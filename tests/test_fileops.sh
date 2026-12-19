#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
unset CDPATH
umask 027

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
base=$(cd -- "${TMPDIR:-/tmp}" && pwd -P)
work=$(mktemp -d "$base/minishell-fileops.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
cd -- "$work"
export TMPDIR="$work"

minishell="$root/minishell"
passed=0
failed=0
blocked=0
shell_blocked=0

check() {
    local name=$1
    shift
    if (( shell_blocked )); then
        ((blocked += 1))
    elif "$@"; then
        printf 'PASS: %s\n' "$name"
        ((passed += 1))
    else
        printf 'FAIL: %s\n' "$name"
        ((failed += 1))
    fi
}

# Each argument is one command line in the same minishell session.
run_shell() {
    printf '%s\n' "$@" | "$minishell" >stdout 2>stderr
}

succeeds() {
    run_shell "$@" && [[ ! -s stderr ]]
}

rejects() {
    if run_shell "$1"; then
        return 1
    fi
    [[ ! -s stdout ]] && grep -Fq -- "$2" stderr
}

same_contents() {
    [[ -f $1 && -f $2 ]] &&
        [[ $(stat -c %s "$1") == "$(stat -c %s "$2")" ]] &&
        cmp -s -- "$1" "$2"
}

unlink_demo() {
    local demo="$root/tests/unlink_demo"
    if [[ ! -x $demo ]]; then
        demo="$work/unlink_demo"
        gcc -std=c11 -Wall -Wextra -Wpedantic -D_POSIX_C_SOURCE=200809L \
            "$root/tests/unlink_demo.c" -o "$demo" || return 1
    fi
    "$demo" >demo.out && grep -Fxq 'PASS: unlink_open_fd' demo.out
}

check_dispatch() {
    # Build the actual project in isolation if the checkout has no executable.
    if [[ ! -x $minishell ]]; then
        minishell="$work/build/minishell"
        if ! (mkdir build && cp -R "$root"/{Makefile,src,include} build/ &&
              make -sB -C build minishell); then
            printf 'BLOCKED: could not build minishell\n' >&2
            shell_blocked=1
            return 1
        fi
    fi
    ln -s reference probe.link || return 1
    if succeeds 'myreadlink probe.link' && [[ $(<stdout) == reference ]]; then
        return 0
    fi
    if grep -Fxq 'arg[0] = myreadlink' stdout; then
        printf 'BLOCKED: minishell prints parsed arguments without executing commands\n' >&2
        shell_blocked=1
    fi
    return 1
}

hard_link() {
    cp reference original &&
        succeeds 'mylink original hard' &&
        [[ -f hard && ! -L hard ]] &&
        [[ $(stat -c '%d:%i' original) == "$(stat -c '%d:%i' hard)" ]] &&
        [[ $(stat -c %h hard) == 2 ]] &&
        same_contents reference hard
}

unlink_hard() {
    succeeds 'myunlink original' &&
        [[ ! -e original && ! -L original && $(stat -c %h hard) == 1 ]] &&
        same_contents reference hard
}

symbolic_link() {
    cp reference target &&
        succeeds 'mysymlink target symbolic' &&
        [[ -L symbolic && symbolic -ef target ]] &&
        succeeds 'myreadlink symbolic' && [[ $(<stdout) == target ]]
}

dangling_link() {
    succeeds 'mysymlink absent dangling' &&
        [[ -L dangling && ! -e dangling ]] &&
        succeeds 'myreadlink dangling' && [[ $(<stdout) == absent ]]
}

unlink_symbolic() {
    [[ -L symbolic ]] && succeeds 'myunlink symbolic' &&
        [[ ! -L symbolic && ! -e symbolic ]] && same_contents reference target
}

unlink_regular() {
    cp reference regular && succeeds 'myunlink regular' &&
        [[ ! -e regular && ! -L regular ]]
}

unlink_directory() {
    mkdir directory && rejects 'myunlink directory' "myunlink: 'directory'" &&
        [[ -d directory ]]
}

unlink_missing() {
    rejects 'myunlink missing' "myunlink: 'missing': No such file or directory" &&
        [[ ! -e missing && ! -L missing ]]
}

chmod_mode() {
    chmod 0640 permissions && succeeds "mychmod $1 permissions" &&
        [[ $(stat -c %04a permissions) == "$1" ]]
}

invalid_mode() {
    chmod 0640 permissions &&
        rejects "mychmod $1 permissions" 'mychmod: invalid mode' &&
        [[ $(stat -c %04a permissions) == 0640 ]]
}

mask_permissions() {
    succeeds "myumask $1" && grep -Fxq "New mask: $1" stdout &&
        grep -Fxq "Resulting file permissions: $2" stdout
}

parent_mask() {
    # A later command in this same shell must still inherit 027 (0666 -> 0640).
    succeeds 'myumask 077' 'mycat_bench B 128 reference after-mask' &&
        grep -Fxq 'Resulting file permissions: 0600' stdout &&
        same_contents reference after-mask &&
        [[ $(stat -c %04a after-mask) == 0640 ]]
}

mask_directories() {
    # myumask creates its private directory in /tmp regardless of TMPDIR.
    find /tmp -maxdepth 1 -name 'minishell-umask-??????' -type d -uid "$EUID" | sort
}

mask_output_failure() {
    mask_directories >mask.before &&
        rejects 'myumask 022 > /dev/full' 'myumask: stdout:' &&
        mask_directories >mask.after &&
        cmp -s mask.before mask.after
}

copy_file() {
    local method=$1 size=$2 sample=$3 action=$4
    local dst="out-$method-$size-$sample-$action"
    cp "$sample" input.bin || return 1
    if [[ $action == truncate ]]; then
        cp binary "$dst" || return 1
        printf 'old tail' >>"$dst" || return 1
    fi
    succeeds "mycat_bench $method $size input.bin $dst" &&
        same_contents "$sample" input.bin && same_contents input.bin "$dst"
}

invalid_copy() {
    cp reference keep.bin && rejects "mycat_bench $1 keep.bin" "$2" &&
        same_contents reference keep.bin
}

same_file() {
    local src="src-$1-$2" dst="dst-$1-$2" id
    cp binary "$src" || return 1
    id=$(stat -c '%d:%i' "$src") || return 1
    case $2 in
        path) dst=$src ;;
        hard) ln "$src" "$dst" || return 1 ;;
        symbolic) ln -s "$src" "$dst" || return 1 ;;
    esac
    rejects "mycat_bench $1 128 $src $dst" 'refer to the same file' &&
        [[ $src -ef $dst && $(stat -c '%d:%i' "$src") == "$id" ]] &&
        same_contents binary "$src"
}

