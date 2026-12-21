#!/bin/bash
# Generate disposable data, run E2/E3, and save measurements.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."
SHELL_BIN="$PWD/minishell"
[[ -x "$SHELL_BIN" ]] || { echo "Build with make first" >&2; exit 1; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
R="$PWD/doc/results"
mkdir -p "$R"
failed=0
if [[ -x /usr/bin/time ]]; then
    timer='/usr/bin/time -q -f %e,%U,%S'
else
    timer='Bash time (TIMEFORMAT=%3R,%3U,%3S)'
fi

# CSV-quote the environment values, including commas and quotes.
csv_env() {
    local value=${2//\"/\"\"}
    printf '%s,"%s"\n' "$1" "$value"
}
{
    echo 'field,value'
    csv_env date "$(date -u +%FT%TZ)"
    csv_env os "$(source /etc/os-release; echo "$PRETTY_NAME")"
    csv_env kernel "$(uname -srmo)"
    csv_env filesystem "$(stat -f -c %T "$T")"
    csv_env filesystem_mount "$(df -T "$T" | tail -1 | awk '{print $2}')"
    csv_env cpu "$(awk -F ': ' '/model name/{print $2; exit}' /proc/cpuinfo)"
    csv_env compiler "$(gcc --version | head -1)"
    csv_env timer "$timer"
    csv_env flags '-std=c11 -Wall -Wextra -Wpedantic -D_POSIX_C_SOURCE=200809L -Iinclude'
} >"$R/e2_environment.csv"

measure() {
    local cmd=$1
    rc=0
    if [[ -x /usr/bin/time ]]; then
        printf '%s\n' "$cmd" | /usr/bin/time -q -f '%e,%U,%S' -o "$T/timing" \
            "$SHELL_BIN" >"$T/stdout" 2>"$T/stderr" || rc=$?
    else
        TIMEFORMAT='%3R,%3U,%3S'
        { time printf '%s\n' "$cmd" | "$SHELL_BIN" >"$T/stdout" 2>"$T/stderr"; } \
            2>"$T/timing" || rc=$?
    fi
    timing=$(cat "$T/timing")
    errors=$(wc -l <"$T/stderr")
    bytes=$(awk '/^Total: [0-9]+ bytes /{print $2}' "$T/stdout")
    bytes=${bytes:-NA}
}

echo 'files,depth,directories,run,real_s,user_s,system_s,errors,exit_code,total_bytes,expected_bytes' >"$R/e2_raw.csv"
payload=$(printf '%064d' 0)
for files in 100 1000 10000; do
    for depth in 1 5 20; do
        tree="$T/e2_tree"
        mkdir "$tree"
        levels=("$tree")
        for ((d=1; d<depth; d++)); do
            levels+=("${levels[d-1]}/d")
            mkdir "${levels[d]}"
        done
        for ((i=0; i<files; i++)); do
            printf '%s' "$payload" >"${levels[i % depth]}/file_$i"
        done
        actual_files=$(find "$tree" -type f | wc -l)
        actual_dirs=$(find "$tree" -type d | wc -l)
        expected=$((files * 64))
        [[ $actual_files -eq $files && $actual_dirs -eq $depth ]]
        for run in 1 2 3; do
            measure "mydu \"$tree\""
            echo "$actual_files,$depth,$actual_dirs,$run,$timing,$errors,$rc,$bytes,$expected" >>"$R/e2_raw.csv"
            if [[ $rc != 0 || $errors != 0 || $bytes != "$expected" ]]; then
                echo "FAIL: E2 $files files depth $depth run $run" >&2
                failed=1
            fi
        done
        echo "E2: $files files, depth $depth, 3 runs"
        rm -rf "$tree"
    done
done
awk -F, 'BEGIN{OFS=","; print "files,depth,directories,runs,mean_real_s,mean_user_s,mean_system_s,total_errors"}
NR>1 {
    a+=$5; b+=$6; c+=$7; errors+=$8; n++
    if(n==3) {
        printf "%s,%s,%s,%d,%.4f,%.4f,%.4f,%d\n",$1,$2,$3,n,a/n,b/n,c/n,errors
        a=b=c=errors=n=0
    }
}' "$R/e2_raw.csv" >"$R/e2_summary.csv"

echo 'tree,tracking,run,regular_entries,unique_files,total_bytes,expected_unique_bytes,expected_mode_bytes,deviation_bytes,errors,exit_code,real_s,user_s,system_s' >"$R/e3_raw.csv"
tree="$T/e3_tree"
mkdir -p "$tree/sub"
truncate -s 1024 "$tree/a"
truncate -s 2048 "$tree/b"
truncate -s 4096 "$tree/sub/c"
ln -s ../a "$tree/sub/symlink"
unique=7168
for scenario in without_links with_links; do
    if [[ $scenario == with_links ]]; then
        ln "$tree/a" "$tree/sub/a_link"
        ln "$tree/b" "$tree/sub/b_link"
        ln "$tree/sub/c" "$tree/c_link"
    fi
    entries=$(find "$tree" -type f | wc -l)
    for tracking in enabled disabled; do
        cmd=mydu
        expected=$unique
        if [[ $tracking == disabled ]]; then
            cmd='mydu -n'
            [[ $scenario != with_links ]] || expected=$((unique * 2))
        fi
        for run in 1 2 3; do
            measure "$cmd \"$tree\""
            deviation=NA
            [[ $bytes == NA ]] || deviation=$((bytes - unique))
            echo "$scenario,$tracking,$run,$entries,3,$bytes,$unique,$expected,$deviation,$errors,$rc,$timing" >>"$R/e3_raw.csv"
            if [[ $rc != 0 || $errors != 0 || $bytes != "$expected" ]]; then
                echo "FAIL: E3 $scenario $tracking run $run" >&2
                failed=1
            fi
        done
        echo "E3: $scenario, tracking $tracking, 3 runs"
    done
done

awk -F, 'BEGIN{OFS=","; print "tree,tracking,runs,regular_entries,unique_files,mean_total_bytes,expected_unique_bytes,expected_mode_bytes,deviation_bytes,deviation_percent,total_errors"}
NR>1 {
    if($6=="NA") bad=1
    sum+=$6; errors+=$10; n++
    if(n==3) {
        if(bad) print $1,$2,n,$4,$5,"NA",$7,$8,"NA","NA",errors
        else printf "%s,%s,%d,%s,%s,%.0f,%s,%s,%.0f,%.2f,%d\n",$1,$2,n,$4,$5,sum/n,$7,$8,sum/n-$7,100*(sum/n-$7)/$7,errors
        sum=errors=n=bad=0
    }
}' "$R/e3_raw.csv" >"$R/e3_summary.csv"
exit "$failed"
