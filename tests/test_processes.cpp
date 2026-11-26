#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

void require(bool ok, const std::string &message) {
  if (!ok)
    throw std::runtime_error(message);
}

struct Marker {
  char path[sizeof("/tmp/minishell-process-XXXXXX")] = "/tmp/minishell-process-XXXXXX";
  Marker() {
    int fd = mkstemp(path);
    require(fd >= 0, "cannot create process test marker");
    close(fd);
  }
  ~Marker() { unlink(path); }
};

template <typename Condition>
void await(Condition ready, const std::string &message) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!ready()) {
    require(std::chrono::steady_clock::now() < deadline, message);
    std::this_thread::sleep_for(10ms);
  }
}

struct Process {
  pid_t pid;
  pid_t parent = 0;
  pid_t group = 0;
  char state = 0;
  unsigned long long start = 0;
};

Process inspect(pid_t pid) {
  Process process{pid};
  std::ifstream file("/proc/" + std::to_string(pid) + "/stat");
  std::string line;
  if (!std::getline(file, line))
    return process;
  std::istringstream fields(line.substr(line.rfind(')') + 2));
  fields >> process.state >> process.parent >> process.group;
  for (int field = 6; field < 22; ++field)
    fields >> line;
  fields >> process.start;
  return process;
}

std::vector<Process> children_of(pid_t parent) {
  const std::string id = std::to_string(parent);
  std::ifstream file("/proc/" + id + "/task/" + id + "/children");
  std::vector<Process> children;
  for (pid_t pid; file >> pid;) {
    Process child = inspect(pid);
    if (child.parent == parent)
      children.push_back(child);
  }
  return children;
}

class Session {
public:
  explicit Session(const char *binary, int output = -1) {
    int pipe[2];
    require(pipe2(pipe, O_CLOEXEC) == 0, "pipe2 failed");
    pid = fork();
    if (pid == 0) {
      close(pipe[1]);
      std::signal(SIGPIPE, SIG_DFL);
      if (pipe[0] == STDIN_FILENO ? fcntl(pipe[0], F_SETFD, 0) < 0
                                 : dup2(pipe[0], STDIN_FILENO) < 0)
        _exit(125);
      if (pipe[0] != STDIN_FILENO)
        close(pipe[0]);
      if (output >= 0 && dup2(output, STDOUT_FILENO) < 0)
        _exit(125);
      execl(binary, binary, static_cast<char *>(nullptr));
      _exit(127);
    }
    close(pipe[0]);
    if (pid < 0) {
      close(pipe[1]);
      throw std::runtime_error("fork failed");
    }
    input = pipe[1];
  }

  ~Session() {
    eof();
    // The subreaper owns both the shell and any children it leaves behind.
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
      for (const Process &child : children_of(getpid())) {
        if (child.state != 'Z')
          kill(child.pid, SIGKILL);
      }
      const pid_t result = waitpid(-1, nullptr, WNOHANG);
      if (result < 0 && errno == ECHILD)
        return;
      if (result == 0)
        std::this_thread::sleep_for(10ms);
    }
    std::cerr << "timed out cleaning up test children\n";
  }

  void send(const std::string &commands) const {
    require(write(input, commands.data(), commands.size()) ==
                static_cast<ssize_t>(commands.size()),
            "cannot send commands to minishell");
  }

  void eof() {
    if (input >= 0) {
      close(input);
      input = -1;
    }
  }

  int finish() {
    int status = 0;
    await([&] {
      const pid_t result = waitpid(pid, &status, WNOHANG);
      require(result >= 0 || errno == EINTR, "waitpid failed");
      return result == pid;
    }, "minishell did not exit");
    return status;
  }

  pid_t pid;

private:
  int input;
};

std::vector<Process> wait_for_children(pid_t shell, size_t count,
                                       bool expect_stopped = false) {
  std::vector<Process> children;
  await([&] {
    children = children_of(shell);
    size_t stopped = 0;
    std::set<pid_t> groups;
    for (const Process &child : children) {
      if (!child.start || child.state == 'Z')
        return false;
      if (child.state == 'T')
        ++stopped;
      groups.insert(child.group);
    }
    if (children.size() != count || stopped != (expect_stopped ? 1u : 0u))
      return false;
    return !expect_stopped || ((count == 1 || groups.size() + 1 == count) &&
                               groups.count(inspect(shell).group) == 0);
  }, "minishell did not start the expected jobs");
  return children;
}

void expect_reaped(pid_t shell, const std::vector<Process> &children) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  for (const Process &child : children) {
    for (Process current = inspect(child.pid); current.state && current.start == child.start;
         current = inspect(child.pid)) {
      require(!current.parent || current.parent == shell,
              "child was reparented while testing reaping");
      require(std::chrono::steady_clock::now() < deadline,
              "child " + std::to_string(child.pid) + " was not reaped, state " + current.state);
      std::this_thread::sleep_for(10ms);
    }
  }
  const Process parent = inspect(shell);
  require(parent.state && parent.state != 'Z', "minishell exited before reaping its jobs");
}

