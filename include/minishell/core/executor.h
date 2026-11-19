#pragma once
#include <sys/types.h>

#include <functional>

#include "minishell/core/parser.h"

namespace minishell {

class Shell;

class Executor {
public:
    // Chạy một pipeline, trả về mã thoát của lệnh cuối (job nền trả về 0).
    static int run(Shell& shell, const Pipeline& pipeline);

    // Thu dọn các tiến trình nền đã kết thúc.
    static bool reap_background(const std::function<void()> &before_report = {});

    // A zero group means the child has no shell-owned process group.
    static void track_child(pid_t child, pid_t group);
    static bool shutdown();

    static int resume_group(pid_t group);
};

}  // namespace minishell
