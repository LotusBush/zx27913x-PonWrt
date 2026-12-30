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

## 10. 原厂完整分层找到了（SKD848 备份已含全部 .ko，无需回传）

`/home/work/zx21973x/temp/a_backup/skd848/kmodule/` 就是原厂 `/kmodule/`（设备 `ls /kmodule` 逐一对上）：
`switch.ko` 238888、**`ffe.ko` 189632**、`tm.ko` 2542392、`bspdriver.ko` 158472、
`upload.ko` 18656、`download.ko` 25152、`upload_optimize.ko` 35096、`wan_bridge.ko` 82296、
`iprt.ko` 26784、`netdriver.ko` 44304、`multicast.ko` 194456、`mt7915_ap.ko` 10736144。

### 10.1 分层职责（符号级证据）

| 模块 | 角色 | 证据 |
|---|---|---|
| `switch.ko` | **API/参数校验层**，不写寄存器 | `sw_port_set_port_isolatemask`@`0x7a08` 校验后 `bl zte_api_sw_port_set_port_isolatemask`；`sw_port_set/get_port_floodcontrol`@`0x7ca0/0x7cd8` 是**只 printk 返回 0 的空桩** |
| `tm.ko` | **硬件寄存器层** | 定义 **71 个 `zte_api_*`**（switch.ko 引用 55 个）。`zte_api_sw_port_set_port_isolatemask`@`0x785a0` → `tm_port_isolate_set`@`0x54b20` → `change_portmask`@`0x54278` + **`sbrg_set_isolate_pt_cfg`@`0x21ea8`** |
| `ffe.ko` | **硬件快速转发引擎（含 L2）** | 导出 `ffe_add_entry`、`ffe_get_entry`、`ffe_entry_alloc/free`、`ffe_fast_forward`@`0xb150`、`ffe_fast_forward_cpu1`@`0x97c8`、`ffe_hard_start_xmit`、`ffe_dev_queue_xmit`、**`ffe_l2_entry_use`@`0x9958`、`ffe_l2_entry_del`@`0xdca8`、`ffe_l2_entry_clr`@`0xe8b0`、`ffe_clr_l2_entry_oper`@`0xe614`**、`ffe_l3_entry_use`@`0x9a70`、`cmcc_flow_add_ffe/del_ffe`；并有 `/proc` 接口 `proc_l2_entry_max/cnt/list`、`proc_l3_entry_*` |
| `bspdriver.ko` | 板级（GPIO/BOSA/I2C/boardtype），**与交换无关** | `.text` 里 `zte_api_*` 计数 = 0；函数名全是 `bsp_*`/`bob_i2c_*`/`board_type_*` |

`tm_port_isolate_set`@`0x54b20` 关键结构：`port ≤ 9` 走跳转表（`0x54bd0` 的 per-port 表 → 硬件索引 `w3`），
再 `mvn w0, port` 取反后 `change_portmask`，最后 `sbrg_set_isolate_pt_cfg(?, w3)`；`port > 9` 直接 printk 报错。
⇒ ISOLATE 的硬件写入点在 **`sbrg_set_isolate_pt_cfg`@`0x21ea8`**，不是 `0x1c3c0+p*4` 的裸假设。

### 10.2 对既有方案的重要修正

此前把 OEM 的 L2 硬件转发归到「BRG FDB + ISOLATE 掩码」。本轮证据显示 **switch.ko 的 floodcontrol 是空桩**，
而原厂另有一个专职的 **FFE 引擎，带显式 L2 表项 API 和 `/proc` 观测口**。
⇒ 只补 BRG 寄存器 + `ndo_fdb_add` 不足以复刻原厂 L2；**必须先搞清 `ffe_l2_entry_use`/`ffe_add_entry` 写的是哪张硬件表、什么格式**。
⇒ 这也解释了为什么历次只改 BRG/CLA 的候选都失败：改的不是承载 L2 的那一层。

### 10.3 下一步取证顺序（全部本地可做，不需设备）

1. `ffe.ko`：`ffe_add_entry`@`0xb828` / `ffe_l2_entry_use`@`0x9958` / `ffe_l2_entry_del`@`0xdca8` → 定 L2 表项格式与硬件写点。
2. `tm.ko`：`sbrg_set_isolate_pt_cfg`@`0x21ea8`、`change_portmask`@`0x54278` → 定 ISOLATE/端口掩码寄存器语义。
3. `tm.ko`：`tm_switch_initial` → 复刻原厂 BRG 初始化顺序（含 `0x1c1c0` 逐位语义的读侧）。
4. `ffe.ko`：`proc_l2_entry_list_seq_show`@`0x5b98` → 反推 L2 表项字段名（最省力的语义来源）。
5. `upload.ko`/`download.ko`/`wan_bridge.ko`/`iprt.ko` → Wi-Fi↔LAN、路由侧卸载的连线方式。

### 10.4 工具坑（本轮）

- SKD848 BusyBox **`grep` 无 `-E`**（只有 BRE/`-e`）；按模块过滤 `/proc/kallsyms` 要用 `grep 'ffe]'` 或 `awk '$4=="[ffe]"'`。
- 设备端 `awk '{print $3}'` 经 telnet 下发会被吞成 `$d`，输出不可用；改用 `grep` 原始行。
- 原厂 tftpd（调试机 `D:\tftp32`）**拒绝写入**：`tftp: server error: (2) Access violation`。但已无必要——备份里都有。
- `find / -name '*.ko'` 在原厂 flash 上会吃满 45s 时间窗，必须直接查 `/kmodule`。

## 11. FFE → HFF 链路（10:03 取证）

- `/proc/.../l2_enable` 的实现 `proc_l2_enable_write`@`ffe.ko:0x4070`：`__copy_from_user(8)` 取 1 字节，
  等于 `'1'`(0x31) 则 `strb #1,[global]`，等于 `'0'`(0x30) 则清零。
  ⇒ **`l2_enable` 是纯软件全局字节开关，不是硬件寄存器**，它门控 FFE 的 L2 快转路径。
- 另有可写口 `proc_l2_entry_max_write`@`0x7af0`、`proc_l3_entry_max_write`@`0x7b68`（表容量）。
- L2 表项在 FFE 里叫 **dev_node**：`dev_node_try_add.part.10`@`0x84d8`、`dev_node_try_del`@`0x80e0`，
  日志串 `dev_node_try_add mac=%02x,...`、`dev_node_try_del up/down mac:%x... idr: %d` ⇒ 按 MAC + `idr` 索引。
- `ffe_l2_entry_use`@`0x9958` 流程：`_raw_spin_lock_bh` → 走哈希桶 `[x26 + idx*8]`、
  沿 `+576` 链表遍历、比较表项 `+376/+380/+386` 与 skb 侧 `[x22]/[x22,#4]` →
  **`bl 0x98f8 <hff_entry_use>`** → 取回 `[x0,#56]` 写 `[x23]` → `unlock`。
  ⇒ **软件命中后由 `hff_entry_use` 把表项激活到硬件**。
- `hff_entry_use` 与 `switch.ko` 的 `sw_hardfastReg`@`0x2db0`（调 `hff_global_export_register` +
  `csp_Hff_Hook_Register`）、`hf_set_entry`→`sw_acl_hardfast_session_add` 是**同一套 HFF 框架**。

### 11.1 由此确定的 OEM L2 真实链路

```
UNI/IDM 收帧 → FFE 软件表(dev_node, MAC+idr) 匹配
             → hff_entry_use → HFF 硬件表项激活
             → BRG/交换矩阵硬件直转（不经 CPU 协议栈）
```
⇒ 要复刻硬件 L2，缺的是 **HFF 表项格式 + `hff_entry_use`/`csp_Hff_*` 的硬件写点**，
  不是 BRG 控制寄存器组，也不是 `ndo_fdb_add` 单独能解决的。
⇒ 下一步：在 `tm.ko` 里定位 `hff_entry_use`/`csp_Hff_*` 的实现与寄存器写点。

## 12. 【再次更正】第二级配置者确实存在（SKD849 原厂在线实测，10:07）

用户给出 SKD849 原厂系统 telnet（`192.168.1.1` admin / `SKYWA88F4F6D`，`su aDm8H%MdA`）。实测：

**SKD849 原厂运行态 == SKD848 原厂运行态，逐字节相同**：
```
1c004=0x002083FF  1c008=0x003FFFFF  1c014=0x01000FFF  1c018=0x00000001
1c050=0x0000000A  1c184=0x00000001  1c188=0x00211B00  1c1c0=0x000003FF
1c1c4=0x00055555  1c2c0=0x3FF007FF  1c300=0x000007FF  1c304=0x00000000
1c340=0x155557FF  1c344=0x00000000  1c380=0x00000001  1c63c=0x000AAAAA
ISOLATE p0..9 = 39E 39D 39B 397 38F 39F 39F 31F 39F 39F
```
（SKD848 同批次实测除 `1c014` 这条 RAM 命令寄存器现值外全部一致。）

与 SKD849 stock 内核 `switch_brg_init` 立即数的差：
`1c004` +bit19、`1c008` `0x260000→0x3fffff`、`1c050` `0xfffffffa→0xa`、
`1c304` `0x18→0`、`1c344` `0x18→0`、`1c380` `0x319→1`、`1c188` aging `300→622`。

### 12.1 §3 的反证本身有漏洞，撤回其结论

§3 我扫描的是 **`k0.bin`（内核镜像）**，而 SKD849/SKD848 原厂的交换栈是 **运行时加载的模块**
（`/proc/modules`: `switch` 167407、`ffe` 145169(被 switch 使用)、`tm` 2045978、`bspdriver` 124193、
`upload`/`download`/`upload_optimize`/`wan_bridge`/`iprt`/`netdriver`/`multicast`，Wi-Fi 为 `mt7916_ap`）。
⇒ 模块代码不在 `k0.bin` 里，所以"每个 BRG 口只有一个写者"只证明了**内核侧**只有一个写者，**不能否定模块侧存在第二级配置者**。
⇒ 两台独立设备收敛到同一组与 init 不同的运行态值 + aging 由 300 变 622 ⇒ **第二级配置者确实存在，位于 `switch.ko`/`tm.ko`（由配置驱动）**。

### 12.2 权威目标值确定

**SKD849 硬件 L2 的 BRG 目标态 = §12 的这组运行态值**（不是 §2 的 init 立即数）。
这也再次说明 `bf3c98e` 失败的原因之一：它照搬 init 立即数，缺了模块侧的第二级配置。

### 12.3 下一步（修正后的取证顺序）

1. 在 `switch.ko`/`tm.ko` 里定位 `1c004 bit19`、`1c008`、`1c304`、`1c344`、`1c380`、aging 的**实际写者**
   （入口应是 `zte_api_*` / `tm_switch_initial` / 配置下发路径）。
2. `tm.ko` 定位 `hff_entry_use`/`csp_Hff_*` 硬件写点（§11 的 L2 落点）。
3. SKD849 原厂在线可继续做**只读**动态取证（`/proc` 下 ffe 的 `l2_enable`/`l2_entry_cnt`/`l2_entry_list` 路径待定位，
   上轮 `find /proc -maxdepth 2 -name 'l2_*'` 无命中 ⇒ 目录层级更深或命名不同）。

