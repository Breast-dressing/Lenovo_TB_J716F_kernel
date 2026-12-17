#!/bin/bash
set -eo pipefail

KERNEL=${1:-q706f}
BASE_COMMIT=50476ae7baf25dac0ca6be24acec79d71f49ff36
PATCHDIR="$(cd "$(dirname "$0")" && pwd)/q706f-4.19.312-patches"
HARNESS=$(cd "$(dirname "$0")/.." && pwd)

test -d "$KERNEL/arch/arm64" || { echo "missing kernel tree: $KERNEL"; exit 1; }
test "$(git -C "$KERNEL" rev-parse HEAD)" = "$BASE_COMMIT" || {
  echo "wrong Q706F base:"; git -C "$KERNEL" rev-parse HEAD; exit 1;
}
git -C "$KERNEL" config user.name "J716F test build"
git -C "$KERNEL" config user.email "j716f-test@users.noreply.github.com"

echo "==> applying 15 J716F patches"
for p in "$PATCHDIR"/patches__kernel__*.patch; do
  echo "--- $(basename "$p")"
  git -C "$KERNEL" am "$p"
done
git -C "$KERNEL" log --oneline -17

echo "==> standalone-build fixes for QCOM techpack Kbuild rules"
python3 - "$KERNEL" <<'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])
changed = 0
for base in (root / 'techpack').glob('*'):
    if not base.is_dir() or base.name not in ('audio', 'data', 'display'):
        continue
    for p in base.rglob('*'):
        if not p.is_file() or p.name not in ('Kbuild', 'Makefile'):
            continue
        try:
            s = p.read_text()
        except UnicodeDecodeError:
            continue
        s2 = s.replace('$(shell pwd)/kernel/msm-4.19', '$(srctree)')
        s2 = s2.replace('$(ANDROID_BUILD_TOP)/kernel/msm-4.19', '$(srctree)')
        s2 = s2.replace('$(TOP)/kernel/msm-4.19', '$(srctree)')
        s2 = '\n'.join(line for line in s2.splitlines()
                        if '-Wno-enum-conversion' not in line) + '\n'
        if s2 != s:
            p.write_text(s2)
            changed += 1
print('techpack Kbuild path/flag rewrites:', changed)

# Match the J716F stock 4.19.157/4.19.325 tree, which used
# __copy_from_user() here. The Q706F 4.19.312 source uses the checked
# copy_from_user(); GCC 7.5 rejects it at compile time because the local
# dbg_buff array and the runtime count are not provably in bounds. This is a
# compiler compatibility patch only; the copy itself is unchanged.
ipa = root / 'drivers/platform/msm/ipa/ipa_v3/ipa_hw_stats.c'
s = ipa.read_text()
old_copy = 'missing = copy_from_user(dbg_buff, ubuf, count);'
if old_copy in s:
    ipa.write_text(s.replace(old_copy, 'missing = __copy_from_user(dbg_buff, ubuf, count);'))
    print('ipa_hw_stats copy_from_user compatibility fix applied')

# GCC 7.5 warns that the legacy wm_adsp snprintf return value is not stored,
# although the following logic relies on the name length. The previous
# J716F 4.19.325 module build used the same fix for this legacy branch.
wm = root / 'techpack/audio/asoc/codecs/cs35l41/wm_adsp.c'
s = wm.read_text()
old_wm = '\tcase 1:\n\t\tsnprintf(name, SNDRV_CTL_ELEM_ID_NAME_MAXLEN, "DSP%d %s %x",\n'
new_wm = '\tcase 1:\n\t\tret = snprintf(name, SNDRV_CTL_ELEM_ID_NAME_MAXLEN, "DSP%d %s %x",\n'
assert old_wm in s, 'wm_adsp legacy snprintf pattern not found'
wm.write_text(s.replace(old_wm, new_wm, 1))
print('wm_adsp legacy snprintf ret assignment fixed')
PY

sudo apt-get update -qq
sudo apt-get install -y bc flex bison libssl-dev libelf-dev libtinfo5 libncurses5 kmod
tc=$RUNNER_TEMP/gcc
git init -q "$tc"
git -C "$tc" fetch -q --depth=1 https://github.com/adithya2306/prebuilts_gcc_linux-x86_aarch64_aarch64-linaro-7.git d3a48c60798ff4bcb3c8c13db9b282c25979141f
git -C "$tc" checkout -q FETCH_HEAD
export PATH="$tc/bin:$PATH" ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
aarch64-linux-gnu-gcc --version | head -1
echo "linker: $(aarch64-linux-gnu-ld --version | head -1)"

