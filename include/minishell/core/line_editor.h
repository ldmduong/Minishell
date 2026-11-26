#pragma once

#include <string>
#include <vector>

namespace minishell {

bool read_line(const std::string &directory, int status,
               const std::vector<std::string> &history, std::string &out);
bool initialize_child_events();
void close_child_events();
bool wait_for_child_event();
void wake_child_wait();
int termination_signal();
}