## 13. 第二级配置者定位成功：`tm_switch_brg_initial`（10:12）

前提核验（SKD849 原厂在线）：
- `uname -a` = `Linux skyworth 4.1.25+ #4 SMP Mon Jun 26 19:16:45 CST 2023 aarch64`
- `/proc/kallsyms`: `ffffffc0003f8158 T switch_brg_init`（**built-in，无模块标签**）
  ⇒ file offset = `0x3f8158 − 0x80000 = 0x378158`，**正是 §2 逐条反汇编的那个函数** ⇒ `k0.bin` 就是当前运行内核。
- 同表另有 `ffffffbffc0c6340 t tm_switch_brg_initial [tm]` ⇒ **第二级配置者在 `tm.ko`**，
  与 `tm_pp_cla_initial`（把 `CFG0` 由 `0x3812` 覆写为 `0x1812`）成对。
- `[switch]` 符号 2245 个 ⇒ `switch.ko` 模块同时提供 API 层。

### 13.1 `tm_switch_brg_initial`@`tm.ko:0x5fff8` 调用的具名原语（SKD848 tm.ko 同框架）

| 调用 | 原语 @ tm.ko | 语义（待逐位确认） |
|---|---|---|
| 逐口循环 `w1=1` | `sbrg_set_pt_transfer_en`@`0x205f8` | **每端口转发使能** ← 极可能即 `0x1c1c0`（OEM `0x3ff` 10 口全开 vs 上游 `0xff` 8 口） |
| `w0=1` | `sbrg_set_macaddr_age_en`@`0x20b30` | MAC 老化使能 |
| `w0=1` | `sbrg_set_globle_mirror_en`@`0x23f08` | 全局镜像使能 |
| `w0=1` | `sbrg_set_hash_collision_pktdeal`@`0x20ff8` | **FDB 哈希冲突处理** |
| 逐口 `(port,0/1,0)` | `tm_vlan_check_ena_set`@`0x5ff50` | 每口 VLAN 检查使能 |
| 逐口 | `sbrg_set_irq_en_mask`@`0x20570` | **BRG 中断掩码** ← 即 §3.1 已证的 `0x1c050`（OEM 运行态 `0xa`） |
| `w0=1` | `sbrg_set_multicst_md`@`0x269c0` | **组播模式**（组播/广播泛洪行为） |
| `w0=1` | `sbrg_set_table_sel`@`0x236f8` | 表选择 |
| `w0=0x00213600` | `sbrg_set_srcaddr_aging_cycle`@`0x222d0` | 源地址老化周期 |
| 逐口 `w1=1` | `sbrg_set_pt_smac_look_en`@`0x21580` | **每口 SMAC 查表使能** |

⇒ **这才是动态参数的定义层**：内核 `switch_brg_init` 只给固定形式，`tm.ko` 的 `tm_switch_brg_initial`
  用一组具名 `sbrg_*` 原语按端口/配置改写，得到 §12 的运行态。
⇒ 语义获取方式从"猜常量"变成"读具名原语的位操作"，可逐个证明。

## 14. `sbrg_*` 原语的两个统一机制（10:17）

### 14.1 全部经 `tmOnuRegWrite(idx, …)` 索引表下发

- `sbrg_set_irq_en_mask`@`0x20570`：`w0=0x25(37), w1=port, w2=0, w4=1` → `bl 0x541e8 <tmOnuRegWrite>`
- `sbrg_set_macaddr_age_en`@`0x20b30`：`w0=0x3(3), w1=val, w2=0, w4=1` → 同一函数
- `sbrg_set_pt_transfer_en`@`0x205f8` / `sbrg_set_pt_smac_look_en`@`0x21580`：先校验 `port ≤ 9 && val ≤ 1`，
  再查 `[x20]` 的**芯片代际号**（`cmp #0x6`，`≤6` 才走下发路径）后进入同一 `tmOnuRegWrite` 通路。

⇒ 原语不直接写 MMIO，而是**用小整数索引查一张寄存器描述表**（索引 → 偏移/移位/掩码/值）。
⇒ **这张表才是"动态参数定义"的载体**，也是 §12 运行态与 §2 init 立即数产生差异的机制。
⇒ 下一步：在 `tm.ko` 里定位 `tmOnuRegWrite`@`0x541e8` 的表基址与条目结构，把索引 `37 / 3 / …` 解成寄存器。

### 14.2 `sbrg_change_portmask`@`0x205e0` = 端口掩码循环左移 1

```
w2 = (x >> 0) & 1  << 7          # ubfiz w2, x, #7, #1
w1 = (x >> 1) & 0x7f             # ubfx  x1, x, #1, #7
w1 = w2 | w1
x  = x & 0x300                   # 保留 bit8/bit9
return w1 | x
```
即 **低 8 位循环左移 1 位，bit[9:8] 原样保留**。
⇒ 硬件端口掩码的位序与逻辑端口号之间存在这个固定旋转；
  这解释了 OEM ISOLATE 运行态（`39E 39D 39B 397 38F 39F …`）为何"看着不像"直觉掩码，
  也说明 `tm_port_isolate_set` 里那句 `mvn w0, port` 之后必须先过 `change_portmask` 再落寄存器。

## 15. 寄存器描述表结构 + SKD849 根文件系统位置（10:28）

### 15.1 表查找与条目布局（`tmOnuGlbRegValidation`@`tm.ko:0x540f8`）

线性遍历：`ldrh w1,[x4,x6]` 与索引比较；命中后校验：
```
[e+0]  u16  索引/寄存器 ID        （与 tmOnuRegWrite 的 w0 比较，如 37、3）
[e+4]  u32  类型/方向            （1=读向, 2=写向；由 tmOnuRegWrite 传的 w3=2 校验）
[e+8]  u32  基偏移
[e+12] u32  值或掩码
[e+16] u16  移位
[e+18] u16  上限/端口数          （与 port 比较：b.cc → 越界拒绝）
[e+20] u32  步长
[e+24] u32  附加
```
`tmOnuRegWrite` 侧：`madd w20, port, [e+20], [e+8]` 算寄存器地址，`lsl w1, [e+12], [e+16]` 做字段放置。
⇒ **一个索引 = 一个可编程字段（基址+步长+移位+上限）**，端口维度的差异由 `[e+20]` 步长承载。
⇒ 这就是 OEM 的"动态参数"机制：`switch_brg_init` 只给内核侧固定形式，
  `tm_switch_brg_initial` 通过这张表按端口/代际改写，得到 §12 的运行态。

### 15.2 SKD849 根文件系统不在 mtd3（实测，纠正我上一条的含糊）

- `k0.bin` 内 `__initramfs_start` @ file `0x753fb8`（=7684536），镜像总长 8,239,968
  ⇒ 尾部仅 **555,432 B**，装不下 `/kmodule` 里 27MB 级的模块集；且该处 gzip 流 `gunzip` 产出 0 字节（是内核内嵌小 stub）。
- `mtd3-kernel0.bin` FIT magic `d00dfeed` @ `480`。
- `mtd10-osgi.bin` / `mtd9-phoneapp.bin` 首 4 字节 `8519 01e0` = **JFFS2**（0x1985 LE）；
  `mtd4/mtd11/mtd14` 全 `ff`（空）。
⇒ SKD849 的 `/kmodule` 应在别处（JFFS2 分区或另一 rootfs 挂载），需从 mtd0 全盘或设备侧定位；
  但按 §15.1 的"固定代码同框架"原则，描述表结构用 SKD848 tm.ko 已解出，SKD849 侧只需**用在线寄存器实测值复核**（§12 已做，与 SKD848 逐字节一致）。

## 16. 描述表实例化（10:33，SKD848 tm.ko）

寻址方式（`tmOnuGlbRegValidation`@`0x540f8` 头三条指令实证）：
```
mov  w6, #0x1c          ; 条目定长 28 字节
umull x6, w0, w6        ; idx * 28
add  x5, x4, x6         ; entry = base + idx*28      ← 直接寻址，非线性搜索
ldrh w1,[x4,x6]; cmp w0,w1  ; [e+0] 必须 == idx（自校验/有效性）
```

`tm.ko` 内按该特征（28 字节步长 + u16 ID 递增）扫出 **10 张表**：
`0x10fcb8`(22) `0x112948`(51) `0x112ef8`(40) `0x113d78`(20) `0x117660`(20)
`0x117c40`(27) `0x117fa0`(46) `0x119aa0`(24) `0x119f18`(31) `0x11ab00`(91)

同时含 `idx=3`(`sbrg_set_macaddr_age_en`) 与 `idx=37`(`sbrg_set_irq_en_mask`) 的候选表：

| 表 @file | 条数 | idx3 | idx37 |
|---|---|---|---|
| `0x112948` | 51 | `type=3 base=0xa01a val=0x3f shift=1 max=0 stride=0` | `type=1 base=0xa060 val=0x1 shift=2` |
| `0x117fa0` | 46 | `type=3 base=0x5020 val=0x7 shift=6 max=10 stride=0x2` | `type=3 base=0x5009 val=0x1 shift=7` |
| `0x112ef8` | 40 | `type=3 base=0x110 val=0xffff max=8 stride=1` | `type=3 base=0x120 val=0xffffffff max=8 stride=1` |

- `0x117fa0` 的 `idx3` 带 **`max=10`**，与 BRG 端口数（ISOLATE 有 10 项）吻合，形态上最像 `sbrg_*` 所用表。
- **未证明**：`base` 字段（`0x5020` / `0x5009` / `0xa01a` / `0x110`）的编码含义（块号+偏移？移位后的字地址？），
  以及 `type` 1/2/3 的确切语义。⇒ 不得据此改码；需从 `tmOnuRegWrite` 后续指令把 `base` 转成 MMIO 地址的那一步逆出来。
- 已知锚点可用于反向校验：`0x1c050` = BRG 中断掩码（§3.1 指令级证明），故 `idx=37` 解出的 MMIO 必须等于 `SW+0x1c050`。

## 17. 【闭环】`sbragRegTable` 解出，`reg×4` = SW 偏移（10:38）

### 17.1 换算链（每跳都有指令级证据）

```
sbrg_set_*(port,val)
  → tmOnuRegWrite(idx, val, 0, tablePtr, block)          # tablePtr 由重定位给出
      → tmOnuGlbRegValidation(idx,...)                   # entry = table + idx*28, [e+0]==idx 自校验
      → reg = madd(w2, [e+20], [e+8])                    # w2=0 ⇒ reg = [e+8]
      → fpga_read_reg(reg, block, w22) / fpga_write_reg(...)
          block: 0=PP 1=SW 2=GMAC 3=XGMAC 4=PON 5=EMAC 6=XEUMAC 7=XEDMAC 8=PON_CRM 9=PON_LPM
          fpga_sw_read_reg: ubfiz x0,x0,#2,#32 → MMIO = SW_base + reg*4
      → 读改写: new = (old & ~([e+12]<<[e+16])) | ((val & [e+12])<<[e+16])
```
⇒ **`[e+8]` 是字索引，×4 得 SW 域偏移；`[e+12]`=字段掩码；`[e+16]`=移位；`[e+20]`=端口步长；`[e+18]`=端口上限。**

