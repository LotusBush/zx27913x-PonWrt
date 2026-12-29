# SKD849 原厂 stock 内核 L2/L3 硬件转发驱动全貌（反编译证据）

样本：`/home/work/tmp/skd849-stock/k0.bin`（stock Linux `4.1.25+`）+ `kallsyms_file.tsv`（49,470 符号，file offset）。
结论先行：**原厂 L2/L3 硬件转发驱动齐全，核心是 Switch BRG + fast table + IDM/Wi-Fi 交接，不是 PP CLA 五元组流表。**

## 一、模块分层与入口

| 层 | 初始化 / 入口（file offset） | 关键函数 | 职责 |
|---|---|---|---|
| Switch 总初始化 | `tm_switch_init` @ `0x373c1c` | `switch_spa_init`@`0x376ddc`, `switch_idm_init`@`0x376620`, `switch_smac_init`@`0x374d04`, `switch_brg_init`@`0x378158`, `switch_sqmg_init`@`0x378480`, `switch_sipc_init`@`0x378500`, `switch_sadm_init`@`0x37881c` | 配置 SPA/IDM/SMAC/BRG/SQMG/SIPC/SADM 全硬件块 |
| Switch L2 表 | `/proc/l2` → `L2WriteProc` @ `0x377850` | `switch_add_mac`@`0x377368`, `switch_del_mac`@`0x37715c`, `switch_cls_port_mac`@`0x3772cc`, `switch_learned_mac`@`0x3777c0`, `brg_ram_set`@`0x376f94` | MAC/FDB 表项与端口分类 |
| Switch VLAN | `/proc/vlan` → `VlanWriteProc` @ `0x377ccc` | `switch_add_port_to_vlan`@`0x377bb4`, `switch_del_port_from_vlan`@`0x377c48` | VLAN 成员表 |
| Fast L2/L3 快转 | `fast_init` @ `0x3739d8`, `/proc/fast` → `fastWriteProc` @ `0x3735f4` | `alloc_table_entry`@`0x372ebc`, `fast_add_l2entry`@`0x372f84`, `fast_del_l2entry`@`0x373098`, `fast_add_l3v4entry`@`0x3731b0`, `fast_del_l3v4entry`@`0x3732cc`, `dump_fast_entry`@`0x3733e8` | 0x48 字节快转表节点的软件管理与 proc 控制面 |
| IDM ↔ Wi-Fi 交接 | 导出符号（外部 Wi-Fi 模块调用，内核内 bl=0） | `idm_T_fwd_init`@`0x37519c`, `idm_X_fwd_init`@`0x375190`, `idm_T/X_fwd_mode_set`@`0x375210`/`0x3751e0`, `Idm_Flow_CTRL_Mode_Set/Clear/Init`@`0x37563c`/`0x375160`/`0x375330`, `wifi_fwd_Tx/Rx`@`0x3762ac`/`0x376470`, `wifi_fwd_TFlush/RFlush`, `div_common_tasklet`@`0x375348`, `idm_divt/r_int_handler` | Wi-Fi ↔ IDM ↔ Switch/PP 数据交接、队列与流控 |
| PP（仅 PON 通道） | `tm_pp_init` @ `0x36f09c` | `pp_usch_init`/`pp_uopc_init`/`pp_dopc_init`（均 8B 空桩）, `pp_cla_init`@`0x372c1c`（仅 `0x4048=0x3812`, `0x404c=0x4`） | PON USCH/UOPC/DOPC/RED 队列调度与 CLA 静态模式，不做五元组流表编程 |

## 二、硬件表写入口（最关键证据）

`brg_ram_set` @ `0x376f94`（`switch_add_mac`+`0x184`、`switch_del_mac`+`0x118`、`switch_add_port_to_vlan`+`0x7c` 三处调用）完整反汇编：

