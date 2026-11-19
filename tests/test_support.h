#pragma once

#include <dirent.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

namespace test {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

inline void require(bool ok, const std::string &message) {
  if (!ok)
    throw std::runtime_error(message);
}

inline fs::path unique_dir(const fs::path &pattern) {
  std::string path = pattern.string();
  require(mkdtemp(path.data()) != nullptr, "cannot create directory " + path);
  return path;
}

class TempDir {
public:
  explicit TempDir(const char *prefix)
      : path(unique_dir(fs::temp_directory_path() / (std::string(prefix) + "-XXXXXX"))) {}
  ~TempDir() {
    std::error_code error;
    fs::remove_all(path, error);
  }
  TempDir(const TempDir &) = delete;
  TempDir &operator=(const TempDir &) = delete;

  const fs::path path;
};

inline std::string read_file(const fs::path &path) {
  std::ifstream in(path);
  require(in.is_open(), "cannot read " + path.string());
  return {std::istreambuf_iterator<char>(in), {}};
}

inline void write_file(const fs::path &path, std::string_view text) {
  std::ofstream out(path);
  out << text;
  out.close();
  require(bool(out), "cannot write " + path.string());
}

inline void become_subreaper() {
  require(prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) == 0, "cannot set test subreaper");
}

inline void close_extra_fds() {
  // Jobserver and launcher descriptors belong to the harness, not the tested program.
  DIR *directory = opendir("/proc/self/fd");
  if (!directory)
    _exit(125);
  const int cursor = dirfd(directory);
  while (dirent *entry = readdir(directory)) {
    const std::string_view name(entry->d_name);
    int fd = -1;
    const auto parsed = std::from_chars(name.data(), name.data() + name.size(), fd);
    if (parsed.ec == std::errc{} && parsed.ptr == name.data() + name.size() &&
        fd > STDERR_FILENO && fd != cursor)
      close(fd);
  }
  closedir(directory);
}

// Keep the session leader unreaped while checking for or cleaning up its members.
class ChildSession {
public:
  ChildSession() = default;
  ChildSession(const ChildSession &) = delete;
  ChildSession &operator=(const ChildSession &) = delete;

  ~ChildSession() {
    if (pid <= 0)
      return;
    kill(pid, SIGKILL);
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    do {
      siginfo_t info{};
      waitid(P_PID, pid, &info, WEXITED | WNOHANG | WNOWAIT);
      bool remaining = false;
      for_members([&](pid_t member) {
        remaining = true;
        kill(member, SIGKILL);
        waitpid(member, nullptr, WNOHANG);
      });
      if (!remaining && info.si_pid == pid) {
        waitpid(pid, nullptr, WNOHANG);
        return;
      }
      std::this_thread::sleep_for(10ms);
    } while (std::chrono::steady_clock::now() < deadline);
    waitpid(pid, nullptr, WNOHANG);
  }

  int finish(std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    siginfo_t info{};
    for (;;) {
      const int result = waitid(P_PID, pid, &info, WEXITED | WNOHANG | WNOWAIT);
      require(result == 0 || errno == EINTR, "waitid failed");
      if (result == 0 && info.si_pid == pid)
        break;
      require(std::chrono::steady_clock::now() < deadline,
              "timed out waiting for process " + std::to_string(pid));
      std::this_thread::sleep_for(10ms);
    }
    bool remaining = false;
    for_members([&](pid_t) { remaining = true; });
    require(!remaining, "session left a process behind after exit");
    int status = 0;
    pid_t waited;
    do {
      waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    require(waited == pid, "waitpid failed after exit");
    pid = -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
  }

  pid_t pid = -1;

private:
  template <class Function>
  void for_members(Function visit) const {
    std::error_code error;
    for (fs::directory_iterator it("/proc", error), end; !error && it != end;
         it.increment(error)) {
      const auto name = it->path().filename().string();
      pid_t member = 0;
      const auto parsed = std::from_chars(name.data(), name.data() + name.size(), member);
      if (parsed.ec == std::errc{} && parsed.ptr == name.data() + name.size() &&
          member > 0 && member != pid && getsid(member) == pid)
        visit(member);
    }
  }
};

} // namespace test
