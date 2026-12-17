#!/usr/bin/env bash
# Fetch compiler, Circle and the Pi firmware (pinned) into work/ and build
# Circle for the Pi 3 and the Pi 4/400. Re-running skips what is there.
# Needs: git, curl, make, python3, mtools, parted on an x86_64 Linux host.
set -euo pipefail
. "$(dirname "$0")/env.sh"
CIRCLE_REV=7a81e1b480fe7d19fc1fc695b89bff0a0848f44b
FW_REV=0641c5bf25d185d5bf25d8dcafd1da6dc8fdbf68
mkdir -p "$WORK/toolchain"

if [[ ! -x $TOOLCHAIN/bin/aarch64-none-elf-gcc ]]; then
	curl -fsSL "https://github.com/xpack-dev-tools/aarch64-none-elf-gcc-xpack/releases/download/v$XPACK_VER/xpack-aarch64-none-elf-gcc-$XPACK_VER-linux-x64.tar.gz" \
		| tar xz -C "$WORK/toolchain"
fi

for r in 3 4; do
	C=$WORK/circle$r
	if [[ ! -d $C ]]; then
		git clone -q https://github.com/rsta2/circle.git "$C.tmp"
		git -C "$C.tmp" -c advice.detachedHead=false checkout -q "$CIRCLE_REV"
		for p in "$KC_ROOT"/patches/circle/*.patch; do git -C "$C.tmp" apply "$p"; done
		mv "$C.tmp" "$C"
	fi
	(cd "$C" && ./configure -f -r "$r" -p aarch64-none-elf- --kernel-max-size 16 >/dev/null)
	for d in lib lib/usb lib/input lib/fs lib/fs/fat lib/sound lib/sched addon/SDCard addon/fatfs; do
		make -s -j"$(nproc)" -C "$C/$d"
	done
done

if [[ ! -f $WORK/firmware/start4.elf ]]; then
	rm -rf "$WORK/fwrepo"
	git init -q "$WORK/fwrepo"
	git -C "$WORK/fwrepo" remote add origin https://github.com/raspberrypi/firmware.git
	git -C "$WORK/fwrepo" config core.sparseCheckout true
	printf '%s\n' boot/bootcode.bin boot/start.elf boot/fixup.dat boot/start4.elf boot/fixup4.dat \
		boot/LICENCE.broadcom boot/COPYING.linux boot/bcm2710-rpi-zero-2-w.dtb \
		boot/bcm2711-rpi-4-b.dtb boot/bcm2711-rpi-400.dtb boot/bcm2711-rpi-cm4.dtb \
		> "$WORK/fwrepo/.git/info/sparse-checkout"
	git -C "$WORK/fwrepo" fetch -q --depth 1 --filter=blob:none origin "$FW_REV"
	git -C "$WORK/fwrepo" checkout -q FETCH_HEAD
	mkdir -p "$WORK/firmware"
	cp "$WORK/fwrepo/boot/"*.* "$WORK/firmware/"
	rm -rf "$WORK/fwrepo"
fi
echo "setup done"
