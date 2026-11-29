#!/bin/bash
# J716F (Lenovo TB-J716F) kernel build script
#   usage: ./build.sh /path/to/aarch64-linux-android-4.9/bin [/path/to/stock/boot.img]
# 工具链：LineageOS android_prebuilts_gcc_linux-x86_aarch64_aarch64-linux-android-4.9
#   版本 4.9.x 20150123 (prerelease)，与联想原厂内核的编译器完全一致。
set -euo pipefail

TC_BIN=${1:?usage: ./build.sh <gcc49-bin-dir> [stock boot.img]}
STOCK_BOOT=${2:-./stock_boot.img}
JOBS=$(nproc)

export PATH="$TC_BIN:$PATH"
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-android-

cd "$(dirname "$0")"

echo "==> configure (vendor/j716f_defconfig)"
make O=out ARCH=arm64 CROSS_COMPILE=$CROSS_COMPILE vendor/j716f_defconfig

echo "==> build Image (-j$JOBS)"
make O=out ARCH=arm64 CROSS_COMPILE=$CROSS_COMPILE -j"$JOBS" Image

echo "==> repack boot.img"
python3 repack_boot.py out/arch/arm64/boot/Image boot.img "$STOCK_BOOT"

ls -lh boot.img out/arch/arm64/boot/Image
sha256sum boot.img
