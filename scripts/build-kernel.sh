#!/usr/bin/env bash
# Build kernel8.img (Pi 3 / Zero 2 W) and kernel8-rpi4.img (Pi 4 / 400).
set -euo pipefail
. "$(dirname "$0")/env.sh"
for r in 3 4; do
	B=$WORK/build/rpi$r; mkdir -p "$B"
	# the version is compiled in: rebuild the files that show it
	rm -f "$B/kernel.o"
	make -s -j"$(nproc)" -C "$B" -f "$KC_ROOT/kernel/Makefile" SRC="$KC_ROOT/kernel" \
		CIRCLEHOME="$WORK/circle$r" KC_VERSION="$VERSION"
done
ls -l "$WORK"/build/rpi3/kernel8.img "$WORK"/build/rpi4/kernel8-rpi4.img
