#include "minishell/core/executor.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <map>
#include <set>
#include <thread>
#include <vector>

#include "minishell/builtins/scripting/scheduler.h"
#include "minishell/core/line_editor.h"
#include "minishell/core/shell.h"
#include "minishell/core/terminal.h"

namespace minishell {
namespace {

const pid_t shell_pid = getpid();

struct ChildJob {
  pid_t group;
  bool stopped = false;
};

std::map<pid_t, ChildJob> live_children;
std::set<pid_t> owned_groups;

volatile std::sig_atomic_t pending_interrupt = 0;

void note_foreground_interrupt(int) {
  pending_interrupt = 1;
  wake_child_wait();
}

class ForegroundInterrupt {
public:
  bool prepare() {
    pending_interrupt = 0;
    struct sigaction action{};
    action.sa_handler = note_foreground_interrupt;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, &previous_) < 0) {
      std::perror("sigaction: SIGINT");
      return false;
    }
    // Hold SIGINT until every child has a process group and can handle it.
    sigset_t blocked;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    if (sigprocmask(SIG_BLOCK, &blocked, &mask_) < 0) {
      std::perror("sigprocmask: SIGINT");
      sigaction(SIGINT, &previous_, nullptr);
      return false;
    }
    active_ = true;
    return true;
  }

  void restore_mask() const {
    if (active_)
      sigprocmask(SIG_SETMASK, &mask_, nullptr);
  }

  void forward(pid_t group) {
    if (active_ && pending_interrupt) {
      pending_interrupt = 0;
      interrupted_ = true;
      kill(-group, SIGINT);
    }
  }

  void child_interrupted() {
    if (active_)
      interrupted_ = true;
    else
      raise(SIGINT);
  }

  void finish() const {
    if (active_) {
      sigaction(SIGINT, &previous_, nullptr);
      if (interrupted_ || pending_interrupt)
        raise(SIGINT);
    }
  }

private:
  struct sigaction previous_{};
  sigset_t mask_{};
  bool active_ = false;
  bool interrupted_ = false;
};

bool has_group_children(pid_t group) {
  siginfo_t info{};
  int result;
  do {
    result = waitid(P_PGID, group, &info, WEXITED | WNOHANG | WNOWAIT);
  } while (result < 0 && errno == EINTR);
  return result == 0;
}

void prune_groups() {
  // An adopted descendant keeps the group owned after the original leader is reaped.
  for (auto group = owned_groups.begin(); group != owned_groups.end();) {
    if (!has_group_children(*group))
      group = owned_groups.erase(group);
    else
      ++group;
  }
}

bool install_fd(int source, int target) {
  if (source < 0 || source == target)
    return true;
  bool installed = dup2(source, target) >= 0;
  if (!installed)
    std::perror("dup2");
  close(source);
  return installed;
}

int redirect_target(RedirectMode mode) {
  return mode == RedirectMode::read ? STDIN_FILENO : STDOUT_FILENO;
}

bool apply_redirects(const Command &command) {
  for (const Redirect &redirect : command.redirects) {
    int flags = O_RDONLY;
    if (redirect.mode != RedirectMode::read) {
      flags = O_WRONLY | O_CREAT |
              (redirect.mode == RedirectMode::append ? O_APPEND : O_TRUNC);
    }
    int fd = open(redirect.path.c_str(), flags, 0666);
    if (fd < 0) {
      std::perror(("minishell: '" + redirect.path + "'").c_str());
      return false;
    }
    if (!install_fd(fd, redirect_target(redirect.mode)))
      return false;
  }

  return true;
}

void close_fd(int fd) {
  if (fd >= 0)
    close(fd);
}

int exit_status(int status) {
  if (WIFEXITED(status))
    return WEXITSTATUS(status);
  if (WIFSIGNALED(status))
    return 128 + WTERMSIG(status);
  if (WIFSTOPPED(status))
    return 128 + WSTOPSIG(status);
  return 0;
}

