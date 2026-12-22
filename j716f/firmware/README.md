# J716F Adreno 650 firmware (kept for future GPU bring-up)

These files are kept for a later Adreno 650 bring-up.  The verified J716F 7.4
DTS deliberately does not ship the a650 firmware: with it the GPU/devfreq path
wedges the machine (msm_devfreq_init cannot register the cooling device and
the GPU stays pinned at the top OPP).  The default 6.18 J716F config therefore
keeps `CONFIG_EXTRA_FIRMWARE=""`, and the 7.4 DTS's zap-shader firmware-name is
`qcom/sm8250/LENOVO/J716F/a650_zap.mbn`, which is intentionally absent.

| File | Source | SHA256 |
| --- | --- | --- |
| `a650_sqe.fw` | linux-firmware `qcom/a650_sqe.fw` | `c863ceac3a823af215205d7803776bfdc68098c2c2a5d2fd05b4aa77cd336b4b` |
| `a650_gmu.bin` | J716F LOS24 vendor `/firmware/a650_gmu.bin` | `df79fa8482fcc7587bb239b9c9e2b24bce4729893b990fe3f82b30da8175b01c` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.mdt` | J716F LOS24 vendor `/firmware/` | `e80c4e572107a4d97f8cef3ba651d6c7798008d7a30cc457af09605cc90e6a72` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.b00` | J716F LOS24 vendor `/firmware/` | `ec9b9d5a67456384809624b14a00d15d36297e5f2e75728504cd872bc95e0947` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.b01` | J716F LOS24 vendor `/firmware/` | `520c1924eadda0ee9c6b56c2839dac274a5cb63a28d90d51dfc89b8001915ee8` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.b02` | J716F LOS24 vendor `/firmware/` | `a415e5452fa8f597670a6e51010e97bfabca7d20fbce8044caed64d9d5873113` |

The J716F vendor's `a650_sqe.fw` (`b4c27420...`) was replaced here with the
linux-firmware version (`c863ceac...`), which the TB371FC ACK 6.18 port found
to be the working one.  The zap shader is device-specific and is kept from the
J716F vendor.  If the GPU is enabled later, change the DTS zap-shader name to
`qcom/sm8250/LENOVO/J716F/a650_zap.mdt` and set `CONFIG_EXTRA_FIRMWARE` to the
six names above with `CONFIG_EXTRA_FIRMWARE_DIR="j716f/firmware"`.

These are proprietary Qualcomm firmware files, not covered by the kernel's
GPL license. They are included only for this personal J716F port.
