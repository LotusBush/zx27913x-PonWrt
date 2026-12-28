# SKD848 (ZX279131) 开发记录与踩坑总结

记录在 immortalwrt-wen / PonWrt（Linux 6.18.66）基础上完成 SKD848 适配并移植 ZWRT PON 栈的过程与证据。日期均为北京时间。

## 1. 项目基线与来源

- 上游：`czghzh/immortalwrt-wen`（PonWrt，Linux 6.18.66）；上游 has feeds：packages/luci/routing/telephony/video + `czghzh/openwrt-pon-drivers`、`czghzh/openwrt-pon-userspace`。
- 本仓库在该基线上新增/完善 **SKD848**：
  - 机型接入：DTS（`target/linux/zx279131/dts/zx279131.dtsi` + `zx279131-skd848.dts`）、镜像（`image/generic.mk` + `image/skd848/*`）、board.d/脚本、feeds 与 Wi-Fi/PCIe 驱动基线。
  - PON 栈：驱动、插件、校准、LED 从 **ZWRT** 移植。
  - 硬件状态插件：来自 https://github.com/czghzh/luci-app-zx279131-hw ，适配到 ZWRT PON 驱动接口。
- 既有提交（基线）：`1419511` 添加 SKD848（DTS/board.d/image，kernel-slot + concat UBI）、`8f884ca` feeds/wlan 校准/三段 UBI/PCIe WiFi、`f1e2252` GN28L95 paged BOSA、`5b403cb` mt76 caldata hotplug、`b50d9d9` Carbon 主题、`7c32e31` iptv/passwall、`1ff0ab2` zh-cn/hw 插件、`be77243` ucode 修复 + mt7915 EEPROM、`3198bf5` mt7915e probe 失败 panic 修复。

## 2. Wi-Fi 与转发性能

- 早先在 ZWRT 7.3 分支上，同一台 SKD848 手机 Wi-Fi 测速只有下行 102 / 上行 363 Mbps，CPU 吃满；回到 PonWrt 6.18 同机同测速为下行 582 / 上行 597 Mbps。
- 对比源码找到实际差异（非硬件上限）：
  - PonWrt 已有 `patches-6.18/010-net-dev-fill-forward-path-wifi-fallback.patch`（无 WED 的 Wi-Fi AP `ndo_fill_forward_path` 失败时回退 `DEV_PATH_ETHERNET`）和 `009-netfilter-flowtable-indr-fallback.patch`，使 nft flowtable 能卸载经过 Wi-Fi 的流；ZWRT 7.3 当时没有。
  - PonWrt 的 `zx279131_eth.c` RX 用 `napi_gro_receive()`（GRO）；ZWRT 7.3 当时用 `netif_receive_skb()`。
  - ZWRT 7.3 的 PON 驱动 RX 用逐包 `netif_rx()`；PonWrt 的 xpon 驱动走 napi_gro_receive。
- 结论：Wi-Fi 速度差距来自软件路径（flowtable 回退 + GRO），不是“ZX279131 性能就这样”。上述三处随后也补回了 ZWRT 7.3 分支。PonWrt 保持已有实现。
- 注意：ZX279131 的 PP 硬件 flow offload（hw_cla_active / flows）在两家固件上都没有实际流表（PonWrt 的 `zx279131_pp_offload.c` 虽实现了 TC_SETUP_FT/indr，但天线流量走软件 flowtable）。UI 里 Wi-Fi IDM 的一项为 133 NPU 版界面遗留，131 上不可用。

## 3. PON 栈移植（2026-12-28）

用户明确目标：“把 ZWRT 的 PON 驱动插件移到 PonWrt，实际需要的是 ZWRT 的 PON 插件和校准启动”。PonWrt 的旧 `kmod-zx279131-xpon`（airoha 兼容 xpon 驱动）+ `luci-app-pon` 无法提供 ZWRT 插件所需 sysfs/流程，故整栈移植：

### 3.1 内核驱动

- 将 ZWRT `zx279131-pon.c`（含 PON RX `napi_gro_receive` 修改）与 `zx279131_pon.h` 放入 `target/linux/zx279131/files-6.18/drivers/net/ethernet/zte/`；`Kconfig` 增加 `ZX279131_PON`、`Makefile` 增加 `obj-$(CONFIG_ZX279131_PON) += zx279131-pon.o`、`generic/config-6.18` 设 `=m`；`package/kernel/linux/modules/zx279131.mk` 定义 `kmod-zx279131-pon`。
- 在 PonWrt `zx279131_eth.c` 末尾追加 ZWRT 接口兼容 shim：
  - `zx279131_eth_register_pon_rx()` 包装 PonWrt 的 `zx279131_pon_pp_ops` 并调用 `zx279131_eth_pon_register()`；
  - `zx279131_eth_pon_tx_gem()` 映射到 `zx279131_eth_pon_xmit_data()`，`zx279131_eth_pon_tx_omci()` 映射到 `zx279131_eth_pon_xmit_omci()`。
- 坑 1：PonWrt eth PON RX 回调的 `src_port` 取值可能等于 15，而 ZWRT PON RX 回调用 `qidx==15` 表示 OMCI；shim 中 `rx_data` 必须固定传 qidx=8。修正提交 `5c69832`。
- 坑 2：DTS 的 `pon` 节点 `reg/reg-names` 在 PonWrt 原为 `sys_ctrl/top_crm/pin_mux/ncs_pll/pon_serdes/pon_base/efuse`，ZWRT 驱动按名字找 `pon/serdes/topcrm/sysctrl/pinmux/ncspll/efuse`，改为 ZWRT 的顺序/名称。
- 坑 3：PonWrt 是单个 96 线 GPIO 控制器（基址 0x10d10000，`offset>>4 * 0x40`），ZWRT 是多 bank 控制器；ZWRT 的 `tx-power-gpios = <&gpio3 0>`（0x10d100c0 bit0）对应 PonWrt `<&gpio0 48>`。
- 坑 4：PonWrt 的 `i2c-zx279131` 为轮询实现，无需 ZWRT 的 `zte,poll-mode` 属性。
- 坑 5：旧 `kmod-zx279131-xpon` 与 `luci-app-pon` 必须从 SKD848 默认包及 `.config` 移除；两者绑定同一个 `zte,zx279131-pon` DTS 节点。

