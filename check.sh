#!/bin/sh
# Builds and tests with GCC, with Clang and with the sanitizers. Names on the command line choose some of them.
cd "$(dirname "$0")" || exit 1
mkdir -p build
for p in ${*:-gcc clang sanitize}; do
    echo "== $p"
    cmake --preset "$p" >build/"$p".log 2>&1 && cmake --build --preset "$p" >>build/"$p".log 2>&1 || { tail -60 build/"$p".log; exit 1; }
    grep -E 'warning:' build/"$p".log
    ctest --preset "$p" >build/"$p"-tests.log 2>&1 || { tail -80 build/"$p"-tests.log; exit 1; }
    tail -3 build/"$p"-tests.log | head -1
    for t in build/"$p"/*_tests; do printf '%s: ' "$(basename "$t")"; "$t" 2>&1 | grep 'test cases'; done
done
