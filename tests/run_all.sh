#!/usr/bin/env bash
set -euo pipefail

minishell=$(realpath "$1")
script_dir=$(cd -- "$(dirname -- "$0")" && pwd)
work_dir=$(mktemp -d)
trap 'rm -rf "$work_dir"' EXIT
mkdir -p "$work_dir/home"

output=$(
    cd "$work_dir"
    HOME="$work_dir/home" "$minishell" <<INPUT
mkdir -p nested/dir
cd nested/dir
pwd
cd -
cd nested/dir
pwd > location.txt
cat location.txt
touch message.txt
echo "hello world" > message.txt
cat message.txt | wc -c
alias say='echo hi there'
say user
export MINISHELL_TEST=value
printenv MINISHELL_TEST
unset MINISHELL_TEST
ram
cpu
uptime
procs
threads demo 2
bookmark add demo "$work_dir/nested/dir"
bookmark list
cd /
bookmark go demo
pwd
bookmark remove demo
base FF 16 2
base -10 10 16
color red
color reset
dance 1
run_script "$script_dir/scenarios/features.ms" "$work_dir/script-output.txt"
rm message.txt
rm location.txt
exit
INPUT
)

[[ "$output" == *"$work_dir/nested/dir"* ]]
[[ "$output" == *$'\n12\n'* ]]
[[ "$output" == *"hi there user"* ]]
[[ "$output" == *"value"* ]]
[[ "$output" == *"RAM tổng"* ]]
[[ "$output" == *"CPU:"* ]]
[[ "$output" == *"Đã chạy:"* ]]
[[ "$output" == *"TÊN"* ]]
[[ "$output" == *"demo xong"* ]]
[[ "$output" == *"11111111"* ]]
[[ "$output" == *"-A"* ]]
[[ "$output" == *"\\o/"* ]]
[[ "$output" == *"loop=alpha"* ]]
[[ "$output" == *"loop=beta"* ]]
[[ "$output" == *"condition=pass"* ]]
[[ "$output" == *"function=hello world"* ]]
[[ $(<"$work_dir/script-output.txt") == "script-output" ]]
[[ ! -e "$work_dir/nested/dir/message.txt" ]]
[[ ! -s "$work_dir/home/.minishell_bookmarks" ]]

schedule_output=$(
    printf 'schedule 1 echo should-not-run | cat\nexit\n' |
        HOME="$work_dir/home" "$minishell" 2>&1
)
[[ "$schedule_output" == *"chỉ dùng như lệnh độc lập"* ]]
[[ "$schedule_output" != *"should-not-run"* ]]

cd "$work_dir"
export HOME="$work_dir/home"

check_run() {
    local expected=$1 status=0
    output=$(printf '%s\n' "$2" | "$minishell" 2>&1) || status=$?
    if [[ "$status" != "$expected" ]]; then
        printf 'Expected exit %s, got %s for %s\n%s\n' \
            "$expected" "$status" "$2" "$output" >&2
        return 1
    fi
}

cat > argv-probe <<'PROBE'
#!/bin/sh
printf '<%s>\n' "$#" "$@"
PROBE
chmod +x argv-probe
for command in argv-probe ./argv-probe "$work_dir/argv-probe"; do
    PATH="$work_dir:$PATH" check_run 0 "\"$command\" \"two words\" \"\" tail"
    [[ "$output" == $'<3>\n<two words>\n<>\n<tail>' ]]
done
check_run 127 './missing-program'
[[ "$output" == *'./missing-program: không tìm thấy lệnh' ]]
chmod -x argv-probe
check_run 126 './argv-probe'
[[ "$output" == 'minishell: ./argv-probe:'* ]]
check_run 0 $'./missing-program\n./argv-probe\necho still-running'
[[ "$output" == *$'\nstill-running' ]]
check_run 23 "true | sh -c 'exit 23'"
check_run 0 'false | true'
check_run 130 "true | sh -c 'kill -INT \$\$'"
check_run 141 "sh -c 'kill -PIPE \$\$'"

status=0
output=$(printf 'sleep 10 | cat | cat\n' |
    timeout 5 bash -c 'ulimit -n 7; exec "$1"' _ "$minishell" 2>&1) || status=$?
[[ "$status" == 1 && "$output" == 'pipe:'* ]]
output=$(printf 'sleep 10 | cat | cat\npwd\n' |
    timeout 5 bash -c 'ulimit -n 7; exec "$1"' _ "$minishell" 2>&1)
[[ "$output" == 'pipe:'*$'\n'"$work_dir" ]]

touch -- keep -i
check_run 1 'rm keep -i'
[[ -e keep && -e ./-i ]]
check_run 0 'rm -- -i'
[[ ! -e ./-i ]]

printf 'keep me\n' > source.txt
ln source.txt link.txt
(
    ulimit -f 128
    check_run 1 'cat source.txt >> link.txt'
)
[[ $(<source.txt) == 'keep me' ]]

