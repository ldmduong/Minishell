#include "minishell/core/terminal.h"

#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <iostream>

namespace minishell::terminal {
namespace {

bool in_script = false;
bool custom_color = false;

} // namespace

bool interactive() { return isatty(STDIN_FILENO) && isatty(STDOUT_FILENO); }

bool ansi() {
  const char *term = std::getenv("TERM");
  return interactive() && (!term || std::string_view(term) != "dumb");
}

bool decorate() { return !in_script && ansi(); }

Size size() {
  winsize window{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &window) != 0)
    return {80, 24};
  return {window.ws_col ? std::max<size_t>(2, window.ws_col) : 80,
          window.ws_row ? std::max<size_t>(2, window.ws_row) : 24};
}

Glyph glyph(std::string_view text) {
  std::mbstate_t state{};
  wchar_t character = 0;
  const size_t length = std::mbrtowc(&character, text.data(), text.size(), &state);
  if (!length || length > text.size())
    return {1, 1, false};
  int width = wcwidth(character);
  return {length, width < 0 ? 1u : static_cast<size_t>(width), width >= 0};
}

size_t columns(std::string_view text) {
  size_t width = 0;
  while (!text.empty()) {
    const auto cell = glyph(text);
    width += cell.columns;
    text.remove_prefix(cell.bytes);
  }
  return width;
}

std::string paint(std::string_view text, Color color, int fd) {
  if (text.empty() || custom_color || !decorate() || std::getenv("NO_COLOR") ||
      !isatty(fd))
    return std::string(text);
  return "\033[" + std::to_string(static_cast<int>(color)) + 'm' +
         std::string(text) + "\033[0m";
}

void script_output(bool enabled) { in_script = enabled; }

void set_color(const std::string &sequence, bool reset) {
  std::cout << sequence << std::flush;
  if (isatty(STDOUT_FILENO))
    custom_color = !reset;
}

void reset_color() {
  if (custom_color && isatty(STDOUT_FILENO))
    set_color("\033[0m", true);
}

} // namespace minishell::terminal