### 17.2 表符号定位（纠正 §16 的误命中）

- `sbrg_*` 里的 `ldr x3, 0x205c8` → 重定位 `R_AARCH64_ABS64 .data+0x47e8` = **`sbragRegTable`**（file `0x114390`）。
- 同族表全部存在（每块一张）：`bmuRegTable` `claRegTable` `dmaRegTable` `dopcRegTable` `PPGlbRegTable`
  `TmGlbRegTable` `UschRegTable` `QmgRegTable` `RedRegTable` `UadmRegTable` `UopcRegTable` `upaRegTable` `pppmRegTable` `sbragRegTable`。
- 源路径由 `SDK_TAG_21___kmodule_sdk_9131XX_tm_switch_src_sw_brg_c` 暴露：**`sdk_9131XX/tm_switch/src/sw_brg.c`**。
- **§16 那 10 张"表"是特征扫描误命中**（其 `reg` 字段全是 `0x0..0xd1` 小值，对不上任何 SW 偏移）。教训：找表要用**重定位/符号**，不要用字节特征猜。

### 17.3 `sbragRegTable` 前 10 条实测解码

| idx | `reg` | **MMIO** | 掩码 | 移位 | 端口步长 |
|---|---|---|---|---|---|
| 0 | `0x7001` | **`SW+0x1c004`** | `0x3ff` | 0 | 0 |
| 1 | `0x7001` | `SW+0x1c004` | `0x3ff` | 10 | 0 |
| 2 | `0x7001` | `SW+0x1c004` | `0x1` | 20 | 0 |
| 3 | `0x7001` | `SW+0x1c004` | `0x1` | **21** | 0 |
| 4 | `0x7001` | `SW+0x1c004` | `0x3ff` | 22 | 0 |
| 5 | `0x7002` | **`SW+0x1c008`** | `0x1` | 20 | 0 |
| 6 | `0x7002` | `SW+0x1c008` | `0x3ff` | 0 | 0 |
| 7 | `0x7002` | `SW+0x1c008` | `0x3ff` | 10 | 0 |
| 8 | `0x7002` | `SW+0x1c008` | `0x1` | 21 | 0 |
| 9 | `0x7002` | `SW+0x1c008` | `0x1` | 23 | 0 |

- 锚点自洽：`sbrg_set_macaddr_age_en` 用 **idx=3** → `SW+0x1c004` bit21 ✓（在 BRG_EN 内，语义合理）。
- **直接解释 §12 的 `1c008: 0x260000 → 0x3fffff`**：`0x3fffff` = bits[21:0] 全开，正是 idx6(bits[9:0]) + idx7(bits[19:10]) + idx8(bit21) 逐字段改写的结果；
  而 `1c004: 0x2003ff → 0x2083ff` 多出的是 **bit19**，落在 idx1 的 bits[19:10] 字段内 ⇒ 由 `tm_switch_brg_initial` 经该表写入，**不是内核 init 常量**。
- 待办：idx10 起 ID 不连续（我按 28 步长解析到 idx9 后 id 归 0），需确认 `sbragRegTable` 实际条目数/是否存在分段，
  才能解出 `sbrg_set_irq_en_mask` 的 **idx=37**（预期 `reg=0x7014` → `SW+0x1c050`，与 §3.1 已证的 IRQ 掩码吻合，可作二次锚点）。

## 18. `sbragRegTable` 条目数随构建变化（10:43）

SKD848 `tm.ko` 的 `sbragRegTable`（file `0x114390`）原始字节确认：**只有 idx0–9 十条，idx10 起全零**。
但同版本 `sbrg_set_irq_en_mask`@`0x20570` 请求 **idx=37** ⇒ 越界。

结论（有依据）：
- 该描述表**条目数不是跨设备恒定的**，属于随 SDK 版本/机型配置变化的部分；
  因此 §17 解出的 idx0–9 只能代表 SKD848 这份构建，**不能当作 SKD849 的完整映射**。
- 要拿到 SKD849 的 `sbragRegTable`（含 idx=37 → 预期 `reg=0x7014` = `SW+0x1c050`），
  **必须解出 SKD849 自己的 `tm.ko`**（设备 `/kmodule/tm.ko` = 2,538,240 B；SKD848 版是 2,542,392 B，大小不同也印证版本差异）。
- 这不违背"同一套框架"：框架/换算链一致（§17.1 已证），**表内容随构建不同**——正是你说的"动态参数"。

### 18.1 SKD849 tm.ko 获取路径（自查，不再问）

已排除：`mtd3-kernel0.bin` 的 initramfs 尾部仅 555,432 B，装不下 27MB 模块（§15.2）。
待试：
1. `mtd0-whole_flash.bin`（268,435,456 B）全盘内搜 `vmlinux`/gzip/cpio 段，找 rootfs 镜像（原厂 rootfs 可能在 kernel 分区的 FIT 另一 image 里，`d00dfeed@480`）。
2. 解析 `mtd3` 的 **FIT 结构**（`d00dfeed@480`）列出全部 image —— 若有 `rootfs`/`ramdisk` image 直接取。
3. JFFS2 分区 `mtd10-osgi` / `mtd9-phoneapp` 用 `jeffs2dump`/python 解析。
4. 设备侧 `tftp put`（tftpd64 需允许写入；此前报 `Access violation`，可改试指定远名 `-r`）。


## 19. 更正 §18 + SKD849 rootfs 解包成功（10:45）

### 19.1 SKD849 原厂 rootfs 在 mtd3 的 FIT 内，已完整解出

- `mtd3-kernel0.bin` @480 = vendor FIT，totalsize 28,100,487。标准 `fdtdump`/`dtc` 不在，且该 FIT 是定制布局
  （`off_struct=56 off_strings=28099908 size_struct=28099852`，手写解析在根节点后遇 `0x300` token 中止）⇒ **改用内嵌压缩签名扫描**：
  `gzip` 命中 2 处 = **248**（内核，→ `k0.bin`）与 **3,805,908**（rootfs）。
- 解 `3805908` 处 gzip → **68,831,232 B**，首 6 字节 `070701` = cpio newc ⇒ 完整 initramfs。
- `cpio -idm` 解到 `/home/work/tmp/skd849-rootfs/`，`kmodule/*.ko` 全套 27 个，
  与设备 `ls -la /kmodule` 逐字节对上：`tm.ko` 2,538,240、`switch.ko` 246,688、`ffe.ko` 185,064、
  `bspdriver.ko` 184,264、`mt7916_ap.ko` 9,608,672、`upload.ko` 18,352、`download.ko` 28,680、
  `upload_optimize.ko` 34,592、`wan_bridge.ko` 81,064、`iprt.ko` 26,336、`netdriver.ko` 43,800、`multicast.ko` 227,136。

### 19.2 撤回 §18 的"条目数随构建变化"

SKD849 `sbragRegTable`（`.data+0x4800`）与 SKD848（`.data+0x47e8`）**条目数都是 10、逐值完全相同**。
⇒ `sbrg_set_irq_en_mask` 请求 idx=37 在**两份构建里都越界**，结合 `tmOnuGlbRegValidation` 的 `[e+0]==idx` 自校验，
   该调用只会返回失败、不写寄存器 ⇒ **`sbrg_set_irq_en_mask` 是死代码**，不能当作 `0x1c050` 的配置来源。
⇒ `0x1c050` 的写入者仍未定位（此前 §3.1 只证明了它的**读侧**语义 = BRG 中断掩码）。

### 19.3 §17.3 的解码经 SKD849 复核成立（保留）

用 SKD849 自己的表验证 OEM 运行态：
- `SW+0x1c008` 运行态 `0x3fffff` = idx6(bits[9:0]=0x3ff) | idx7(bits[19:10]=0x3ff) | idx5(bit20) | idx8(bit21) ✓ 精确吻合。
- `SW+0x1c004` 运行态 `0x2083ff` = bits[9:0]=0x3ff(idx0) + idx1 字段(bits[19:10]) 内 bit11/bit19 + **bit21 = idx3(`macaddr_age_en`) ✓**。
⇒ 描述表换算链（`MMIO = SW + reg*4`、掩码/移位语义）经两台设备双向验证，机制可信。


## 20. 【突破】`sbragRegTable` 全 81 条解出，BRG 寄存器索引表完整（10:52）

> 更正 §19.2：上一条"只有 10 条 / `sbrg_set_irq_en_mask` 是死代码"是**错的**——
> 根因是我解析 `objdump -t` 时列数搞错（`g O .data` 是 6 列），漏掉了符号 size 字段。
> 实际 `sbragRegTable` size = `0x8dc` = 2268 = **81 条 × 28 字节**，ID 连续 0..80。

### 20.1 锚点预测命中

| idx | MMIO | 掩码 | 移位 | max | stride | 含义 |
|---|---|---|---|---|---|---|
| 0–4 | `SW+0x1c004` BRG_EN | `0x3ff`/`0x3ff`/`0x1`/`0x1`/`0x3ff` | 0/10/20/**21**/22 | | | 端口使能[9:0]、[19:10]、bit20、**`macaddr_age_en`=bit21**、[31:22] |
| 5–9 | `SW+0x1c008` | `0x1`/`0x3ff`/`0x3ff`/`0x1`/`0x1` | 20/0/10/21/23 | | | |
| **27/28** | **`SW+0x1c1c0`** | `0x3ff` / `0x3ff` | 0 / 10 | | | **两个 10 位字段** ← OEM `0x3ff` vs 上游 `0xff` 之所在 |
| **37** | **`SW+0x1c050`** | **`0xf`** | 0 | | | **BRG IRQ 掩码 bits[3:0]**（§3.1 读侧证明 + 此处写侧命中，双向闭环） |
| 42/52/45 | `SW+0x1c2c0` | `0x3ff`/`0x3ff`/`0x3ff` | 0/10/20 | | | |
| 49 | `SW+0x1c304` | `0x3ff` | 0 | | | |
| 50/51 | `SW+0x1c340` | `0x3ff`/`0xfffff` | 0/10 | | | |
| 53 | `SW+0x1c344` | `0x3ff` | 0 | | | |
| 54 | `SW+0x1c380` | `0x3ff` | 0 | | | |
| **55** | **`SW+0x1c3c0`** | **`0x3ff`** | 0 | **10** | **0x1** | **ISOLATE 端口掩码数组：10 端口 × 每端口 1 字 ⇒ `0x1c3c0 + p*4` 由描述表证明** |

### 20.2 意义

- `0x1c050` 写侧 = idx37（`sbrg_set_irq_en_mask`），与 §3.1 从 `switch_brg_int` 推出的"BRG 中断掩码"读侧语义**完全一致** ⇒ 描述表换算链（`MMIO = SW + reg*4`、`[e+12]`掩码、`[e+16]`移位、`[e+18]`端口上限、`[e+20]`端口步长）**双向验证通过**。
- ISOLATE 的 `max=10 / stride=1` 从表里直接给出，不再是"我从运行态反推的经验公式"。
- OEM 运行态 `1c050=0xa` 落在 `val=0xf` 的 4 位字段内 ✓；`1c1c0=0x3ff` 落在 idx27 的 10 位字段内 ✓；
  `1c304/1c344/1c380` 运行态 `0/0/1` 都落在各自 `0x3ff` 字段内 ⇒ §12 的差异全部可用该表逐字段解释。
