# J716F clean 6.18.70 + isning/j716f-linux-port patch series

This branch is based on the clean Android 17 GKI source tree
`android17-6.18.70` (Linux 6.18.70), without the previous J716F custom
kernel patches.

## Applied upstream port

All 25 patches from
<https://github.com/isning/j716f-linux-port> are applied in series order:

- the series was generated against vanilla Linux 6.18.68;
- on the clean 6.18.70 base, 0001-0004 and 0006-0025 apply with `--fuzz=0`;
- 0005 needed only its two duplicate vendor-ID hunks merged by hand into
  `drivers/hid/hid-ids.h` (`I2C_VENDOR_ID_ELAN` and
  `I2C_VENDOR_ID_LENOVO`). The rest of 0005 is applied unchanged.

The J716F DTS from 0011 is identical to the standalone
`dts/sm8250-lenovo-j716f.dts` in the isning repository. The isning
`j716f_defconfig` and `j716f-6.18-lts.fragment` are included here as
`arch/arm64/configs/j716f_defconfig` and
`arch/arm64/configs/j716f_linux.fragment`.

## Android 17 build

`build-isning.sh` starts from `gki_defconfig` and merges, in order:

1. `arch/arm64/configs/j716f_linux.fragment` (isning J716F options);
2. `arch/arm64/configs/sm8250_618.fragment` (Android 17 SM8250 core,
   display and the existing J716F hardware options);
3. `arch/arm64/configs/sm8250_debug.fragment` in `BUILD_MODE=fast`.

It then builds the raw arm64 `Image` and the J716F DTB. The DTB is compiled
with `-@` (the patch's Makefile change), so the stock ABL can apply the
vendor DTBO overlays.

```text
OPLUS_TARGET=j716f BUILD_MODE=fast ./build-isning.sh
```

The `tools/sm8250/pack_j716f_boot.py` packer can replace the stock boot DTB
with the compiled J716F DTB (`--dtb-file`). The stock ramdisk, command line
and boot header shell are still used.

## Relationship to the isning system requirements

The isning repository states a verified runtime of Debian 13.8 (Trixie)
arm64 + KDE Plasma. Its patch series is a Linux 6.18 LTS kernel, not the
Android 17 GKI userspace stack, and its full config has SELinux disabled.
This branch therefore does not claim that the isning Debian rootfs is
included or that its config is used. This branch's intended userspace is
the existing Android 17 system image with the stock J716F vendor partition,
using the Android 17 config fragments above. The boot image itself is
assembled separately by CI with the stock boot shell.
