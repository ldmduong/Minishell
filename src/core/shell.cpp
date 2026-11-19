#include "minishell/core/shell.h"

#include <fcntl.h>
#include <sys/prctl.h>
#include <unistd.h>

#include <clocale>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <utility>

#include "minishell/builtins/core/alias.h"
#include "minishell/builtins/core/directory.h"
#include "minishell/builtins/core/environment.h"
#include "minishell/builtins/core/file.h"
#include "minishell/builtins/core/help.h"
#include "minishell/builtins/core/history.h"
#include "minishell/builtins/core/navigation.h"
#include "minishell/builtins/core/session.h"
#include "minishell/builtins/extras/base_conversion.h"
#include "minishell/builtins/extras/bookmark.h"
#include "minishell/builtins/extras/dancing.h"
#include "minishell/builtins/extras/set_color.h"
#include "minishell/builtins/scripting/run_script.h"
#include "minishell/builtins/scripting/scheduler.h"
#include "minishell/builtins/system/process.h"
#include "minishell/builtins/system/system_info.h"
#include "minishell/builtins/system/threads.h"
#include "minishell/core/executor.h"
#include "minishell/core/line_editor.h"
#include "minishell/core/parser.h"
#include "minishell/core/terminal.h"

namespace minishell {
namespace {

std::string prompt_directory() {
  std::string directory = builtins::current_directory();
  if (directory.empty())
    return "?";
  if (const char *value = std::getenv("HOME")) {
    std::string home(value);
    while (home.size() > 1 && home.back() == '/')
      home.pop_back();
    if (!home.empty() &&
        (directory == home || directory.compare(0, home.size() + 1, home + '/') == 0))
      directory.replace(0, home.size(), "~");
    else if (home == "/")
      directory.insert(0, "~");
  }
  std::string visible;
  for (std::string_view path(directory); !path.empty();) {
    const auto cell = terminal::glyph(path);
    if (cell.printable)
      visible.append(path.substr(0, cell.bytes));
    else
      visible += '?';
    path.remove_prefix(cell.bytes);
  }
  return visible;
}

} // namespace

Shell::Shell() {
  signal(SIGINT, SIG_IGN);
  if (isatty(STDIN_FILENO)) {
    signal(SIGTSTP, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
  }

  builtins::register_navigation(registry_);
  builtins::register_session(registry_);
  builtins::register_help(registry_);
  builtins::register_history(registry_);
  builtins::register_directory(registry_);
  builtins::register_file(registry_);
  builtins::register_environment(registry_);
  builtins::register_alias(registry_);
  builtins::register_system_info(registry_);
  builtins::register_process(registry_);
  builtins::register_threads(registry_);
  builtins::register_scripting(registry_);
  builtins::register_scheduler(registry_);
  builtins::register_base_conversion(registry_);
  builtins::register_bookmark(registry_);
  builtins::register_set_color(registry_);
  builtins::register_dancing(registry_);
}

int Shell::execute_line(const std::string &line) {
  Pipeline pipeline;
  std::string error;
  if (!Parser::parse(line, pipeline, error)) {
    std::cerr << terminal::paint("minishell: lỗi cú pháp:", terminal::Color::red, STDERR_FILENO)
              << ' ' << error << '\n';
    return 2;
  }

  return execute_pipeline(std::move(pipeline));
}

int Shell::execute_pipeline(Pipeline pipeline) {
  for (Command &command : pipeline.commands) {
    if (command.args.empty())
      continue;

    auto alias = aliases_.find(command.args[0]);
    if (alias == aliases_.end())
      continue;

    const auto &args = alias->second.args;
    command.args.erase(command.args.begin());
    command.args.insert(command.args.begin(), args.begin(), args.end());
  }

  if (pipeline.commands.empty())
    return 0;
  return Executor::run(*this, pipeline);
}

int Shell::run() {
  if (fcntl(STDIN_FILENO, F_GETFD) < 0)
    return 0;
  if (!initialize_child_events())
    return 1;
  if (prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0) != 0) {
    std::perror("minishell: PR_SET_CHILD_SUBREAPER");
    return 1;
  }
  const bool interactive = isatty(STDIN_FILENO);
  const bool show_prompt = terminal::interactive();
  if (show_prompt) {
    std::setlocale(LC_CTYPE, "C.UTF-8");
    std::cout << terminal::paint("MINISHELL", terminal::Color::cyan)
              << " | ET4291 | Go help de xem lenh\n\n";
  }
  int last_status = 0;
  std::string line;
  while (running_ && !termination_signal()) {
    Executor::reap_background();
    if (!read_line(show_prompt ? prompt_directory() : std::string(),
                   last_status, history_, line) || termination_signal())
      break;

    size_t start = line.find_first_not_of(" \t");
    if (start == std::string::npos)
      continue;
    history_.push_back(line);
    if (line[start] != '#')
      last_status = execute_line(line);
  }

  const bool clean = Executor::shutdown();
  if (!clean)
    std::cerr << "minishell: hết thời gian thu hồi tiến trình khi thoát\n";
  terminal::reset_color();
  const int signal = termination_signal();
  const int status = signal ? 128 + signal : (running_ && !interactive ? last_status : exit_code_);
  return !clean && status == 0 ? 1 : status;
}

} // namespace minishell