- ⇒ **BRG 块的"索引→寄存器"清单已完整**，可作为重建实现的依据层。剩余：`claRegTable`（L3）与 `hff_entry_use`/`csp_Hff_*`（HFF 表项格式）。


## 21. `sbragRegTable` 全清单入库（10:57）

完整 81 条导出到 **`docs/SKD849-SBRAG-REGTABLE.txt`**（来源：SKD849 自己的 `tm.ko`，file `0x114ca8`，size `0x8dc`）。

- 覆盖 **37 个不同 SW 寄存器**：
  `1c004 1c008 1c014 1c018 1c01c 1c020 1c024 1c050 1c180 1c184 1c188 1c190 1c1c0 1c1c4 1c1d4 1c200 1c2c0 1c2d4 1c2d8 1c300 1c304 1c340 1c344 1c380 1c3c0 1c630 1c634 1c638 1c63c 1c640 1c670 1c730 1c800 1c8c0 1ccd4 1ccd8`
- **带端口上限（`max>0`）的数组条目**——这些是"每端口一条"的硬件表，L2 重建的关键：

| idx | MMIO | 掩码 | max | stride | 备注 |
|---|---|---|---|---|---|
| 17 | `0x1c01c` | `0xffffffff` | 3 | 1 | BRG RAM 数据口（§4 的 `1c01c/20/24`） |
| **40** | **`0x1c1d4`** | **`0x7fff`** | **10** | 1 | 10 端口数组，15 位 |
| **41** | **`0x1c200`** | **`0x7fff`** | **10** | 1 | 10 端口数组，**type=1** |
| **46** | **`0x1c2d8`** | **`0x3ff`** | **10** | 1 | 10 端口数组，10 位 |
| **55** | **`0x1c3c0`** | **`0x3ff`** | **10** | 1 | ISOLATE（已证） |
| 70/71 | `0x1c670`/`0x1c730` | `0xfffffffc` | 48 | 1 | |
| 72 | `0x1c800` | `0x7ff` | 48 | 1 | |
| 73 | `0x1c8c0` | `0xff` | 48 | 1 | |

⇒ 除 ISOLATE 外，BRG 还有 **3 张 10 端口表**（`1c1d4`/`1c200`/`1c2d8`）与 **4 张 48 项表**。
  10 = BRG 端口数（UNI1-4、port0/CPU、IDM8/9 等），这些极可能对应每端口学习使能 / 泛洪使能 / 查表使能。
⇒ 下一步：把 `sbrg_set_*` 具名函数逐个映射到 idx，即可**用函数名直接确定每张表的语义**（不再靠猜）。


## 22. 【核心成果】`sbrg_*` 函数名 → idx → 寄存器/位域 全映射（10:57）

完整清单入库 **`docs/SKD849-SBRAG-API-MAP.txt`**（78 行映射，来源 SKD849 `tm.ko`）。
方法：扫 `bl <tmOnuRegWrite>` 前最近的 `mov w0,#idx`，再查 `sbragRegTable[idx]`。

### 22.1 L2 硬件转发的关键项（现在都有名字了）

| 函数 | idx | 寄存器 | 位域 | OEM 运行态 | 上游 | 判定 |
|---|---|---|---|---|---|---|
| `sbrg_set_pt_transfer_en` | 0 | `0x1c004` | bits[9:0] | `0x2083ff`→`0x3ff` | `0x3ff` | 同 |
| `sbrg_set_pt_macaddr_clr` | 2 | `0x1c004` | bit20 | | | |
| `sbrg_set_macaddr_age_en` | 3 | `0x1c004` | bit21 | bit21=1 | | |
| `sbrg_set_pt_learn_limit_en` | 4 | `0x1c004` | bits[31:22] | | | |
| `sbrg_set_hash_collision_pktdeal` | 5 | `0x1c008` | bit20 | | | |
| `sbrg_set_inport_vl_chk_en` | 6 | `0x1c008` | bits[9:0] | `0x3fffff` | `0x260000` | **不同** |
| `sbrg_set_outport_vl_chk_en` | 7 | `0x1c008` | bits[19:10] | 同上 | | |
| `sbrg_set_from_cpu_chk_en` | 8 | `0x1c008` | bit21 | | | |
| `sbrg_set_stat_clean_en` | 9 | `0x1c008` | bit23 | | | |
| **`sbrg_set_indreg_cmd`** | 14 | **`0x1c014`** | **`0x8fc00fff`** | | | **掩码 `0x8fc00fff` 正好 = bit27(读向) + ram_id bits[26:22] + addr bits[9:0]** ⇒ §4 的 BRG RAM 访问契约**被描述表独立证实** |
| `sbrg_set_ind_access_data` | 17 | `0x1c01c` | 全 32 位, **max=3** | | | RAM 数据口 3 个 |
| `sbrg_set_hash_mode` | 18 | `0x1c180` | bit3 | | | |
| `sbrg_set_multi_vlan_mode` | 19 | `0x1c180` | bit2 | | | |
| `sbrg_set_macaddr_exchange_md` | 20 | `0x1c180` | bit0 | | | |
| **`sbrg_set_multicst_md`** | 21 | `0x1c180` | **bit1** | | | **组播模式** |
| `sbrg_set_multicst_mac_vlan_md` | 22 | `0x1c180` | bit4 | | | |
| `sbrg_set_multicst_mac_hash_md` | 23 | `0x1c180` | bit5 | | | |
| **`sbrg_set_table_sel`** | 24 | **`0x1c184`** | `0x3` | 1 | 1 | **FDB 深度选择**（§4 的 `0x1c184&3` 索引得证） |
| `sbrg_set_srcaddr_aging_cycle` | 25 | `0x1c188` | 全 32 位 | 622 | 225 | 老化 |
| **`sbrg_set_pt_smac_look_en`** | **27** | **`0x1c1c0`** | **bits[9:0]** | **`0x3ff`** | **`0xff`** | **每端口 SA/MAC 查表使能 ⇒ 上游缺 bit8/bit9 = IDM/Wi-Fi 口被排除** |
| `sbrg_set_pt_smac_lookfail_pktdeal` | 28 | `0x1c1c0` | bits[19:10] | | | SA 查表失败动作 |
| **`sbrg_set_pt_learn_mode`** | **36** | **`0x1c1c4`** | **bits[1:0]** (`0x3`) | `0x55555` | `0x55555` | 学习模式 |
| `sbrg_set_irq_en_mask` | 37 | `0x1c050` | `0xf` | `0xa` | `0xf` | BRG 中断掩码（§3.1 读侧 + 此处写侧闭环） |
| **`sbrg_set_macaddr_ln_num_limit`** | **40** | **`0x1c1d4`** | `0x7fff`, **max=10** | | | **每端口学习条目上限** |
| **`sbrg_set_pt_da_lookup_en`** | **42** | **`0x1c2c0`** | **bits[9:0]** | **`0x3ff`** | **`0x3fe`** | **每端口 DA 查表使能 ⇒ 上游 bit0 被清** |
| `sbrg_set_multicst_transmit_ctrl` | 43 | `0x1c2d4` | `0xfffff` | | | |
| `sbrg_set_unknown_multicst_pktdeal` | 44 | `0x1c2d4` | bits[31:20] | | | |
| **`sbrg_set_unknown_multicst_fwd`** | **45** | **`0x1c2c0`** | **bits[29:20]** | **`0x3ff`** | | **未知组播转发使能** |
| **`sbrg_set_unkmul_flood_portmask`** | **46** | **`0x1c2d8`** | `0x3ff`, **max=10** | | | **每端口未知组播泛洪端口掩码** |
| `sbrg_set_brdcst_fld_en` / `_fwd_en` | 47/48 | `0x1c300` | bits[9:0] / [19:10] | `0x7ff` | `0xffffff` | 广播泛洪/转发 |
| `sbrg_set_pon_brdcst_flood_portmask` | 49 | `0x1c304` | `0x3ff` | `0` | `0x3ff` | PON 广播泛洪端口掩码 |
| **`sbrg_set_unknown_unicst_transmit_ctrl`** | **50** | **`0x1c340`** | **bits[9:0]** | **`0x155557ff`** | **`0x3d5ff7ff`** | **未知单播转发控制** |
| `sbrg_set_unknown_unicst_pktdeal` | 51 | `0x1c340` | bits[29:10] (`0xfffff`) | | | 未知单播处理 |
| **`sbrg_set_unknown_unicst_fwd`** | **52** | **`0x1c2c0`** | **bits[19:10]** | | | **未知单播转发使能** |
| `sbrg_pon_unkuni_flood_portmask` | 53 | `0x1c344` | `0x3ff` | `0` | `0x1e` | PON 未知单播泛洪掩码 |
| `sbrg_set_pt_tls` | 54 | `0x1c380` | `0x3ff` | `1` | `0x31f` | 端口 STP/TLS |
| **`sbrg_set_isolate_pt_cfg`** | **55** | **`0x1c3c0`** | `0x3ff`, **max=10** | `39E 39D 39B 397 38F 39F 39F 31F 39F 39F` | bit0 已清 | **ISOLATE 端口隔离矩阵** |
| `sbrg_add_vltbl` | 74 | `0x1c01c` | | | | VLAN 表写入（经 RAM 间接口） |

### 22.2 由此得到的 L2 结论（可证明，非猜测）

1. **上游把 Wi-Fi 排除在硬件查表之外**：`sbrg_set_pt_smac_look_en`(idx27, `0x1c1c0` bits[9:0]) OEM=`0x3ff` 十口全开，
   上游=`0xff` 只开 8 口 ⇒ **IDM 口 8/9 不参与 MAC 查表**，Wi-Fi 帧无法在 BRG 内转发。
2. **`sbrg_set_pt_da_lookup_en`(idx42, `0x1c2c0` bits[9:0])** OEM=`0x3ff`，上游 `0xfffffcfe` 的低 10 位=`0x3fe` ⇒ **port0 DA 查表被关**。
3. 未知单播/组播的转发使能与泛洪端口掩码是**独立三件套**：`1c2c0[19:10]`(unkuni fwd)、`1c2c0[29:20]`(unkmul fwd)、
   `1c2d8`(每口 unkmul 泛洪掩码)、`1c340`(unkuni 控制) —— 上游这几处取值与 OEM 全不同。
4. `0x1c014` 的字段掩码 `0x8fc00fff` **独立证实** §4 我纠正过的 BRG RAM 访问编码（bit27 读向、ram_id bits[26:22]、addr bits[9:0]）。
5. `0x1c184` = `sbrg_set_table_sel`（FDB 深度选择，2 位）⇒ §4 用 `0x1c184&3` 查深度表的做法得证。