ln -s "$work_dir/source.txt" "$HOME/.minishell_bookmarks.tmp"
check_run 0 'bookmark add safe .'
[[ $(<source.txt) == 'keep me' ]]
[[ $(<"$HOME/.minishell_bookmarks") == $'safe\t'"$work_dir/." ]]
mkdir -p a/sub b/sub
check_run 0 $'cd a\nbookmark add sub sub\ncd ../b\nbookmark go sub\npwd'
[[ "$output" == "$work_dir/a/sub" ]]
printf 'legacy\tb/sub\n' >> "$HOME/.minishell_bookmarks"
check_run 0 $'bookmark go legacy\npwd'
[[ "$output" == "$work_dir/b/sub" ]]
HOME='' check_run 1 'bookmark list'

printf '%s\n' 'if 1 -eq 1' 'if invalid' 'endif' 'endif' \
    'echo should-not-run' > syntax.ms
check_run 2 'run_script syntax.ms'
[[ "$output" != *should-not-run* ]]

printf '\nfunction f\n  echo before-error\n  if invalid\n  endif\nendfunction\ncall f\n' > function-error.ms
check_run 2 'run_script function-error.ms'
[[ "$output" == *'function-error.ms: dòng 4: điều kiện không hợp lệ'* ]]

mkfifo script.fifo
status=0
output=$(printf 'run_script script.fifo\n' | timeout 3 "$minishell" 2>&1) || status=$?
[[ "$status" == 1 && "$output" == *'tệp thường'* ]]
exec 3<> script.fifo
output=$(printf '%s\n' 'run_script script.fifo' 'echo fifo-rejected' |
    timeout 3 "$minishell" 3>&- 2>&1)
exec 3>&-
[[ "$output" == *'tệp thường'*$'\nfifo-rejected' ]]

printf '%s\n' 'if 1 -eq 2' 'for x in y' 'endif' > invalid-block.ms
check_run 2 'run_script invalid-block.ms'
for malformed in 'else extra' 'endif extra'; do
    printf '%s\n' 'if 1 -eq 2' "$malformed" 'endif' > invalid-block.ms
    check_run 2 'run_script invalid-block.ms'
    [[ "$output" == *'không nhận đối số'* ]]
done
printf '%s\n' "sh -c 'exit 130'" 'echo script-continued' > status130.ms
check_run 0 'run_script status130.ms'
[[ "$output" == script-continued ]]
printf '%s\n' "sh -c 'kill -INT \$\$'" 'echo should-not-run' > signal-int.ms
check_run 130 'run_script signal-int.ms'
[[ "$output" != *should-not-run* ]]

printf '%s\n' 'run_script recurse.ms' 'echo should-not-run' > recurse.ms
check_run 1 'run_script recurse.ms'
[[ "$output" == *'độ sâu gọi tệp'* && "$output" != *should-not-run* ]]

printf '%s\n' 'function f' 'function f' 'echo updated' 'endfunction' \
    'echo original' 'endfunction' 'call f' 'call f' > redefine.ms
check_run 0 'run_script redefine.ms'
[[ "$output" == $'original\nupdated' ]]

check_run 1 $'false\n  # comment\n  '
[[ -z "$output" ]]
printf 'pwd' > repl-input.txt
[[ $("$minishell" < repl-input.txt) == "$work_dir" ]]
check_run 7 'exit 7'
[[ -z "$output" ]]
check_run 0 $'exit 7xyz\nexit 7 extra\necho still-running'
[[ "$output" == *$'\nstill-running' ]]
check_run 2 'exit ""'
check_run 1 'threads demo 1bad'
check_run 1 'threads demo 1 extra'
check_run 1 'resume --group 0'

check_run 0 $'pwd\r\n'
[[ "$output" == "$work_dir" ]]
printf 'echo script-crlf\r\n' > crlf.ms
check_run 0 'run_script crlf.ms'
[[ "$output" == script-crlf ]]
check_run 1 "alias invalid='echo hi | wc -c'"
check_run 1 "alias invalid='echo hi > file'"
check_run 1 "alias invalid='echo hi &'"
timeout 3 bash -c 'exec "$1" 0<&-' _ "$minishell"

check_run 0 $'head -c 4\nabc\necho done'
[[ "$output" == $'abc\ndone' ]]

