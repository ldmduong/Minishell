#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <termios.h>

#include <algorithm>
#include <iostream>
#include <regex>
#include <set>
#include <sstream>
#include <utility>

#include "test_support.h"

namespace {

using namespace test;
#define CHECK(condition) require((condition), "line " + std::to_string(__LINE__) + ": " #condition)

const std::regex sgr(R"(\x1b\[[0-9;]*m)");
const std::string prompt_pattern = R"((?:\x1b\[36m)?minishell(?:\x1b\[0m)? [^\r\n]*? \$ )";

std::string regex_literal(std::string_view text) {
  std::string escaped;
  for (char ch : text) {
    if (std::string_view(R"(\.^$|()[]{}*+?)").find(ch) != std::string_view::npos)
      escaped += '\\';
    escaped += ch;
  }
  return escaped;
}

class Pty {
public:
  explicit Pty(const std::string &binary, unsigned short columns = 120,
               const char *term = "xterm-256color", bool no_color = true,
               const fs::path &cwd = fs::current_path(), const fs::path &output = {},
               int input = -1) {
    const winsize size{24, columns, 0, 0};
    process_.pid = forkpty(&fd_, nullptr, nullptr, &size);
    require(process_.pid >= 0, "forkpty failed");
    if (process_.pid == 0) {
      if (chdir(cwd.c_str()) < 0 || setenv("HOME", cwd.c_str(), 1) < 0 ||
          setenv("TERM", term, 1) < 0 ||
          (no_color ? setenv("NO_COLOR", "1", 1) : unsetenv("NO_COLOR")) < 0)
        _exit(125);
      if (input >= 0 && dup2(input, STDIN_FILENO) < 0)
        _exit(125);
      if (!output.empty()) {
        const int file = open(output.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (file < 0 || dup2(file, STDOUT_FILENO) < 0)
          _exit(125);
        if (file != STDOUT_FILENO)
          close(file);
      }
      close_extra_fds();
      execl(binary.c_str(), binary.c_str(), static_cast<char *>(nullptr));
      _exit(127);
    }
  }

  ~Pty() { close(fd_); }
  pid_t pid() const { return process_.pid; }
  pid_t foreground() const { return tcgetpgrp(fd_); }
  int finish() { return process_.finish(3s); }

  tcflag_t flags() const {
    termios mode{};
    require(tcgetattr(fd_, &mode) == 0, "cannot read terminal mode");
    return mode.c_lflag;
  }

  void resize(unsigned short columns) {
    const winsize size{24, columns, 0, 0};
    require(ioctl(fd_, TIOCSWINSZ, &size) == 0, "resize failed");
  }

  void send(std::string_view text) {
    while (!text.empty()) {
      const auto written = write(fd_, text.data(), text.size());
      if (written < 0 && errno == EINTR)
        continue;
      require(written > 0, "cannot write to PTY");
      text.remove_prefix(written);
    }
  }

  std::string until(std::string_view marker, std::chrono::milliseconds timeout = 4s) {
    return receive([&] {
      const auto match = pending_.find(marker);
      return match == std::string::npos ? match : match + marker.size();
    }, timeout, std::string(marker));
  }

  std::string match(const std::string &pattern, std::chrono::milliseconds timeout = 4s) {
    const std::regex expression(pattern);
    return receive([&] {
      std::smatch found;
      return std::regex_search(pending_, found, expression)
                 ? static_cast<size_t>(found.position() + found.length())
                 : std::string::npos;
    }, timeout, pattern);
  }

  std::string prompt(std::string_view prefix = {}, std::chrono::milliseconds timeout = 4s) {
    return match(regex_literal(prefix) + prompt_pattern, timeout);
  }

private:
  template <class Matcher>
  std::string receive(Matcher end, std::chrono::milliseconds timeout, const std::string &marker) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
      const size_t position = end();
      if (position != std::string::npos) {
        auto result = pending_.substr(0, position);
        pending_.erase(0, position);
        return result;
      }
      const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
          deadline - std::chrono::steady_clock::now()).count();
      if (remaining <= 0)
        break;
      pollfd fd{fd_, POLLIN, 0};
      const int ready = poll(&fd, 1, static_cast<int>(remaining));
      if (ready < 0 && errno == EINTR)
        continue;
      if (ready <= 0)
        break;
      char input[4096];
      const auto length = read(fd_, input, sizeof(input));
      if (length < 0 && errno == EINTR)
        continue;
      if (length <= 0)
        break;
      pending_.append(input, length);
    }
    throw std::runtime_error("waiting for [" + marker + "], got [" + pending_ + ']');
  }

  ChildSession process_;
  int fd_ = -1;
  std::string pending_;
};

