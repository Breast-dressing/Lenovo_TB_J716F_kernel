# J716F on Google ACK 6.18

目标：在 `android17-6.18`（Google Android Common Kernel 6.18，Linux 6.18.0-rc6）
上建立 Lenovo TB-J716F（p11_pro_plus，SM8250-AC）可启动内核，配置面向
Android 17 用户态（GKI/Android 选项 + J716F 硬件），并生成 boot.img。

## 源码来源

| 内容 | 来源 |
| --- | --- |
| 基线 | `aosp-mirror/kernel_common`，分支 `android17-6.18`，提交 `1afe39edbe66c201d26f23f2e3396583238f6842` |
| 4.19 厂商部分 | 本仓库 4.19.325 `main`（`b98debf71f30`）：J716F 设备树、defconfig、背光/USB/音频补丁，见 `j716f/4.19-vendor/` |
| 6.18 硬件适配参考 | `wanfanggreat/j716f-mainline-kernel`（Linux 7.3.1 的 J716F 主线移植，75 文件约 6700 行改动） |

4.19 中的 `kona-j716f-v1/v2/v2.1.dts` 是从原厂 boot.img 追加 DTB 反编译得到的
设备树（Lenovo 未发布），用作硬件描述参考；6.18 使用主线绑定重写的
`arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dts`，两者在寄存器地址、供电、
GPIO 和面板时序上对应同一块板子。

## 6.18 回移内容

设备树/配置：

- `arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dts`：面板 EDO EB50QBC73.A
  (Raydium RM69380, dual DSI)、GT738x 触摸、PMIC/regulator、音频、USB、存储等。
- `arch/arm64/boot/dts/qcom/Makefile`：加入 J716F DTB。
- `arch/arm64/boot/dts/qcom/sm8250.dtsi`：interconnect tag 更新。
- 绑定：`Documentation/devicetree/bindings/display/panel/raydium,rm69380.yaml`。
- `arch/arm64/configs/j716f_defconfig`：J716F 7.3.1 配置与 6.18 GKI
  `gki_defconfig` 合并，启用 binder/binderfs/SELinux/dm-verity 等 Android 17 基础项。
- `j716f/repack_boot_618.py`：原厂 boot 壳 + 6.18 Image + 6.18 DTB 打包脚本。

驱动/固件（从 7.3.1 移植回 6.18，解决 API 断裂）：

- 显示：`panel-raydium-rm69380`、DSI host/PHY 7nm、DPU catalog/encoder、
  UBWC（`lenovo,j716f` compatible）、`dispcc-sm8250`、`drm/msm` 相关修复。
- 触摸：`goodix` GT738x 支持、`i2c-qcom-geni` 的 `qcom,force-fifo`。
- 时钟/电源/互联：`clk-rpmh`、`qcom-cpufreq-hw`、`rpmh`/`rpmh-rsc`、
  `rpmhpd`、`qcom-rpmh-regulator`（PM8150A ldoc 显式资源名）、`cmd-db`、
  `spmi-pmic-arb`、`interconnect`/`bcm-voter`/`osm-l3`。
- 启动/安全：`psci`、`qcom_scm`、ARM64 Cortex-A77 errata 1542418。
- 外设：`qcom_geni_serial`、`qcom-wdt`、`hci_qca`（QCA6390 no-ibs-sleep、复位延时）、
  `i2c-hid`、USB gadget（NCM/serial console）。
- GPU：`a6xx_gpu` 的 OPP 引用 UAF 修复（`dev_pm_opp_put` 移到
  `dev_pm_opp_set_opp` 之后）。

## 暂缓/未回移

- 7.3.1 移植中的 DSPP 色彩管理（`dpu_crtc.c`、`dpu_hw_dspp.c` 的 PCC/IGC/3D GAMUT）
  暂未回移；6.18 先保证显示链路可用。
- 音频栈（CS35L41/ES7210、q6asm/q6afe/q6dsp-lpass、`sm8250.c` 机器驱动）暂未回移。
- 7.3.1 的诊断/冻结定位代码（`CONFIG_QCOM_J716F_DIAG=n`）：源文件已带入，
  默认关闭；GPU/DPU 诊断开关未启用。

## API 断裂点与 6.18 适配

