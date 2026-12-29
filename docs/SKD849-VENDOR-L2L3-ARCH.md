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
