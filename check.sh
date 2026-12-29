#!/bin/bash
# Builds and tests with GCC, with Clang and with the sanitizers, all three at the same time, and the test files of each
# at the same time too. Names on the command line choose some of them.
cd "$(dirname "$0")" || exit 1
mkdir -p build
jobs=$(( ($(nproc) + 2) / 3 ))

check() {
    local p=$1 log=build/$1.log tests=build/$1-tests.log
    { cmake --preset "$p" && cmake --build --preset "$p" -j $jobs; } >"$log" 2>&1 || { echo "== $p: build failed"; grep -A3 -E 'error|undefined reference|CMake Error' "$log" | head -40; return 1; }
    ctest --preset "$p" -j $jobs --timeout 60 >"$tests" 2>&1 || { echo "== $p: tests failed"; grep -vE "^ +Start|Passed|^Test project" "$tests" | head -60; return 1; }
    echo "== $p: $(grep -E 'tests passed' "$tests"), $(cat build/"$p"/Testing/Temporary/LastTest.log | awk '/test cases:/ {n += $4} END {print n+0}') test cases, $(grep 'Total Test time' "$tests" | sed 's/.*= *//')"
    grep -E 'warning:' "$log"
    return 0
}

pids=()
for p in ${*:-gcc clang sanitize}; do check "$p" & pids+=($!); done
bad=0
for pid in "${pids[@]}"; do wait "$pid" || bad=1; done
exit $bad