⇒ **依据层已经齐了**：BRG 侧每个可控位都有函数名、寄存器、位域、端口上限。
  下一步据此设计 L2 实现（打开 IDM 口的 SA/DA 查表 + 配未知单播动作 + ISOLATE/泛洪掩码），
  并解 `claRegTable` 与 HFF 表项格式做 L3。


## 23. 原厂 BRG 配置配方 + switch 初始化全序（11:08，SKD849 `tm.ko`）

`tm_switch_brg_initial`@`tm.ko:0x60340` 实际调用序列（扫 `bl` 前的 `mov wN,#imm` 还原参数；
`w0=None` 表示该参数由循环变量/寄存器传入，即**逐端口循环**）：

```
sbrg_set_pt_transfer_en(port, 1)              # 逐端口循环 → 0x1c004 bits[9:0] 全开
sbrg_set_macaddr_age_en(1)                    # 0x1c004 bit21
sbrg_set_globle_mirror_en(1)                  # 0x1c630 bit8
sbrg_set_hash_collision_pktdeal(1)            # 0x1c008 bit20
tm_vlan_check_ena_set(port, 0, 0)             # 逐端口
tm_vlan_check_ena_set(port, 1, 0)             # 逐端口
sbrg_set_irq_en_mask(port)                    # 0x1c050 bits[3:0]
sbrg_set_multicst_md(1)                       # 0x1c180 bit1
sbrg_set_table_sel(1)                         # 0x1c184 = 1 → FDB 深度 256/ram（与我们实测一致）
sbrg_set_srcaddr_aging_cycle(6912)            # 6912 = 0x1B00 → 0x1c188
sbrg_set_pt_smac_look_en(port, 1)             # 逐端口 → 0x1c1c0 bits[9:0] 全开 ★
sbrg_set_pt_smac_lookfail_pktdeal(port, 0)    # 0x1c1c0 bits[19:10] = 0
sbrg_set_pt_learn_mode(0)                     # 0x1c1c4 bits[1:0]
sbrg_set_srcaddr_aging_cycle(1)
sbrg_set_stat_clean_en(1) / sbrg_set_stat_clean_en(0)   # 0x1c008 bit23
sbrg_set_srcaddr_aging_cycle(6912)
sbrg_set_pt_learn_mode(1)
sbrg_set_pt_da_lookup_en(port, 1)             # 逐端口 → 0x1c2c0 bits[9:0] 全开 ★
sbrg_set_unknown_unicst_fwd(port, 0)          # 0x1c2c0 bits[19:10]
sbrg_set_unknown_multicst_fwd(port, 1)        # 0x1c2c0 bits[29:20]
sbrg_set_unknown_unicst_fwd(0, 1)
sbrg_set_pt_tls(0, 1) / sbrg_set_pt_tls(port, 0)        # 0x1c380
sbrg_set_isolate_pt_cfg(port, ...)            # 0x1c3c0 max=10
```

### 23.1 直接可执行的结论

★ **原厂对「每一个端口」都调用 `sbrg_set_pt_smac_look_en(port,1)` 与 `sbrg_set_pt_da_lookup_en(port,1)`**
（逐端口循环，端口数 = 描述表 `max=10`）。
⇒ 这解释了 §22 的实测差异（OEM `0x1c1c0=0x3ff` 十口全开 vs 上游 `0xff` 只八口）不是"常量抄错"，
  而是**上游的逐端口循环只覆盖 8 个端口，IDM 口 8/9 从未被使能查表**。
⇒ L2/Wi-Fi 硬件加速的第一个可证改动：**把 SMAC/DA 查表使能覆盖到端口 8/9**（`0x1c1c0 |= 0x300`，
  且 `0x1c2c0` bits[9:0] 保持全 1），其余位一律不动，作为单变量认证。

### 23.2 switch 初始化全序（同一函数体内后续调用点）

```
tm_switch_reg_initial → tm_switch_sdet_initial → tm_switch_sipc_initial → tm_switch_spa_initial
→ tm_switch_sadm_initial → tm_switch_brg_initial → tm_switch_sqmg_initial → tm_switch_ssch_initial
→ tm_switch_smac_initial → tm_switch_pm_initial → tm_switch_dpa_initial
```
⇒ 比记忆里"OEM 是 `tm_pp_initial` → `tm_switch_initial`"更细一层：BRG 在 **spa/sadm 之后、sqmg/ssch/smac 之前**。
⇒ 另有读侧 `sbrg_get_inport_vl_chk_en` / `sbrg_get_outport_vl_chk_en` 在初始化后被调用（回读校验）。


## 24. 【根因确认】连线在 Wi-Fi 驱动里，不在寄存器（12:41）

### 24.1 先记录一次重复错误

2026-12-29 已证「只改 BRG 寄存器/ISOLATE 单变量到顶，L2 仍全 CPU」，今天 11:28 又做了一次同类实验
（`8e6da3e` 改 `SW_BRG_CFG1C0 0xff→0x3ff`）。实测：
```
0x1c1c0 = 0x000003ff   ← 改动确实生效且未被覆盖
0x1c2c0 = 0x3ffffcfe   （未动）
3 秒计数：lan4 rx +169,888 / phy1-ap0 tx +169,903  → 仍 1:1
cpu0 irq jiffies +1798/3s，cpu1 irq 0
```
⇒ **第三次证明寄存器路线无效**。规则已写进记忆：**不再在上游驱动上做寄存器/使能位类尝试**；
  `0x1c1c0=0x3ff` 仅作为"与原厂一致的硬件状态"保留，不得当作 L2 修复尝试。

### 24.2 我上一条猜的 `idm_X/T_fwd_mode` 也是错的（证据否定）

`0x88ba60`/`0x88ba64` 的访问点**全部落在 setter/getter 自身**（`0x375194..0x375238`），
且 `idm_X/T_fwd_check`、`_mode_set`、`_disable` 在 `0x360000..0x37a000` 内**零调用者**，
模块侧除 `tm.ko: idm_stati` 外**无任何 `idm_*` 引用**
⇒ 这些 mode 口在本构建里是**死旋钮**，不是"IDM 交 CPU 还是交矩阵"的开关。**假设作废。**

### 24.3 真正的连线证据（决定性）

```
k0.bin 导出符号：R__ksymtab_wifi_fwd_Tx / wifi_fwd_Rx / wifi_fwd_cleanQ / wifi_fwd_TFlush / wifi_fwd_RFlush
                 R__ksymtab_idm_skb_recv / idm_recv_cmpl / idm_stati / idm_*_fwd_*
mt7916_ap.ko 未定义引用：wifi_fwd_Tx ×1, wifi_fwd_Rx ×1,
                         idm_skb* ×4, idm_hook* ×4,
                         switch_write, switch_tbl_to_fw, switch_parms_from_file,
                         Switch_Mode, Switch_En_Proc, switch_ch ×4
```
⇒ **原厂 Wi-Fi 驱动（mt7916_ap.ko）自己调用 `wifi_fwd_Tx/Rx` 把帧交给 IDM 环**，
  并带 `idm_hook`/`idm_skb` 交接机制与 `Switch_Mode`/`Switch_En_Proc` 开关。
⇒ 我们用的是**主线 mt76（mt7915e/mt7916）**，没有这套 hook ⇒ Wi-Fi 帧从不进入交换矩阵。
⇒ **这就是 L2/Wi-Fi 硬件加速无法靠寄存器实现的根本原因**，也解释了 2026-12-29 全部候选失败。

### 24.4 重建任务因此被精确定义

要让 Wi-Fi 吃上硬件加速，必须补的是**驱动间连线**，不是位：
1. 在 `zx279131-eth` 侧导出 `wifi_fwd_Tx/Rx` 等价的交接接口（IDM TX 环入队 + `idm_trigger_tx_irq`，§9.1 已反编译出完整流程）；
2. 在 mt76 侧加 hook：把已分类的 LAN 目的帧交给该接口（对应原厂 `idm_hook`/`idm_skb`）；
3. 配 BRG 侧每端口 SA/DA 查表与未知单播/组播动作（§22 的具名清单，作为**配套**而非主角）；
4. HFF/FFE 表项（§11）承接 L3。

---

## 25. 2026-12-30 12:45–13:35：L2/L3 无卸载的**直接原因**（实测定位，非推断）

用户强调"写代码前先看记忆，不要走老路"。本轮**不动寄存器**，只做定位取证，结论全部来自
设备 sysfs + 反汇编 + 符号，无一条推测。

### 25.1 设备现场读数（我们固件，`ssh -p 2323 root@192.168.66.124`）

```
/sys/kernel/debug/zx279131-pp/offload:
  enabled: 1  hw_cla_active: 0  dn_flows: 0
  pp_cla_cfg0: 0x00007812  cfg2: 0x7fff479e
  pp_cla_cfg1: 0x00000002  ttl_cfg: 0x00002075  oth_idx: 0x0000372d  outspace: 0x00000003
  cla_up_cnt: fwd=0 trap=112 drop=0     cla_dn_cnt: fwd=0 trap=0 drop=0
  pp_fwd_cnt: red_fwd=0 red_drop=1421 ...
  flows_active: 0 added: 0 deleted: 0 failed: 0 hw_bytes_total: 0
  idm_ready: 1  up_wifi_flows: 0  idm_rx: pkts=0 bytes=0 drops=6 unmapped=0
                                  idm_tx: pkts=0 bytes=0 drops=0
  wifi_slots:            ← 空
  active_flows:          ← 空
```
```
/sys/class/net: br-lan lan1..lan4 lo phy0-ap0 phy1-ap0 pon0
br-lan 成员：lan1 lan2 lan3 lan4 phy0-ap0 phy1-ap0
nft flowtable ft { devices = { lan1 lan2 lan3 lan4 pon0 } }  ← **不含 wifi 网口**
nft flowtable fb { devices = { lan1 lan2 lan3 lan4 } }
```
⇒ **`wifi_slots` 空 = `zx_pp_wifi_alloc_slot_locked()` 从未被调用**。这是零 Wi-Fi 卸载的第一现场。

### 25.2 `up_wifi_flows=0` 是自锁的闸门（代码级）

`zx279131_pp_offload.c`:
- `zx_pp_wifi_ingress()` 第 1 行：`if (likely(!atomic_read(&offload->up_wifi_flows))) return NF_ACCEPT;`
- `up_wifi_flows` 只在 `zx_pp_flow_replace()` 成功建流**之后**才 `atomic_inc`（第 1928 行），
  且要求 `entry->dir == ZX_PP_DIR_UP && !entry->is_bridge && entry->is_wifi_in`，
  而 `is_wifi_in` 又要求 `ctx->is_indr && in_port ∈ [0x10, 0x1f]`。
⇒ **先有流才挂钩，先挂钩才有流** → 死锁态。`up_wifi_flows=0` ⇒ ingress hook 永远第一行返回。

### 25.3 建流入口的 UNI↔UNI 分支显式拒绝（代码级，`zx_pp_flow_replace`）

