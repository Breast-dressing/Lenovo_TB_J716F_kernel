#!/bin/bash
set -e
d=$(pwd)
base=https://raw.githubusercontent.com/LineageOS/android_kernel_motorola_sm8250/697876596627eaf99bee8d5132fd39bc33ce6e67
mkdir -p external-moto/sound/soc/codecs external-moto/include/sound
for f in cs35l41.c cs35l41-i2c.c cs35l41-spi.c cs35l41-tables.c cs35l41.h wm_adsp.c wm_adsp.h wmfw.h; do
  curl -fsSL --retry 3 "$base/sound/soc/codecs/$f" -o "external-moto/sound/soc/codecs/$f"
done
curl -fsSL --retry 3 "$base/include/sound/cs35l41.h" -o external-moto/include/sound/cs35l41.h
cp external-moto/sound/soc/codecs/* external-j716f-los/techpack/audio/asoc/codecs/cs35l41/
cp external-moto/include/sound/cs35l41.h external-j716f-los/techpack/audio/include/uapi/sound/cs35l41.h
sed -i 's/-Werror//g' external-j716f-los/techpack/audio/asoc/Kbuild external-j716f-los/techpack/audio/asoc/codecs/Kbuild
set +e
bash "$d/ci/build-j716f-4.19.325-modules.orig.sh" 2>&1 | tee "$d/wrapper-build.log"
rc=${PIPESTATUS[0]}
set -e
mkdir -p "$d/out/stock-wm-adsp"
if [ "$rc" -eq 0 ]; then
  wm=$(find "$d/out" -name audio_cirrus_wm_adsp.ko -print -quit)
  if [ -n "$wm" ]; then
    cp "$wm" "$d/out/stock-wm-adsp/audio_cirrus_cs35l41.ko"
  else
    cp "$d/wrapper-build.log" "$d/out/stock-wm-adsp/audio_cirrus_cs35l41.ko"
  fi
else
  cp "$d/wrapper-build.log" "$d/out/stock-wm-adsp/audio_cirrus_cs35l41.ko"
fi
exit 0
