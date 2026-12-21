#!/bin/bash
# Run the directory built-ins through the real shell.
set -eu
cd "$(dirname "$0")/.." || exit 1
SHELL_BIN="$PWD/minishell"
[[ -x "$SHELL_BIN" ]] || { echo "FAIL: minishell not built"; exit 1; }
T=$(mktemp -d) || exit 1
trap 'chmod -R u+rwx "$T" 2>/dev/null; rm -rf "$T"' EXIT
export LC_ALL=C
failed=0

check() {
    local name=$1
    shift
    if "$@"; then
        echo "PASS: $name"
    else
        echo "FAIL: $name"
        failed=1
    fi
}

run() {
    printf '%s\n' "$1" | "$SHELL_BIN" >"$T/out" 2>"$T/err"
}

expect() {
    run "$1" && [[ ! -s "$T/err" ]] &&
        diff -u <(printf '%s\n' "$2") "$T/out"
}

expect_error() {
    ! run "$1" && [[ -s "$T/err" ]]
}

tree="$T/tree"
mkdir -p "$tree/a/sub" "$T/empty" "$T/plain" "$T/large" || exit 1
printf '12345' >"$tree/b"
printf '1234567' >"$tree/a/sub/nested"
printf '123' >"$tree/run"
printf 'x' >"$tree/a-plain"
printf 'xx' >"$tree/.hidden"
chmod 711 "$tree/run"
ln "$tree/b" "$tree/a/hard"
ln -s a "$tree/link-dir"
ln -s b "$tree/link-file"
ln -s missing "$tree/dangling"
ln -s ../.. "$tree/a/sub/cycle"
mkfifo "$tree/fifo"
printf 12345 >"$T/plain/file"
truncate -s 1048576 "$T/large/big"

check "myls sorted names and suffixes" expect "myls -F \"$tree\""     $'.hidden\na/\na-plain\nb\ndangling@\nfifo\nlink-dir@\nlink-file@\nrun*'
empty_listing() {
    run "myls -F \"$T/empty\"" && [[ ! -s "$T/out" && ! -s "$T/err" ]]
}
check "myls empty directory" empty_listing
check "mydu nested files and unique hard links" expect "mydu \"$tree\"" "Total: 18 bytes (0.02 KiB)"
check "mydu -n counts both hard-link names" expect "mydu -n \"$tree\"" "Total: 23 bytes (0.02 KiB)"
check "mydu no hard links" expect "mydu \"$T/plain\"" "Total: 5 bytes (0.00 KiB)"
check "mydu -n no hard links" expect "mydu -n \"$T/plain\"" "Total: 5 bytes (0.00 KiB)"
check "mydu empty" expect "mydu \"$T/empty\"" "Total: 0 bytes (0.00 KiB)"
check "mydu logical sparse size and MiB" expect "mydu \"$T/large\"" "Total: 1048576 bytes (1.00 MiB)"
default_listing() {
    (cd "$T/plain" && expect "myls -F" "file")
}
default_total() {
    (cd "$T/plain" && expect "mydu" "Total: 5 bytes (0.00 KiB)")
}
check "myls default directory" default_listing
check "mydu default directory" default_total
check "myls missing path" expect_error "myls -F \"$T/missing\""
check "mydu missing path" expect_error "mydu \"$T/missing\""
check "mydu rejects symlink root even with trailing slash" expect_error "mydu \"$tree/link-dir/\""
check "myls invalid arguments" expect_error "myls"
check "mydu invalid arguments" expect_error "mydu -bad"
check "mydu too many arguments" expect_error "mydu . ."

redirected() {
    run "myls -F \"$T/plain\" > \"$T/list\"" &&
        [[ ! -s "$T/out" && ! -s "$T/err" ]] &&
        grep -qx file "$T/list" &&
        ! run "mydu \"$T/missing\" > \"$T/total\" 2> \"$T/diagnostic\"" &&
        [[ ! -s "$T/out" && ! -s "$T/err" && -s "$T/diagnostic" ]] &&
        grep -Fxq "Total: 0 bytes (0.00 KiB)" "$T/total" &&
        grep -Fq "$T/missing" "$T/diagnostic"
}
check "stdout and stderr redirection" redirected

deep="$T/deep"
mkdir "$deep"
for ((i=0; i<40; i++)); do
    deep="$deep/d"
    mkdir "$deep" || exit 1
done
printf abc >"$deep/data"
bounded() {
    (ulimit -n 16 && expect "mydu \"$T/deep\"" "Total: 3 bytes (0.00 KiB)")
}
check "deep tree with low descriptor limit" bounded

mkdir "$T/denied" "$T/denied/blocked"
printf 1234 >"$T/denied/visible"
printf 123456 >"$T/denied/blocked/invisible"
chmod 000 "$T/denied/blocked"
partial() {
    ! run "mydu \"$T/denied\"" &&
        grep -Fxq "Total: 4 bytes (0.00 KiB)" "$T/out" &&
        grep -Fq "$T/denied/blocked" "$T/err"
}
if [[ $(id -u) != 0 && ! -r "$T/denied/blocked" ]]; then
    check "permission error reported; traversal continues" partial
else
    echo "SKIP: permission error (current user can read mode 000)"
fi
exit "$failed"
