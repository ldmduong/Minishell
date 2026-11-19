#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace minishell::terminal {

enum class Color { red = 31, green, yellow, blue, cyan = 36 };

struct Size {
  size_t columns;
  size_t rows;
};

struct Glyph {
  size_t bytes;
  size_t columns;
  bool printable = true;
};

bool interactive();
bool ansi();
bool decorate();
Size size();
Glyph glyph(std::string_view text);
size_t columns(std::string_view text);
std::string paint(std::string_view text, Color color, int fd = 1);
void script_output(bool enabled);
void set_color(const std::string &sequence, bool reset);
void reset_color();

} // namespace minishell::terminal