void forget_child(pid_t child) {
  builtins::forget_scheduled(child);
  live_children.erase(child);
}

void report_finished(pid_t child, int status) {
  forget_child(child);
  const int code = exit_status(status);
  std::cout << terminal::paint("[xong]", code == 0 ? terminal::Color::green
                                                    : terminal::Color::yellow)
            << " pid " << child << " (mã " << code
            << ")\n";
}

pid_t wait_child(int &status, int options) {
  pid_t child;
  do {
    child = waitpid(-1, &status, options);
  } while (child < 0 && errno == EINTR);
  if (child < 0 && errno == ECHILD) {
    while (!live_children.empty())
      forget_child(live_children.begin()->first);
    owned_groups.clear();
    errno = ECHILD;
  } else if (child > 0 && (WIFEXITED(status) || WIFSIGNALED(status))) {
    prune_groups();
  }
  return child;
}

int wait_pipeline(std::set<pid_t> &children, pid_t last_child,
                  pid_t group, int options, bool &stopped,
                  ForegroundInterrupt &interrupt) {
  int result = 0;
  const bool main_shell = getpid() == shell_pid;
  while (!children.empty() && !termination_signal()) {
    interrupt.forward(group);
    int status = 0;
    pid_t child = wait_child(status, options | (main_shell ? WNOHANG : 0));
    if (child == 0) {
      if (!wait_for_child_event())
        return 1;
      continue;
    }
    if (child < 0) {
      std::perror("waitpid");
      return 1;
    }
    auto member = children.find(child);
    if (member == children.end()) {
      if (!WIFSTOPPED(status))
        report_finished(child, status);
      continue;
    }
    if (WIFSTOPPED(status)) {
      stopped = true;
      if (group > 0) {
        kill(-group, SIGSTOP);
      } else {
        for (pid_t pid : children)
          kill(pid, SIGSTOP);
      }
      std::cout << terminal::paint("[dừng]", terminal::Color::yellow)
                << " pid " << child;
      if (group > 0) {
        for (pid_t pid : children)
          live_children.at(pid).stopped = true;
        std::cout << " pgid " << group;
      }
      std::cout << '\n';
      return exit_status(status);
    }
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGINT)
      interrupt.child_interrupted();
    if (child == last_child)
      result = exit_status(status);
    forget_child(child);
    children.erase(member);
  }
  return result;
}

int flush_builtin(int result) {
  if (std::cout.flush())
    return result;
  std::cout.clear();
  std::clearerr(stdout);
  std::cerr << "minishell: lỗi ghi đầu ra\n";
  return result == 0 ? 1 : result;
}

int run_builtin_in_shell(Shell &shell, const Command &command) {
  if (command.redirects.empty())
    return flush_builtin(shell.registry().run(shell, command.args));

  int saved[] = {-1, -1};
  for (const Redirect &redirect : command.redirects) {
    int target = redirect_target(redirect.mode);
    if (saved[target] >= 0)
      continue;
    saved[target] = fcntl(target, F_DUPFD_CLOEXEC, 3);
    if (saved[target] < 0) {
      std::perror("fcntl");
      for (int fd : saved)
        close_fd(fd);
      return 1;
    }
  }

  int result = 1;
  if (apply_redirects(command)) {
    result = flush_builtin(shell.registry().run(shell, command.args));
  }

  for (int target : {STDIN_FILENO, STDOUT_FILENO}) {
    if (!install_fd(saved[target], target))
      result = 1;
  }
  return result;
}

