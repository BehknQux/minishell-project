#!/bin/bash
# Runs every module test script and reports one overall result.
# Usage: make test   (or: bash tests/test_suite.sh)

cd "$(dirname "$0")/.." || exit 1

if [ ! -x ./minishell ]; then
    echo "minishell not built, run make first"
    exit 1
fi

failed=0
for t in tests/test_shell.sh tests/test_dir.sh tests/test_fileops.sh; do
    if [ ! -f "$t" ]; then
        echo "SKIP: $t (not written yet)"
        continue
    fi
    echo "== $t"
    bash "$t" || failed=1
done

if [ $failed -eq 0 ]; then
    echo "ALL TESTS PASSED"
else
    echo "SOME TESTS FAILED"
fi
exit $failed
