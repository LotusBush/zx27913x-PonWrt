# SKD849 / ZX279131 硬件加速：按原厂语义重建（取证与方案）

样本：SKD849 stock `k0.bin`（`/home/work/tmp/skd849-stock/`，file offset = kallsyms − `0xffffffc000000000` − `0x80000`）、
F7610M `/home/work/tmp/f7610m-re/switch.ko`、SKD848 原厂在线（telnet `devmem`，SW base `0x1a000000`）。
本设备运行态：SKD849 `b9c2880`，debugfs `/sys/kernel/debug/zx279131-pp/sw_reg`。

## 1. 为什么必须离开上游路线（实测，非推断）

| 证据 | 数值 |
|---|---|
| CLA 流表 | `flows_active=0 added=0 hw_bytes_total=0`，`cla_up_cnt fwd=0 trap=193` |
| Wi-Fi IDM 槽位 | 未绑定（LuCI「当前没有已绑定的 Wi-Fi IDM 槽位」，`up_wifi_flows=0 idm_rx/tx=0`） |
| Wi-Fi↔LAN 转发路径 | `lan4 rx +150,577/2s` ≈ `phy1-ap0 tx +152,020/2s`（1:1），`cpu0 softirq +215 jiffies/2s` = 100% 满载 |
| 上游代码 | 无 `.ndo_fdb_add`、无 BRG FDB 编程；UNI↔UNI 卸载显式 `-EOPNOTSUPP` |
| 原厂 SKD848 对照 | MIB port2 `in 801384/out 530757`、port3 `in 4986363/out 2515146`、port0(CPU) 仅 `in 4696/out 28881` → L2 100% 在 BRG 硬件，PP/CLA 只做分类与管理帧 |

⇒ 上游架构里 L2 数据面本就在 CPU；改寄存器值不会让它变成 BRG 硬件交换。

## 2. OEM `switch_brg_init`@`0x378158` 完整契约（逐条反汇编）

| 偏移 | init 写入值 |
|---|---|
| `0x1c004` | `0x002003ff` |
| `0x1c340` | `0x155557ff` |
| `0x1c344` | `0x00000018` |
| `0x1c380` | `0x00000319` |
| `0x1c63c` | `0xaaaaaaaa` |
| `0x1c1c0` | `0x000003ff` |
| `0x1c1c4` | `0x00055555` |
| `0x1c2c0` | `0xffffffff` |
| `0x1c300` | `0x00ffffff` |
| `0x1c304` | `0x00000018` |
| `0x1c050` | `0xfffffffa` |
| `0x1c3e0` | `0x00000080`（= ISOLATE[8]） |
| `0x1c3dc` | `0x00000100`（= ISOLATE[7]） |
| `0x1c014` | `0x01000000` |
| `0x1c01c` | `0x00078001` |
| `0x1c008` | `0x00260000` |
| 调用 | `switch_set_aging_time(300)` @`0x377f84` |

与 F7610M `switch_brg_init`@`0xcbe0` 独立交叉一致（14 项逐值相同，见 `memory/2026-12-29.md`）。

## 3. 关键发现：**init 值不是 OEM 的稳态**（本轮新增）

SKD848 原厂运行态 vs init 写值 vs 我们运行态：

| 偏移 | OEM init | **OEM 运行态** | 我们运行态 | 判定 |
|---|---|---|---|---|
| `0x1c004` | `0x002003ff` | `0x002083ff` | `0x002003ff` | **init 后被改写**（bit19，此前"未溯源 bit19"到此归位） |
| `0x1c008` | `0x00260000` | `0x003fffff` | 待补 | **init 后被改写** |
| `0x1c050` | `0xfffffffa` | `0x0000000a` | `0x0000000f` | 读掩码 4bit，写值一致；**bit0/bit2 与我们有差** |
| `0x1c1c0` | `0x000003ff` | `0x000003ff` | `0x000000ff` | **稳定差异：我们缺 bit8/bit9** |
| `0x1c1c4` | `0x00055555` | `0x00055555` | `0x00055555` | 一致 |
| `0x1c2c0` | `0xffffffff` | `0x3ff007ff` | 待补 | 读掩码所致 |
| `0x1c300` | `0x00ffffff` | `0x000007ff` | 待补 | 读掩码所致 |
| `0x1c304` | `0x00000018` | `0x00000000` | `0x000003ff` | **init 后被清零** |
| `0x1c340` | `0x155557ff` | `0x155557ff` | `0x3d5ff7ff` | **稳定差异** |
| `0x1c344` | `0x00000018` | `0x00000000` | `0x0000001e` | **init 后被清零** |
| `0x1c380` | `0x00000319` | `0x00000001` | `0x0000031f` | **init 后被改写** |
| `0x1c63c` | `0xaaaaaaaa` | `0x000aaaaa` | `0xaaaaaaaa` | 读掩码所致 |
| `0x1c184` | — | `0x00000001` | `0x00000001` | 一致（FDB 深度索引） |
| ISOLATE | 仅 port7/8 | `39e,39d,39b,397,38f,39f,39f,31f,39f,39f` | port1..4/7..9 bit0 已清 | 见 §6 |

