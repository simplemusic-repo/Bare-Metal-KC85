#!/usr/bin/env bash
# Build and run the PC tests (needs gcc and the ROMs in work/roms, see README). Pictures: work/test/*.ppm
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); O=${1:-$R/work/test}; mkdir -p "$O"
gcc -O2 -g -fsanitize=address,undefined -fno-sanitize=shift -Wall -Wno-unused-function -Wno-missing-braces \
	-I"$R/kernel" -I"$R/third_party/chips" "$R"/tests/test.c "$R"/kernel/{kccore,kcmodel3,kcmodel4,menu,keymap,hdmimode,scale}.c -lm -o "$O/test"
"$O/test" "${ROMS:-$R/work/roms}" "$O"
