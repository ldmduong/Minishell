#include "minishell/builtins/core/history.h"

#include <iomanip>
#include <iostream>

#include "minishell/core/shell.h"
#include "minishell/core/terminal.h"

namespace minishell::builtins {
namespace {

int history_command(Shell &shell, const std::vector<std::string> &) {
  const auto &history = shell.history();
  for (size_t i = 0; i < history.size(); ++i) {
    const std::string number = std::to_string(i + 1);
    std::cout << std::setw(4) << number;
    std::cout << terminal::paint(terminal::decorate() ? "  |  " : "  ", terminal::Color::cyan)
              << history[i] << '\n';
  }
  return 0;
}

} // namespace

void register_history(Registry &registry) {
  registry.add("history", history_command, "history  in các lệnh đã nhập");
}

} // namespace minishell::builtins
