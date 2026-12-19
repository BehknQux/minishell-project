#!/usr/bin/env bash
# E4: run one freshly built minishell per copy, in a fixed sequential order.
set -euo pipefail
export LC_ALL=C
unset CDPATH
umask 077

mode=${1-}
repetitions=3
configs=(B:128 B:1024 B:8192 B:65536 C:1 D:128 D:1024 D:8192 D:65536)
if [[ $mode == --large || $mode == --large-dry-run ]]; then
    source_bytes=524288000
    prefix=e4_large
    buffer_note='C ignores BUFSIZE=128.'
else
    source_bytes=20971520
    prefix=e4
    configs=(A:1 "${configs[@]}")
    buffer_note='A and C ignore BUFSIZE=128.'
fi
total=$((${#configs[@]} * repetitions))

usage() {
    cat <<'HELP'
Usage: bash tests/bench.sh [--help | --dry-run | --check | --new-run | --large | --large-dry-run]

  (no option)  Run E4 and save e4_raw.csv, e4_summary.csv and
               e4_environment.csv in doc/results. Existing files are protected.
  --new-run    Run E4 in a new, unique results directory under doc/results.
  --dry-run    Print the 30 planned copies without building, timing or saving.
  --check      Check tools, rebuild minishell and probe dispatch without timing.
  --large      Run 27 supplemental copies of one 500 MiB source (B, C, D).
               Save e4_large_*.csv separately and remove each output after checking it.
  --large-dry-run  Preview the 500 MiB plan without building, timing or saving.
  --help       Show this message.

On WSL, set E4_WSL_DRIVE if the distribution is hosted outside /mnt/c.
Run as a normal user. Default E4 uses one 20 MiB source, 10 configurations and
3 consecutive repetitions each. A and C ignore the BUFSIZE argument 128
and operate on one byte at a time. B and D use the specified block size.
GNU /usr/bin/time measures minishell. Caches are not cleared. Earlier reads
and verification can warm the cache and affect later measurements.
HELP
}

die() {
    printf 'ERROR: %s\n' "$*" >&2
    exit 1
}

check_tools() {
    local tool
    (( EUID != 0 )) || die 'Run E4 as a normal user.'
    for tool in dirname mktemp mkdir rm cp cat make gcc git head stat cmp \
                sha256sum awk date uname findmnt; do
        command -v "$tool" >/dev/null || die "Missing tool: $tool"
    done
    [[ -r /dev/urandom ]] || die 'Cannot read /dev/urandom.'
    [[ -x /usr/bin/time ]] || die 'GNU /usr/bin/time is required.'
    time_version=$(/usr/bin/time --version 2>&1)
    [[ ${time_version,,} == *'gnu time'* ]] || die '/usr/bin/time must be GNU Time.'
    printf 'PASS: dependencies\n'
}

build_and_probe() {
    # Build only from current sources. Never reuse a checkout binary or .o files.
    mkdir -p build/src build/include
    cp "$root/Makefile" build/
    cp "$root"/src/*.c build/src/
    cp "$root"/include/*.h build/include/
    make -sB --no-print-directory -C build CC=gcc minishell
    flags=$(make -s --no-print-directory -C build CC=gcc \
        --eval='e4-flags:;@echo "$(CFLAGS)"' e4-flags)
    printf 'PASS: fresh minishell build (%s)\n' "$flags"

    printf 'E4\x00\xffprobe\n' >probe.bin
    cp probe.bin expected.bin
    if ! printf '%s\n' 'mycat_bench B 128 probe.bin probe.out' |
            "$minishell" >probe.stdout 2>probe.stderr ||
       [[ ! -f probe.out || -L probe.out || probe.bin -ef probe.out ]] ||
       ! cmp -s expected.bin probe.bin || ! cmp -s expected.bin probe.out; then
        printf 'BLOCKED: minishell did not execute a correct mycat_bench copy.\n' >&2
        cat probe.stdout probe.stderr >&2
        exit 2
    fi
    printf 'PASS: mycat_bench dispatch and binary copy\n'
}

# Record one CSV field per value, keeping multiline diagnostics on one line.
meta() {
    local value=$2
    value=${value//$'\n'/\\n}
    value=${value//$'\r'/\\r}
    printf '%s,"%s"\n' "$1" "${value//\"/\"\"}" >>environment
}

record_environment() {
    local kernel os cpu ram compiler tree commit filesystem wsl=no
    kernel=$(uname -srvm)
    [[ ${kernel,,} != *microsoft* && -z ${WSL_DISTRO_NAME:-} ]] || wsl=yes
    os=$(awk -F'"' '/^PRETTY_NAME=/{print $2; exit}' /etc/os-release)
    cpu=$(awk -F' *: *' '/^model name|^Hardware/{print $2; exit}' /proc/cpuinfo)
    ram=$(awk '/^MemAvailable:/{print $2; exit}' /proc/meminfo)
    compiler=$(gcc --version)
    filesystem=$(findmnt -n -T "$work/source.bin" -o FSTYPE)
    commit=$(git -C "$root" rev-parse HEAD)
    tree=$(git -C "$root" status --porcelain --untracked-files=all)
    printf 'key,value\n' >environment
    meta started_at "$(date -Is)"
    meta operating_system "${os:-$(uname -s)}"
    meta kernel "$kernel"
    meta wsl "$wsl"
    meta cpu_model "${cpu:-unknown}"
    meta available_ram_kib "${ram:-unknown}"
    meta test_directory "$work"
    meta filesystem "$filesystem"
    meta compiler "${compiler%%$'\n'*}"
    meta compiler_flags "$flags"
    meta git_commit "$commit"
    meta git_status "${tree:-clean}"
    meta source_size_bytes "$source_bytes"
    meta source_sha256 "${source_hash%% *}"
    meta repetitions "$repetitions"
    meta planned_runs "$total"
    meta configurations "${configs[*]}"
    meta buffer_policy "$buffer_note The recorded 1 is the application operation size."
    meta time_version "${time_version%%$'\n'*}"
    meta measurement_command "printf '%s\n' '<command>' | /usr/bin/time -q -f '%e,%U,%S' -o timing '$minishell' >stdout 2>stderr"
    meta execution_order 'Sequential in configuration order. Raw rows and numbered commands follow actual execution order. No retries.'
    meta cache_policy 'No cache clearing. Generation, SHA-256 and cmp may warm caches for later runs. Verification is outside timing.'
}

# WSL's virtual filesystem can report more free space than the host drive.
check_large_space() {
    local needed=$1 path blocks unit
    local paths=("$work")
    if [[ -n ${WSL_DISTRO_NAME:-} ]]; then
        paths+=("${E4_WSL_DRIVE:-/mnt/c}")
    fi
    for path in "${paths[@]}"; do
        read -r blocks unit < <(stat -f -c '%a %S' -- "$path") ||
            die "Cannot check free space on $path."
        (( blocks * unit >= needed )) || die "Need $needed free bytes on $path."
    done
}

measure() {
    local index=$1 method=$2 size=$3 rep=$4 dst=$5 command=$6
    local rc=0 status=PASS timing actual_size dst_size source_changed=0
    local number='[0-9]+([.][0-9]+)?'
    local pattern="^$number,$number,$number$"
    local -a errors=()

    rm -f -- "$dst"
    if [[ $mode == --large ]]; then check_large_space "$source_bytes"; fi
    : >timing
    printf '%s\n' "$command" |
        /usr/bin/time -q -f '%e,%U,%S' -o timing "$minishell" >stdout 2>stderr || rc=$?

    # All checks and CSV work take place after GNU time returns.
    timing=$(<timing)
    if [[ ! $timing =~ $pattern ]]; then
        errors+=("invalid timing")
        meta "run_${index}_time_output" "$timing"
        timing=',,'
    fi
    if (( rc != 0 )); then
        errors+=("exit $rc")
    fi
    actual_size=$(stat -c %s source.bin) || actual_size=
    if [[ $actual_size != "$source_bytes" || $(stat -c '%d:%i:%y:%z' source.bin) != "$source_id" ]] ||
       ! sha256sum --status -c source.sha256; then
        errors+=("source changed or unavailable (size=${actual_size:-unknown})")
        source_changed=1
    fi
    if [[ ! -f $dst || -L $dst || source.bin -ef $dst ]]; then
        errors+=("missing or invalid destination")
    else
        dst_size=$(stat -c %s "$dst") || dst_size=
        [[ $dst_size == "$actual_size" && $dst_size == "$source_bytes" ]] ||
            errors+=("destination size=${dst_size:-unknown}")
        cmp -s source.bin "$dst" || errors+=("cmp failed")
    fi
    if (( ${#errors[@]} )); then
        status=FAIL
        ((failures += 1))
        printf 'Run %d failed: %s\n' "$index" "${errors[*]}" >&2
    fi
    printf '%s,%s,%d,%s,%s,%s\n' "$method" "$size" "$rep" "$timing" \
        "$source_bytes" "$status" >>rows
    meta "run_${index}_command" "$command"
    meta "run_${index}_exit" "$rc"
    if [[ $status == FAIL ]]; then meta "run_${index}_errors" "${errors[*]}"; fi
    if [[ -s stdout ]]; then meta "run_${index}_stdout" "$(<stdout)"; fi
    if [[ -s stderr ]]; then meta "run_${index}_stderr" "$(<stderr)"; fi
    if [[ $mode == --large ]]; then rm -f -- "$dst"; fi
    printf '%02d/%d %s %s rep=%d %s\n' "$index" "$total" "$method" "$size" "$rep" "$status"
    (( source_changed == 0 )) || die 'Cannot continue with a changed source.'
}

# The preview and the real experiment use exactly the same order and commands.
run_plan() {
    local config method size arg dst command rep index=0
    for config in "${configs[@]}"; do
        method=${config%:*}
        size=${config#*:}
        arg=$size
        if [[ $method == A || $method == C ]]; then arg=128; fi
        dst="out_${method}_$size.bin"
        command="mycat_bench $method $arg source.bin $dst"
        for ((rep = 1; rep <= repetitions; rep++)); do
            ((index += 1))
            if [[ $mode == --dry-run || $mode == --large-dry-run ]]; then
                printf 'PLAN %02d method=%s buffer_size_bytes=%s repetition=%d command="%s"\n' \
                    "$index" "$method" "$size" "$rep" "$command"
            else
                measure "$index" "$method" "$size" "$rep" "$dst" "$command"
            fi
        done
    done
}

# Include all configurations, even if the experiment stopped early.
summarize() {
    awk -F, -v configs="${configs[*]}" -v required="$repetitions" '
        {
            k = $1 ":" $2
            attempts[k]++
            if ($8 == "PASS") {
                ok[k]++
                real[k] += $4
                user[k] += $5
                sys[k] += $6
            }
        }
        END {
            print "method,buffer_size_bytes,successful_runs,mean_real_seconds,mean_user_seconds,mean_system_seconds"
            count = split(configs, order, " ")
            for (i = 1; i <= count; i++) {
                k = order[i]
                split(k, parts, ":")
                n = ok[k] + 0
                printf "%s,%s,%d,", parts[1], parts[2], n
                if (n)
                    printf "%.9f,%.9f,%.9f\n", real[k]/n, user[k]/n, sys[k]/n
                else
                    print ",,"
                state = (attempts[k] < required ? "INCOMPLETE" : (n == required ? "PASS" : "FAIL"))
                printf "status_%s_%s,%s\n", parts[1], parts[2], state >> "environment"
            }
        }' rows
}

finish() {
    local rc=$?
    trap - EXIT
    if [[ -s $work/rows ]]; then
        # Preserve actual rows on failure or interruption. Never replace results.
        if ! (
            set -C
            {
                printf '%s\n' 'method,buffer_size_bytes,repetition,real_seconds,user_seconds,system_seconds,source_size_bytes,copy_status' &&
                cat rows
            } >"$results/${prefix}_raw.csv" &&
            summarize >"$results/${prefix}_summary.csv" &&
            cat environment >"$results/${prefix}_environment.csv"
        ); then
            printf 'ERROR: could not save all results. Recorded rows and diagnostics follow.\n' >&2
            cat rows environment >&2
            rc=1
        else
            printf 'Results: %s\n' "$results"
        fi
    fi
    rm -rf -- "$work"
    exit "$rc"
}

(( $# <= 1 )) || die 'Use --help for usage.'
case $mode in
    --help|-h) usage; exit 0 ;;
    --dry-run|--large-dry-run)
        printf 'E4 dry run: %d executions, %d bytes. %s\n' "$total" "$source_bytes" "$buffer_note"
        run_plan
        exit 0 ;;
    ''|--check|--new-run|--large) ;;
    *) die 'Unknown option. Use --help for usage.' ;;
esac

check_tools
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
work=$(mktemp -d /tmp/minishell-e4.XXXXXXXX)
trap finish EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP
cd -- "$work"
export TMPDIR="$work"
minishell="$work/build/minishell"
build_and_probe
if [[ $mode == --check ]]; then exit 0; fi

results="$root/doc/results"
mkdir -p -- "$results"
if [[ $mode == --new-run ]]; then
    results=$(mktemp -d "$results/e4_run_XXXXXXXX")
fi
[[ -w $results ]] || die "Cannot write to $results"
for file in "${prefix}_raw.csv" "${prefix}_summary.csv" "${prefix}_environment.csv"; do
    if [[ -e $results/$file || -L $results/$file ]]; then
        if [[ $mode == --large ]]; then die "$results/$file already exists."; fi
        die "$results/$file already exists. Use --new-run to keep both result sets."
    fi
done

if [[ $mode == --large ]]; then check_large_space "$((2 * source_bytes))"; fi
head -c "$source_bytes" /dev/urandom >source.bin
[[ $(stat -c %s source.bin) == "$source_bytes" ]] || die 'Unexpected source size.'
source_id=$(stat -c '%d:%i:%y:%z' source.bin)
source_hash=$(sha256sum source.bin)
printf '%s\n' "$source_hash" >source.sha256
record_environment
failures=0
run_plan
(( failures == 0 ))