```
} else {
    /* UNI<->UNI / Wi-Fi offload needs the ZWRT single-bank CLA layout;
     * PonWrt's dual-bank dir=UP/DN encoding stalls USCH/IDM. Keep on
     * kernel software offload until the table layout is ported properly. */
    ret = -EOPNOTSUPP;
    goto out_put_in;
}
```
⇒ L2 桥接 / LAN↔LAN / LAN↔Wi-Fi 的建流请求在此**无条件返回 `-EOPNOTSUPP`**。
  这与「L2 桥接全 CPU 硬扛」的实测完全对应，也是用户第 5 点说的
  "上游只实现了网口/wifi→pon 的 L3"。

### 25.4 flow_block 绑不上 wifi 网口的根因（模块级）

- `zx279131-eth` 的 `.ndo_setup_tc = zx279131_pp_setup_tc`（`zx279131_eth.c:1177`），
  `zx279131_pp_setup_tc()` 的入口门是 `zx_pp_map_in_port(eth, ndev, &dummy_port)`，
  wifi 网口不在 map 里 ⇒ 返回 `-EOPNOTSUPP`（那是给 lan/pon 用的绑定）。

  （注：`zx279131_pp_indr_setup_cb` 这条 **indr** 路径是专门接 wifi 网口的，
  它要求 `TC_SETUP_FT` 且 `zx_pp_is_wifi_netdev(dev)`，内部调
  `zx_pp_wifi_alloc_slot_locked(..., indr_bind=true)`。）

- 设备实读：`/lib/modules/<ver>/mt7915e.ko` 的 `strings | grep -c setup_tc` = **0**；
  `/proc/kallsyms` 只有 `t ieee80211_netdev_setup_tc [mac80211]`，
  `strings mac80211.ko | grep -i 'flow_block\|TC_SETUP_FT'` **无输出**。
⇒ **主线 mt7915e/mac80211 不带 `TC_SETUP_FT` 支持** ⇒ 内核的 `flow_indr_dev_register`
  永远不会回调 `zx_pp_indr_setup_cb` ⇒ `wifi_slots` 永远空。

### 25.5 原厂就是这个位置接的线（反汇编，决定性）

`/home/work/tmp/skd849-rootfs/kmodule/mt7916_ap.ko`：
```
U wifi_fwd_Tx          U wifi_fwd_Rx            U idm_skb_recv
T wifi_rx_for_idm_hook (0x16fbb8)
T wifi_tx_for_idm_hook (0x16fc3c)
T wlan_xmit_idm_hook   (0x172cc0)
O __ksymtab_idmdev     ← 模块导出的注册接口
`.rodata.str1.1`: "init the wifi hardware forward handler(to idm0)" / "(to idm1)"
```
- `wifi_rx_for_idm_hook(skb)` → `bl RtmpOsPktRcvHandle` → 返回 0；`skb==NULL` 返回 -1。
- `wifi_tx_for_idm_hook(skb)` → `bl rt28xx_packet_xmit`。
- `wlan_xmit_idm_hook(dev, skb)`：把 skb 交给 **`_wifi0_/wifi1_ unicast / mcast / bcast _xmit`**，
  并用 `wifi_tx_for_idm_hook` 的返回值表（`0x16fce0` 等 4 个指针槽，按 `0x4/0x6/0x2` 判）选路。
- 调用点：
  - `announce_802_3_packet()` → `bl wifi_fwd_Rx`（收到帧发给 IDM）
  - `rt28xx_send_packets()` 判 `skb[260] & 0x80`(bit7) → `bl wifi_fwd_Tx`（上行交 IDM TX 环）
- hook 指针表（重定位 R_AARCH64_ABS64）：`0x16f198/0x172048 = wlan_xmit_idm_hook`，
  `0x172058 = wifi_tx_for_idm_hook`，`0x172068 = wifi_rx_for_idm_hook`。

⇒ 原厂 **挂接线是 mt76 侧主动调内核导出的 `wifi_fwd_Tx/Rx`**，不是走 `TC_SETUP_FT`。
  我们主线 mt79xx 没有这段 ⇒ **不是寄存器问题，是缺这段连线**。

### 25.6 结论与下一步（可执行）

- **L2 断点的三处，按顺序**：
  1. `zx_pp_wifi_ingress` 的 `up_wifi_flows` 自锁闸门（先有流才挂钩）；
  2. `zx_pp_flow_replace` 的 UNI↔UNI `-EOPNOTSUPP`（上游自己写上"需要单 bank CLA 布局"）；
  3. 主线 mt7915e 无 `wifi_fwd_Tx/Rx` 等价 hook（§25.5 原厂有）。
- **任何一条单独修都不够**，因为 1 和 2 是同一套流表逻辑的两端。
- 真正要复现的原厂链路：**mt76 帧 → (hook) → IDM 环 → USCH/QMG → CLA 命中 → PON**，
  以及 L2 侧 **BRG FDB 直接转发**（不经过 CLA 流表）。
- **不再在 `zx279131_eth.c` 上改寄存器/使能位**（已三次证伪）。

---

## 26. 2026-12-30 14:05–14:30：`CFG2C0` 改动实测复核 —— 对 Wi-Fi 路径在原理上无效

### 26.1 改动确实生效（但**没解决问题**）

```
0x01c2c0 = 0x3ff007ff    ← commit a35b5b2 生效（连读两次一致，非暖机伪影）
0x01c1c0 = 0x000003ff    0x01c004 = 0x002003ff
0x01c340 = 0x3d5ff7ff    0x01c380 = 0x0000031f    0x01c300 = 0x000fffff
ISOLATE p0..9 = 39e 39c 39a 396 38e 39e 39e 31e 39e 39e
offload: hw_cla_active=0 flows_active=0 up_wifi_flows=0 wifi_slots 空
         idm_ready=1  idm_rx pkts=0  idm_tx pkts=0
```

### 26.2 用户测的到底是哪条路径（数字对上了，此前我判错了）

用户在 LuCI 截图看到的是 **LAN4 收 510.7 Mbps / 发 282.5 Mbps**，CPU0 96%。
设备实测：

```
phy1-ap0 rx_pkts = 3,436,159   ≈  lan4 tx_pkts = 3,436,465
phy1-ap0 tx_pkts = 6,125,370   ≈  lan4 rx_pkts = 6,125,194
lan1 rx=2349 / tx=17335   lan2/lan3/pon0 全 0   br-lan rx=15496 / tx=4768
bridge fdb show  → 空
/proc/interrupts: mt7915e=280,398(20s +6401)  zx279131-pp=31,238  zx279131-idm=0
```
⇒ **这是 `lan4 ↔ phy1-ap0`（Wi-Fi）的 L2 桥接**，不是 LAN↔LAN。
⇒ `zx279131-idm` 中断 0、`idm_rx` 0 ⇒ **Wi-Fi 帧全程走 CPU**（mt7915e 中断 20 秒涨 6401）。
⇒ Wi-Fi 是 **IDM 端口 8/9**，`wifi_slots` 一直是空，**从不进 BRG 转发通道**。

**结论：`a35b5b2`（`CFG2C0=0x3ff007ff`）对这条路径在原理上无效。**
它是「与原厂一致的硬件状态」，**不得当作 L2 修复尝试或成果**。

### 26.3 本轮又推翻了自己两条旧判断（必须记录，防重复）

1. **`SW_SMAC_PORT(p)+0x718 / +0x780` 不是有效的端口计数器偏移**：
   port1 读出来是 0，但 lan1 实际有 2349 rx / 17335 tx 包。该偏移是上游自己写的，
   **没有 OEM 依据**。
   ⇒ 12-29 那批「MIB port2 in 801384/out 530757、port3 in 4986363/out 2515146 →
      L2 桥接 100% 在 BRG 硬件直转，不经 PP/CLA」的推论，**建立在不可靠的寄存器上，需复核**。
   ⇒ 今后唯一口径：**`/sys/class/net/*/statistics` + `/proc/interrupts`**。

2. **`b9c2880` 清 ISOLATE bit0（12-29 实机认证过"消除周期波动"）可能是错的方向**：
   ISOLATE 与 OEM 的**唯一差异就是 bit0**（OEM p1..p9 全部含 bit0 = `39d/39b/397/38f/39f/39f/31f/39f/39f`）。
   清掉 bit0 后未知 DA 帧**没有 CPU 兜底**。**待复核，不擅改。**

### 26.4 当前唯一要做的三件事（第 3 次落到同一结论，说明它是真靶点）

Wi-Fi ↔ LAN 的 L2 桥接 = `phy1-ap0` 帧 → CPU（mt7915e）→ Linux bridge → lan4，全程无硬件。
缺的三件（与 §25 一致）：

1. `zx_pp_wifi_ingress()` 的 `up_wifi_flows` 自锁闸门（第一行就 `return NF_ACCEPT`）；
2. `zx_pp_flow_replace()` 的 UNI↔UNI `-EOPNOTSUPP` 分支；
3. 主线 `mt7915e` 没有 `TC_SETUP_FT`，也没有 `wifi_fwd_Tx/Rx` hook
   （原厂 `mt7916_ap.ko` 有：`wlan_xmit_idm_hook`@0x172cc0、`__ksymtab_idmdev`）。

**只改 BRG 寄存器对 Wi-Fi 路径在原理上无效** —— Wi-Fi 是 IDM 口，不在 BRG 转发通道里。
**不再做寄存器类尝试**（这是第 4 次得同一结论）。

---

## 27. 2026-12-30 14:30–15:10：读完全部文档/记忆后，重核 §11 的 HFF 链路（**发现 §11.1 不成立**）

用户要求「把文档和每日记忆全部读一遍再继续挖」。读完后重核 §11 的结论，发现**那条链路是错的**。

### 27.1 §11.1 的「HFF 硬件表项」链路不成立（证据）

§11.1 曾写：`收帧 → FFE 软件表(dev_node) → hff_entry_use → HFF 硬件表项 → 交换矩阵直转`。
本轮把 `hff_entry_use`@`ffe.ko:0x9648` 完整反汇编（33 条指令）后：

```
hff_entry_use(x0 = 表项节点):
  x1 = [.bss+0]                      # = &bss[0]
  x1 = [x1 + 0x130]                  # = g_hff_cb + 0x28（十进制 304 = 0x130）
  if (x1 == 0) goto out              # 钩子没注册就不做
  if ([x0+648] == 0) goto out        # 表项未"激活"就不做
  blr x1                             # 调钩子
  if ((w0 & 0xff) == 0) goto out
  [x0+0x2e0+56] = jiffies            # 只更新时间戳
out: return [x0+0x2e0+56]
```

⇒ **`hff_entry_use` 不写任何硬件**，它只做「调一个钩子 + 更新时间戳」。
⇒ 而且那个钩子（`g_hff_cb+0x28`）是 **`switch.ko` 的 `hf_query_l3_status`**（`zxic_Hff_Hook_Register`
   第 5 个参数 x4 → `g_hff_cb+40`；`hf_query_l3_status`@`switch.ko:0x1368` → `bl sw_acl_l3_hardfast_refresh_entry`）
   ⇒ **是 L3 的状态查询/刷新，不是 L2 表项写入**。
⇒ **§11.1 的「hff_entry_use → HFF 硬件表项 → L2 直转」不成立，撤回。**

### 27.2 `zxic_Hff_Hook_Register` 的 8 个钩子全部解出（`switch.ko:l3_hardfastReg`@0x1f70）