### 3.2 用户态包

- `package/zx279131/zx279131-pon-tools`（`pon-mgr`、`/etc/init.d/zx279131-pon`、`/etc/config/pon`、uci-defaults、BOB 文件）与 `package/zx279131/luci-app-zx279131-pon`（含 zh_Hans）直接复制自 ZWRT。
- `package/zte/zte-pon-calibrate`：把 ZWRT 的 `pon_calibrate.c`、`zte_core_common.c`、`zte_core.h`、`uci_cfg.c`、`ponctl.c`、`zte_pond.h`、`main.c`、`zte_pon.h` 收入本地 `src/`，Makefile 本地化编译（去掉对 ZWRT 其它 package 路径的依赖），DEPENDS 改为 `@TARGET_zx279131 +kmod-i2c-core`。
- LED：复制 `target/linux/zx279131/base-files/{usr/sbin/zx279131-pon-leds,etc/init.d/zx279131-pon-leds}`；在 `97-zx279131-pon-enable` 顺带 enable pon-leds。
- DTS LED：原 `led_fault(led-fault)` → `led_los(led-los, function "los")`、`led_wan(led-wan)` → `led_net(led-net, function "net")`，去掉 `linux,default-trigger = "pon0-*"`，加 `default-state = "off"`；`aliases.led-failsafe` 同步改 `&led_los`（否则 dtc 报 `path_references` 错误）；`01_leds` 删掉旧 `wan` netdev LED 行。
- 菜单名：用户要求把“PON 光口接入”改成“PON”，改 `menu.d` 的 `PON Access` → `PON` 并同步 `zh_Hans` msgstr（commit `b20f26d`），ZWRT 仓库同改。

### 3.3 硬件状态插件适配

- 现象：PON 插件识别正常，但 `luci-app-zx279131-hw` 显示“接收光功率/温度 无法读取、PON0 未激活”。
- 原因：hw 插件的 ucode 仍读旧驱动 debugfs `/sys/kernel/debug/zx279131-xpon/status`；新 PON 驱动的数据在 `/sys/class/net/pon0/xpon/*`（含 `bosa_ddm`）与 `zx279131-pon-mgr status-json`。
- 处理：用 ZWRT 已适配好的 `zx279131-hw.uc`、`status.js`（5s 轮询）、`Makefile`（`PKG_FILE_DEPENDS`）覆盖 `package/custom/luci-app-zx279131-hw`（commit `1b8261f`）。
- 坑：PonWrt 仓库同时存在 `package/luci-app-zx279131-hw`（r2）和 `package/custom/luci-app-zx279131-hw`（r1），镜像 manifest 显示实际安装的是 `custom` r1，必须改正确的副本。

## 4. 实机验证（2026-12-28）

- 刷入含 PON 栈的 PonWrt 镜像后：
  - `/sys/class/net/pon0/xpon/` 属性齐全；`/var/run/zte-pon-calib.state` → `applied/GN28L95/mtd7/571B`；
  - `/etc/rc.d/S19zx279131-pon`、`S50zx279131-pon-leds` 存在；无光时 `red:los` 250ms 闪、`green:pon/net` 灭；
  - `ubus call luci.zx279131-hw status` 返回 `optical.available=true`、`temp_c=28.9`、`voltage_v=3.318`、`tx_dbm=-7.64`（修复后）。
- 接入宽带光纤后：PON 面板显示 **O5**、XG-PON (10G/2.5G)、业务通道就绪、光信号正常、激光发射开；ONU-ID 146、测距均衡延迟 405826、LOID 认证 721452086；光模块遥测 RX -21.55 dBm、TX 4.08 dBm、偏置 8.80 mA、温度 25.0 ℃（用户确认“全线贯通，接入宽带光纤 O5 注册通过”）。

## 5. 构建/发布约定

- 构建机：`ubuntu-make`（10.16.1.10），`/home/work` 大分区；`make -j50`。
- 发布目录：`/home/work/firmware/zx27913x/skd848/sysupgrade/<北京时间>/`（本仓库沿用 `immortalwrt-zx279131-generic-zte_skd848-squashfs-sysupgrade.bin` + `sha256.txt`，HTTP 8090），并同步调试机 `D:\tftp32\ponwrt-skd848-sysupgrade.bin`。
- 修改包内文件后需触发重编（`PKG_FILE_DEPENDS` 或清理 build_dir）；新增/修改 DTS 后可用 `dtc -I dtb -O dts` 反查最终 DTB 属性。

## 6. 经验清单

- 先实机比对、再改代码：同机同测速对比（PonWrt 582/597 vs ZWRT 102/363）直接暴露了 flowtable/GRO 差异。
- 跨树移植驱动要先对齐 ABI：sysfs 属性名、DTS reg-names、GPIO 编号体系、`ops` 回调语义（qidx/src_port）、以及旧驱动/新驱动的互斥。
- 同名包要确认镜像实际装的是哪一份（看 manifest 版本 release）。
- 改 DTS label 时所有引用（aliases/board.d）必须同步；`dtc` 报错会中断镜像构建。
- 插件读数依赖的接口要从驱动源码/实机 sysfs 确认，不能只改前端。
