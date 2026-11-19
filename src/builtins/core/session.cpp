#include "minishell/builtins/core/session.h"

#include <charconv>
#include <iostream>
#include <string>
#include <vector>

#include "minishell/core/shell.h"

namespace minishell::builtins {
namespace {

int exit_command(Shell &shell, const std::vector<std::string> &args) {
  if (args.size() > 2) {
    std::cerr << "exit: quá nhiều đối số\n";
    return 2;
  }
  int code = 0;
  if (args.size() == 2) {
    const char *begin = args[1].data();
    const char *end = begin + args[1].size();
    if (end - begin > 1 && begin[0] == '+' &&
        begin[1] >= '0' && begin[1] <= '9')
      ++begin;
    auto parsed = std::from_chars(begin, end, code);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
      std::cerr << "exit: đối số phải là số nguyên\n";
      return 2;
    }
  }

  shell.request_exit(code);
  return code;
}

int clear_command(Shell &, const std::vector<std::string> &) {
  std::cout << "\033[H\033[2J" << std::flush;
  return 0;
}

} // namespace

void register_session(Registry &registry) {
  registry.add("exit", exit_command, "exit [mã]  thoát shell");
  registry.add("clear", clear_command, "clear  xóa màn hình");
}

} // namespace minishell::builtins