void test_zombies(const char *binary) {
  Session shell(binary);
  // Let jobs exit normally to avoid racing a signal against their exec.
  const std::string jobs =
      "/bin/sleep 1 &\n/bin/sleep 1 &\n/bin/sleep 1 | /bin/sleep 1 &\n";
  for (int round = 0; round < 3; ++round) {
    shell.send(jobs);
    const auto children = wait_for_children(shell.pid, 4);
    expect_reaped(shell.pid, children);
    require(children_of(shell.pid).empty(), "unexpected child after reaping");
  }

  shell.send("schedule 60 /bin/true\n");
  const auto scheduled = wait_for_children(shell.pid, 1);
  const auto scheduled_pid = std::to_string(scheduled[0].pid);
  shell.send("stop " + scheduled_pid + "\n");
  await([&] { return inspect(scheduled[0].pid).state == 'T'; },
        "scheduled job did not stop");
  shell.send("schedule cancel " + scheduled_pid + "\n");
  expect_reaped(shell.pid, scheduled);

  Marker listing;
  shell.send("schedule 1 /bin/sh -c 'trap \"\" TERM; kill -STOP $$; exec /bin/sleep 60'\n");
  const auto resistant = wait_for_children(shell.pid, 1, true);
  shell.send("schedule cancel " + std::to_string(resistant[0].pid) +
             "\nschedule list > " + listing.path + "\n");
  await([&] {
    std::ifstream file(listing.path);
    std::string label;
    pid_t pid;
    return (file >> label >> pid) && label == "PID" && pid == resistant[0].pid;
  }, "running job disappeared from the schedule before it was reaped");
  require(kill(resistant[0].pid, SIGKILL) == 0, "cannot terminate resistant test job");
  expect_reaped(shell.pid, resistant);

  shell.send("schedule 1 /bin/true\n");
  expect_reaped(shell.pid, wait_for_children(shell.pid, 1));

  shell.send(jobs);
  const auto children = wait_for_children(shell.pid, 4);
  shell.send("/bin/sh -c 'read -r line; exit 23'\n");
  wait_for_children(shell.pid, 5);
  expect_reaped(shell.pid, children);
  shell.send("continue\n");
  shell.eof();
  const int status = shell.finish();
  require(WIFEXITED(status) && WEXITSTATUS(status) == 23, "wrong foreground exit status");
}

void test_missing_command(const char *binary) {
  Session shell(binary);
  shell.send("./missing-process-probe\n");
  shell.eof();
  const int status = shell.finish();
  require(WIFEXITED(status) && WEXITSTATUS(status) == 127, "wrong status for missing command");
  require(children_of(getpid()).empty(), "missing-command child was not reaped by the shell");
}

bool expect_gone(const std::vector<Process> &children, const std::string &mode) {
  bool clean = true;
  for (const Process &child : children) {
    const Process current = inspect(child.pid);
    if (!current.state || current.start != child.start)
      continue;
    std::cerr << mode << ": pid " << current.pid << ", pgid " << current.group
              << ", ppid " << child.parent << " -> " << current.parent
              << ", state " << current.state
              << (current.state == 'Z' ? " (unreaped zombie)\n" : " (orphan)\n");
    clean = false;
  }
  return clean;
}

bool expect_clean_shutdown(const std::vector<Process> &children, const std::string &mode) {
  const bool recorded_clean = expect_gone(children, mode);
  const bool adopted_clean = expect_gone(children_of(getpid()), mode + " (adopted by runner)");
  return recorded_clean && adopted_clean;
}

bool test_orphans(const char *binary, const std::string &mode, int signal = 0) {
  Session shell(binary);
  shell.send("/bin/sleep 60 &\n/bin/sleep 60 | /bin/sleep 60 &\n"
             "/bin/sh -c 'kill -STOP $$; exec /bin/sleep 60' &\n"
             "/bin/sh -c 'trap \"\" TERM; /bin/sleep 60 & wait' &\n"
             "schedule 60 /bin/true\n");
  auto children = wait_for_children(shell.pid, 6, true);
  std::vector<Process> descendants;
  await([&] {
    for (const Process &child : children) {
      descendants = children_of(child.pid);
      if (!descendants.empty())
        return true;
    }
    return false;
  }, "TERM-resistant job did not start its descendant");
  children.insert(children.end(), descendants.begin(), descendants.end());
  if (mode == "exit")
    shell.send("exit\n");
  else if (signal == 0)
    shell.eof();
  else
    require(kill(shell.pid, signal) == 0, "cannot signal test shell");

  const int status = shell.finish();
  require((WIFEXITED(status) && WEXITSTATUS(status) == (signal ? 128 + signal : 0)) ||
              (signal && WIFSIGNALED(status) && WTERMSIG(status) == signal),
          "unexpected shell status for " + mode);
  return expect_clean_shutdown(children, mode);
}

void test_broken_stdout(const char *binary) {
  int output[2];
  require(pipe2(output, O_CLOEXEC) == 0, "cannot create output pipe");
  Session shell(binary, output[1]);
  close(output[1]);
  shell.send("/bin/sleep 60 &\n");
  const auto children = wait_for_children(shell.pid, 1);
  close(output[0]);
  shell.send("pwd\n");
  const int status = shell.finish();
  require(expect_clean_shutdown(children, "broken stdout"), "broken stdout left a job behind");
  require(WIFEXITED(status) && WEXITSTATUS(status) == 128 + SIGPIPE,
          "shell did not exit cleanly after stdout closed");
}