std::set<int> children(pid_t pid) {
  const auto id = std::to_string(pid);
  std::istringstream input(read_file(fs::path("/proc") / id / "task" / id / "children"));
  std::set<int> result;
  for (int child; input >> child;)
    result.insert(child);
  return result;
}

std::string read_pid(Pty &shell, const char *prefix) {
  shell.until(prefix);
  const auto output = shell.until("\r\n");
  const auto id = output.substr(0, output.find_first_of(" \r"));
  CHECK(std::regex_match(id, std::regex("[1-9][0-9]*")));
  return id;
}

std::string scheduled_pid(Pty &shell) {
  shell.until("[schedule] PID ");
  const auto output = shell.prompt();
  std::smatch match;
  CHECK(std::regex_search(output, match, std::regex("^[1-9][0-9]*")));
  return match.str();
}

void test_signals(const std::string &binary) {
  Pty shell(binary);
  const auto banner = shell.prompt();
  const std::string greeting = "MINISHELL | ET4291 | Go help de xem lenh";
  CHECK(banner.find(greeting) != std::string::npos && banner.find(greeting) == banner.rfind(greeting));
  CHECK(!std::regex_search(banner, sgr));

  shell.send("echo discarded\x1b\x03");
  shell.prompt("^C\r\n");
  shell.send("echo \"tiếng Việtế\"\x1b[D\x1b[D\x1b[3~ế\x7f\n");
  shell.prompt("\r\ntiếng Việt\r\n");
  shell.send("printf\t\"<%s>\\n\"\t\"two\twords\"\x1b[H");
  shell.until("printf \"<%s>\\n\" \"two words\"\x1b[27D");
  shell.send("\n");
  shell.prompt("\r\n<two\twords>\r\n");

  shell.send("echo alive\n");
  shell.prompt("alive\r\n");
  shell.send("echo draft-ok\x1b[A\x1b[B\n");
  CHECK(std::regex_search(shell.prompt("\r\ndraft-ok\r\n"),
                          std::regex(prompt_pattern + "echo alive")));
  shell.send("history\n");
  CHECK(std::regex_search(shell.prompt("  |  history\r\n"),
          std::regex(R"((^|\r\n) +\d+  \|  echo alive\r\n +\d+  \|  echo draft-ok\r\n)")));

  shell.send("export MINISHELL_SCOPE=parent\n");
  shell.prompt("\r\n");
  for (const auto &job : {std::pair{"cd /", 0}, {"export MINISHELL_SCOPE=background", 0},
                         {"exit 9", 9}}) {
    shell.send(std::string(job.first) + " &\n");
    const auto pid = read_pid(shell, "[nền] pid ");
    shell.until("[xong] pid " + pid + " (mã " + std::to_string(job.second) + ")\r\n");
    shell.prompt();
  }
  shell.send("pwd\n");
  shell.prompt("\r\n" + fs::current_path().string() + "\r\n");
  shell.send("printenv MINISHELL_SCOPE\n");
  shell.prompt("\r\nparent\r\n");

  shell.send("sleep 10\n");
  std::this_thread::sleep_for(200ms);
  shell.send("\x03");
  shell.prompt({}, 3s);
  shell.send("echo survived\n");
  shell.prompt("survived\r\n");

  shell.send("sh -c 'echo interrupt-pipeline-ready >&2; exec sleep 10' | cat\n");
  shell.until("\r\ninterrupt-pipeline-ready\r\n");
  CHECK(children(shell.pid()).size() == 2 && shell.foreground() != shell.pid());
  shell.send("\x03");
  shell.prompt({}, 3s);
  CHECK(shell.foreground() == shell.pid() && children(shell.pid()).empty());

  shell.send("cat\n");
  shell.until("cat\r\n");
  std::this_thread::sleep_for(100ms);
  shell.send("\x03");
  shell.prompt();

  {
    const TempDir work("minishell-ctrl-c");
    const auto script = work.path / "interrupt.ms";
    write_file(script, "echo script-ready\nsleep 10\necho should-not-run\n");
    shell.send("run_script \"" + script.string() + "\"\n");
    shell.until("script-ready\r\n");
    std::this_thread::sleep_for(100ms);
    shell.send("\x03");
    CHECK(shell.prompt().find("should-not-run") == std::string::npos);
  }

  shell.send("dance 5\n");
  shell.until("\r\\o/  ");
  shell.send("\x03");
  shell.prompt({}, 1500ms);

  shell.send("sleep 1 &\n");
  const auto background = read_pid(shell, "[nền] pid ");
  CHECK(shell.prompt().find("[xong]") == std::string::npos);
  CHECK(fs::exists(fs::path("/proc") / background));
  shell.send("echo kept-draft");
  shell.until("[xong] pid " + background + " (mã 0)\r\n");
  shell.match(prompt_pattern + "echo kept-draft");
  shell.send("\n");
  shell.prompt("\r\nkept-draft\r\n");
  CHECK(children(shell.pid()).empty());

  for (int i = 0; i < 20; ++i) {
    shell.send("sh -c 'kill -STOP $$; echo resumed'\n");
    const auto stopped = read_pid(shell, "[dừng] pid ");
    shell.prompt();
    shell.send("resume " + stopped + '\n');
    shell.until("resumed\r\n");
    shell.until("[xong] pid " + stopped);
    shell.prompt();
  }

  shell.send("sh -c 'echo pipeline-ready >&2; sleep 2; echo pipeline-resumed' | cat\n");
  shell.until("\r\npipeline-ready\r\n");
  shell.send("\x1a");
  shell.until("[dừng] pid ");
  const auto stopped = shell.until("\r\n");
  std::smatch group;
  CHECK(std::regex_match(stopped, group, std::regex(R"(\d+ pgid (\d+)\r\n)")));
  shell.prompt();
  CHECK(shell.foreground() == shell.pid());
  const auto pipeline = children(shell.pid());
  CHECK(pipeline.size() == 2);
  shell.send("resume --group " + group.str(1) + '\n');
  auto output = shell.until("pipeline-resumed\r\n");
  const std::regex finished_pattern(R"(\[xong\] pid (\d+))");
  std::set<int> finished;
  for (int attempt = 0; attempt < 3; ++attempt) {
    for (std::sregex_iterator it(output.begin(), output.end(), finished_pattern), end;
         it != end; ++it)
      finished.insert(std::stoi((*it)[1]));
    if (std::includes(finished.begin(), finished.end(), pipeline.begin(), pipeline.end()))
      break;
    if (attempt < 2)
      output = shell.prompt();
  }
  CHECK(std::includes(finished.begin(), finished.end(), pipeline.begin(), pipeline.end()));
  CHECK(children(shell.pid()).empty());
  shell.send("resume --group " + group.str(1) + '\n');
  shell.prompt("resume: không tìm thấy nhóm đang dừng " + group.str(1) + "\r\n");

  shell.send("schedule 30 echo cancelled\n");
  const auto scheduled = scheduled_pid(shell);
  shell.send("schedule list\n");
  CHECK(shell.until("còn ").find("PID " + scheduled + " ") != std::string::npos);
  shell.prompt();
  shell.send("schedule cancel " + scheduled + '\n');
  shell.until("Đã gửi yêu cầu hủy lịch PID " + scheduled);
  shell.until("[xong] pid " + scheduled + " (mã 143)\r\n");
  shell.prompt();
  shell.send("schedule list\n");
  CHECK(shell.prompt("\r\n").find("PID " + scheduled + " ") == std::string::npos);

  shell.send("schedule 1 echo scheduled-ok\n");
  const auto expiring = scheduled_pid(shell);
  shell.send("sleep 2\n");
  shell.until("scheduled-ok\r\n");
  shell.prompt();
  shell.send("schedule cancel " + expiring + '\n');
  shell.until("không tìm thấy lịch PID");
  shell.prompt();
  shell.send("exit 7\n");
  CHECK(shell.finish() == 7);
}