check_run 1 'echo should-not-run > ""'
[[ "$output" != *should-not-run* ]]
check_run 0 'echo last > first.txt > last.txt'
[[ -f first.txt && ! -s first.txt && $(<last.txt) == last ]]
printf 'one\nx\ntwo\n' > parser-input.txt
printf 'prior\n' > parser-output.txt
check_run 0 'cat<parser-input.txt|grep x>>parser-output.txt'
[[ -z "$output" && $(<parser-output.txt) == $'prior\nx' ]]
check_run 2 'touch parser-unexpected| |cat'
[[ "$output" == *'lỗi cú pháp:'* && ! -e parser-unexpected ]]
check_run 1 'echo x > created.txt < missing.txt'
[[ -f created.txt ]]
check_run 1 'pwd > /dev/full'
[[ "$output" == *'lỗi ghi đầu ra'* ]]
check_run 0 $'pwd > /dev/full\npwd'
[[ "$output" == *$'\n'"$work_dir" ]]
check_run 0 $'pwd < parser-input.txt > missing/output\nhead -c 4\nabc\necho stdin-restored'
[[ "$output" == *'missing/output'*$'\nabc\nstdin-restored' ]]

check_run 0 $'cd /\nprintenv PWD\nprintenv OLDPWD'
[[ "$output" == '/'$'\n'"$work_dir" ]]

check_run 7 $'cd a\nexport MINISHELL_SCOPE=parent\ncd / | cat\nexport MINISHELL_SCOPE=pipeline | cat\nexit 9 | cat\npwd\nprintenv MINISHELL_SCOPE\nexit 7'
[[ "$output" == "$work_dir/a"$'\nparent' ]]

check_run 0 'help'
[[ "$output" == *$'\n[Điều hướng]\n'* && "$output" == *$'\n  pwd  '* ]]
[[ "$output" == *$'\n[Phiên làm việc]\n'* && "$output" == *$'\n  history  '* ]]
check_run 0 'clear'
[[ "$output" == $'\033[H\033[2J' ]]
check_run 0 'mkdir "empty dir"'
[[ -d 'empty dir' && -z "$output" ]]
check_run 0 'rmdir "empty dir"'
[[ ! -e 'empty dir' && -z "$output" ]]

check_builtin_error() {
    local status=0
    output=$(printf '%s\n' "$1" | "$minishell" 2> builtin-error.txt) || status=$?
    if [[ "$status" != "$2" || -n "$output" || $(<builtin-error.txt) != "$3"* ]]; then
        printf 'Incorrect status or output for %s (exit %s)\nstdout: %s\nstderr: %s\n' \
            "$1" "$status" "$output" "$(<builtin-error.txt)" >&2
        return 1
    fi
}

check_builtin_error 'cd missing' 1 'cd: missing:'
check_builtin_error 'cd a b' 1 'cd: quá nhiều đối số'
check_builtin_error 'mkdir missing/child' 1 'mkdir: missing/child:'
check_builtin_error 'rmdir a' 1 'rmdir: a:'
check_builtin_error 'touch missing/child' 1 'touch: missing/child:'
check_builtin_error 'cat missing' 1 'cat: missing:'
check_builtin_error 'exit invalid' 2 'exit: đối số phải là số nguyên'
[[ -d a/sub && ! -e missing ]]
output=$(printf 'cd a\ncd missing\npwd\n' | "$minishell" 2> builtin-error.txt)
[[ "$output" == "$work_dir/a" && $(<builtin-error.txt) == 'cd: missing:'* ]]

check_run 0 $'bookmark add root /\nbookmark go root\nprintenv PWD'
[[ "$output" == '/' ]]
check_run 1 'bookmark go no-such-bookmark'
check_run 0 $'alias scoped="echo unexpected"\nunalias scoped\nalias'
[[ -z "$output" ]]
check_run 1 $'export MINISHELL_REMOVED=value\nunset MINISHELL_REMOVED\nprintenv MINISHELL_REMOVED'
[[ -z "$output" ]]
check_run 1 'schedule 0 echo unexpected'
check_run 1 'schedule 1 pwd'
check_run 1 'schedule cancel 0'
check_run 1 'run_script missing.ms'
[[ "$output" == *'không mở được missing.ms' ]]

cat > quotes.ms <<'SCRIPT'
printf '%s\n' '$1' "$1" "\$1" \$1
SCRIPT
check_run 0 'run_script quotes.ms "two words"'
[[ "$output" == $'$1\ntwo words\n$1\n$1' ]]
printf '%s\n' 'echo should-not-run > "$1"' > empty-redirect.ms
check_run 1 'run_script empty-redirect.ms ""'
[[ "$output" != *should-not-run* ]]
printf '%s\n' 'if 1 -eq 1 | cat' 'echo should-not-run' 'endif' > invalid-header.ms
check_run 2 'run_script invalid-header.ms'
[[ "$output" != *should-not-run* ]]

(
    ulimit -n 64
    pipeline='printf x | '
    for ((i = 0; i < 35; ++i)); do
        pipeline+='cat | '
    done
    check_run 0 "$pipeline"'wc -c'
    [[ "$output" == 1 ]]
)

output=$(printf '%s\n' 'head -c 2097152 /dev/zero | cat | wc -c' | timeout 5 "$minishell")
[[ "$output" == 2097152 ]]
