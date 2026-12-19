#!/bin/bash
# Tests for the mini-shell core and redirections (Student 1).
# Runs in a temporary directory, never touches the user's files.

SHELL_BIN="$(cd "$(dirname "$0")/.." && pwd)/minishell"
T=$(mktemp -d) || exit 1
trap 'rm -rf "$T"' EXIT
cd "$T" || exit 1

fails=0

check() {   # check NAME EXPECTED ACTUAL
    if [ "$2" == "$3" ]; then
        echo "PASS: $1"
    else
        echo "FAIL: $1"
        echo "  expected: $(printf '%q' "$2")"
        echo "  got:      $(printf '%q' "$3")"
        fails=$((fails + 1))
    fi
}

run() {     # feed one or more command lines to the shell, capture stdout only
    printf '%s\n' "$@" | "$SHELL_BIN" 2>/dev/null
}

# helper command that writes one line to stdout and one to stderr
OUTERR="sh -c 'echo OUT; echo ERR >&2'"

# 1. external command, parent waits for the child
check "external command and wait" \
    "$(printf 'done\nafter')" \
    "$(run "sh -c 'sleep 0.3; echo done'" "echo after")"

# 2. > and >>
run "echo test > out.txt" "echo more >> out.txt"
check "truncate and append" "$(printf 'test\nmore')" "$(cat out.txt)"
run "echo again > out.txt"
check "> truncates existing file" "again" "$(cat out.txt)"

# 3. <
printf 'line1\nline2\n' > input.txt
check "stdin from file" "$(printf 'line1\nline2')" "$(run "cat < input.txt")"

# 4. order of 2>&1
term=$(printf '%s\n' "$OUTERR > both.txt 2>&1" | "$SHELL_BIN" 2>&1)
check "> f 2>&1: nothing on terminal" "" "$term"
check "> f 2>&1: file has OUT and ERR" "$(printf 'OUT\nERR')" "$(cat both.txt)"

term=$(printf '%s\n' "$OUTERR 2>&1 > only_out.txt" | "$SHELL_BIN" 2>/dev/null)
check "2>&1 > f: ERR goes to old stdout" "ERR" "$term"
check "2>&1 > f: file has only OUT" "OUT" "$(cat only_out.txt)"

# 2>
term=$(printf '%s\n' "$OUTERR 2> err.txt" | "$SHELL_BIN" 2>/dev/null)
check "2> file: stdout still on terminal" "OUT" "$term"
check "2> file: file has ERR" "ERR" "$(cat err.txt)"

# 5. N> with a descriptor other than 0/1/2
run "sh -c 'echo three >&3' 3> fd3.txt" "sh -c 'echo nine >&9' 9> fd9.txt"
check "3> file" "three" "$(cat fd3.txt)"
check "9> file" "nine" "$(cat fd9.txt)"

# parsing
check "quotes keep spaces" "a  b c d" "$(run "echo \"a  b\" 'c d'")"
check "quoted > is a normal argument" "> x" "$(run "echo '>' x")"
run "echo nospace>ns.txt"
check "operator without spaces" "nospace" "$(cat ns.txt)"
check "empty line is ignored" "ok" "$(run "" "   " "echo ok")"

# errors must not stop the shell
errs=$(printf '%s\n' "nosuchcmd_xyz" "echo alive" | "$SHELL_BIN" 2>&1)
check "command not found, shell continues" \
    "$(printf 'minishell: nosuchcmd_xyz: command not found\nalive')" "$errs"

errs=$(printf '%s\n' "echo hi >" "echo alive" | "$SHELL_BIN" 2>&1)
check "missing file name, shell continues" \
    "$(printf 'minishell: syntax error: missing file name after redirection\nalive')" "$errs"

errs=$(printf '%s\n' "echo 'abc" "echo alive" | "$SHELL_BIN" 2>&1)
check "missing quote, shell continues" \
    "$(printf 'minishell: syntax error: missing closing quote\nalive')" "$errs"

errs=$(printf '%s\n' "cat < no_such_file.txt" "echo alive" | "$SHELL_BIN" 2>&1)
check "cannot open input file" \
    "$(printf 'minishell: no_such_file.txt: No such file or directory\nalive')" "$errs"

touch noexec.sh
chmod 644 noexec.sh
errs=$(printf '%s\n' "./noexec.sh" "echo alive" | "$SHELL_BIN" 2>&1)
check "permission denied" \
    "$(printf 'minishell: ./noexec.sh: Permission denied\nalive')" "$errs"

# exit status of the shell
# empty quoted argument right before an operator is kept
run "printf '[%s]\\n' a ''>log.txt"
check "empty quoted arg before >" "$(printf '[a]\n[]')" "$(cat log.txt)"

# a built-in whose output cannot be written must not report success
ln -s target s
printf 'myreadlink s > /dev/full\n' | "$SHELL_BIN" >/dev/null 2>&1
check "write error gives non-zero status" "yes" "$([ $? -ne 0 ] && echo yes || echo no)"

printf 'exit 3\necho never\n' | "$SHELL_BIN" >/dev/null 2>&1
check "exit with status" "3" "$?"

if [ $fails -eq 0 ]; then
    echo "test_shell: all passed"
    exit 0
fi
echo "test_shell: $fails failed"
exit 1
