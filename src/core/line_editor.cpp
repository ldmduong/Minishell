#include "minishell/core/line_editor.h"

#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cwchar>
#include <iostream>
#include <iterator>

#include "minishell/core/executor.h"
#include "minishell/core/terminal.h"

namespace minishell {
namespace {

volatile std::sig_atomic_t child_event_writer = -1;
volatile std::sig_atomic_t termination = 0;
volatile std::sig_atomic_t resized = 0;

void wake_reader(int) {
  const int saved_errno = errno;
  const char byte = 0;
  // A full pipe already has a pending wakeup.
  [[maybe_unused]] const ssize_t written = write(child_event_writer, &byte, 1);
  errno = saved_errno;
}

void terminate_input(int signal) {
  if (!termination)
    termination = signal;
  wake_reader(signal);
}

void resize_input(int signal) {
  resized = 1;
  wake_reader(signal);
}

constexpr int session_signals[] = {SIGCHLD, SIGHUP, SIGTERM, SIGPIPE};

class ChildEvents {
public:
  ChildEvents() {
    if (pipe2(fds_, O_NONBLOCK | O_CLOEXEC) != 0) {
      std::perror("pipe2");
      return;
    }
    child_event_writer = fds_[1];
    struct sigaction action{};
    sigemptyset(&action.sa_mask);
    sigaddset(&action.sa_mask, SIGTERM);
    sigaddset(&action.sa_mask, SIGHUP);
    sigaddset(&action.sa_mask, SIGPIPE);
    for (int signal : session_signals) {
      action.sa_handler = signal == SIGCHLD ? wake_reader : terminate_input;
      // Child notifications must not interrupt terminal writes.
      action.sa_flags = signal == SIGCHLD ? SA_RESTART : 0;
      if (sigaction(signal, &action, &previous_[installed_]) != 0) {
        std::perror("sigaction");
        close_pipe();
        return;
      }
      ++installed_;
    }
  }

  ~ChildEvents() { close_pipe(); }

  void close_pipe() {
    if (fds_[0] >= 0) {
      while (installed_) {
        --installed_;
        sigaction(session_signals[installed_], &previous_[installed_], nullptr);
      }
      close(fds_[0]);
      close(fds_[1]);
      fds_[0] = fds_[1] = -1;
      child_event_writer = -1;
    }
  }

  int fd() const { return fds_[0]; }

  void drain() const {
    char bytes[128];
    while (read(fd(), bytes, sizeof(bytes)) > 0) {
    }
  }

private:
  int fds_[2] = {-1, -1};
  struct sigaction previous_[std::size(session_signals)]{};
  size_t installed_ = 0;
};

ChildEvents &child_events() {
  static ChildEvents events;
  return events;
}

class RawMode {
public:
  RawMode() {
    if (child_events().fd() < 0 || tcgetattr(STDIN_FILENO, &original_) < 0)
      return;

    struct sigaction action{};
    sigemptyset(&action.sa_mask);
    action.sa_handler = resize_input;
    installed_ = sigaction(SIGWINCH, &action, &previous_) == 0;
    termios raw = original_;
    raw.c_lflag &= ~(ICANON | ECHO);
    raw.c_cc[VINTR] = _POSIX_VDISABLE;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    active_ = tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
  }

  ~RawMode() {
    if (active_) {
      while (tcsetattr(STDIN_FILENO, TCSANOW, &original_) < 0 && errno == EINTR) {
      }
    }
    if (installed_)
      sigaction(SIGWINCH, &previous_, nullptr);
  }

  bool active() const { return active_; }

private:
  termios original_{};
  struct sigaction previous_{};
  bool installed_ = false;
  bool active_ = false;
};

bool utf8_continuation(unsigned char byte) { return (byte & 0xc0) == 0x80; }

size_t next_character(const std::string &text, size_t cursor) {
  while (++cursor < text.size() && utf8_continuation(text[cursor])) {
  }
  return cursor;
}

size_t previous_character(const std::string &text, size_t cursor) {
  while (utf8_continuation(text[--cursor])) {
  }
  return cursor;
}

class LineDisplay {
public:
  LineDisplay(const std::string &directory, int status)
      : directory_(directory), status_(status == 0 ? "" : " [exit " + std::to_string(status) + ']') {}

  std::string prompt(size_t limit, size_t &width) const {
    std::string_view path = directory_;
    const size_t fixed = 13 + status_.size();
    if (limit <= fixed + 3) {
      width = limit >= 2 ? 2 : 0;
      return width ? "$ " : "";
    }
    size_t path_width = terminal::columns(path);
    const size_t budget = limit - fixed - std::min<size_t>(8, limit - fixed - 3);
    bool shortened = path_width > budget;
    while (shortened && path_width > budget - 3) {
      const auto cell = terminal::glyph(path);
      path.remove_prefix(cell.bytes);
      path_width -= cell.columns;
    }
    width = fixed + path_width + (shortened ? 3 : 0);
    return terminal::paint("minishell", terminal::Color::cyan) + ' ' +
           terminal::paint((shortened ? "..." : "") + std::string(path), terminal::Color::blue) +
           terminal::paint(status_, terminal::Color::red) + " $ ";
  }