```
zxic_Hff_Hook_Register(x0..x7) 写 g_hff_cb+0/16/24/32/40/48/56/64（偏移 264/280/288/296/…）
  x0 = switch.ko .text+0x448    → g_hff_cb+0
  x1 = switch.ko .text+0x464    → g_hff_cb+16
  x2 = switch.ko .text+0x1f00   → g_hff_cb+24
  x3 = switch.ko .text+0x1530   → g_hff_cb+32
  x4 = switch.ko .text+0x1368 = hf_query_l3_status   → g_hff_cb+40  ★ hff_entry_use 用的就是这个
  x5 = switch.ko .text+0xbc8    → g_hff_cb+48
  x6 = switch.ko .text+0x4e0    → g_hff_cb+56
  x7 = g_hff_pps                → g_hff_cb+64
```
⇒ 这套 HFF 框架**全是 L3 硬快转（`sw_acl_l3_hardfast_*`）**，与 L2 无关。

### 27.3 原厂真正的「快转」入口在 k0.bin 的 nf hook 骨架（新发现）

`k0.bin` 的 kallsyms 里有一批 ffe 钩子符号（**模块侧调用者为空**）：
```
set_ffe_l3_mark_hook       0x4036ec      v6_set_ffe_l3_mark_hook       0x403794
set_ffe_l3_route_xmit_dev_hook  0x403898  v6_set_ffe_l3_route_xmit_dev_hook  0x403858
ffe_local_forward_hook     0x4038ac      v6_ffe_local_forward_hook     0x403d34
get_ffe_local_entry_hook   0x4039ec      v6_get_ffe_local_entry_hook   0x403a94
set_ffe_local_mark_hook    0x403b8c      v6_set_ffe_local_mark_hook    0x403c68
ffe_l3_hook_init  0x73e5fc (initcall)   ffe_l3_mark_ops 0x7cf7d0 / ffe_local_forward_ops 0x7cf878 …
__ksymtab_g_ffe_cb / __ksymtab_g_ffe_cfg
```
`ffe_l3_hook_init`@`0x73e5fc`：对 `0x7cf7d0` 起 4 个 ops 结构各调 `0x3bce54`
= **`nf_register_hook`**（kallsyms 证实 `003bce54 T nf_register_hook`）。

⇒ **原厂的快转入口 = k0.bin 用 `nf_register_hook` 注册的 netfilter hook**，
  ops 里的回调指针由 ffe.ko 通过 `set_ffe_*_hook` 填（或由 `g_ffe_cb`/`g_ffe_cfg` 传递）。
⇒ 但**实测 27 个模块里没有任何一个引用 `set_ffe_*`**（`nm | grep ' U set_ffe'` 零命中）；
  只有 `ffe.ko` 引用 `g_ffe_cb`（3 处重定位：`.data+0x4088`、`.data+0x45a0`、`.init.text+0x340`）。
  ⇒ 这两处（`g_ffe_cb` 的填充者、`set_ffe_*` 的调用者）**尚未定位**，是下一步的靶点。
⇒ 顺带：`g_ffe_cfg`（k0.bin `0x8a4700`）被 ffe.ko 17 处引用、k0.bin 内零代码引用（只导出），
  说明它是**给模块用的配置/回调表**，填充者同样待查。

### 27.4 结论（可执行）

- §11.1 的 HFF=L2 链路**撤回**；HFF 框架经证据确认是 **L3**（`sw_acl_l3_hardfast_*`）。
- 原厂快转骨架 = **k0.bin 的 `nf_register_hook` + ops（`ffe_*_ops`）+ 模块填回调**。
- 下一步（按证据强度）：
  1. 定位 `set_ffe_*_hook` 的调用者（谁填 ops 回调）——全树 `nm` 已扫 27 个 .ko 无命中 ⇒ 可能在 k0.bin 自身或未解出的模块；
  2. 定位 `g_ffe_cb` 的填充者（ffe.ko 只读它）；
  3. 反汇编 `ffe_l3_hook_init` 后续（0x73e67c 之后）确认 4 个 ops 的 hooknum/priority；
  4. 回到 L2：**L2 的硬件落点仍未找到**（BRG FDB 无法表达 port8/9；HFF 已证是 L3；FFE 的 L2 表 `dev_node` 是软件表）。
## 28 原厂 L2 硬件落点 = CLA 额外规则表（2026-12-30 15:0x，证据链完整）

上轮（§27）结论是「L2 硬件落点仍未找到」。本轮找到，且**拿到寄存器级闭环**：
原厂 L2 不是 BRG FDB（它只有 MAC 学习，IDM 口 8/9 无法入表即 §22 结论），
而是 **CLA（分类器）的「额外规则表」**——交换机初始化时安装 11 条，与 L3 流表共用同一套
间接写窗口（`PP_CLA_RW_CMD/STAT/DATA`，我们驱动里已有同名宏）。

### 28.1 证据链 1：switch.ko 是 Realtek 风格交换机 API 壳，L2 原语齐全

`nm switch.ko` 的 `ptrFunc_rtk_*` 全套（BSS 函数指针，运行期由下层实现注册）：
```
rtk_unicast_mac_add / rtk_unicast_mac_del      rtk_multicast_mac_add/del
rtk_mactable_print_get / rtk_multicast_mactable_print_get
rtk_l2_learningCnt_get / rtk_l2_ucastAddr_flush
rtk_port_isolation_get/set  rtk_port_l2_macLimitLearning_get/set  ...
```
switch.ko 从 tm.ko 导入两个关键符号：
```
U tm_acl_l2_fast_init            ← L2 快转初始化
U tm_mac_learning_number_get     ← 每口 L2 学习计数
```

### 28.2 证据链 2：L2 学习计数 = BRG 寄存器 idx41

`tm_mac_learning_number_get(port,&val)` @`tm.ko 0x5d070`：
- 端口映射表 `0..9 → {2,4,5,6,7,0,8,9,1,3}`（跳转表逐分支实证）
- 转发到 `sbrg_get_macaddr_ln_statistics(port)` @`tm.ko 0x22498`
- 实现 = `tmOnuRegRead(idx=0x29=41, ...)` ⇒ **sbragRegTable idx41 = 每口 MAC 学习数寄存器**
⇒ 原厂读 L2 表状态的官方口径就是 BRG idx41；但 L2 **转发**不靠它（见 28.6）。

### 28.3 证据链 3：sw_init_switch 的调用全序（L2 初始化顺序）

`sw_init_switch` @`switch.ko 0x2940`，CALL26 目标序列：
```
0x2998 sw_reg_set_onu_swcap                       ← ONU 交换能力寄存器
0x299c tm_acl_l2_fast_init                        ← ★ L2 快转规则安装
0x29b4 l3_hardfastReg                             ← HFF 钩子注册（§27 已证 L3）
0x29b8 regPortLookbackNotify  0x29bc sw_alarm_init
0x29c0 sw_qos_init           0x29cc regPortGetStatNotify
0x2a38 zte_api_sw_mac_set_port_macfiltermode
0x2b58 zte_api_sw_mac_add_port_macfilterentry
0x2c80 zte_api_sw_mac_del_port_macfilterentry
0x2d60 zte_api_sw_mac_set_onu_stpaction
```

### 28.4 证据链 4：tm_acl_l2_fast_init = 循环 11 次安装「额奺规则」

`tm_acl_l2_fast_init` @`tm.ko 0x6a960`（224B 栈帧）：
- 先构造 128B 规则模板`[x29+80..208]`：bfi 写入字段选择子
  `{2,5,12,14,16,18,20,24,26,28,30,32,34,36}`、掩码 `0xff/0xfff`；
- 尾循环（0x6addc..0x6af00）：`w19: 0..0xa`（**11 条**）、`w20 += 8`：
  `cla_get_acl_extra_index_table` → `cla_set_acl_extra_rule_table` → `cla_set_acl_extra_index_table`
- 无其他调用者（tm.ko 全文件 grep 重定位零命中）⇒ 只在 switch 初始化走一次。

### 28.5 证据链 5：CLA 额外规则的间接写协议（寄存器级）

`cla_set_acl_extra_rule_table` @`tm.ko 0x7ba0`：
- 前半全是调试 printk（逐字段 dump）；
- 真实动作：轮询 `cla_get_indirect_rw_status`（≤19 次）→
  `tmOnuRegWrite(idx=0, val=1, extra=规则号)` 触发；
- 数据经 `cla_set_indirect_rw_data(槽位≤0x11, val)` = `tmOnuRegWrite(idx=2, ...)`。
附表 = **claRegTable** @`tm.ko .data+0x390`（28B/条：idx,id,reg,mask,shift,max,stride）：

```
idx0  reg 0x10cd → 0x4334   ★ 触发/CMD       （= 我们 PP_CLA_RW_CMD）
idx1  reg 0x10ce → 0x4338   ★ 状态轮询 bit0   （= 我们 PP_CLA_RW_STAT）
idx2  reg 0x10cf → 0x433c   ★ 数据槽          （= 我们 PP_CLA_RW_DATA(0)）
idx3/4 reg 0x1012 → 0x4048 = 我们 PP_CLA_CFG0 (bit0/3)；idx7 = bit11
idx8  reg 0x1013 → 0x404c = 我们 PP_CLA_CFG1
idx9–13 reg 0x1014 → 0x4050 = 我们 PP_CLA_CFG2 (0x3fff@0, 3@14, 0x3fff@16, 3@30)
idx14 reg 0x1122 → 0x4488 = 我们 PP_CLA_MTU_UP(pp_offload.c)
idx15–26 reg 0x1015 → 0x4054 (bit12..5 各 1bit)
idx6  reg 0x1076 → 0x41d8 = 我们 PP_CLA_FLOW_STA_CFG
```
（reg 单位 = word，物理 = reg×4 + PP 块基址；与 sbragRegTable idx0=0x7001→0x01c004 同构。）

### 28.6 证据链 6：我们驱动已有同窗口的 CLA RAM 写协议

`zx279131_pp_offload.c:245–302`：
```c
zx_pp_cla_wait_ready()   // 轮询 PP_CLA_RW_STAT bit0（1000×/udelay 1，与 OEM ≤19 次同性质）
zx_pp_cla_write(ram_id, addr, data[], nwords)
  // CMD = (ram_id&31)<<21 | addr、写 data[n-1..1] 到 0x433c+4i、
  // data[0] 触发、再轮询
zx_pp_cla_read()        // 同，CMD 加 BIT(27)
zx_pp_cla_write_hash()  // hash_addr<0x100→ram2、<0x200→ram3、<0x280→ram4
```
⇒ **间接窗口机制不缺**（上游 L3 建流就在用）。缺的是 OEM 语义的两件事：
1. **初始化 11 条「额外规则」**（`tm_acl_l2_fast_init` 的模板字节语义 + extra_index 编址）；
2. **L2 条目的正确编码**（`switch_add_mac`/rtk_unicast_mac_add 落 CLA 时的字段排布）。

### 28.7 证据链 7：FFE 与硬件无关（修正 §27 遗留）

