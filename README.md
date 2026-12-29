# zx27913x-PonWrt

面向 ZTE **ZX279131** 光猫的第三方 OpenWrt 固件仓库（SKD848 / SKD849 适配）。

> **上游项目声明**
> 本项目基于 **immortalwrt-wen / PonWrt**（[czghzh/immortalwrt-wen](https://github.com/czghzh/immortalwrt-wen)，Linux 6.18.66 内核）。
> 本仓库是在 immortalwrt-wen 基础上维护的第三方分支，**不是** OpenWrt/ImmortalWrt 官方仓库，也不以官方名义发布。
> 本分支的增量：在 **ZTE/Skyworth SKD848 (ZX279131)** 和 **SKD849 (ZX279131)** 上完整移植并实机验证 ZWRT 的 PON 驱动、PON LuCI 插件、GN28L95 光校准启动与 PON/LOS/NET LED 同步服务，修复 Wi-Fi flowtable 卸载与硬件状态插件的光模块读数；SKD849 新增并行 NAND（Denali）驱动支持及 MT7916 Wi-Fi 6E 固件/校准适配，并已实机验证启动、UBI 挂载、双频 Wi-Fi 与无光纤 PON/LOS LED 状态。
>
> 其它 ZX279131 机型（F7610U / F4610U / F7610M0 等）的适配情况请参考上游 [immortalwrt-wen](https://github.com/czghzh/immortalwrt-wen)。

## 设备支持情况

本仓库只列出在本仓库实际编译并实机验证过的机型；其它机型请参考上游 immortalwrt-wen。

| SoC 平台 | 本仓库已验证机型 | Profile | 状态 | 说明 |
| :--- | :--- | :--- | :--- | :--- |
| ZX279131 | ZTE/Skyworth **SKD848** | `zte_skd848` | 实机验证（PON O5 + Wi-Fi） | 512 MiB DDR3、256 MiB SPI-NAND、4×GbE、**MT7915 Wi-Fi 6**（`MT7915_EEPROM.bin`）、USB 3.0+2.0、GN28L95 BOSA。详见 [docs/SKD848.md](docs/SKD848.md) |
| ZX279131 | ZTE/Skyworth **SKD849** | `zte_skd849` | 实机验证（启动/UBI/Wi-Fi/LED，待接光纤测 O5） | 512 MiB DDR3、256 MiB 并行 NAND（Toshiba TC58NVG1S3H，Denali 4-bit/512 B）、4×GbE、**MT7916 Wi-Fi 6E**（`14c3:7906` + `14c3:790a`，`MT7916_EEPROM.bin`）、USB 3.0+2.0、GN28L95 BOSA。详见 [docs/SKD849.md](docs/SKD849.md) |

## 功能状态（SKD848 / SKD849）

- **PON / 光模块**：使用从 **ZWRT** 项目移植的 `zx279131-pon` 驱动（`CONFIG_ZX279131_PON=m`，sysfs `/sys/class/net/pon0/xpon/*`、debugfs `/sys/kernel/debug/zx279131-pon/status`）；SKD848 实机接入光纤后完成 O5 注册（ONU-ID 146，接收光功率 -21.55 dBm、发送光功率 4.08 dBm、激光器偏置 8.80 mA、光模块温度 25.0 ℃）；SKD849 已完成驱动加载与 BOSA 校准，待接光纤验证 O5。
- **光校准**：从 ZWRT 移植的 `zte-pon-calibrate`，启动时由 `/etc/init.d/zx279131-pon` 在加载驱动前按原厂 `wlan` (mtd7) 的 GN28L95 ASCII 表校准，读数来自原始 BOSA SFF-8472 DDM。
- **PON 插件**：从 ZWRT 移植的 `luci-app-zx279131-pon`（菜单“网络 → PON”，含链路/光功率、参数配置、诊断与备份）和 `zx279131-pon-tools`（`zx279131-pon-mgr` 后端、启动脚本、`/etc/config/pon`）。
- **PON 指示灯**：`zx279131-pon-leds` 服务按 DDM `rx_raw`（阈值 `>= 3`，约 `-35 dBm`；无光底噪为 `1`）与 ONU 状态驱动 `green:pon` / `red:los` / `green:net`（无光 LOS 闪、PON 灭；有光未注册 PON 闪；O5 PON 常亮）。
- **Wi-Fi**：
  - **SKD848**：**MT7915 Wi-Fi 6**（DBDC，`mt7915e` + `kmod-mt7915-firmware`），`wlan` (mtd7) 内为 `MT7915_EEPROM.bin`，启动早期由 `skd848-caldata` 复制为 `/lib/firmware/mediatek/mt7915_eeprom*.bin`。
  - **SKD849**：**MT7916 Wi-Fi 6E**（PCIe0 `14c3:790a` `mt7915e_hif` + PCIe1 `14c3:7906` `mt7915e`，需同时带 `kmod-mt7916-firmware`），`wlan` (mtd7) 内为 `MT7916_EEPROM.bin`（4096 B），启动早期由 `skd848-caldata` 复制为 `/lib/firmware/mediatek/mt7916_eeprom.bin`；实机双频 `phy0-ap0`（2.4G ch1 20MHz）与 `phy1-ap0`（5G ch36 160MHz）均已正常拉起。
  - `eeprom load fail, use default bin` 是无 efuse 板子回退读取 `/lib/firmware/mediatek/*_eeprom.bin` 时的常规提示，不影响正常加载。
- **硬件状态页**：`luci-app-zx279131-hw`（上游 [czghzh/luci-app-zx279131-hw](https://github.com/czghzh/luci-app-zx279131-hw)，本仓库适配了 ZWRT PON 驱动的 sysfs / `zx279131-pon-mgr status-json`），显示 CPU/内存/光参数/PON 状态/端口/PP offload。
- **NAND（SKD849）**：ZX279131 Denali 并行 NAND 控制器（`zxic,zx-denali-nand`，`patches-6.18/013-mtd-denali-add-zxic-zx279131-nand.patch`），PIO 传输、按 bootloader 的 ECC 强度与 main/spare 几何自适应（64 B spare、4-bit/512 B，`CFG_DATA_BLOCK_SIZE=0` 默认 512）、RAM BBT；物理分区布局与 SKD848 相同，UBI 拼接 202 MiB。
- **网络转发**：flowtable 软件卸载（fw4 `flow_offloading=1`，含 Wi-Fi AP 的 flowtable 回退）已启用；ZX279131 的 PP 硬件流表当前未使用（`hw_cla_active=0`）。
- **默认主题 / 应用**：Carbon 默认主题、中文界面、`luci-app-iptv`、`luci-app-passwall`（含 Xray / sing-box 等；不含 shadowsocks-rust）。

### 已知问题 / 说明

- `wan` 默认配置为 `pon0` DHCP；如上游需要 PPPoE，请在 LuCI/`/etc/config/network` 按运营商设置修改。
- 启动日志中的 `smp_cpus_done` CPU 模式 warning、`zx279131-pcie: Invalid eDMA IRQs found`、`mt7915e eeprom load fail, use default bin` 在当前硬件/内核上为已知无害项。
- SKD849 `wlan` 分区启动时有一条非致命 `jffs2: mtd->read(0x1fbb8 bytes from 0xc0448) returned ECC error`，当前只读挂载与校准文件读取正常，待后续排查。
- `zx279131-pon` 驱动的 `autopoll` 调试日志在启动阶段会输出若干行，属正常。
- ZX279131 当前 PON 驱动基于 XG-PON 通路（O5 实机验证环境为 XG-PON 10G/2.5G）；接入 GPON OLT 时可能停在 O1。

## 编译方法

推荐 Ubuntu 22.04/24.04（x86_64），至少 16 GiB 内存，建议将源码与构建目录放在大盘分区。

```bash
# 1. 安装依赖
sudo apt update
sudo apt install -y build-essential clang flex bison g++ gawk git gettext \
  libncurses-dev libssl-dev python3 python3-setuptools rsync swig unzip \
  zlib1g-dev file wget libelf-dev libdw-dev

# 2. 克隆与更新 feeds
git clone <本仓库地址> zx27913x-PonWrt
cd zx27913x-PonWrt
cp feeds.conf.default feeds.conf
./scripts/feeds update -a
./scripts/feeds install -a

# 3. 选择目标（SKD848 或 SKD849）
make menuconfig
# Target System  -> ZTE ZX279131 (Cortex-A53)
# Subtarget      -> Generic
# Target Profile -> ZTE SKD848 或 ZTE SKD849
# （可选）Target Images -> 勾选 ramdisk 以同时生成 initramfs

# 或使用命令行快速生成 .config
cat > .config <<'CFG'
CONFIG_TARGET_zx279131=y
CONFIG_TARGET_zx279131_generic=y
CONFIG_TARGET_zx279131_generic_DEVICE_zte_skd849=y   # 或 zte_skd848
CFG
make defconfig

# 4. 下载源码包并编译
make download -j$(nproc)
make -j$(nproc)
```

产物路径：`bin/targets/zx279131/generic/immortalwrt-zx279131-generic-zte_skd848-squashfs-sysupgrade.bin`（SKD849 对应 `...-zte_skd849-...`）。

### 编译注意事项

- 修改包内 `files/` 或源码后，相关包必须带 `PKG_FILE_DEPENDS`（或删除 `build_dir/target-.../` 下旧目录），否则镜像里仍是旧内容。
- 不要同时启用旧的 `kmod-zx279131-xpon`：它与本仓库的 `kmod-zx279131-pon` 共享 `zte,zx279131-pon` 节点，SKD848/SKD849 镜像默认已禁用旧包。
- SKD849 需要 `CONFIG_PACKAGE_kmod-mt7916-firmware=y`（`Device/zte_skd849` 已包含，切换 profile 后请确认 `.config` 已同步启用）。
- 修改 `.config` 后如果 `make` 正在运行，必须终止后重新启动 `make`。
- SKD848/SKD849 原厂保留分区（`u-boot`/`loader`/`others`/`parameter tags`/`wlan`/`awifi`）只读保留，不要擦写。

## 刷机与恢复

SKD848 / SKD849 使用 **kernel 槽模式**（`kernel1` @ 0x2200000，32 MiB，ZTE 131 供应商头 0x1e0 字节 + 64-bit FIT），rootfs/overlay 位于 `ubiconcat0/1a/1b` 拼接的 202 MiB UBI。SKD849 请使用 **uboot2 loader r7 及以上版本**（修复 Denali 写页 ECC 几何配置与网页上传分块 CRC32 校验）。日常升级在 LuCI 或 SSH 中使用标准 `sysupgrade`；首次从原厂切换与分区保护红线见 [docs/SKD848.md](docs/SKD848.md) 和 [docs/SKD849.md](docs/SKD849.md)。

## 文档

- [docs/SKD848.md](docs/SKD848.md)：SKD848 设备分析（硬件、分区、DTS、PON 驱动/插件/校准、LED、Wi-Fi、硬件状态插件）。
- [docs/SKD848-development-log.md](docs/SKD848-development-log.md)：开发记录与踩坑总结（重点：Wi-Fi 速率、PON 驱动/插件/校准移植、O5 注册验证）。
- [docs/SKD849.md](docs/SKD849.md)：SKD849 设备说明（硬件与原厂分区、并行 NAND / Denali 补丁、MT7916 Wi-Fi 6E、PON LED、实机验证记录）。
- [docs/README.md](docs/README.md)：文档索引。

## 致谢与许可

- 上游：[immortalwrt-wen / PonWrt](https://github.com/czghzh/immortalwrt-wen)（[czghzh](https://github.com/czghzh)）及 OpenWrt / ImmortalWrt 社区。
- PON 驱动、PON LuCI 插件、光校准与 LED 同步实现来自 **ZWRT** 项目（本仓库 ZWRT 分支：[LotusBush/zx27913x-ZxWrt](https://github.com/LotusBush/zx27913x-ZxWrt)；ZWRT 上游：[fxfall/ZWRT](https://github.com/fxfall/ZWRT)）。
- 硬件状态插件上游：[czghzh/luci-app-zx279131-hw](https://github.com/czghzh/luci-app-zx279131-hw)。
- 本项目遵循各软件包原有开源许可证（GPL-2.0-only 等）。
