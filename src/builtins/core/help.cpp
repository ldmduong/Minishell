#include "minishell/builtins/core/help.h"

#include <algorithm>
#include <iostream>
#include <set>
#include <vector>

#include "minishell/core/shell.h"
#include "minishell/core/terminal.h"

namespace minishell::builtins {
namespace {

struct Group {
  const char *title;
  std::vector<std::string> commands;
};

const std::vector<Group> groups = {
    {"Điều hướng", {"cd", "pwd"}},
    {"Phiên làm việc", {"exit", "clear", "help", "history"}},
    {"Thư mục & tệp", {"mkdir", "rmdir", "touch", "rm", "cat"}},
    {"Môi trường & alias", {"env", "export", "unset", "alias", "unalias"}},
    {"Hệ thống", {"ram", "cpu", "uptime"}},
    {"Tiến trình & luồng", {"procs", "kill", "stop", "resume", "threads"}},
    {"Script", {"run_script"}},
    {"Lập lịch", {"schedule"}},
    {"Tiện ích", {"base", "bookmark", "color", "dance"}},
};

void print_wrapped(std::string_view text, size_t width, size_t indent,
                   bool indent_first = true) {
  indent = std::min(indent, width / 2);
  while (!text.empty()) {
    size_t offset = 0, used = 0;
    while (offset < text.size()) {
      const auto cell = terminal::glyph(text.substr(offset));
      if (used + cell.columns > width - indent && offset != 0)
        break;
      offset += cell.bytes;
      used += cell.columns;
    }
    if (offset < text.size()) {
      const size_t space = text.rfind(' ', offset);
      if (space != text.npos && space != 0)
        offset = space;
    }
    if (indent_first)
      std::cout << std::string(indent, ' ');
    std::cout << text.substr(0, offset) << '\n';
    text.remove_prefix(offset);
    while (!text.empty() && text.front() == ' ')
      text.remove_prefix(1);
    indent_first = true;
  }
}

void print_command(std::string_view entry) {
  if (!terminal::decorate()) {
    std::cout << "  " << entry << '\n';
    return;
  }
  const size_t width = terminal::size().columns - 1;
  const size_t split = entry.find("  ");
  if (split == entry.npos) {
    print_wrapped(entry, width, 2);
    return;
  }
  const auto syntax = entry.substr(0, split);
  const auto description = entry.substr(split + 2);
  const size_t syntax_width = terminal::columns(syntax);
  constexpr size_t description_column = 30;
  if (width >= 63 && syntax_width + 4 <= description_column) {
    std::cout << "  " << syntax << std::string(description_column - syntax_width - 2, ' ');
    print_wrapped(description, width, description_column, false);
  } else {
    print_wrapped(syntax, width, 2);
    print_wrapped(description, width, 4);
  }
}

int help_command(Shell &shell, const std::vector<std::string> &) {
  const auto &commands = shell.registry().all();
  std::set<std::string> printed;
  std::cout << "Các lệnh builtin, chia theo nhóm:\n";

  for (const Group &group : groups) {
    std::vector<std::string> descriptions;
    for (const std::string &name : group.commands) {
      auto command = commands.find(name);
      if (command == commands.end())
        continue;
      descriptions.push_back(
          command->second.help.empty() ? name : command->second.help);
      printed.insert(name);
    }

    if (descriptions.empty())
      continue;
    std::cout << '\n'
              << terminal::paint("[" + std::string(group.title) + "]", terminal::Color::cyan)
              << '\n';
    for (const std::string &description : descriptions) {
      print_command(description);
    }
  }

  bool has_other_commands = false;
  for (const auto &[name, command] : commands) {
    if (printed.count(name) != 0)
      continue;
    if (!has_other_commands) {
      std::cout << '\n' << terminal::paint("[Khác]", terminal::Color::cyan) << '\n';
      has_other_commands = true;
    }
    print_command(command.help.empty() ? name : command.help);
  }

  std::cout << '\n';
  const std::string_view support = "Hỗ trợ: pipe |, chuyển hướng < > >>, chạy nền &";
  if (terminal::decorate())
    print_wrapped(support, terminal::size().columns - 1, 0);
  else
    std::cout << support << '\n';
  return 0;
}

} // namespace

void register_help(Registry &registry) {
  registry.add("help", help_command, "help  liệt kê các lệnh");
}

} // namespace minishell::builtins