void test_shutdown(const std::string &binary) {
  for (int stop : {0, SIGTERM, SIGHUP}) {
    Pty shell(binary);
    shell.prompt();
    shell.send("sleep 60 &\n");
    const auto job = read_pid(shell, "[nền] pid ");
    shell.prompt();
    shell.send("x");
    shell.match(prompt_pattern + "x");
    const tcflag_t flags = ICANON | ECHO;
    CHECK((shell.flags() & flags) == 0);
    if (stop)
      CHECK(kill(shell.pid(), stop) == 0);
    else
      shell.send("\x7f\x04");
    CHECK(shell.finish() == (stop ? 128 + stop : 0));
    CHECK((shell.flags() & flags) == flags);
    CHECK(!fs::exists(fs::path("/proc") / job));
  }
}

void test_redirected_interrupt(const std::string &binary) {
  const TempDir work("minishell-redirected-input");
  const auto script = work.path / "interrupt.ms";
  write_file(script, "sh -c 'echo interrupt-ready >&2; exec sleep 10' | cat\n"
                     "sh -c 'echo should-not-run >&2'\n");
  const std::string commands = "run_script interrupt.ms\nsh -c 'echo continued >&2'\n";
  const auto file = work.path / "input";
  write_file(file, commands);

  for (bool use_pipe : {false, true}) {
    int input;
    if (use_pipe) {
      int fds[2];
      CHECK(pipe2(fds, O_CLOEXEC) == 0);
      const auto count = write(fds[1], commands.data(), commands.size());
      close(fds[1]);
      input = fds[0];
      CHECK(count == static_cast<ssize_t>(commands.size()));
    } else {
      input = open(file.c_str(), O_RDONLY | O_CLOEXEC);
      CHECK(input >= 0);
    }
    Pty shell(binary, 120, "xterm-256color", true, work.path, {}, input);
    close(input);
    shell.until("interrupt-ready\r\n");
    CHECK(shell.foreground() == shell.pid());
    shell.send("\x03");
    CHECK(shell.until("continued\r\n", 3s).find("should-not-run") == std::string::npos);
    CHECK(shell.finish() == 0);
  }
}

