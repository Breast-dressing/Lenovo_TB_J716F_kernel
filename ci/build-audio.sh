#!/bin/bash
set -eo pipefail
sudo apt-get update -qq
sudo apt-get install -y bc flex bison libssl-dev libelf-dev libtinfo5 libncurses5
tc=$RUNNER_TEMP/gcc
git init -q "$tc"
git -C "$tc" fetch -q --depth=1 https://github.com/adithya2306/prebuilts_gcc_linux-x86_aarch64_aarch64-linaro-7.git d3a48c60798ff4bcb3c8c13db9b282c25979141f
git -C "$tc" checkout -q FETCH_HEAD
export PATH="$tc/bin:$PATH" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
aarch64-linux-gnu-gcc --version | head -1
echo "linker: $(aarch64-linux-gnu-ld --version | head -1)"
trap 'grep -Ei "error:|undefined reference|not found|No rule|Error [1-9]" build.log | head -25 | while read -r line; do echo "::error::$line"; done' ERR
make O=out vendor/j716f_defconfig 2>&1 | tee build.log
test "$(grep -c '^CONFIG_SND_SOC_DBMDX.*=y' out/.config)" = 8
grep -Fx CONFIG_SND_SOC_ES7210=y out/.config
if grep -q '^CONFIG_SND_SOC_AS33970=' out/.config; then exit 1; fi
make O=out -j$(nproc) -k Image 2>&1 | tee -a build.log
mkdir dist
cp out/arch/arm64/boot/Image out/System.map dist/
cp out/.config dist/kernel.config
cp out/Module.symvers dist/Module.symvers
make O=out -s kernelrelease > dist/kernelrelease
git rev-parse HEAD > dist/revision
grep -aFq '4.047.2.20200503d' dist/Image
grep -F es7210_i2c_probe dist/System.map
grep -F dbmdx_common_probe dist/System.map
(cd dist && sha256sum Image kernel.config System.map Module.symvers kernelrelease revision | tee SHA256SUMS)