void test_adopted_descendant(const char *binary) {
  Session shell(binary);
  shell.send("/bin/sh -c '/bin/sleep 60 &' &\n");
  std::vector<Process> children;
  await([&] {
    children = children_of(shell.pid);
    return children.size() == 1 && children[0].group != children[0].pid &&
           children[0].state != 'Z' && !inspect(children[0].group).state;
  }, "minishell did not adopt the descendant after the group leader exited");
  shell.send("exit\n");
  require(shell.finish() == 0, "shell did not exit cleanly");
  require(expect_clean_shutdown(children, "adopted descendant"), "adopted descendant survived shutdown");
}

void test_shutdown_during_foreground(const char *binary) {
  Session shell(binary);
  shell.send("/bin/sleep 60 | cat\n");
  const auto children = wait_for_children(shell.pid, 2);
  require(kill(shell.pid, SIGTERM) == 0, "cannot signal waiting shell");
  const int status = shell.finish();
  require(WIFEXITED(status) && WEXITSTATUS(status) == 128 + SIGTERM,
          "wrong status after SIGTERM during foreground wait");
  require(expect_clean_shutdown(children, "foreground pipeline"), "foreground pipeline survived shutdown");
}

void test_stopped_term_handler(const char *binary) {
  Marker marker;
  Session shell(binary);
  shell.send("/bin/sh -c 'trap \"echo continued > " + std::string(marker.path) +
             "; /bin/sleep 60 & exit 0\" TERM; kill -STOP $$; /bin/sleep 60' &\n");
  const auto children = wait_for_children(shell.pid, 1, true);
  shell.send("exit\n");
  require(shell.finish() == 0, "shell did not close the stopped job");
  std::ifstream output(marker.path);
  std::string status;
  require((output >> status) && status == "continued", "stopped job did not handle SIGTERM");
  require(expect_clean_shutdown(children, "stopped TERM handler"), "continued job survived shutdown");
}

void test_sigkill(const char *binary) {
  Session shell(binary);
  shell.send("/bin/sleep 60 &\n");
  const Process child = wait_for_children(shell.pid, 1)[0];
  require(kill(shell.pid, SIGKILL) == 0, "cannot kill test shell");
  const int status = shell.finish();
  require(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL, "missing SIGKILL status");
  const Process adopted = inspect(child.pid);
  require(adopted.start == child.start && adopted.parent == getpid() && adopted.state != 'Z',
          "test subreaper did not adopt live job after SIGKILL");
}

void test_resources(const char *binary) {
  Marker marker;
  Session shell(binary);
  auto sync = [&](unsigned batch) {
    shell.send("/bin/echo " + std::to_string(batch) + " > " + marker.path + "\n");
    await([&] {
      std::ifstream file(marker.path);
      unsigned value;
      return (file >> value) && value == batch && children_of(shell.pid).empty();
    }, "resource test batch did not finish");
  };
  auto descriptors = [&] {
    std::set<std::string> fds;
    for (const auto &entry : std::filesystem::directory_iterator(
             "/proc/" + std::to_string(shell.pid) + "/fd"))
      fds.insert(entry.path().filename());
    return fds;
  };
  sync(0);
  const auto baseline = descriptors();
  for (unsigned batch = 1; batch <= 5; ++batch) {
    for (int i = 0; i < 100; ++i)
      shell.send("pwd > /dev/null\n/bin/true | cat\n");
    sync(batch);
    require(descriptors() == baseline, "shell descriptor set changed after batch " + std::to_string(batch));
  }
  shell.eof();
  require(shell.finish() == 0, "resource test shell did not exit cleanly");
  std::cout << "1000 commands: descriptor set unchanged after each batch\n";
}

} // namespace

int main(int argc, char **argv) {
  try {
    require(argc == 3, "usage: test_processes MINISHELL zombies|orphans|resources");
    require(prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) == 0, "cannot set child subreaper");
    std::signal(SIGCHLD, SIG_DFL);
    std::signal(SIGPIPE, SIG_IGN);
    const std::string mode = argv[2];
    if (mode == "zombies") {
      test_zombies(argv[1]);
      test_missing_command(argv[1]);
      return 0;
    }
    if (mode == "resources") {
      test_resources(argv[1]);
      return 0;
    }
    require(mode == "orphans", "unknown test mode");
    bool clean = test_orphans(argv[1], "exit");
    test_broken_stdout(argv[1]);
    clean &= test_orphans(argv[1], "EOF");
    clean &= test_orphans(argv[1], "SIGHUP", SIGHUP);
    clean &= test_orphans(argv[1], "SIGTERM", SIGTERM);
    test_adopted_descendant(argv[1]);
    test_shutdown_during_foreground(argv[1]);
    test_stopped_term_handler(argv[1]);
    test_sigkill(argv[1]);
    return clean ? 0 : 1;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