```
base = [0x525000+3904]          ; Switch MMIO base
poll base + 0x1c018 bit0        ; 50 次
str  ((ram_id << 22) | addr) -> base + 0x1c014
str  data[2] -> base + 0x1c024
str  data[1] -> base + 0x1c020
str  data[0] -> base + 0x1c01c  ; 写 data[0] 触发硬件间接写
```

- 这就是原厂 **Switch FDB / VLAN 硬件表编程路径**：`0x1c000` OPC 块，命令 `(ram_id<<22)|addr` + 3-word 数据。
- 上游 `zx279131_eth.c` 的 `zx_switch_sqmg_write`（`SW_SQMG_RAM_CMD=0x1c014`, `D0/1/2=0x1c01c..24`）用的是**同一硬件 OPC 机制**，说明 Switch 表写入口径可直接对齐原厂。
- `sadm_ram_set`@`0x37851c`（`sadm_port_limit` 调用）、`sqmg_set_cfg_ram`@`0x378334`（`switch_sqmg_init` 调用）同理。

## 三、fast 表性质（避免误判）
`fast_add_l2entry` / `fast_add_l3v4entry` 申请 0x48（72 字节）节点、按 3–4 个 32-bit key word 查重后插入软件哈希链表，**不直接写硬件寄存器**；`fast_invalid_cache`@`0x372f7c` 与 `fast_flush_cache`@`0x372f80` 均为纯 `ret` 空桩。原厂 fast 控制面是 `/proc/fast`（`fastWriteProc` 按命令字符串分发 add/del l2/l3v4），硬件快转表刷写由导出接口/外部模块承接。

## 四、与原厂策略 & 上游的关系
- 全端口隔离（`SW_BRG_ISOLATE`）是原厂/上游固件层策略，不是 Switch 硬件能力上限；原厂 `switch_brg_init`@`0x378158` 对 port 0..6 不设隔离，仅写 `0x1c3dc=0x100`/`0x1c3e0=0x80`。
- 上游 `immortalwrt-wen` 的 PP+IDM（来源 F7610U/F7610M0）走 PP CLA 18-word 流表；SKD849 原厂 L2/L3 走 Switch BRG + fast + IDM，**两套卸载架构不同**，不可混拼。
- 因此要补 SKD849 的 L2/L3 硬件卸载，正确对象是原厂 `switch_brg_init`/`brg_ram_set` + `switch_add_mac`/`switch_add_port_to_vlan` + `idm_T/X_fwd_*`/`wifi_fwd_Tx/Rx`，而不是继续改 PP CLA 的 `CFG0`。

## 五、待继续逐层反编译
1. `switch_brg_init` / `switch_idm_init` 的完整寄存器基线与 IDM port8/9 ↔ 物理端口矩阵。
2. `brg_ram_set` 各 `ram_id` 对应的 FDB/VLAN 表项 3-word 编码（`switch_add_mac` / `switch_add_port_to_vlan` 调用参数）。
3. `idm_T/X_fwd_*` 与 `wifi_fwd_Tx/Rx` 的 doorbell/队列交接时序（哪些导出函数被 Wi-Fi vendor `.ko` 调用）。

## 六、续挖：Switch 硬件表项编码与 IDM 交接软件层（file offset）

