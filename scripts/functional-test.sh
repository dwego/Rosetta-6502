#!/usr/bin/env bash
# Run Klaus Dormann's 6502 functional test (downloaded, GPL-3.0, not vendored).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$root/build/functional"
url="https://raw.githubusercontent.com/Klaus2m5/6502_65C02_functional_tests/master/bin_files/6502_functional_test.bin"
mkdir -p "$dir"
[ -f "$dir/test.bin" ] || curl -sSfL -o "$dir/test.bin" "$url"
"${CC:-cc}" -O2 -I"$root/include" -I"$root/src/utils" \
    "$root/scripts/functional_test.c" "$root/src/cpu/cpu6502.c" \
    "$root/src/cpu/cpu_exec.c" \
    "$root/src/cpu/illegal.c" "$root/src/debug/disasm.c" "$root/src/debug/debug.c" \
    "$root/include/config.c" -o "$dir/run"
"$dir/run" "$dir/test.bin"