⇒ **存在 init 之后的第二级配置者**（候选：`switch_smac_init`@`0x374d04`、`switch_idm_init`@`0x376620`、`tm_switch_initial`）。
⇒ 这解释了 `bf3c98e` 的失败：它把 OEM 的 **init 中间态** 写进上游 PP-trap 上下文，既不是原厂稳态、又与上游数据面叠加 → 双路径自环。

## 4. BRG RAM 访问契约（本轮纠正，此前编码写反）

`brg_ram_get(ram_id, buf, addr)` @`0x376eec`：

```
cmd = 0x08000000 | (ram_id << 22) | addr      # bit27 = 读方向；addr bits[9:0]；ram_id bits[26:22]
写 cmd → 0x1c014 ；轮询 0x1c018 bit0 ；读 0x1c01c / 0x1c020 / 0x1c024 → buf[0..2]
```
`brg_ram_set(ram_id, buf, addr)` @`0x376f94`：**不带 bit27**，先写 `0x1c024/20/1c` 再写 `0x1c014` 触发写。
超时返回 `-EAGAIN`（`0x376f74`，50× 外层 / 50× 内层轮询）。

- 深度表 `[0x7c7428] = {1024, 256, 256, 256}`，索引 = `0x1c184 & 3`（实测 `=1` → **每 ram 256 条，ram_id 0..3**）
- 条目编码（`switch_add_mac`@`0x377368` 尾部 `0x377484..0x3774ec` 实证）：
  `byte0 = 1<<port`、`byte1..6 = MAC[5..0]`、`byte7 = VID[7:0]`、`byte8 = 0xf0 | VID[11:8]`
- 有效位判据（`switch_learned_mac`@`0x3777c0`）：`byte0 & 0xf0`
- **限制**：`byte0 = 1<<port` 经 `strb` 截断，port 8/9 → `0x100/0x200` 截为 `0x00` ⇒ **IDM/Wi-Fi 端口不能经 `switch_add_mac` 入 FDB**，另有通路（`idmfdb.ko`，尚未取回）

## 5. 我们设备 BRG FDB 实测（`b9c2880`，正确编码全表扫）

`ram0 nonempty=19`、`ram1 nonempty=1`、`ram2/3 = 0`，`portmask` 绝大多数 `0x10`（port4 = lan4 上联侧）。

⇒ **BRG 硬件学习在本 build 已经在工作**，不是"学习被禁用"。
⇒ 对照：SKD848 原厂**空闲态** FDB 与 VLAN 表（`ram_id=8`）几乎全空，却仍硬件转发 ⇒ 空表时未知 DA 依 ISOLATE 掩码硬件泛洪，不依赖预置表项。

## 6. 已认证成果（单变量）

`b9c2880`：相对 `bea98dd` 仅清 `SW_BRG_ISOLATE` 的 bit0（`0x39d/39b/397/38f/39f/31f → 0x39c/39a/396/38e/39e/31e`）。
实机：3 分钟零 `link down`，lan1/lan4 稳 1000M。坐实此前 1.04s 网格周期波动来自 BRG 直转帧复制上送 port0 + Linux bridge 二次转发。
SHA `96b51c46629df4a794fdf33bd97dcdaad854c4dc07daa7c2232c5e085c81343a`，发布 `2026-12-29-22-36-21-isolate-noport0`。

## 7. 重建方案（按 OEM 语义，四层，逐层实机认证）

1. **BRG 稳态层**：以 §3 的 **OEM 运行态**（非 init 值）为准配置 BRG 核心组；先反编译 §3 结尾的候选函数，找出第二级配置者并复刻其顺序。
2. **FDB/VLAN 层**：实现 `ndo_fdb_add/del` + bridge 通知器，用 §4 契约写 `brg_ram_set`；同时确认未知 DA/泛洪动作寄存器。
3. **IDM/Wi-Fi 层**：`0x1c1c0` bit8/bit9 + 反编译 `switch_idm_init`@`0x376620`（0x500 B）取 IDM slot ↔ BRG 端口矩阵；这是 Wi-Fi 摆脱 CPU 的唯一通路（`switch_add_mac` 无法表达 port8/9）。
4. **L3 层**：CLA/HFF 硬件会话（`switch.ko` `sw_acl_hardfast_session_add`@`0x1838` / `sw_hardfastReg`@`0x2db0`：注册 `hff_global_export_register` + `csp_Hff_Hook_Register`，`hf_set_entry`→`sw_acl_hardfast_session_add`，`hf_query_status`→`sw_acl_hardfast_refresh_entry`）。

## 8. 待补证据（不得猜）

- `switch_idm_init`@`0x376620` 全反编译（IDM slot ↔ BRG 端口矩阵）
- OEM BRG 第二级配置者定位（`0x1c008/1c004/1c304/1c344/1c380` 的改写点）
- `idmfdb.ko` / `bspdriver.ko`（F7610M）取回 —— port8/9 FDB 通路
- 我们设备 `0x1c008/1c300/1c2c0` 运行态（本轮 SSH 超时未采）
- OEM 负载态 FDB（验证学习 + 未知 DA 动作）
