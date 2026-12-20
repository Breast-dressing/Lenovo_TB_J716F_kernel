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

## 启动链路（r2 修复）

首版 boot.img 刷入后直接回到 fastboot，没有内核日志。对照 4.19 可启动镜像和已在
J716F 实机验证的主线项目（`windows0041/J716F-ubuntu` 的 7.4 移植、
`doubleloves/j716f-steamos` 的 6.13 移植），问题出在 boot 打包和 DTBO 两条启动链上：

1. **boot header v2 的 `dtb_size` 没有更新**。原厂 shell 的 header 中
   `dtb_size`（offset 1648）= 1597734，是 4 个原厂 kona DTB 的总和；首版镜像却
   只放了 176193 字节的主线 DTB。ABL 按旧大小读取 DTB 段，校验失败后直接回
   fastboot。`j716f/repack_boot_618.py` 现在会更新 `dtb_size`、按新布局放置 DTB，
   并重算 boot header SHA1 id（offset 576）；`dtb_addr`（0x1f00000）、原厂 cmdline
   和 Android ramdisk 保持原样。
2. **原厂 Android DTBO 不能叠加到主线 DTB 上**。原厂 `dtbo_a/dtbo_b` 的 11 个
   fragment 是为原厂 kona 设备树写的；J716F 主线项目明确说明只刷 boot 会回
   fastboot，必须同时刷与主线 DTB 配套的 no-op DTBO。`j716f/make_noop_dtbo.py`
   从原厂 dtbo 生成 no-op DTBO，保留所有 board-id 选择元数据和条目结构，但每个
   fragment 都不修改主线 DTB（已逐个用 `fdtoverlay` 验证输出 byte-identical）。
3. **配置层**：之前的 `gki_defconfig` 覆盖把 `CONFIG_SPMI_MSM_PMIC_ARB` 关掉了
   （PMIC SPMI 总线，触摸、regulator、显示供电等依赖），还带入了 KASAN/CFI/KFENCE/
   INIT_ON_ALLOC 等调试项；已验证的 J716F 6.13/7.4/7.3.1 配置均不含这些检查。
   r2 配置恢复 SPMI PMIC arbiter、关闭 KASAN/KFENCE/CFI/INIT_ON_ALLOC，
   `CONFIG_CMDLINE=""`（使用 bootloader cmdline）。**不要**再把 `gki_defconfig`
   覆盖到 `j716f_defconfig` 上。

刷机（boot 与 dtbo 必须一起刷，A/B 双槽一致）：

```sh
fastboot flash boot_a boot-J716F-6.18-r2.img
fastboot flash boot_b boot-J716F-6.18-r2.img
fastboot flash dtbo_a dtbo-J716F-6.18-mainline-noop.img
fastboot flash dtbo_b dtbo-J716F-6.18-mainline-noop.img
fastboot set_active a
fastboot reboot
```

如果 fastboot 只暴露 `boot`/`dtbo`，使用对应的非 A/B 名字。注意：

- 主线 6.18 与原厂 Android DTBO 不能混用；刷主线前先备份当前的 `dtbo_a/b`。
- 切回 Android 或 4.19 内核前，先把 `dtbo_a/b` 恢复成原备份，否则 4.19 内核
  会缺少 J716F 板级设备树。
- 若仍回到 fastboot，先确认 `fastboot set_active a`（J716F 的 A/B 重试计数耗尽时
  会直接进 fastboot），并确认两个槽的 dtbo 都已写入。


## 6.18 回移内容

设备树/配置：

- `arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dts`：面板 EDO EB50QBC73.A
  (Raydium RM69380, dual DSI)、GT738x 触摸、PMIC/regulator、音频、USB、存储等。
- `arch/arm64/boot/dts/qcom/Makefile`：加入 J716F DTB。
- `arch/arm64/boot/dts/qcom/sm8250.dtsi`：interconnect tag 更新。
- 绑定：`Documentation/devicetree/bindings/display/panel/raydium,rm69380.yaml`。
- `arch/arm64/configs/j716f_defconfig`：以 J716F 7.3.1 硬件配置为基线，补入 Android 17
  所需的 binder/binderfs/SELinux/dm-verity 等选项，同时恢复 SPMI PMIC arbiter 并关闭
  GKI 带来的调试项。不要再用 `gki_defconfig` 覆盖它。
- `j716f/repack_boot_618.py`：原厂 boot 壳 + 6.18 Image + 6.18 DTB 打包脚本
  （更新 `dtb_size` 与 boot header SHA1 id）。
- `j716f/make_noop_dtbo.py`：为原厂 `dtbo_a/b` 生成与主线 DTB 兼容的 no-op DTBO。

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
cp arch/arm64/configs/j716f_defconfig "$O/.config"
make O="$O" ARCH=arm64 LLVM=1 olddefconfig
make O="$O" ARCH=arm64 LLVM=1 -j4 Image dtbs

python3 j716f/make_noop_dtbo.py \
  --stock-dtbo /path/to/dtbo-stock.img \
  --mainline-dtb "$O/arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dtb" \
  --output dtbo-J716F-6.18-mainline-noop.img

python3 j716f/repack_boot_618.py \
  "$O/arch/arm64/boot/Image" \
  "$O/arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dtb" \
  /path/to/stock_boot.img boot-J716F-6.18-r2.img
```

`j716f_defconfig` 是完整配置，直接作为 `.config` 使用；不要在其上再合并
`gki_defconfig`，否则 GKI 的显式关闭项会再次关掉 SPMI PMIC arbiter 等驱动。

### GitHub Actions（云端构建）

`.github/workflows/build-6.18.yml` 在 `ubuntu-24.04` 上用 clang/LLD 18 交叉构建
（`ARCH=arm64 LLVM=1`），推送 tag `j716f-6.18-*`（或手动 `workflow_dispatch`）触发：

```sh
git tag -a j716f-6.18-r2-build1 -m "J716F 6.18 r2 build"
git push <remote> refs/tags/j716f-6.18-r2-build1
```

workflow 上传 artifact `j716f-6.18-kernel`（`Image`、`sm8250-lenovo-j716f.dtb`、
`j716f_defconfig.used`、`BUILD-INFO.txt`），并在 tag 构建时创建预发布版本，
把同样四个文件作为 release asset。原厂 boot 壳/DTBO 属于私有固件，不在 CI 中；
下载 Image/DTB 后用上面的 `repack_boot_618.py` 在本地打包 boot.img。

## 验证状态

- 首版 boot.img（2026-12-20 08:24 本地构建）刷机后直接回 fastboot，确认是 boot 头
  `dtb_size` 未更新并缺少主线 no-op DTBO；修复见“启动链路（r2 修复）”。
- r2 通过 GitHub Actions（`ubuntu-24.04`，clang/LLD 18）构建，tag
  `j716f-6.18-r2-build1`。产物为 Actions artifact `j716f-6.18-kernel` 和同名
  Pre-release 的 `Image` / `sm8250-lenovo-j716f.dtb` / `j716f_defconfig.used` /
  `BUILD-INFO.txt`。
- r2 的 Image、boot.img 校验值在云端构建完成并本地打包后写入本文件；
  尚未在真机刷入验证。