void test_ui(const std::string &binary) {
  const TempDir work("minishell-ui");
  fs::create_directory(work.path / "short");
  const std::string long_path = "directory-long-long-long-long-long-long-long-long-long-long-tail";
  fs::create_directory(work.path / long_path);
  write_file(work.path / "plain.ms", "help\n");
  {
    Pty shell(binary, 40, "xterm-256color", false, work.path);
    auto output = shell.prompt();
    CHECK(output.find("\x1b[36mMINISHELL\x1b[0m") != std::string::npos);
    CHECK(output.find("\x1b[34m~\x1b[0m") != std::string::npos);
    auto plain_prompt = [&] { return std::regex_replace(shell.prompt("\r\n"), sgr, ""); };
    auto ends_with = [](const std::string &text, std::string_view ending) {
      return text.size() >= ending.size() &&
             text.compare(text.size() - ending.size(), ending.size(), ending) == 0;
    };
    shell.send("cd short\n");
    CHECK(ends_with(plain_prompt(), "minishell ~/short $ "));
    shell.send("false\n");
    output = shell.prompt("\r\n");
    CHECK(output.find("\x1b[31m [exit 1]\x1b[0m") != std::string::npos);
    CHECK(ends_with(std::regex_replace(output, sgr, ""), "minishell ~/short [exit 1] $ "));
    shell.send("cd ..\n");
    CHECK(ends_with(plain_prompt(), "minishell ~ $ "));
    shell.send("bookmark add saved short\n");
    shell.prompt("\r\n");
    shell.send("bookmark go saved\n");
    CHECK(ends_with(plain_prompt(), "minishell ~/short $ "));
    shell.send("cd ../" + long_path + '\n');
    CHECK(std::regex_search(plain_prompt(), std::regex(R"(minishell \.\.\.[^ ]*tail \$ $)")));
    shell.send("cd ..\n");
    CHECK(ends_with(plain_prompt(), "minishell ~ $ "));

    const std::string payload = std::string(90, 'x') + '!';
    const std::string draft = "Echo " + payload;
    shell.send(draft);
    shell.until("\r" + payload.substr(59));
    shell.send("\x1b[H");
    shell.until("\x1b[2A\x1b[14C");
    shell.resize(80);
    shell.until("\x1b[1A\x1b[14C");
    shell.resize(120);
    shell.until(draft + "\x1b[96D");
    shell.send("\x1b[3~e\x1b[F\n");
    shell.prompt("\r\n" + payload + "\r\n");

    for (unsigned short width : {40, 80, 120}) {
      shell.resize(width);
      shell.send("help\n");
      shell.until("\r\nCác lệnh builtin, chia theo nhóm:\r\n");
      output = shell.prompt();
      CHECK(output.find("\x1b[36m") != std::string::npos);
      std::istringstream lines(std::regex_replace(output, sgr, ""));
      bool pwd = false;
      for (std::string line; std::getline(lines, line);) {
        const auto characters = std::count_if(line.begin(), line.end(), [](unsigned char ch) {
          return ch != '\r' && (ch & 0xc0) != 0x80;
        });
        CHECK(characters < width);
        pwd |= line.find("pwd") != std::string::npos;
      }
      CHECK(pwd);
    }

    shell.send("help > help.txt\n");
    shell.prompt("\r\n");
    output = read_file(work.path / "help.txt");
    CHECK(output.find("MINISHELL") == std::string::npos && !std::regex_search(output, sgr));
    shell.send("run_script plain.ms\n");
    shell.until("\r\nCác lệnh builtin, chia theo nhóm:\r\n");
    CHECK(!std::regex_search(shell.until("chạy nền &\r\n"), sgr));
    shell.prompt();

    auto set_red = [&] {
      shell.send("color red\n");
      shell.until("\r\n\x1b[31m");
      shell.prompt();
    };
    set_red();
    shell.send("color reset\n");
    shell.until("\r\n\x1b[0m");
    shell.prompt();
    set_red();
    shell.send("echo plain-child\n");
    shell.prompt("\r\n\x1b[0mplain-child\r\n");
    set_red();
    shell.send("exit\n");
    shell.until("exit\r\n\x1b[0m");
    CHECK(shell.finish() == 0);
  }
  {
    Pty shell(binary, 120, "dumb", false, work.path);
    CHECK(shell.prompt().find('\x1b') == std::string::npos);
    shell.send("help\n");
    CHECK(shell.prompt("\r\n").find('\x1b') == std::string::npos);
    shell.send("exit\n");
    CHECK(shell.finish() == 0);
  }
  {
    const auto captured = work.path / "redirected.txt";
    Pty shell(binary, 120, "xterm-256color", false, work.path, captured);
    shell.send("help\nexit 7\n");
    CHECK(shell.finish() == 7);
    const auto output = read_file(captured);
    CHECK(output.find("MINISHELL") == std::string::npos &&
          output.find("minishell ") == std::string::npos &&
          output.find("Điều hướng") != std::string::npos && output.find('\x1b') == std::string::npos);
  }
}

} // namespace

int main(int argc, char **argv) {
  try {
    test::require(argc == 2, "usage: test_ctrl_c MINISHELL");
    test::become_subreaper();
    const auto binary = test::fs::absolute(argv[1]).string();
    test_redirected_interrupt(binary);
    test_signals(binary);
    test_shutdown(binary);
    test_ui(binary);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