  void erase() {
    if (!drawn_)
      return;
    const auto size = terminal::size();
    std::cout << '\r';
    if ((size.columns != size_.columns || size.rows != size_.rows) &&
        (last_row_ != 0 || last_column_ >= size.columns)) {
      // shortcut: restart on a fresh row after reflow, query cursor position if in-place resize is needed.
      std::cout << "\033[K\n";
    } else {
      move(cursor_row_, 'A');
      std::cout << "\033[J";
    }
    drawn_ = false;
  }

  void draw(const std::string &text, size_t cursor) {
    erase();
    size_ = terminal::size();
    const size_t limit = size_.columns - 1;
    size_t column = 0;
    std::vector<std::string> rows{prompt(limit, column)};
    std::vector<size_t> widths;
    size_t row = 0;
    size_t cursor_row = 0, cursor_column = 0;
    // shortcut: count columns per code point, use grapheme widths for emoji clusters if needed.
    for (size_t i = 0; i <= text.size();) {
      const auto cell = i < text.size() ? terminal::glyph(std::string_view(text).substr(i))
                                        : terminal::Glyph{0, 0};
      const size_t width = std::min(limit, cell.columns);
      if (column + width > limit) {
        widths.push_back(column);
        rows.emplace_back();
        ++row;
        column = 0;
      }
      if (i == cursor) {
        cursor_row = row;
        cursor_column = column;
      }
      if (i == text.size())
        break;
      if (text[i] == '\t')
        rows.back() += ' ';
      else if (cell.columns > limit)
        rows.back() += '?';
      else
        rows.back().append(text, i, cell.bytes);
      column += width;
      i += cell.bytes;
    }
    widths.push_back(column);

    const size_t visible = size_.rows - 1;
    const size_t first = rows.size() > visible ? std::min(cursor_row, rows.size() - visible) : 0;
    const size_t end = std::min(rows.size(), first + visible);
    for (size_t i = first; i < end; ++i) {
      if (i != first)
        std::cout << "\n\r";
      std::cout << rows[i];
    }

    cursor_row_ = cursor_row - first;
    last_row_ = end - first - 1;
    last_column_ = widths[end - 1];
    if (cursor_row_ == last_row_) {
      move(last_column_ - cursor_column, 'D');
    } else {
      std::cout << '\r';
      move(last_row_ - cursor_row_, 'A');
      move(cursor_column, 'C');
    }
    std::cout << std::flush;
    drawn_ = true;
  }

  void finish(bool interrupted = false) const {
    move(last_row_ - cursor_row_, 'B');
    if (interrupted) {
      std::cout << '\r';
      move(last_column_, 'C');
      std::cout << "^C";
    }
    std::cout << '\n' << std::flush;
  }

private:
  static void move(size_t count, char direction) {
    if (count)
      std::cout << "\033[" << count << direction;
  }