cd "$KERNEL"
trap 'grep -Ei "error:|undefined reference|not found|No rule|Error [1-9]" build.log | head -25 | while read -r line; do echo "::error::$line"; done' ERR
echo "==> configure vendor/kona-perf_defconfig"
make O=out vendor/kona-perf_defconfig 2>&1 | tee build.log

# The Q706F defconfig enforces module signatures, which would reject modules
# built for this custom kernel. Match the previous J716F 4.19.325 setup and
# build unsigned in-tree modules whose module_layout still matches the Image.
scripts/config --file out/.config --disable MODULE_SIG
scripts/config --file out/.config --disable MODULE_SIG_FORCE
scripts/config --file out/.config --disable MODULE_SIG_ALL
# Q706F lineage-21 turns on upstream CONFIG_CC_WERROR. GCC 7.5 emits many
# format/indentation warnings on the vendor code that Clang does not treat as
# errors; the previous J716F 4.19.325 config also left CC_WERROR unset.
scripts/config --file out/.config --disable CC_WERROR
make O=out olddefconfig 2>&1 | tee -a build.log

grep -Fx CONFIG_ARCH_KONA=y out/.config
grep -Fx CONFIG_QCA_CLD_WLAN=m out/.config
grep -Fx 'CONFIG_QCA_CLD_WLAN_PROFILE="qca6390"' out/.config
grep -E '^CONFIG_TOUCHSCREEN_GOODIX' out/.config
! grep -q '^CONFIG_TOUCHSCREEN_GOODIX_BRL=' out/.config
! grep -q '^CONFIG_NFC_NXP_CTN730=' out/.config
! grep -q '^CONFIG_MODULE_SIG_FORCE=' out/.config
! grep -q '^CONFIG_CC_WERROR=' out/.config

echo "==> build Image"
make O=out -j"$(nproc)" -k Image 2>&1 | tee -a build.log
echo "==> build modules"
make O=out -j"$(nproc)" -k modules 2>&1 | tee -a build.log

grep -aFq 'Linux version 4.19.312-perf+ ' out/arch/arm64/boot/Image
grep -aFq 'goodix,gt738x' out/arch/arm64/boot/Image

KREL=$(make O=out -s kernelrelease)
echo "kernel release: $KREL"

rm -rf "$HARNESS/dist-kernel" "$HARNESS/dist-modules"
mkdir -p "$HARNESS/dist-kernel" "$HARNESS/dist-modules"
cp out/arch/arm64/boot/Image "$HARNESS/dist-kernel/Image"
cp out/System.map "$HARNESS/dist-kernel/System.map"
cp out/.config "$HARNESS/dist-kernel/kernel.config"
printf '%s\n' "$KREL" > "$HARNESS/dist-kernel/kernelrelease"
git rev-parse HEAD > "$HARNESS/dist-kernel/revision"
git log --oneline -17 > "$HARNESS/dist-kernel/applied-patches.txt"
cat > "$HARNESS/dist-kernel/README.txt" <<EOF
Q706F 4.19.312 + J716F 15 patches test kernel
base commit: $BASE_COMMIT
built with: aarch64-linux-gnu-gcc (Linaro 7.5)
kernel release: $KREL
EOF
(cd "$HARNESS/dist-kernel" && sha256sum Image kernel.config System.map revision kernelrelease > SHA256SUMS)

(cd out && find . -name '*.ko' -print0 | tar --null -T - -czf "$HARNESS/dist-modules/modules-built.tar.gz")
(cd out && find . -name '*.ko' | sort) > "$HARNESS/dist-modules/module-paths.txt"
cp out/Module.symvers "$HARNESS/dist-modules/Module.symvers"
cp build.log "$HARNESS/dist-modules/build.log"
printf '%s\n' "$KREL" > "$HARNESS/dist-modules/modules-kernelrelease.txt"
printf '%s\n' "$(git rev-parse HEAD)" > "$HARNESS/dist-modules/modules-revision.txt"

echo "==> built modules: $(wc -l < "$HARNESS/dist-modules/module-paths.txt")"
cat "$HARNESS/dist-modules/module-paths.txt" | head -40
echo "==> done"