| 文件 | 6.18 与 7.3.1 的差异 | 处理 |
| --- | --- | --- |
| `drivers/soc/qcom/rpmh.c`、`rpmh-rsc.c` | 7.3.1 引入 `kzalloc_obj/kzalloc_objs/kzalloc_flex`；6.18 的 `rpmh_request` 为栈上完成量 | 采用 7.3.1 移植版（引用计数、txid、rpmh_rsc_debug），分配器改为 `kzalloc`/`kcalloc`/`struct_size` |
| `drivers/regulator/qcom-rpmh-regulator.c` | 6.18 的 `resource_name` 是格式串，没有 7.3.1 的 vreg_hw_type/index | 新增 `resource_name_fixed` 与 `RPMH_VREG_EXPLICIT`，PM8150A `ldocN` 走显式资源名 |
| `drivers/i2c/busses/i2c-qcom-geni.c` | 6.18 以 `desc->no_dma_support`/`fifo_disable` 选 FIFO/GPI | 新分支读取 `qcom,force-fifo` 并强制 FIFO/PIO 路径 |
| `drivers/bluetooth/hci_qca.c` | 6.18 无 `no_ibs_sleep` 字段 | 增加字段、DT 属性读取、suspend 跳过与 200 ms 复位延时 |
| `arch/arm64`（Kconfig、cpucaps、mm/context、mmu_context、tlbflush、cpu_errata） | 6.18 无 Cortex-A77 1542418 ASID errata | 移植 errata 与 workaround；去掉 7.3.1 才有、6.18 不存在的自旋锁上下文行 |
| `drivers/gpu/drm/msm/dsi/dsi_host.c` | 6.18 无 `byte_intf_clk_div_2`/`byte_intf_clk_rate` 缓存 | 合并 J716F 的 byte interface clock 处理与字段 |
| `drivers/gpu/drm/msm/dsi/phy/dsi_phy_7nm.c` | 7.3.1 上下文含 pll_enable_lock 自旋锁 | 保留 J716F 的 PLL SYSTEM_MUXES 写入，去掉不存在于 6.18 的锁行 |
| `drivers/gpu/drm/msm/disp/dpu1/dpu_hw_catalog.h` | 6.18 的 DSPP 子块结构较小 | 合并新增枚举/字段（供 catalog 使用）；`dpu_crtc.c`/`dpu_hw_dspp.c` 色彩编程暂未回移 |
| `drivers/gpu/drm/msm/adreno/a6xx_gpu.c` | 7.3.1 移植主要是 dev_info 诊断 | 只保留 `dev_pm_opp_put()` 移到 `dev_pm_opp_set_opp()` 之后的 UAF 修复 |
| `mm/*`、`fs/exec.c`、`kernel/sched/*`、`kernel/async.c` | 7.3.1 移植的诊断埋点与 6.18 代码差异大 | 回退不完整的诊断补丁；`CONFIG_QCOM_J716F_DIAG=n`，j716f-diag.c 保留编译关闭 |

## 构建

```sh
export O=/path/to/build-618-j716f
make O="$O" ARCH=arm64 LLVM=1 gki_defconfig   # 或使用已合并的 j716f_defconfig
# 设备配置：把 j716f_defconfig 作为 defconfig 使用：
# cp arch/arm64/configs/j716f_defconfig "$O/.config"
# make O="$O" ARCH=arm64 LLVM=1 olddefconfig
make O="$O" ARCH=arm64 LLVM=1 -j4 Image dtbs
python3 j716f/repack_boot_618.py \
  "$O/arch/arm64/boot/Image" \
  "$O/arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dtb" \
  stock_boot.img boot-J716F-6.18.img
```

## 验证状态

- 构建工具链：Ubuntu clang 18.1.3 / LLD 18.1.3，`ARCH=arm64 LLVM=1`。
- J716F DTB 编译通过：`sm8250-lenovo-j716f.dtb`，176193 字节，根节点
  `qcom,msm-id = <0x164 0x20001>`（SM8250-AC v2.1）、`qcom,board-id = <0x2010008 0>`。
- Image 编译通过：`6.18.0-rc6-perf+ #1 SMP PREEMPT`，39750144 字节。
  SHA256 `28e7ff2c012747e66710641c0a074727b057afc5b8018d0702cb2826d8d6b72d`。
- 启动关键驱动均为内建（`=y`）：ARCH_QCOM、DRM_MSM、PANEL_RAYDIUM_RM69380、
  TOUCHSCREEN_GOODIX、SCSI_UFS_QCOM、USB_DWC3_QCOM、SERIAL_QCOM_GENI、
  I2C_QCOM_GENI、QCOM_RPMH/RPMHPD/CLK_RPMH、REGULATOR_QCOM_RPMH、
  INTERCONNECT_QCOM(+RPMH/BCM_VOTER)、ARM_SMMU、QCOM_SCM、QCOM_WDT 等。
- Android 17 基础项：`ANDROID_BINDER_IPC=y`、`ANDROID_BINDERFS=y`、
  `SECURITY_SELINUX=y`、`DM_VERITY=y`；`ARM64_ERRATUM_1542418=y`。
- boot.img 已生成（原厂 96 MiB boot 壳 + 6.18 Image + 6.18 DTB，stock ramdisk
  保留，4 个 stock DTB 替换为 1 个新 DTB，AVB 尾部清零）：
  `boot-J716F-6.18.img`，100663296 字节，
  SHA256 `68ed371372eae76f154c0f1b353163ad58da3f06d0477e046fa2f3ea72f3d146`。
- 交付路径：`/storage/emulated/0/Download/DSH-Go/J716F-6.18/boot-J716F-6.18.img`。
- 尚未在真机上刷入验证（kernel 级构建与 boot 打包校验已完成）。
