---
name: minishell-debug
description: Debug minishell regressions, crashes, memory leaks, and zombie or orphan processes with CTest and Valgrind on Linux or WSL.
---

Reproduce the bug with the smallest shell input. Compare stdout, stderr, and exit status as relevant. Use Bash as a reference only for behavior minishell intends to match. Trace the cause and check affected callers. Add a regression case to the closest existing test when coverage is missing: `parser`, `shell_integration`, `ctrl_c`, `process_zombies`, or `process_orphans`.

From the repo root in Linux or WSL:

```sh
cmake -S . -B build -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

The full CTest run includes both process tests. To rerun them together after changing process lifecycle code, use:

```sh
ctest --test-dir build -R '^process_(zombies|orphans)$' --output-on-failure
```

`process_zombies` checks that finished jobs are reaped while the shell is idle or waiting for a foreground command. `process_orphans` checks the recorded PIDs after `exit`, EOF, SIGHUP, and SIGTERM. The runner adopts and reaps surviving test processes. Report any survivors by exit path, PID, and state, and keep lifecycle failures visible in CTest.

Run Memcheck on the reproducer and let the shell exit. Replace the example commands with input that exercises the fix.

```sh
printf 'echo smoke\nexit\n' | valgrind --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=definite,indirect,possible --error-exitcode=99 ./build/minishell
```

Read allocation stacks and distinguish lost blocks from still-reachable memory. Add `--trace-children=yes` when the issue involves an executed program. Report the CTest and Memcheck results, including any checks blocked by missing tools.

For process lifecycle changes, run both C++ driver modes under Memcheck. Trace into minishell and skip the external fixture commands `sleep`, `sh`, and `true` to isolate project memory errors.

```sh
log_dir=$(mktemp -d build/process-memcheck.XXXXXX)
for mode in zombies orphans; do
  status=0
  valgrind --trace-children=yes --trace-children-skip=/bin/sleep,/bin/sh,/bin/true \
    --leak-check=full --show-leak-kinds=all \
    --errors-for-leak-kinds=definite,indirect,possible --error-exitcode=99 \
    --log-file="$log_dir/$mode.%p.log" \
    ./build/test_processes ./build/minishell "$mode" || status=$?
  printf '%s exit status: %s\n' "$mode" "$status"
done
printf 'Memcheck logs: %s\n' "$log_dir"
```

Report test status separately from memory errors and inspect the per-PID logs. A child killed during cleanup may have no final Memcheck summary.