### 6.1 `switch_add_port_to_vlan` @ `0x377bb4` → `brg_ram_set` 参数
签名 `(w0=vid, w1=port, w2=tag_mode)`，完整反汇编得到：
- `addr = vid & 0xfff`，**`ram_id = 8`**，`data = &stack[0x30]`（3 words）
- 先 `brg_ram_set(addr, &data, 8)` 读出现有表项到 `w[0]`（[x29,#48]）
- `bitpos = (port << 1) + 1`（port 0..9 → bit1..19）
- `w[0] = (old | 1) & ~(3 << bitpos) | ((tag_mode & 3) << bitpos)`
- 再 `brg_ram_set(addr, &data, 8)` 写回

即 **VLAN 表项 = `ram_id 8`、地址 = VID、3-word 数据，w[0] bit0 = enable，每端口占 2 bit（从 bit1 起）存 tag_mode(0..3)**。

### 6.2 `switch_add_mac` @ `0x377368` → `brg_ram_set` 参数
- 4-way 哈希桶：`w23 = bucket (0..3)`，循环比对 4 路；哈希由 `brg_cal_mac_hash`@`0x3770b0` 计算
- 表项缓冲 `[x29,#0x40..0x4f]`：字节 `#65..#70` 为 6-byte MAC，`#71 = (vid&0xff)` 与端口位组合，`#72 = ((vid>>8)&0xf) | 0xf0`，`#73` 控制位；`w21 = 1 << port`
- 调 `brg_ram_set(addr=w20, data=&[x29,#0x40], ram_id=w23)`，即 **FDB 表按 `ram_id = hash bucket(0..3)` 分 4 组**

### 6.3 IDM / Wi-Fi 交接软件层
- `wifi_fwd_Tx`@`0x3762ac` 与 `wifi_fwd_Rx`@`0x376470` 结构完全对称：
  - 上下文 `x22 = 0x515000+0x9f0`，`[x22+56]` 指向 Tx/Rx 队列控制块
  - Tx 查 `[ctrl+104]`（队列计数）vs `[0x451000+984]`（阈值），超限则 `0x5258f0+784` 计数++ 并告警；否则入队 `x1+0x88`、计数 `+792`++、`[ctrl-32]`++，最后调 `0x170e90`/`0x170f00`（IRQ/doorbell 触发）并置 `[ctrl+0]`=1
  - Rx 对应 `[ctrl+160]`、入队 `x1+0xc0`、计数 `+808`/`+816`、置 `[ctrl+1]`=1
- `idm_divt_int_handler`@`0x37537c`、`idm_divr_int_handler`@`0x3753bc`、`div_common_tasklet`@`0x375348` 均为 tasklet/spinlock 包装，不直接写 MMIO。
- `Idm_Flow_CTRL_Init`@`0x375330` / `Idm_Flow_CTRL_Mode_Set`@`0x37563c` 仅操作软件状态数组 `0x516000+0x9f0+0x40`，不写 MMIO。

### 仍开放（未证实，不得推断）
- IDM 硬件 doorbell / TX-RX ring MMIO 寄存器的确切偏移（在 `idm_net_*` 等未展开函数中）。
- `brg_ram_set` 的 `ram_id` 全表（除已证实的 FDB 0..3、VLAN 8）及对应地址空间。
- 原厂 fast 表从软件哈希节点刷到硬件的导出接口与硬件格式。

## 七、续挖闭环：IDM MMIO 寄存器 + BRG RAM 调用图

### 7.1 IDM 硬件寄存器（IDM MMIO base = `[0x525000+3904]` / `[0x526000+3904]`）
`tidm_net_tx`@`0x375da0` +0x3c0 完整反汇编：
```
dsb st
x0 = [0x525000+3904] + 0x8040
str (w21 << 16), [x0]     ; IDM_TX_DOORBELL = (提交包数 << 16) | 低16位回收数
```
与上游 `zx279131_idm_xmit` 的 `1U << 16` 写法一致（已证实交接非 bug）。
`Tidm_net_int`@`0x3756b8`：读 `[0x526000+3904] + 0x8020`（IDM IRQ status）并按 mask `[ctx+2528]` 清除，存 `[ctx+0x800+12]`。
`tidm_net_poll`@`0x3757f8` 使用 `+0x804c`（RX ready）与 `+0x8048`；`tidm_net_tx` 另使用 `+0x8044`。
汇总：`0x8020` IRQ status、`0x8040` TX doorbell、`0x8044`/`0x8048` 队列状态、`0x804c` RX ready。

### 7.2 `brg_ram_set` / `brg_ram_get` 全调用图（file offset）
- `brg_ram_set`@`0x376f94` 三个调用点：`0x377274`（`switch_del_mac` 内）、`0x3774ec`（`switch_add_mac` 内）、`0x377c30`（`switch_add_port_to_vlan` 内）。
- `brg_ram_get`@`0x376eec` 八个调用点：`0x3771dc`/`0x3773e0`（del/add mac）、`0x377618`/`0x377728`（`switch_dump_mac`/`switch_dump_hash_mac`）、`0x377814`（`switch_learned_mac`）、`0x377bf4`/`0x377c7c`（`switch_add/del_port_to_vlan`）、`0x377f04`（`dump_all_vlan_info`）。
- 已解码的 `ram_id`：FDB = `0..3`（4-way 哈希桶），VLAN 成员 = `8`（addr = VID）。
- `sqmg_set_cfg_ram`@`0x378334`（`switch_sqmg_init`+0x20）、`sadm_ram_set`@`0x37851c`（`sadm_port_limit`+0x4c/+0x70）走同类 OPC 表写机制。

### 7.3 fast 表硬件刷写（结论：k0.bin 内无此实现）
- `fast_add_l2entry`/`fast_add_l3v4entry` 维护软件 0x48B 节点哈希链表；`fast_invalid_cache`/`fast_flush_cache` 为纯 `ret` 空桩。
- 全 `k0.bin` 无其它 fast→硬件刷表函数；扫描原厂备份各分区（`mtd3-kernel0`/`mtd4-middleware`/`mtd7-others`/`mtd10-osgi`/`mtd11-plugin_data`）也未发现 `fastpath.ko` 一类模块。
- 因此**不得假定存在原厂 fast 硬件表编程接口**；原厂 L2 硬件转发由 Switch BRG FDB/VLAN 表（`brg_ram_set`）+ IDM/Wi-Fi 交接承担，fast proc 是软件快转控制面。

## 八、续挖：`switch_brg_init` 与上游 `zx_switch_init` 逐寄存器对照

原厂 `switch_brg_init`@`0x378158..0x3782bc`（全部 17 次上传寄存器写入）vs 上游 `zx279131_eth.c` `zx_switch_init`：

| 寄存器 | 上游（af0d1cd） | SKD849 原厂 | 判定 |
|---|---|---|---|
| `0x1c004` SW_BRG_EN | `0x002003ff` | `0x002003ff` | 一致 |
| `0x1c008` SW_BRG_CFG8 | `0x00260000` | `0x00260000` | 一致 |
| `0x1c014` SW_BRG_CFG14 | `0x01000000` | `0x01000000` | 一致 |
| `0x1c01c` SW_BRG_CFG1C | `0x00078001` | `0x00078001` | 一致 |
| `0x1c050` SW_BRG_CFG50 | `0xffffffff` | `0xfffffffa` | 差异 |
| `0x1c1c0` SW_BRG_CFG1C0 | `0x000000ff` | `0x000003ff` | 差异 |
| `0x1c1c4` SW_BRG_CFG1C4 | `0x00055555` | `0x00055555` | 一致 |
| `0x1c2c0` SW_BRG_CFG2C0 | `0xfffffcfe` | `0xffffffff` | 差异 |
| `0x1c300` SW_BRG_CFG300 | `0x00ffffff` | `0x00ffffff` | 一致 |
| `0x1c304` SW_BRG_CFG304 | `0xffffffff` | `0x00000018` | 显著差异 |
| `0x1c340` SW_BRG_CFG340 | `0x3d5ff7ff` | `0x155557ff` | 显著差异 |
| `0x1c344` SW_BRG_CFG344 | `0x0000001e` | `0x00000018` | 差异 |
| `0x1c380` SW_BRG_CFG380 | `0x0000031f` | `0x00000319` | 差异 |
| `0x1c63c` SW_BRG_CFG63C | `0xaaaaaaaa` | `0xaaaaaaaa` | 一致 |
| `0x1c3dc` (port7) | `0x001` | `0x100` | 差异 |
| `0x1c3e0` (port8) | `0x001` | `0x080` | 差异 |
| `SW_BRG_ISOLATE` port0..6,9 | `0x31e` / `0x001` 全端口隔离 | **不写**（仅 port7/8 互隔） | 策略差异；原厂复位默认未证实 |

**结论**：上游 Switch BRG 基线有 9 处与原厂不同（含 `0x1c304`/`0x1c340`/`0x1c1c0` 等显著差异）。上游来自 F7610U/F7610M0 的重新实现路径，OEM 固定形式来自 SKD849/F7610M 同代 SDK；两条路径各自自洽，字面值不同不是硬件冲突，但不得跨路径搬单个寄存器。
**不得把原厂单个寄存器值搬入上游基线**；且原厂未写 `0x1c3c0..0x1c3d8` 时硬件复位默认值尚无证据，不能假定为 0 或全允许（我此前"原厂 port0..6 不隔离"的说法缺少复位值证据，予以撤回）。


## 九、实机反证与 OEM 硬件表项证据（2026-12-29）

### 9.1 上游路径 L2 硬件卸载现状（只读计数器）
实机 `/sys/kernel/debug/zx279131-pp/offload`：
```
enabled:1 hw_cla_active:0 dn_flows:0 pp_cla_cfg0=0x00007812
cla_up_cnt: fwd=0 trap=193  cla_dn_cnt: fwd=0 trap=0
pp_fwd_cnt: red_fwd=0 red_drop=340 dopc_in=0 qmg_dn_hw=0 usch_out=0 uopc_tx=0
flows_active:0 added:0 failed:0 hw_bytes_total:0
idm_ready:1 up_wifi_flows:0 idm_rx/idm_tx: pkts=0  wifi_slots: (空)
sw_sqmg_cnt: succ=488896 smac0_tx=10747 smac0_rx=3584
```
PP CLA 与 IDM 完全空闲，桥接帧全部经 `SMAC0` CPU 口转发（cpu0 满负荷，桥接测速下 780 / 上 580）。只改 `SW_BRG_ISOLATE` 的候选（commit `6708289`）实测无改善，已由 `b2127e9` 回退。根因是上游 BRG 核心块 + 无 BRG FDB/VLAN 硬件表编程共同决定帧进 port0/PP，单独改掩码无效。

### 9.2 F7610M 官方 `brg_ram_set` / `switch_add_mac` 的 FDB 硬件表编码
`/kmodule/plat-zxylzb_9131.ko`（与 SKD849 stock `k0.bin`@`0x376f94`/`0x377368` 同源）：
- `brg_ram_set`@`0xbd78`：轮询 `0x1a01c018` bit0（50 次）→ `0x1a01c014 = (ram_id<<22)|addr` → `data[2]/[1]/[0]` 写 `0x1a01c024/0x1c020/0x1c01c`。
- `switch_add_mac`@`0xc1d8`：4-way 哈希桶 `ram_id = 0..3`（`crc_16(mac,6)&0x3ff & (depth-1)`，depth 来自 `0x1a01c184` 索引表），遍历最多 4 路比对 MAC+VID；表项 3-word：
  - `w[0]` byte0 = `(1 << port)`（egress 端口位图，port 0..9），byte1..3 = MAC[5:3]；
  - `w[1]` byte4..6 = MAC[2:0]，byte7 = `VID[7:0]`；
  - `w[2]` byte8 = `0xf0 | (VID[11:8]&0xf)`，byte9 为使能/标志位（由 `brg_ram_get` 读回后 `&~1` 保留其余位）。
- `switch_add_port_to_vlan`@`0xc800`：`ram_id=8`（VLAN 成员表），addr=VID，w[0] bit0=enable，每端口 2-bit tag_mode 自 bit `2p+1`。

### 9.3 路线选择（不混搭）
- **上游路径**：PP CLA 18-word 流表 + USCH + IDM；BRG 核心配置导向 port0/PP；无 BRG FDB/VLAN 编程；UNI↔UNI 流为 `-EOPNOTSUPP`。此路径已证实能跑基础 L2/LuCI，但不能满足 UNI↔UNI 与桥接硬件 L2/L3 贯通。
- **OEM 固定形式**：BRG 核心 17 项寄存器 + `brg_ram_set` FDB/VLAN 表 + IDM port8/9 Wi-Fi 交接 + `switch.ko` HFF。以实现 OpenWrt 下 L2/L3 全硬件贯通为目标，应按该路径整体逐层移植并在 `af0d1cd` 基线上单变量实机认证，不把 OEM 单个寄存器或表项字面值拼入上游上下文。

### 9.4 OEM BRG 子系统整体候选（commit `bf3c98e`，待实机认证）
在 `af0d1cd` 基线上，**仅替换 BRG 子系统**，CLA 寄存器完全不动：
- `zx_switch_init` BRG 核心块中 8 项与两家 OEM 不一致的寄存器改为 F7610M + SKD849 stock 共同值：`0x1c340=0x155557ff`、`0x1c344=0x18`、`0x1c380=0x319`、`0x1c1c0=0x3ff`、`0x1c2c0=0xffffffff`、`0x1c304=0x18`、`0x1c050=0xfffffffa`（`0x1c050` 上游 `0xffffffff`；共 7 项 + 注释，见源码）；`SW_BRG_AGING` 因 SKD849 stock `brg_init` 未写、复位值无证据，保持上游原值不动。
- 配合 `zx_switch_brg_sync_work` 按 Linux bridge 成员动态生成 `SW_BRG_ISOLATE(0..9)` egress mask（同桥物理口开放硬件 L2，异桥/WAN 保持仅到 port0）。
- 这是「OEM 固定形式 BRG 核心 + 隔离策略」作为一个自洽子系统的整体替换，不是把 OEM 单值拼入上游 BRG 上下文；`PP_CLA_CFG0/CFG1/CFG2` 等仍为上游 `0x7812/0x2/0x7fff479e`。
- 编译通过，镜像 sha `1005c43e3ddb19f3609d525081c6309673df6a55f0d7e4e57714ea8ccbb20a04`，归档 `.../2026-12-29-16-37-44-oem-brg-candidate/`，调试机 `D:\tftp32\ponwrt-skd849-oem-brg-candidate.bin`；**未实机认证，不称成功**，基线 `ceec5ec1` 未覆盖。

## 十、OEM BRG 核心整体候选实测否定与架构缺口（2026-12-29 16:50）

### 10.1 实机只读计数器（`bf3c98e` 候选，sha `1005c43e…`）
```
enabled:1 hw_cla_active:0 pp_cla_cfg0=0x00007812
cla_up_cnt: fwd=0 trap=199  cla_dn_cnt: fwd=0 trap=0
pp_fwd_cnt: red_fwd=0 red_drop=967 dopc_in=0 qmg_dn_hw=0 usch_out=0 uopc_tx=0
sw_sqmg_cnt: succ=1294011 smac0_tx=12405 smac0_rx=3258
flows_active:0 added:0 failed:0 hw_bytes_total:0
idm_ready:1 up_wifi_flows:0 idm_rx/idm_tx: pkts=0
wifi_slots: [0] name=phy0-ap0 ifindex=8 port=0x10 indr_bound=1 hook=1
```
CPU softirq 全在 cpu0（`cpu0 softirq=4311`，`cpu1=0`，单核绑定是刻意设计）；`/proc/net/dev` 显示 `lan2 ↔ phy1-ap0` 已跑 2.2GB，全部经 Linux 桥 + SMAC0 CPU 口。用户实测桥接测速下 780 / 上 580、cpu0 吃满，与 `6708289`（仅掩码）完全一致。两次候选（`6708289` 掩码、`bf3c98e` 掩码+OEM BRG 核心 7 项）均被实机否定，已回退到 `af0d1cd`（commit `b8d1b3a`）。

### 10.2 架构根因（有证据，不再局部试错）
1. 上游 `zx279131_eth.c` 的入口路径把 UNI 帧全部送进 PP/RED DMA（`cla_up_cnt trap=199`、`red_drop=967`、`smac0_rx=3258`），交由 Linux 网桥/CPU 转发；`zx_switch_init` 注释原文明确 `Isolate physical ports 1..4 from each other so all L2 switching goes through Linux bridge/netdev`。因此只改 `SW_BRG_ISOLATE` 或 BRG 核心寄存器，都无法把 UNI↔UNI / Wi-Fi↔UNI 帧从 CPU 口移走。
2. 上游 PP CLA 18-word 流表只在 `out_port==7`(PON) 的 UP 分支或 `in_port==0x20`(PON_IN) 的 DN 分支创建；所有非 PON 流（UNI↔UNI、Wi-Fi↔UNI）一律 `-EOPNOTSUPP`，所以无光纤时 `added=0`、`flows_active=0`。
3. Wi-Fi 在 OpenWrt 中走标准 `mt7915e`/mac80211 netdev（`phy0-ap0`/`phy1-ap0`）与 Linux 桥；`wifi_slots` 虽然绑定了 hook，但 `idm_rx/idm_tx` 为 0，IDM 硬件环未进入实际数据通路。

### 10.3 闭合 OEM 路线所需子系统（按依赖顺序，整体逐层认证）
| 层 | OEM 证据 | 必须移植/对齐的内容 |
|---|---|---|
| 入口路由 | `switch_spa_init`@`0x376ddc`、`switch_smac_init`@`0x374d04`、`switch_sqmg_init`@`0x378480` | SPA CPU 端口内存 + per-port proto 表 + SQMG/SMAC 入口分类，使同桥 UNI 帧查 BRG FDB 硬件转发而非全部陷进 PP port0 |
| BRG 核心 + 表项 | `switch_brg_init`@`0x378158`/`0xcbe0`、`brg_ram_set`@`0x376f94`/`0xbd78`、`switch_add_mac`@`0x377368`/`0xc1d8`、`switch_add_port_to_vlan`@`0x377bb4`/`0xc800` | 17 项核心寄存器 + `brg_ram_set` FDB(`ram_id=0..3`) / VLAN(`ram_id=8`) 编程并挂钩 Linux bridge FDB/端口成员 |
| IDM/Wi-Fi 交接 | `switch_idm_init`@`0x376620`/`0xb2a8`、`idmfdb.ko`、`wifi_fwd_Tx/Rx`@`0x3762ac`/`0x376470` | IDM TX/RX 硬件环 + mt76/IDM ESSID 映射交接，替代当前纯 software bridge 的 Wi-Fi 数据通路 |
| L3 硬件会话 | `switch.ko` HFF：`sw_acl_hardfast_session_add`@`0x1838`、`sw_hardfastReg`@`0x2db0`、`tm_acl_l2_fast_init` | 在 L2 贯通后单独逐层认证 L3 硬件快转 |

以上四层为同一 OEM 固定形式的闭合依赖链，不得只抽其中一层拼入上游 PP-trap 上下文；每层落地后按 `af0d1cd` 基线单变量实机认证（基础 L2/LuCI → 计数器命中 → CPU 占用 → 测速）。

## 十一、OEM PP RED/DMA/CLA 与上游逐项差量（入口路由根因补证）

SPA 已核实三方一致（F7610M `switch_spa_init`@`0xbbf8`、SKD849 `switch_spa_init`@`0x376ddc`、上游 `zx_switch_init` 均写 `0x14000/14004/14008 = 0xffffffff`），**SPA 不是差异点**。真正的入口路由差异在 PP RED/DMA/CLA 整组表项与控制寄存器：

| 项 | 上游 `zx_pp_init` | SKD849 原厂 `pp_dma_init`/`pp_red_init`/`pp_cla_init` | 证据 |
|---|---|---|---|
| `PP_DMA_CFG3C` `0x1803c` | `0x00400040` | `0x00200020` | eth.c:675 / k0.bin `0x372398` |
| RED 队列 `ram_id=0` 0x108 项 `P0` | `(512<<13)|32 = 0x00400020` | `0x80800400` | eth.c:565-572 / k0.bin `0x37261c,0x372630,0x372640` |
| RED 队列 `ram_id=1` 0x100 项 | `P0=0xff803fff` 等 4-word | 原厂独立表项 | eth.c:573-580 / k0.bin `0x3726c8..` |
| RED 端口 `ram_id=6` 9 项 `P0` | `(3072<<12)|64 = 0x00c00040` | `0x80800400` | eth.c:581-588 / k0.bin `0x372654..0x372690` |
| `PP_RED_CMD` `0x0c004` | `0x0000001e` | `0x00000008` | eth.c:590 / k0.bin `0x3726a4` |
| `PP_CLA_CFG0` `0x4048` | `0x00037892` | `0x00003812` | eth.c:593 / k0.bin `0x372c2c` |
| `PP_CLA_CFG1` `0x404c` | `0x00000002` | `0x00000004` | eth.c:594 / k0.bin `0x372c38` |
| `PP_CLA_CFG2/EN/OTH_IDX/OUTSPACE/OMCI_Q/MTU_UP` | 上游写 | OEM 全内核 0 次 | 全 `k0.bin` 扫描 |

**结论**：上游按同一硬件结构（`PP_RED_CMD=(ram_id<<22)|q` + 3-word `P0..P3`）重写了 RED 描述符表，但**表项内容、DMA 配置、CLA 模式与原厂固定形式整组不同**。RED 表决定入口帧的归属/队列/是否陷进 PP，因此只换 BRG 核心或隔离掩码不可能把 UNI↔UNI 帧留在硬件；任何有效修复必须是「PP RED/DMA/CLA 固定形式 + BRG 核心/FDB/VLAN + IDM/Wi-Fi 交接」作为完整闭合子系统的整体替换，保持 `af0d1cd` 为可回滚基线，逐层实机认证。

## 十二、另起炉灶：OEM PP RED/DMA/CLA + BRG 整组替换（commit `8ea152f`/`fe5cc88`，待实机认证）
不再对上游骨架做局部 OEM 差量替换，而是保留 Linux netdev/ring/NAPI 框架，把硬件初始化整组切到 OEM 固定形式：
- `zx_pp_init`：按 `pp_red_init`@`0x372618` 用 `ram_id=0` 0x108 项 + `ram_id=6` 9 项、全 `{0x80800400,0,0,0}` 替换上游 4 类 RED 表；`PP_RED_CMD=0x8`、`0x0c060=7`；`PP_DMA_CFG3C=0x200020`；`PP_CLA_CFG0=0x3812`、`CFG1=0x4`，去掉上游独有 CFG2/EN/OTH_IDX/OUTSPACE/OMCI_Q/MTU_UP。
- `zx279131_pp_offload.c`：probe 不再写上游独有 CLA 控制寄存器、不再调用 `zx_pp_program_cla_tables`；`zx_pp_sync_cla_mode_locked` 只保留 `PP_CLA_LOCAL_IPV4`，不动态改写 CLA 控制寄存器。
- `zx_switch_init`：OEM BRG 核心 7 项（`0x1c340=0x155557ff`、`0x1c344=0x18`、`0x1c380=0x319`、`0x1c1c0=0x3ff`、`0x1c2c0=0xffffffff`、`0x1c304=0x18`、`0x1c050=0xfffffffa`）+ `zx_switch_brg_sync_work` 动态 egress mask。
- 编译通过；镜像 sha `889dd2ba59e8b6bb41ad36dd6ad77d87b4003f3b613884d0cb0577c9cbfa23bb`，目录 `.../2026-12-29-17-14-06-oem-full-candidate/`，调试机 `D:\tftp32\ponwrt-skd849-oem-full-candidate.bin`；**未实机认证、不称成功**，基线 `ceec5ec1` 未覆盖。