[[noreturn]] void run_child(Shell &shell, const Command &command, int input,
                           const int next_pipe[2], bool background,
                           pid_t group, const int gate[2],
                           const ForegroundInterrupt &interrupt) {
  signal(SIGINT, SIG_DFL);
  close_child_events();
  live_children.clear();
  owned_groups.clear();
  signal(SIGCHLD, SIG_DFL);
  signal(SIGPIPE, SIG_DFL);
  signal(SIGTSTP, SIG_DFL);
  signal(SIGTTIN, SIG_DFL);
  signal(SIGTTOU, SIG_DFL);

  if (group >= 0 && setpgid(0, group) < 0) {
    std::perror("setpgid");
    _exit(1);
  }
  interrupt.restore_mask();
  if (gate[0] >= 0) {
    close(gate[1]);
    char byte;
    ssize_t count;
    do {
      count = read(gate[0], &byte, 1);
    } while (count < 0 && errno == EINTR);
    close(gate[0]);
    if (count != 0)
      _exit(1);
  }

  close_fd(next_pipe[0]);
  if (input < 0 && background) {
    input = open("/dev/null", O_RDONLY);
    if (input < 0) {
      std::perror("/dev/null");
      _exit(1);
    }
  }
  if (!install_fd(input, STDIN_FILENO) ||
      !install_fd(next_pipe[1], STDOUT_FILENO) || !apply_redirects(command))
    _exit(1);

  if (shell.registry().has(command.args[0])) {
    int result = flush_builtin(shell.registry().run(shell, command.args));
    std::cerr.flush();
    _exit(result);
  }

  std::vector<char *> argv;
  argv.reserve(command.args.size() + 1);
  for (const std::string &argument : command.args) {
    argv.push_back(const_cast<char *>(argument.c_str()));
  }
  argv.push_back(nullptr);
  execvp(argv[0], argv.data());

  const int error = errno;
  const char *message =
      error == ENOENT ? "không tìm thấy lệnh" : std::strerror(error);
  std::cerr << terminal::paint("minishell:", terminal::Color::red, STDERR_FILENO)
            << ' ' << command.args[0] << ": " << message << '\n';
  std::cerr.flush();
  _exit(error == ENOENT ? 127 : 126);
}

} // namespace

int Executor::run(Shell &shell, const Pipeline &pipeline) {
  if (termination_signal())
    return 128 + termination_signal();
  if (pipeline.commands.empty())
    return 0;
  for (const Command &command : pipeline.commands) {
    if (command.args.empty())
      return 2;
  }
  const Command &first = pipeline.commands.front();
  if (pipeline.commands.size() != 1 || pipeline.background ||
      !first.redirects.empty() || first.args[0] != "color")
    terminal::reset_color();

  if (pipeline.commands.size() == 1 && !pipeline.background &&
      first.args[0] != "cat" && shell.registry().has(first.args[0])) {
    return run_builtin_in_shell(shell, first);
  }

  const bool terminal = !pipeline.background && getpid() == shell_pid &&
                        tcgetpgrp(STDIN_FILENO) == getpgrp();
  ForegroundInterrupt interrupt;
  if (!terminal && !pipeline.background && getpid() == shell_pid && !interrupt.prepare())
    return 1;
  termios terminal_modes{};
  bool saved_modes = terminal && tcgetattr(STDIN_FILENO, &terminal_modes) == 0;
  int gate[2] = {-1, -1};
  // Release foreground children only after their group owns the terminal.
  if (terminal && pipe2(gate, O_CLOEXEC) != 0) {
    std::perror("pipe");
    return 1;
  }

  std::cout.flush();
  std::set<pid_t> children;
  pid_t group = getpid() == shell_pid ? 0 : -1;
  pid_t last_child = 0;
  int input = -1;
  size_t stage = 0;
  for (; stage < pipeline.commands.size() && !termination_signal(); ++stage) {
    int next_pipe[2] = {-1, -1};
    if (stage + 1 < pipeline.commands.size() && pipe2(next_pipe, O_CLOEXEC) != 0) {
      std::perror("pipe");
      break;
    }
    pid_t child = fork();
    if (child == 0)
      run_child(shell, pipeline.commands[stage], input, next_pipe,
                pipeline.background, group, gate, interrupt);
    close_fd(input);
    close_fd(next_pipe[1]);
    input = next_pipe[0];
    if (child < 0) {
      std::perror("fork");
      break;
    }
    children.insert(child);
    last_child = child;
    if (group == 0)
      group = child;
    if (group > 0 && setpgid(child, group) < 0 && errno != EACCES) {
      std::perror("setpgid");
      track_child(child, 0);
      break;
    }
    track_child(child, group > 0 ? group : 0);
  }
  close_fd(input);
  close_fd(gate[0]);
  bool started = stage == pipeline.commands.size() && !termination_signal();
  if (started && terminal && tcsetpgrp(STDIN_FILENO, group) < 0) {
    std::perror("tcsetpgrp");
    started = false;
  }
  if (!started && !termination_signal()) {
    for (pid_t child : children)
      kill(child, SIGKILL);
  }
  close_fd(gate[1]);
  interrupt.restore_mask();

  if (started && pipeline.background) {
    std::cout << terminal::paint("[nền]", terminal::Color::cyan)
              << " pid " << last_child << '\n';
    return 0;
  }

  bool stopped = false;
  int result = wait_pipeline(children, last_child, group, started ? WUNTRACED : 0,
                             stopped, interrupt);
  interrupt.finish();
  if (started && terminal) {
    if (tcsetpgrp(STDIN_FILENO, getpgrp()) < 0) {
      std::perror("tcsetpgrp");
      return 1;
    }
    if ((stopped || termination_signal()) && saved_modes)
      tcsetattr(STDIN_FILENO, TCSADRAIN, &terminal_modes);
  }
  return started ? result : 1;
}

