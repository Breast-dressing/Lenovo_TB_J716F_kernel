# SPDX-License-Identifier: GPL-2.0
#
# Device trees for Lenovo TB-J716F (Xiaoxin Pad Pro 2021, SM8250-AC / kona v2.1).
#
# The vendor devicetree sources were never published by Lenovo, so these three
# files are decompiled from the DTB blobs appended to the stock boot.img of the
# TB-J716F. They are kept here so that the kernel source tree is self contained
# and the hardware description shipped with this device is reviewable.
#
#   kona-j716f-v2.1.dts  <- appended dtb #0 (kona v2.1 SoC, the SoC in this device)
#   kona-j716f-v2.dts    <- appended dtb #1 (kona v2 SoC fallback)
#   kona-j716f-v1.dts    <- appended dtb #2 (kona v1 SoC fallback)
#
# The boot.img produced by this tree keeps the stock DTBs in place; these file
# are the source level equivalent of those blobs.

dtb-$(CONFIG_ARCH_KONA) += kona-j716f-v1.dtb
dtb-$(CONFIG_ARCH_KONA) += kona-j716f-v2.dtb
dtb-$(CONFIG_ARCH_KONA) += kona-j716f-v2.1.dtb
