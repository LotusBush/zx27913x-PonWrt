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

## 3. 【已更正】上一轮「存在第二级配置者」的推断是错的

我上一轮把 **SKD849 stock 的 `switch_brg_init` 写值** 和 **SKD848 的运行态读数** 直接对比，
发现 `0x1c008/1c304/1c344/1c380/1c004` 不一致，就推断"init 之后有第二级代码改写"。**这个推断不成立**，
全内核指令扫描给出反证：

对 `k0.bin` 全量扫描 `add x?, x?, #0x1c, lsl #12`（51 个使用点，全部落在 `0x3726d4..0x37829c`），
并把「基址 + 立即数偏移 + 紧随的 `str`」程序化配对，结果每个 BRG 控制口在**整个 SKD849 stock 内核里只有一个写者，且全部在 `switch_brg_init`(`0x378158..0x3782bc`) 函数体内**：

| 偏移 | 唯一写者地址 | 是否在 brg_init 内 |
|---|---|---|
| `0x1c008` | `0x3782a4` | 是 |
| `0x1c050` | `0x378250` | 是（另有 `0x377fd0` 读） |
| `0x1c1c0` | `0x3781f4` | 是 |
| `0x1c1c4` | `0x378204` | 是 |
| `0x1c2c0` | `0x378224` | 是 |
| `0x1c300` | `0x378234` | 是 |
| `0x1c304` | `0x378240` | 是 |
| `0x1c340` | `0x3781b4` | 是 |
| `0x1c344` | `0x3781c4` | 是 |
| `0x1c380` | `0x3781d4` | 是 |
| `0x1c3dc` / `0x1c3e0` | `0x378270` / `0x378260` | 是 |
| `0x1c63c` | `0x3781e4` | 是 |
| `0x1c004` | 写 `0x378194`（经 `mov x19,#0x1c004` 构造）；读 `0x37733c` | 是 |

⇒ 差异的真实原因是 **SKD848 与 SKD849 是不同固件构建**，各自的 `switch_brg_init` 常量不同，不是运行期改写。
⇒ 独立佐证：`switch_set_aging_time(sec)`@`0x377f84` 是 `0x1c188 = sec × 0xd9f(3487)`。
SKD849 stock 传参 `300`；我们设备实测 `0xBF874/3487 = 225`；SKD848 实测 `0x211B00/3487 = 622`。
三个不同值 ⇒ 三份不同配置，坐实"版本差异"而非"后置改写"。
⇒ 因此**不能用 SKD848 运行态当 SKD849 的目标值**。SKD849 的权威目标 = SKD849 stock 自己的 `switch_brg_init` 17 项（§2）。
⇒ 上一轮据此得出的"`bf3c98e` 失败是因为写了 init 中间态"这条解释**一并撤回**。

### 3.1 顺带钉死的两个寄存器语义（有指令级证据）

- `0x1c050` = **BRG 中断掩码**，`0x1c054` = 原始状态：`switch_brg_int`@`0x377fa4` 在 `0x377fd8` 算 `w19 = [0x1c054] & ~[0x1c050]`，再按 bit0/bit1 分派，读 `0x1c060`/`0x1c064`，并在 `0x378008` 向 `0x1c068` 写 0 清除。
  ⇒ 它**不是**转发/学习控制位。OEM `0xfffffffa` vs 上游 `0xffffffff` 的差是"少开 bit0/bit2 两类 BRG 中断"。
- `0x1c188` = **MAC 老化时间**（`sec × 3487`），非状态计数器。此前把它当"live counter"是误判。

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

## 9. Wi-Fi / IDM 通路取证（09:50 本轮，指令级）

### 9.1 `wifi_fwd_Tx`@`0x3762ac` = IDM TX 环入队 + 踢硬件（**证实**，此前是断言）

```
x22 = IDM 控制块 (0x88b9f0);  Q = [x22,#56]
if (Q->[104] > [0x7c73ac])  { counter0x89b8f0+784++; bl 0x391260(w1=1); return }   # 队深超限 → 丢弃
else { lock(Q+0x88); 挂 skb 到 Q->[96]/Q->[88] 链表尾; Q->[104]++; counter0x89b8f0+792++; unlock }
if (Q->[0] == 0) { Q->[0] = 1; bl 0x376254 }                                        # idm_trigger_tx_irq
```
⇒ **全程不写任何 BRG / PP 寄存器**，只是把帧塞进 IDM TX 环并触发 IDM 硬件中断。
⇒ 硬件出口是 IDM DMA 环，不是 CPU 协议栈。

### 9.2 `switch_idm_init`@`0x376620` 不碰 BRG 块

全函数只引用两个块基：`SW+0x8008`(`0x3767d4`)、`SW+0x8004`(`0x3767e4`)，即 IDM 环基址/尺寸；
`0x10,lsl#12` 两处（`0x3767dc`、`0x376818`）是 **DMA 地址算术**（`w2+0x10000`、`dma_alloc_coherent(0x900)` 结果偏移），不是寄存器偏移。
调用：`idm_net_register`@`0x3753fc` ×2（X/T 两个 IDM 设备）、`idm_cfg_byteorder`@`0x3765f8`。
⇒ **不存在独立的 "IDM slot ↔ BRG 端口绑定寄存器"**。

### 9.3 推论（带限定）

- IDM/Wi-Fi 口在原厂就是 **BRG 的原生端口 8/9**：BRG 侧 `0x1c1c0` stock 写 `0x3ff`（10 位全置）、上游写 `0xff`（只 8 位），
  缺的两位在结构上正好对应 ISOLATE 有 10 项（`0x1c3c0..0x1c3e4`）= 10 个 BRG 端口这一事实。
- **限定**：`0x1c1c0` 的逐位语义（是"端口使能"还是别的每端口属性）**尚未证明**——stock 内核里它只有 `switch_brg_init` 一个写者、无读侧、F7610M 用独立基址指针（`#0x1c,lsl#12` 零命中）也扫不到 setter。
  ⇒ 不得据此直接改码；需从读侧、proc 接口（`create_l2_proc`@`0x3782bc`/`_dump_vlan_info`）或 `idmfdb.ko` 取证。
- `switch_add_mac` 的 `byte0 = 1<<port` 经 `strb` 截断 ⇒ port 8/9 无法入 FDB ⇒ IDM 侧转发表必另有通路（`idmfdb.ko`，未取回）。

### 9.4 与上游的架构差（这是 CPU 硬扛的根因）

| | 原厂 | 上游 / 我们 |
|---|---|---|
| IDM 角色 | BRG 交换矩阵的原生端口（DMA 环进出） | **面向 CPU 的 netdev**（IDM RX ring → 协议栈） |
| Wi-Fi↔LAN | `wifi_fwd_Tx` → IDM 环 → BRG 硬件转发 | IDM → CPU → Linux bridge → `zx_port_xmit` → PP_DMA_TX1 |
| 实测 | port0 仅 `in 4696/out 28881` | `lan4 rx +150,577/2s` ≈ `phy1-ap0 tx +152,020/2s`，cpu0 softirq 100% |

⇒ 重建的核心不是"改哪个寄存器"，而是**把 IDM 从 CPU 侧 netdev 改造成 BRG 交换端口**，
并补齐 FDB（含 IDM 口）编程入口。上游那条 IDM→CPU→bridge 的连线方式，本身就和硬件 L2 加速互斥。
