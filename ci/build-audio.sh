#!/bin/bash
set -eo pipefail
sudo apt-get update -qq
sudo apt-get install -y bc flex bison libssl-dev libelf-dev libtinfo5 libncurses5
tc=$RUNNER_TEMP/gcc
git init -q "$tc"
git -C "$tc" fetch -q --depth=1 https://github.com/LineageOS/android_prebuilts_gcc_linux-x86_aarch64_aarch64-linux-android-4.9.git 5e030eafe024784a73cdf47e6936ac0dbfc763dc
git -C "$tc" checkout -q FETCH_HEAD
export PATH="$tc/bin:$PATH" ARCH=arm64 CROSS_COMPILE=aarch64-linux-android-
trap 'grep -Ei "error:|undefined reference|not found|No rule|Error [1-9]" build.log | head -25 | while read -r line; do echo "::error::$line"; done' ERR
make O=out vendor/j716f_defconfig 2>&1 | tee build.log
test "$(grep -c '^CONFIG_SND_SOC_DBMDX.*=y' out/.config)" = 8
grep -Fx CONFIG_SND_SOC_ES7210=y out/.config
if grep -q '^CONFIG_SND_SOC_AS33970=' out/.config; then exit 1; fi
make O=out -j$(nproc) -k Image 2>&1 | tee -a build.log
mkdir dist
cp out/arch/arm64/boot/Image out/System.map dist/
cp out/.config dist/kernel.config
git rev-parse HEAD > dist/revision
grep -aFq '4.047.2.20200503d' dist/Image
grep -F es7210_i2c_probe dist/System.map
grep -F dbmdx_common_probe dist/System.map
(cd dist && sha256sum Image kernel.config System.map revision | tee SHA256SUMS)