bool Executor::reap_background(const std::function<void()> &before_report) {
  int status = 0;
  bool reported = false;
  pid_t child;
  while ((child = wait_child(status, WNOHANG)) > 0) {
    if (!reported && before_report)
      before_report();
    report_finished(child, status);
    reported = true;
  }
  return reported;
}

void Executor::track_child(pid_t child, pid_t group) {
  live_children.insert_or_assign(child, ChildJob{group});
  if (group > 0)
    owned_groups.insert(group);
}

bool Executor::shutdown() {
  if (getpid() != shell_pid)
    return true;
  using namespace std::chrono_literals;
  auto reaped = [] {
    int status;
    for (pid_t child; (child = wait_child(status, WNOHANG)) > 0;)
      forget_child(child);
    return live_children.empty() && owned_groups.empty();
  };
  auto signal_jobs = [](int signal) {
    prune_groups();
    for (pid_t group : owned_groups) {
      if (group != getpgrp() && has_group_children(group))
        kill(-group, signal);
    }
    for (const auto &[pid, job] : live_children) {
      if (job.group == 0 || job.group == getpgrp() || getpgid(pid) != job.group)
        kill(pid, signal);
    }
  };
  auto await_reaping = [&](auto interval) {
    const auto deadline = std::chrono::steady_clock::now() + interval;
    while (!reaped()) {
      if (std::chrono::steady_clock::now() >= deadline)
        return false;
      std::this_thread::sleep_for(10ms);
    }
    return true;
  };
  if (reaped())
    return true;
  signal_jobs(SIGTERM);
  // A stopped job needs SIGCONT to handle its pending SIGTERM.
  signal_jobs(SIGCONT);
  if (await_reaping(300ms))
    return true;
  signal_jobs(SIGKILL);
  return await_reaping(1s);
}

int Executor::resume_group(pid_t group) {
  if (getpid() != shell_pid || group <= 0 ||
      std::none_of(live_children.begin(), live_children.end(),
                   [group](const auto &entry) {
                     return entry.second.stopped && entry.second.group == group &&
                            getpgid(entry.first) == group;
                   })) {
    std::cerr << "resume: không tìm thấy nhóm đang dừng " << group << '\n';
    return 1;
  }
  if (kill(-group, SIGCONT) != 0) {
    std::perror("resume: SIGCONT");
    return 1;
  }
  for (auto &[pid, job] : live_children) {
    if (job.group == group)
      job.stopped = false;
  }
  return 0;
}

} // namespace minishell
