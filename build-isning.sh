#!/usr/bin/env bash
# Build Android 17 (gki_defconfig) for the J716F from the clean Android
# 6.18.70 tree carrying the complete isning/j716f-linux-port 6.18 patch series.
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
BUILD_MODE="${BUILD_MODE:-fast}"
JOBS="${JOBS:-$(nproc --all)}"
KERNEL_OUT="${KERNEL_OUT:-$ROOT_DIR/out/core}"

setup_build_env() {
  if [[ -n "${RUST_BIN_DIR:-}" ]]; then
    export PATH="$RUST_BIN_DIR:$PATH"
  fi

  MAKE_ARGS=(
    -C "$ROOT_DIR"
    O="$KERNEL_OUT"
    ARCH=arm64
    LLVM=1
    LLVM_IAS=1
    CC=clang
    LD=ld.lld
    AR=llvm-ar
    NM=llvm-nm
    OBJCOPY=llvm-objcopy
    OBJDUMP=llvm-objdump
    READELF=llvm-readelf
    STRIP=llvm-strip
    HOSTCC=clang
    HOSTCXX=clang++
    HOSTLD=ld.lld
    -j"$JOBS"
  )

  if command -v rustc >/dev/null 2>&1; then
    MAKE_ARGS+=(RUSTC="$(command -v rustc)")
  fi
  if [[ -n "${BINDGEN:-}" ]]; then
    MAKE_ARGS+=(BINDGEN="$BINDGEN")
  elif command -v bindgen >/dev/null 2>&1; then
    MAKE_ARGS+=(BINDGEN="$(command -v bindgen)")
  fi
}

setup_build_env
mkdir -p "$KERNEL_OUT"

make "${MAKE_ARGS[@]}" gki_defconfig

frags=(
  "$ROOT_DIR/arch/arm64/configs/j716f_linux.fragment"
  "$ROOT_DIR/arch/arm64/configs/sm8250_618.fragment"
)
if [[ "$BUILD_MODE" == "fast" ]]; then
  frags+=("$ROOT_DIR/arch/arm64/configs/sm8250_debug.fragment")
elif [[ "$BUILD_MODE" != "release" ]]; then
  echo "error: unsupported BUILD_MODE='$BUILD_MODE' (use fast or release)" >&2
  exit 2
fi

KCONFIG_CONFIG="$KERNEL_OUT/.config" \
  "$ROOT_DIR/scripts/kconfig/merge_config.sh" -m -O "$KERNEL_OUT" \
  "$KERNEL_OUT/.config" "${frags[@]}"
make "${MAKE_ARGS[@]}" olddefconfig

make "${MAKE_ARGS[@]}" Image qcom/sm8250-lenovo-j716f.dtb

echo "Image: $KERNEL_OUT/arch/arm64/boot/Image"
echo "DTB:   $KERNEL_OUT/arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dtb"
echo "release: $(cat "$KERNEL_OUT/include/config/kernel.release")"