  const std::string &directory_;
  std::string status_;
  terminal::Size size_{};
  size_t cursor_row_ = 0, last_row_ = 0, last_column_ = 0;
  bool drawn_ = false;
};

int read_byte(LineDisplay *display, const std::string &text, size_t cursor) {
  auto &events = child_events();
  pollfd fds[] = {{STDIN_FILENO, POLLIN, 0}, {events.fd(), POLLIN, 0}};
  while (termination == 0) {
    if (poll(fds, 2, -1) < 0) {
      if (errno == EINTR)
        continue;
      std::perror("poll");
      return -1;
    }
    if (termination != 0)
      break;
    if (fds[1].revents & POLLIN) {
      events.drain();
      const bool redraw = resized;
      resized = 0;
      if (display) {
        if (Executor::reap_background([display] { display->erase(); }) || redraw)
          display->draw(text, cursor);
      } else if (Executor::reap_background()) {
        std::cout << std::flush;
      }
    }
    if (fds[0].revents == 0)
      continue;
    unsigned char byte;
    ssize_t count = read(STDIN_FILENO, &byte, 1);
    if (count < 0 && errno == EINTR)
      continue;
    if (count < 0)
      std::perror("read");
    return count == 1 ? byte : -1;
  }
  return -1;
}

void move_history(int direction, const std::vector<std::string> &history,
                  size_t &position, std::string &draft, std::string &text,
                  size_t &cursor) {
  if (direction < 0 && position > 0) {
    if (position == history.size())
      draft = text;
    text = history[--position];
  } else if (direction > 0 && position < history.size()) {
    ++position;
    text = position == history.size() ? draft : history[position];
  } else {
    return;
  }

  cursor = text.size();
}

bool read_key(LineDisplay &display,
              const std::vector<std::string> &history, std::string &text) {
  size_t cursor = 0;
  size_t history_position = history.size();
  std::string draft;
  enum class Escape { none, pending, csi, ss3, delete_key, parameters };
  Escape escape = Escape::none;
  std::mbstate_t utf8{};
  std::string character;

  while (true) {
    int key = read_byte(&display, text, cursor);
    if (key < 0) {
      display.finish();
      return false;
    }
    if (key < 128) {
      utf8 = {};
      character.clear();
    }

    if (key == '\r' || key == '\n') {
      display.finish();
      return true;
    }

    if (key == 4) {
      if (text.empty()) {
        display.finish();
        return false;
      }
      continue;
    }

    if (key == 3) {
      text.clear();
      display.finish(true);
      return true;
    }

    if (key == 127 || key == 8) {
      escape = Escape::none;
      if (cursor > 0) {
        size_t previous = previous_character(text, cursor);
        text.erase(previous, cursor - previous);
        cursor = previous;
        display.draw(text, cursor);
      }
      continue;
    }

    if (key == 27) {
      escape = Escape::pending;
      continue;
    }
    if (escape == Escape::pending && (key == '[' || key == 'O')) {
      escape = key == '[' ? Escape::csi : Escape::ss3;
      continue;
    }
    if (escape != Escape::none && escape != Escape::pending &&
        key >= 0x20 && key < 0x40) {
      escape = escape == Escape::csi && key == '3' ? Escape::delete_key
                                                  : Escape::parameters;
      continue;
    }
    if (escape != Escape::none && escape != Escape::pending &&
        key >= 0x40 && key <= 0x7e) {
      Escape sequence = escape;
      escape = Escape::none;

      if (sequence == Escape::delete_key && key == '~' && cursor < text.size()) {
        text.erase(cursor, next_character(text, cursor) - cursor);
      } else if (sequence == Escape::delete_key || sequence == Escape::parameters) {
        continue;
      } else if (key == 'A' || key == 'B') {
        move_history(key == 'A' ? -1 : 1, history, history_position, draft,
                     text, cursor);
      } else if (key == 'C' && cursor < text.size()) {
        cursor = next_character(text, cursor);
      } else if (key == 'D' && cursor > 0) {
        cursor = previous_character(text, cursor);
      } else if (key == 'H') {
        cursor = 0;
      } else if (key == 'F') {
        cursor = text.size();
      }
      display.draw(text, cursor);
      continue;
    }
    escape = Escape::none;

    if (key >= 32 || key == '\t') {
      char byte = static_cast<char>(key);
      character += byte;
      size_t count = std::mbrtowc(nullptr, &byte, 1, &utf8);
      if (count == static_cast<size_t>(-2))
        continue;
      if (count != static_cast<size_t>(-1)) {
        text.insert(cursor, character);
        cursor += character.size();
        display.draw(text, cursor);
      } else {
        utf8 = {};
        std::cout << '\a' << std::flush;
      }
      character.clear();
    }
  }
}

} // namespace

bool initialize_child_events() { return child_events().fd() >= 0; }

void close_child_events() {
  if (child_event_writer >= 0)
    child_events().close_pipe();
  termination = 0;
}

bool wait_for_child_event() {
  auto &events = child_events();
  pollfd fd{events.fd(), POLLIN, 0};
  while (!termination) {
    if (poll(&fd, 1, -1) > 0 && (fd.revents & POLLIN)) {
      events.drain();
      return true;
    }
    if (errno != EINTR)
      break;
  }
  return false;
}

void wake_child_wait() { wake_reader(0); }

int termination_signal() { return termination; }

bool read_line(const std::string &directory, int status,
               const std::vector<std::string> &history, std::string &out) {
  out.clear();
  if (fcntl(STDIN_FILENO, F_GETFD) < 0)
    return false;
  if (!directory.empty()) {
    LineDisplay display(directory, status);
    if (terminal::ansi()) {
      RawMode raw;
      if (raw.active()) {
        display.draw(out, 0);
        return read_key(display, history, out);
      }
    }
    size_t width = 0;
    std::cout << display.prompt(terminal::size().columns - 1, width) << std::flush;
  }

  // Leave stdin at the first byte after the command for a child that reads it.
  for (;;) {
    int byte = read_byte(nullptr, out, out.size());
    if (byte == '\n' || byte < 0) {
      if (!out.empty() && out.back() == '\r')
        out.pop_back();
      return byte == '\n' || !out.empty();
    }
    out += static_cast<char>(byte);
  }
}

} // namespace minishell
