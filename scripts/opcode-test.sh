#!/usr/bin/env bash
# Check every opcode against cases recorded from a real 6502
# (SingleStepTests/65x02, MIT, downloaded on demand).
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$root/build/opcodes"
base="https://raw.githubusercontent.com/SingleStepTests/65x02/main/6502/v1"
mkdir -p "$dir"
for i in $(seq 0 255); do
    name="$(printf '%02x' "$i").json"
    # The first 120 kB hold a few hundred cases, enough for each opcode.
    [ -s "$dir/$name" ] || curl -sSfL -r 0-120000 -o "$dir/$name" "$base/$name"
done
python3 -I "$root/scripts/opcode_cases.py" "$dir" > "$dir/cases.txt"
"${CC:-cc}" -O2 -I"$root/include" -I"$root/src/utils" \
    "$root/scripts/opcode_test.c" "$root/src/cpu/cpu6502.c" \
    "$root/src/cpu/cpu_exec.c" "$root/src/cpu/illegal.c" \
    "$root/src/debug/disasm.c" "$root/src/debug/debug.c" \
    "$root/include/config.c" -o "$dir/run"
"$dir/run" < "$dir/cases.txt"