printf 'Student 3 file operations\n' >reference
check unlink_open_fd unlink_demo
check minishell_dispatch check_dispatch

check mylink_device_inode_count hard_link
check myunlink_hard_link_survives unlink_hard
check mysymlink_and_myreadlink symbolic_link
check dangling_symlink dangling_link
check myunlink_symlink_preserves_target unlink_symbolic
check myunlink_regular unlink_regular
check myunlink_directory unlink_directory
check myunlink_missing unlink_missing

: >permissions
for mode in 0644 0755 0600 0000; do
    check "mychmod_$mode" chmod_mode "$mode"
done
for mode in 888 78 abc -1 10000; do
    check "mychmod_invalid_$mode" invalid_mode "$mode"
done

check myumask_000 mask_permissions 000 0666
check myumask_022 mask_permissions 022 0644
check myumask_027 mask_permissions 027 0640
check myumask_077 mask_permissions 077 0600
check myumask_777 mask_permissions 777 0000
for mask in 888 abc -1 1000; do
    check "myumask_invalid_$mask" rejects "myumask $mask" 'myumask: invalid mask'
done
check myumask_parent_unchanged parent_mask
if [[ -c /dev/full && -w /dev/full ]]; then
    check myumask_output_failure mask_output_failure
else
    printf 'SKIP: myumask_output_failure (/dev/full unavailable)\n'
fi

# 65539 bytes, with NUL and 0xFF, leave a partial block for every buffer size.
if (( ! shell_blocked )); then
    : >empty
    {
        for ((i = 0; i < 8192; i++)); do
            printf '%06d\x00\xff' "$i"
        done
        printf 'end'
    } >binary
fi

for method in A B C D; do
    sizes=(ignored)
    if [[ $method == B || $method == D ]]; then
        sizes=(128 1024 8192 65536)
        for size in 0 4096 128x; do
            check "invalid_buffer_${method}_$size" invalid_copy \
                "$method $size binary" 'invalid buffer size'
        done
    fi
    for size in "${sizes[@]}"; do
        check "copy_${method}_$size" copy_file "$method" "$size" binary new
        check "truncate_${method}_$size" copy_file "$method" "$size" binary truncate
        check "empty_${method}_$size" copy_file "$method" "$size" empty truncate
    done
    check "missing_source_$method" invalid_copy "$method 128 absent" "open: 'absent'"
    for alias in path hard symbolic; do
        check "same_file_${method}_$alias" same_file "$method" "$alias"
    done
done
for method in X AB; do
    check "invalid_method_$method" invalid_copy "$method 128 binary" 'invalid method'
done

executed=$((passed + failed))
printf 'Summary: total=%d executed=%d passed=%d failed=%d blocked=%d\n' \
    "$((executed + blocked))" "$executed" "$passed" "$failed" "$blocked"
(( failed == 0 && blocked == 0 ))