`nm ffe.ko`：`U tm_*` 零命中（不 import 任何 tm 函数）；导出 `ffe_fast_forward`、
`ffe_fast_forward_cpu1`（**名字自证 CPU1 软件快转**）、`ffe_tfm_fast_forward`。
⇒ 原厂 FFE = 软件兜底路径（CPU1），**不是** L2 硬件落点。至此 §11.1 的 HFF/FFE
两条 L2 候选全部证伪，只剩 CLA 额外规则表（恰好与上游 is_bridge 分支走的引擎同族）。

### 28.8 结论与下一步

- **原厂 L2 硬件 = CLA 额外规则表**：初始 11 条（`tm_acl_l2_fast_init`）+ 运行期 MAC 条目
  （rtk_unicast/multicast_mac_add → tm 层 → 同窗口）。
- BRG 的职责只到「学习 + 计数」（idx41）（转发决策在 CLA。
- 我们缺 = ①初始化规则集 ②L2 条目字段编码。
- 下一步（按证据强度）：
  1. 把 `tm_acl_l2_fast_init` 的 128B 模板 + 11 条规则逐字节还原（模拟 bfi 序列）；
  2. 解 extra_index/extra_rule 编址映射到 `zx_pp_cla_write(ram_id, addr) 的 (ram,addr);�&ˈ9g*9�$y.�]9b'yi��c%�a�:$/yg,LH9�hz)�9b&{�"9ceyc�:a���"{�#9k���.�j�:+�H���YH9ki�.h:+�y�l
�9�iy��H�x� ## 28 原厂 L2 硬件落点 = CLA 额外规则表（2026-12-30 15:0x，证据链完整）

上轮（§27）结论是「L2 硬件落点仍未找到」。本轮找到，且**拿到寄存器级闭环**：
原厂 L2 不是 BRG FDB（它只有 MAC 学习，IDM 口 8/9 无法入表即 §22 结论），
而是 **CLA（分类器）的「额外规则表」**——交换机初始化时安装 11 条，与 L3 流表共用同一套
间接写窗口（`PP_CLA_RW_CMD/STAT/DATA`，我们驱动里已有同名宏）。

### 28.1 证据链 1：switch.ko 是 Realtek 风格交换机 API 壳，L2 原语齐全

`nm switch.ko` 的 `ptrFunc_rtk_*` 全套（BSS 函数指针，运行期由下层实现注册）：
```
rtk_unicast_mac_add / rtk_unicast_mac_del      rtk_multicast_mac_add/del
rtk_mactable_print_get / rtk_multicast_mactable_print_get
rtk_l2_learningCnt_get / rtk_l2_ucastAddr_flush
rtk_port_isolation_get/set  rtk_port_l2_macLimitLearning_get/set  ...
```
switch.ko 从 tm.ko 导入两个关键符号：
```
U tm_acl_l2_fast_init            ← L2 快转初始化
U tm_mac_learning_number_get     ← 每口 L2 学习计数
```

### 28.2 证据链 2：L2 学习计数 = BRG 寄存器 idx41

`tm_mac_learning_number_get(port,&val)` @`tm.ko 0x5d070`：
- 端口映射表 `0..9 → {2,4,5,6,7,0,8,9,1,3}`（跳转表逐分支实证）
- 转发到 `sbrg_get_macaddr_ln_statistics(port)` @`tm.ko 0x22498`
- 实现 = `tmOnuRegRead(idx=0x29=41, ...)` ⇒ **sbragRegTable idx41 = 每口 MAC 学习数寄存器**
⇒ 原厂读 L2 表状态的官方口径就是 BRG idx41；但 L2 **转发**不靠它（见 28.6）。

### 28.3 证据链 3：sw_init_switch 的调用全序（L2 初始化顺序）

`sw_init_switch` @`switch.ko 0x2940`，CALL26 目标序列：
```
0x2998 sw_reg_set_onu_swcap                       ← ONU 交换能力寄存器
0x299c tm_acl_l2_fast_init                        ← ★ L2 快转规则安装
0x29b4 l3_hardfastReg                             ← HFF 钩子注册（§27 已证 L3）
0x29b8 regPortLookbackNotify  0x29bc sw_alarm_init
0x29c0 sw_qos_init           0x29cc regPortGetStatNotify
0x2a38 zte_api_sw_mac_set_port_macfiltermode
0x2b58 zte_api_sw_mac_add_port_macfilterentry
0x2c80 zte_api_sw_mac_del_port_macfilterentry
0x2d60 zte_api_sw_mac_set_onu_stpaction
```

### 28.4 证据链 4：tm_acl_l2_fast_init = 循环 11 次安装「额外规则」

`tm_acl_l2_fast_init` @`tm.ko 0x6a960`（224B 栈帧）：
- 先构造 128B 规则模板 `[x29+80..208]`：bfi 写入字段选择子
  `{2,5,12,14,16,18,20,24,26,28,30,32,34,36}`、掩码 `0xff/0xfff`；
- 尾循环（0x6addc..0x6af00）：`w19: 0..0xa`（**11 条**）、`w20 += 8`：
  `cla_get_acl_extra_index_table` → `cla_set_acl_extra_rule_table` → `cla_set_acl_extra_index_table`
- 无其他调用者（tm.ko 全文件 grep 重定位零命中）⇒ 只在 switch 初始化走一次。

### 28.5 证据链 5：CLA 额外规则的间接写协议（寄存器级）

`cla_set_acl_extra_rule_table` @`tm.ko 0x7ba0`：
- 前半全是调试 printk（逐字段 dump）；
- 真实动作：轮询 `cla_get_indirect_rw_status`（≤19 次）→
  `tmOnuRegWrite(idx=0, val=1, extra=规则号)` 触发；
- 数据经 `cla_set_indirect_rw_data(槽位≤0x11, val)` = `tmOnuRegWrite(idx=2, ...)`。
附表 = **claRegTable** @`tm.ko .data+0x390`（28B/条：idx,id,reg,mask,shift,max,stride）：

```
idx0  reg 0x10cd → 0x4334   ★ 触发/CMD       （= 我们 PP_CLA_RW_CMD）
idx1  reg 0x10ce → 0x4338   ★ 状态轮询 bit0   （= 我们 PP_CLA_RW_STAT）
idx2  reg 0x10cf → 0x433c   ★ 数据槽          （= 我们 PP_CLA_RW_DATA(0)）
idx3/4 reg 0x1012 → 0x4048 = 我们 PP_CLA_CFG0 (bit0/3)；idx7 = bit11
idx8  reg 0x1013 → 0x404c = 我们 PP_CLA_CFG1
idx9–13 reg 0x1014 → 0x4050 = 我们 PP_CLA_CFG2 (0x3fff@0, 3@14, 0x3fff@16, 3@30)
idx14 reg 0x1122 → 0x4488 = 我们 PP_CLA_MTU_UP(pp_offload.c)
idx15–26 reg 0x1015 → 0x4054 (bit12..5 各 1bit)
idx6  reg 0x1076 → 0x41d8 = 我们 PP_CLA_FLOW_STA_CFG
```
（reg 单位 = word，物理 = reg×4 + PP 块基址；与 sbragRegTable idx0=0x7001→0x01c004 同构。）

### 28.6 证据链 6：我们驱动已有同窗口的 CLA RAM 写协议

`zx279131_pp_offload.c:245–302`：
```c
zx_pp_cla_wait_ready()   // 轮询 PP_CLA_RW_STAT bit0（1000×/udelay 1，与 OEM ≤19 次同性质）
zx_pp_cla_write(ram_id, addr, data[], nwords)
  // CMD = (ram_id&31)<<21 | addr、写 data[n-1..1] 到 0x433c+4i、
  // data[0] 触发、再轮询
zx_pp_cla_read()        // 同，CMD 加 BIT(27)
zx_pp_cla_write_hash()  // hash_addr<0x100→ram2、<0x200→ram3、<0x280→ram4
```
⇒ **间接窗口机制不缺**（上游 L3 建流就在用）。缺的是 OEM 语义的两件事：
1. **初始化 11 条「额外规则」**（`tm_acl_l2_fast_init` 的模板字节语义 + extra_index 编址）；
2. **L2 条目的正确编码**（`switch_add_mac`/rtk_unicast_mac_add 落 CLA 时的字段排布）。

### 28.7 证据链 7：FFE 与硬件无关（修正 §27 遗留）

`nm ffe.ko`：`U tm_*` 零命中（不 import 任何 tm 函数）；导出 `ffe_fast_forward`、
`ffe_fast_forward_cpu1`（**名字自证 CPU1 软件快转**）、`ffe_tfm_fast_forward`。
⇒ 原厂 FFE = 软件兜底路径（CPU1），**不是** L2 硬件落点。至此 §11.1 的 HFF/FFE
两条 L2 候选全部证伪，只剩 CLA 额外规则表（恰好与上游 is_bridge 分支走的引擎同族）。

### 28.8 结论与下一步

- **原厂 L2 硬件 = CLA 额外规则表**：初始 11 条（`tm_acl_l2_fast_init`）+ 运行期 MAC 条目
  （rtk_unicast/multicast_mac_add → tm 层 → 同窗口）。
- BRG 的职责只到「学习 + 计数」（idx41），转发决策在 CLA。
- 我们缺 = ①初始化规则集 ②L2 条目字段编码。
- 下一步（按证据强度）：
  1. 把 `tm_acl_l2_fast_init` 的 128B 模板 + 11 条规则逐字节还原（模拟 bfi 序列）；
  2. 解 extra_index/extra_rule 编址映射到 `zx_pp_cla_write(ram_id, addr)` 的 (ram,addr)；
  3. 在我们 eth 初始化里落地 11 条规则（单变量），实机验证 BRG idx41 学习计数 + 桥接 CPU。

## §29 单变量修复 68e4d8d: OEM L2 CLA 模板落地

上游 zx_pp_program_cla_tables 已有 for(k=1;k<=11;k++) 写 ram=1,addr=k*8+4..7, 与 OEM tm_acl_l2_fast_init 的 w20=8..88,w22=w20+2 同编址。但 v4_l2/v6_l2 模板字节错误: OEM v4_l2 = 上游 v4_l3 + D[9]=0xffffffff,D[10]=0x00000fff (上游 D[0]=0x00002492,D[3]=0x00000001,D[9]=0x00000fff 错); OEM v6_l2 = 上游 v6_l3 + D[15]=0xffffffff,D[16]=0x00000fff (上游 D[1]=0x60036db6,D[6]=0x00000002,D[15]=0x00000fff 错)。第二bug(待下一刀): zx_pp_set_extra_index_active 写 18 字, OEM cla_set_acl_extra_index_table@0x408450 是 ram=0,addr=index_id,5字(data 4..0), 且 active=true 只在 flows_active>0 调会覆盖 L2 index。交付 commit 68e4d8d, 目录 2026-12-31-00-43-33, SHA be87d4b378768eea9be51d6de37bde12ab9e609c41299f6fba22d0fb1ca8147f, 调试机 D:	ftp32\ponwrt-skd849-oem-l2-template.bin。判据: CLA ram1 addr 8..43 读回新模板, BRG idx41 学习计数增长, Wi-Fi↔LAN 桥接 CPU 下降。
