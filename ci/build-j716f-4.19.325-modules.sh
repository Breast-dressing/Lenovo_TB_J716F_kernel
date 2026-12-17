#!/bin/bash
set -eo pipefail

base=$(pwd)
tc=$RUNNER_TEMP/gcc

sudo apt-get update -qq
sudo apt-get install -y bc flex bison libssl-dev libelf-dev libtinfo5 libncurses5 kmod
git init -q "$tc"
git -C "$tc" fetch -q --depth=1 https://github.com/adithya2306/prebuilts_gcc_linux-x86_aarch64_aarch64-linaro-7.git d3a48c60798ff4bcb3c8c13db9b282c25979141f
git -C "$tc" checkout -q FETCH_HEAD
export PATH="$tc/bin:$PATH" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
aarch64-linux-gnu-gcc --version | head -1
echo "linker: $(aarch64-linux-gnu-ld --version | head -1)"

ext=$base/external-j716f-los
test -d "$ext/techpack/audio"
test -d "$ext/techpack/data"
test -d "$ext/drivers/staging/qcacld-3.0"
test -d "$ext/drivers/staging/qca-wifi-host-cmn"
test -d "$ext/drivers/staging/fw-api"

# Import the TB-J716F LineageOS kernel's vendor module sources into this tree.
cp -a "$ext/techpack/audio" techpack/audio
cp -a "$ext/techpack/data" techpack/data
cp -a "$ext/drivers/staging/qcacld-3.0" drivers/staging/qcacld-3.0
cp -a "$ext/drivers/staging/qca-wifi-host-cmn" drivers/staging/qca-wifi-host-cmn
cp -a "$ext/drivers/staging/fw-api" drivers/staging/fw-api

python3 - <<'PY'
from pathlib import Path

# Root Kconfig: make the techpack/data Kconfig visible (RMNET_PERF/RMNET_SHS).
k = Path('Kconfig')
s = k.read_text()
if 'source "techpack/Kconfig"' not in s:
    s = s.rstrip() + '\n\nsource "techpack/Kconfig"\n'
    k.write_text(s)

Path('techpack/Kconfig').write_text('''menu "Tech packages"\n\nsource "techpack/data/Kconfig"\n\nendmenu\n''')

# drivers/staging: qcacld Kconfig/Makefile hooks.
kc = Path('drivers/staging/Kconfig')
s = kc.read_text()
line = '\nsource "drivers/staging/qcacld-3.0/Kconfig"\n\n'
if 'source "drivers/staging/qcacld-3.0/Kconfig"' not in s:
    marker = 'endif # STAGING'
    assert marker in s
    s = s.replace(marker, line + marker, 1)
    kc.write_text(s)

mk = Path('drivers/staging/Makefile')
s = mk.read_text()
if 'qcacld-3.0/' not in s:
    if not s.endswith('\n'):
        s += '\n'
    s += 'obj-$(CONFIG_QCA_CLD_WLAN)\t+= qcacld-3.0/\n'
    mk.write_text(s)

# The Qualcomm audio Kbuilds assume an AOSP build root in standalone builds.
# Rewrite those path assumptions so an ordinary in-tree kernel build finds the
# techpack/audio headers (the top-level Makefile also adds the include paths).
changed = 0
for p in Path('techpack/audio').rglob('*'):
    if not p.is_file() or p.name not in ('Kbuild', 'Makefile'):
        continue
    try:
        s = p.read_text()
    except UnicodeDecodeError:
        continue
    s2 = s.replace('$(shell pwd)/kernel/msm-4.19', '$(srctree)')
    s2 = s2.replace('$(ANDROID_BUILD_TOP)/kernel/msm-4.19', '$(srctree)')
    s2 = s2.replace('$(TOP)/kernel/msm-4.19', '$(srctree)')
    # GCC 7.5 does not recognize this vendor Clang warning switch; it becomes
    # a hard error because the audio build also enables -Werror.
    s2 = '\n'.join(line for line in s2.splitlines()
                    if '-Wno-enum-conversion' not in line) + '\n'
    if s2 != s:
        p.write_text(s2)
        changed += 1
print('audio Kbuild path/flag rewrites:', changed)

# GCC 7.5 enables -Wmaybe-uninitialized and the vendor code treats it as an
# error.  The legacy firmware branch formatted the name but never stored the
# length that the following subname appending logic relies on.
wm = Path('techpack/audio/asoc/codecs/cs35l41/wm_adsp.c')
s = wm.read_text()
old_wm = '\tcase 1:\n\t\tsnprintf(name, SNDRV_CTL_ELEM_ID_NAME_MAXLEN, "DSP%d %s %x",\n'
new_wm = '\tcase 1:\n\t\tret = snprintf(name, SNDRV_CTL_ELEM_ID_NAME_MAXLEN, "DSP%d %s %x",\n'
assert old_wm in s, 'wm_adsp legacy snprintf pattern not found'
wm.write_text(s.replace(old_wm, new_wm, 1))
print('wm_adsp legacy ret assignment fixed')
PY

trap 'grep -Ei "error:|undefined reference|not found|No rule|Error [1-9]" build.log | head -40 | while read -r line; do echo "::error::$line"; done' ERR

make O=out vendor/j716f_defconfig 2>&1 | tee build.log
scripts/config --file out/.config --module QCA_CLD_WLAN
scripts/config --file out/.config --set-str QCA_CLD_WLAN_PROFILE qca6390
scripts/config --file out/.config --module RMNET_PERF
scripts/config --file out/.config --module RMNET_SHS
make O=out olddefconfig 2>&1 | tee -a build.log

grep -Fx CONFIG_ARCH_KONA=y out/.config
grep -Fx CONFIG_CNSS2=y out/.config
grep -Fx CONFIG_SND_SOC=y out/.config
grep -Fx CONFIG_QCA_CLD_WLAN=m out/.config
grep -Fx 'CONFIG_QCA_CLD_WLAN_PROFILE="qca6390"' out/.config
grep -Fx CONFIG_RMNET_PERF=m out/.config
grep -Fx CONFIG_RMNET_SHS=m out/.config
test "$(grep -c '^CONFIG_SND_SOC_DBMDX.*=y' out/.config)" = 8
grep -Fx CONFIG_SND_SOC_ES7210=y out/.config
! grep -q '^CONFIG_SND_SOC_AS33970=' out/.config

make O=out -j$(nproc) -k Image 2>&1 | tee -a build.log
make O=out -j$(nproc) -k modules 2>&1 | tee -a build.log

mkdir -p dist-modules
(cd out && find . -name '*.ko' -print0 | tar --null -T - -czf ../dist-modules/modules-built.tar.gz)
(cd out && find . -name '*.ko' | sort) > dist-modules/module-paths.txt
cp out/arch/arm64/boot/Image dist-modules/Image
cp out/.config dist-modules/kernel.config
cp out/System.map dist-modules/System.map
cp out/Module.symvers dist-modules/Module.symvers
cp build.log dist-modules/build.log
sha256sum dist-modules/Image dist-modules/kernel.config > dist-modules/SHA256SUMS
echo "built modules: $(wc -l < dist-modules/module-paths.txt)"
cat dist-modules/SHA256SUMS
