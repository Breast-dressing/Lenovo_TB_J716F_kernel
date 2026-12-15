#!/bin/bash
set -euo pipefail
if [ ! -d sound/soc/codecs/dbmdx ]; then
  base=f6bb9c6f41dcc2a81f08a6f6e954472aad5cb236
  git init -q "$RUNNER_TEMP/dsp"
  git -C "$RUNNER_TEMP/dsp" fetch -q --depth=1 --filter=blob:none https://github.com/adazem009/kernel_lenovo_tbj606.git "$base"
  paths=(sound/soc/codecs/dbmdx include/linux/dbmdx.h include/dt-bindings/sound/dbmdx-va-regmap.h include/sound/dbmdx-export.h)
  git -C "$RUNNER_TEMP/dsp" archive "$base" "${paths[@]}" | tar -x
  git add -f "${paths[@]}"
  test "$(git write-tree --prefix=sound/soc/codecs/dbmdx/)" = a29a5867d9fcc1b1bd6a5db22c5653a598a6a858
  git config user.name 'github-actions[bot]'
  git config user.email '41898282+github-actions[bot]@users.noreply.github.com'
  git commit -qm 'ASoC: import DSPG DBMDX 4.047.2.20200503d and headers' -m "Source: https://github.com/adazem009/kernel_lenovo_tbj606/commit/$base"
  python3 - <<'PY'
from pathlib import Path
def replace(file,a,b):
    p=Path(file); s=p.read_text(); assert s.count(a)==1, file
    p.write_text(s.replace(a,b))
d='sound/soc/codecs/'
replace(d+'Kconfig','menu "CODEC drivers"','menu "CODEC drivers"\n\nsource "sound/soc/codecs/dbmdx/Kconfig"')
replace(d+'Makefile','# SYNA','obj-$(CONFIG_SND_SOC_DBMDX) += dbmdx/\n\n# SYNA')
p=d+'es7210_adc.c'
guard='#if IS_REACHABLE(CONFIG_SND_SOC_AS33970)\n'
decl='extern int as33970_probe_status(void);'
replace(p,decl,guard+decl+'\n#endif')
s=Path(p).read_text(); a=s.index('\tif (as33970_probe_status()'); b=s.index('\n\t}',a)+3
replace(p,s[a:b],guard+s[a:b]+'\n#endif')
opts=['','_AEC_REF_32_TO_16_BIT','_I2S_BUFFERING_SUPPORTED','_MELON_SRATE_48KHZ','_VA_I2S_MASTER','_I2S_CAPTURE_DEVICE','_OKG_WWE_SUPPORT','_OKG_2_CH_AEC_ONLY']
replace('arch/arm64/configs/vendor/j716f_defconfig','CONFIG_SND_SOC_AS33970=y','# CONFIG_SND_SOC_AS33970 is not set\n'+'\n'.join('CONFIG_SND_SOC_DBMDX'+x+'=y' for x in opts))
PY
  git diff --check
  git commit -am 'ASoC: wire DBMDX into J716F and avoid waiting for absent AS33970 on ES7210 probe'
  git push origin HEAD:refs/heads/fix/j716f-audio
fi
