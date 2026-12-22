# J716F Adreno 650 firmware for the ACK 6.18 kernel

These files are embedded with `CONFIG_EXTRA_FIRMWARE` so the Adreno 650 can
load its GMU, SQE and signed zap shader without depending on the 4.19 Android
vendor firmware layout.

| File | Source | SHA256 |
| --- | --- | --- |
| `a650_sqe.fw` | linux-firmware `qcom/a650_sqe.fw` | `c863ceac3a823af215205d7803776bfdc68098c2c2a5d2fd05b4aa77cd336b4b` |
| `a650_gmu.bin` | J716F LOS24 vendor `/firmware/a650_gmu.bin` | `df79fa8482fcc7587bb239b9c9e2b24bce4729893b990fe3f82b30da8175b01c` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.mdt` | J716F LOS24 vendor `/firmware/` | `e80c4e572107a4d97f8cef3ba651d6c7798008d7a30cc457af09605cc90e6a72` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.b00` | J716F LOS24 vendor `/firmware/` | `ec9b9d5a67456384809624b14a00d15d36297e5f2e75728504cd872bc95e0947` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.b01` | J716F LOS24 vendor `/firmware/` | `520c1924eadda0ee9c6b56c2839dac274a5cb63a28d90d51dfc89b8001915ee8` |
| `qcom/sm8250/LENOVO/J716F/a650_zap.b02` | J716F LOS24 vendor `/firmware/` | `a415e5452fa8f597670a6e51010e97bfabca7d20fbce8044caed64d9d5873113` |

The J716F vendor's `a650_sqe.fw` (`b4c27420...`) is replaced with the
linux-firmware version (`c863ceac...`), which the TB371FC ACK 6.18 port found
to be the working one. The zap shader is device-specific and is kept from the
J716F vendor; the DTS `zap-shader` firmware-name points at
`qcom/sm8250/LENOVO/J716F/a650_zap.mdt`.

These are proprietary Qualcomm firmware files, not covered by the kernel's
GPL license. They are included only for this personal J716F port.
