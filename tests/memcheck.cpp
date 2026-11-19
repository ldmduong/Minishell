#include <fcntl.h>

#include <cstdio>
#include <iostream>
#include <regex>
#include <vector>

#include "test_support.h"

namespace {

using namespace test;

struct Output {
  int status;
  std::string out;
  std::string err;
};

Output run(const std::vector<std::string> &command, std::string_view source,
           const fs::path &directory) {
  write_file(directory / "stdin", source);
  std::vector<char *> args;
  for (const auto &arg : command)
    args.push_back(const_cast<char *>(arg.c_str()));
  args.push_back(nullptr);

  ChildSession process;
  process.pid = fork();
  require(process.pid >= 0, "fork failed");
  if (process.pid == 0) {
    if (setsid() < 0 || chdir(directory.c_str()) < 0)
      _exit(125);
    const char *files[] = {"stdin", "stdout", "stderr"};
    for (int fd = 0; fd < 3; ++fd) {
      const int flags = fd == 0 ? O_RDONLY : O_WRONLY | O_CREAT | O_TRUNC;
      const int opened = open(files[fd], flags, 0600);
      if (opened < 0 || dup2(opened, fd) < 0)
        _exit(125);
      if (opened != fd)
        close(opened);
    }
    close_extra_fds();
    execvp(args[0], args.data());
    perror(args[0]);
    _exit(127);
  }
  const int status = process.finish(50s);
  return {status, read_file(directory / "stdout"), read_file(directory / "stderr")};
}

unsigned count(const std::ssub_match &match) {
  unsigned value = 0;
  for (auto it = match.first; it != match.second; ++it) {
    if (*it != ',')
      value = value * 10 + static_cast<unsigned>(*it - '0');
  }
  return value;
}

bool check_logs(const fs::path &directory, const std::string &prefix, bool track_fds) {
  const std::regex summary(track_fds ? R"(FILE DESCRIPTORS: ([\d,]+) open)"
                                   : R"(ERROR SUMMARY: ([\d,]+) errors)");
  const std::regex opened(R"(\bOpen (?:file descriptor|[\w/ -]*socket) (\d+)(?:[: ]))");
  const std::regex invalid("invalid file descriptor|already closed|bad file descriptor",
                           std::regex_constants::icase);
  size_t reports = 0;
  std::vector<std::string> problems;
  for (const auto &entry : fs::directory_iterator(directory)) {
    if (entry.path().filename().string().compare(0, prefix.size() + 1, prefix + '.') != 0)
      continue;
    const auto log = read_file(entry.path());
    bool failed = false;
    for (std::sregex_iterator it(log.begin(), log.end(), summary), end; it != end; ++it) {
      ++reports;
      if (count((*it)[1]) > (track_fds ? 3u : 0u))
        failed = true;
    }
    if (track_fds) {
      for (std::sregex_iterator it(log.begin(), log.end(), opened), end; it != end; ++it)
        failed |= count((*it)[1]) > 2;
      failed |= std::regex_search(log, invalid);
    }
    if (failed)
      problems.push_back((track_fds ? "unexpected descriptor state: " : "Memcheck errors: ") +
                         entry.path().string());
  }
  if (!reports)
    problems.emplace_back("no completed Valgrind reports");
  std::cout << prefix << ": " << reports << " completed reports, "
            << problems.size() << " issues" << std::endl;
  for (const auto &problem : problems)
    std::cerr << problem << '\n';
  return problems.empty();
}

int check(const fs::path &build) {
  const auto binary = (build / "minishell").string();
  const auto driver = (build / "test_processes").string();
  const auto logs = unique_dir(build / "memcheck-XXXXXX");
  std::cout << "Valgrind logs: " << logs.string() << std::endl;
  const TempDir work("minishell-memcheck");
  write_file(work.path / "input.txt", "input\n");
  write_file(work.path / "outer.ms", "run_script inner.ms\n");
  write_file(work.path / "inner.ms", "echo nested-script\n");

  bool failed = false;
  for (bool track_fds : {false, true}) {
    // Valgrind may count redirected fd 0–2 at child exit as errors.
    // Audit descriptors separately so they cannot mask memory errors.
    for (const std::string name : {"smoke", "zombies", "orphans"}) {
      const std::string prefix = (track_fds ? "fds-" : "memory-") + name;
      std::vector<std::string> command = {
          "valgrind", "--leak-check=full", "--show-leak-kinds=all",
          "--errors-for-leak-kinds=definite,indirect,possible",
          track_fds ? "--track-fds=yes" : "--track-fds=no",
          "--log-file=" + (logs / (prefix + ".%p.log")).string()};
      if (!track_fds)
        command.emplace_back("--error-exitcode=99");
      std::string_view source;
      if (name == "smoke") {
        command.push_back(binary);
        source = "pwd\nprintf \"unterminated\n./missing-memcheck-probe\n"
                 "pwd < input.txt > missing/out\nprintf abc | cat | wc -c\n"
                 "run_script outer.ms\nsleep 60 &\nschedule 60 /bin/true\nexit\n";
      } else {
        command.insert(command.end(), {"--trace-children=yes",
            "--trace-children-skip=/bin/sleep,/bin/sh,/bin/true", driver, binary, name});
      }
      try {
        const auto output = run(command, source, work.path);
        require(output.status == 0,
                "exit " + std::to_string(output.status) + '\n' + output.out + output.err);
        if (name == "smoke")
          require(output.out.find("\n3\nnested-script\n") != std::string::npos &&
                  output.err.find("lỗi cú pháp:") != std::string::npos &&
                  output.err.find("không tìm thấy lệnh") != std::string::npos &&
                  output.err.find("missing/out") != std::string::npos,
                  "smoke paths incomplete:\n" + output.out + output.err);
      } catch (const std::exception &error) {
        failed = true;
        std::cerr << prefix << ": " << error.what() << '\n';
      }
      failed |= !check_logs(logs, prefix, track_fds);
    }
  }
  return failed ? 1 : 0;
}

} // namespace

int main(int argc, char **argv) {
  try {
    test::require(argc == 2, "usage: memcheck BUILD_DIR");
    test::become_subreaper();
    return check(test::fs::absolute(argv[1]));
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
