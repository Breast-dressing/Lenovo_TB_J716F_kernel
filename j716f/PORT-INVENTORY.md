# J716F 6.18.68 厂商修改清单（Step 1）

## 基线
- 纯 Google 4.19.325：`deprecated/android-4.19-stable`，`a8bf86a0e0fa`（Makefile 4.19.325，0 个 J716F 文件）。
- J716F 厂商分支：`fix/j716f-4.19.325-logs`，`750364b4635e`。
- diff：**7419 个文件**，+2,238,259 / -206,124。

## 差异构成
- Documentation：3247（其中 Documentation/devicetree 3221，主要是 DT binding）
- drivers：2214
- techpack：727（camera 392、display 278、video 52 等）
- include：575
- arch：159（arch/arm64 86、arch/arm 62）
- fs：103；net：88；kernel：87；sound：66；mm：51；scripts：19
- 其余：crypto/init/security/tools/lib/block/certs 等

## J716F 专用文件（相对整个 QCOM vendor 基座很小）
- `arch/arm64/boot/dts/vendor/qcom/kona-j716f-v1.dts`
- `arch/arm64/boot/dts/vendor/qcom/kona-j716f-v2.1.dts`
- `arch/arm64/boot/dts/vendor/qcom/kona-j716f-v2.dts`
- `arch/arm64/configs/vendor/j716f_defconfig`
- `drivers/input/touchscreen/goodix/*`（goodix 触摸，14 个文件）
- `drivers/of/irq.c`
- `drivers/gpu/drm/Makefile`
- `.github/workflows/j716f-*`（4 个 CI）
- J716F logs 分支在基座之上还有 5 个文件（ci/build-audio.sh、ctn730.c、of/irq.c、smcinvoke.c、logs workflow）

## 关键结论
- 4.19.325 厂商源码不是“只比 Google 多几个 J716F 修改”，而是整套 QCOM vendor 内核（7419 文件）。
- 6.18.68 ACK 是 mainline 内核，不能直接套 4.19 QCOM vendor 驱动。
- 6.15/7.4 主线 J716F 移植能作为硬件参考，但按你的要求只做参考，不作为基础。
- 要让 6.18.68 能开机，必须明确“全部厂商修改”的范围。

## 两个范围选项
A. J716F 板级 + J716F 专用驱动修改移植到干净 ACK 6.18.68；QCOM 子系统用 6.18 mainline 驱动（6.15/7.4 只作参考）；重建 6.18.68 Android 启动链。这是能落地的开机路线。
B. 把 4.19.325 的整套 QCOM vendor 内核（7419 文件）移植到 6.18.68；4.19 vendor 驱动不能直接编译进 6.18.68 mainline，需要 QCOM 6.18 vendor 源码；没有它，B 不可行。

## 当前状态
- 干净 ACK 6.18.68 分支：`j716f-6.18.68-ack`，`b65239911`，无 J716F 文件。
- 基线构建：Actions run 51116060580，进行中（gki_defconfig Image+modules）。
- 旧的 `j716f-6.18.68` 分支（r1-r3，85 文件）已丢弃。
