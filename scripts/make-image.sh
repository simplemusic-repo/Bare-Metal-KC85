#!/usr/bin/env bash
# Build the SD card image: one small FAT32 boot partition. The data partition
# is made by the Pi at the first start, over the whole card.
set -euo pipefail
. "$(dirname "$0")/env.sh"
NAME=BM-KC85-4${VERSION}${WITH_ROMS:+-mit-ROMs}
OUT=$WORK/out; IMG=$OUT/$NAME.img; FW=$WORK/firmware
mkdir -p "$OUT"; rm -f "$IMG" "$OUT/$NAME.zip"
truncate -s 68M "$IMG"
parted -s "$IMG" mklabel msdos mkpart primary fat32 1MiB 100% set 1 boot on
P="$IMG@@1M"
mformat -i "$P" -F -v KC85BOOT ::
mcopy -i "$P" "$FW"/{bootcode.bin,start.elf,fixup.dat,start4.elf,fixup4.dat,LICENCE.broadcom,COPYING.linux} "$FW"/*.dtb ::
mcopy -i "$P" "$KC_ROOT"/image/{config.txt,hdmi.txt,cmdline.txt,LIESMICH.txt} ::
mcopy -i "$P" "$WORK/build/rpi3/kernel8.img" "$WORK/build/rpi4/kernel8-rpi4.img" ::
mmd -i "$P" ::data ::data/rom ::data/programme ::data/sys
mcopy -i "$P" "$KC_ROOT/image/rom-LIESMICH.txt" ::data/rom/LIESMICH.txt
# private test image with the ROMs from work/roms: WITH_ROMS=1
if [[ -n ${WITH_ROMS:-} ]]; then mcopy -i "$P" "$WORK"/roms/*.bin ::data/rom/; fi
for f in ${TESTFILES:-}; do mcopy -i "$P" "$f" ::data/programme/; done	# for QEMU runs
if [[ -n ${TESTLOG:-} ]]; then mcopy -i "$P" /dev/null ::data/sys/log.txt; fi
mdir -i "$P" ::
(cd "$OUT" && python3 -c "import zipfile,sys; zipfile.ZipFile('$NAME.zip','w',zipfile.ZIP_DEFLATED,compresslevel=9).write('$NAME.img')")
ls -l "$IMG" "$OUT/$NAME.zip"
