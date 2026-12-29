# SKD849 PP 两套反编译来源兼容性审计（只论证，不改代码）

## 目的与纪律
上游 `lionderful/immortalwrt-wen` 的 `zx279131_pp_offload.c` / `zx279131_eth.c`
是反编译**其它机型**得到的 PP+IDM 流程；SKD849 原厂 stock 4.1.25+（`k0.bin`）
是另一套完整实现。二者**不默认兼容**。本文只列可复核证据，不做拼接、不发固件。

上游基线：`af0d1cd`（用户确认可用的 `12-09-23` 固件，sha `ceec5ec1...`）。
原厂样本：`/home/work/tmp/skd849-stock/k0.bin` + `/home/work/tmp/skd849-stock/kallsyms_file.tsv`
（49,470 符号，`file = addr - 0xffffffc000000000 - 0x80000`）。

## 一、原厂 PP 初始化准确调用链（修正此前文档错误）
`tm_pp_init` @ `0x36f09c`，在 `0x36f0bc..0x36f0d0` 依次 bl：

| 调用点 | 符号（file offset） | 实际写入 |
|---|---|---|
| `0x36f0bc` | `pp_red_init` @ `0x372618` | `0xc004=8`, `0xc060=7`，并 264+9 次调用 `red_set_queue_cfg`(@`0x3723d8`，写 `0xc014`/`0xc01c..0xc028`) |
| `0x36f0c0` | `pp_dma_init` @ `0x3722e4` | `0x18000` 块（见下表） |
| `0x36f0c4` | `pp_usch_init` @ `0x372a3c` | **8 字节空桩** `mov w0,#0; ret` |
| `0x36f0c8` | `pp_uopc_init` @ `0x372b28` | **8 字节空桩** `mov w0,#0; ret` |
| `0x36f0cc` | `pp_dopc_init` @ `0x372c14` | **8 字节空桩** `mov w0,#0; ret` |
| `0x36f0d0` | `pp_cla_init` @ `0x372c1c` | **仅 `0x4048=0x3812`、`0x404c=0x4`** |

**勘误**：此前 `docs/SKD849-PP-IDM-RE.md` 把 `usch_set_pq_shp_max`(@`0x3729e0..0x372a3c`，写 `base+0x20014/1c/20/24`)
和 `uopc_ram_get`(@`0x372aa8..0x372b28`，写 `base+0x28014/1c/20/24`) 的尾部误当成
`pp_usch_init`/`pp_uopc_init`。那些是运行时配置/读函数尾部，不是初始化序列。

## 二、逐寄存器对照（上游 af0d1cd vs SKD849 原厂）

| 寄存器 | 上游写入 | 原厂写入 | 判定 | 证据 |
|---|---|---|---|---|
| `0x18030` (`PP_DMA_CFG30`) | `0x4e20` | `0x4e20` | 一致 | eth.c:671 / `0x3722e4+0x3c` |
| `0x18034` (`PP_DMA_CFG34`) | `0x80` | `0x80` | 一致 | eth.c:672 / `0x3722e4+0x48` |
| `0x18020`/`0x18024` | `0x40`/`0x40` | `0x40`/`0x40` | 一致 | eth.c:673-674 / `0x3722e4+0x68,0x70` |
| `0x18004` (`PP_DMA_CFG04`) | `0x7f` | `0x7f` | 一致 | eth.c:667 / `0x3722e4+0x58` |
| `0x18028`/`0x1802c` | `1`/`1` | `1`/`1` | 一致 | eth.c:669-670 / `0x3722e4+0x18,0x2c` |
| `0x1c000` | `0x46` | `0x46` | 一致 | eth.c:626 / `0x372618-0x80000` 附近 PON 日志亦见 `1c000=0x46` |
| `0x0c060` | `7` | `7` | 一致 | eth.c:591 / `0x372618+0x98` |
| `0x1803c` (`PP_DMA_CFG3C`) | **`0x00400040`** | **`0x200020`** | 字面值不同（不同实现路径） | eth.c:675 / `0x3722e4+0xb8` |
| `0x0c004` (`PP_RED_CMD`) | **`0x0000001e`** | **`0x00000008`** | 字面值不同（不同实现路径） | eth.c:590 / `0x372618+0x8c` |
| `0x4048` (`PP_CLA_CFG0`) | **`0x00037892`** (bit17/16/14=1) | **`0x00003812`** (bit17/16/14=0, bit1=1) | 字面值不同（不同实现路径） | eth.c:594 / `0x372c20` |
| `0x404c` (`PP_CLA_CFG1`) | **`0x2`** | **`0x4`** | 字面值不同（不同实现路径） | eth.c:595 / `0x372c34` |
| `0x4050` CFG2 / `0x4088` TTL / `0x408c` OTH_IDX / `0x4094` / `0x4098` / `0x4174` OUTSPACE | 上游写 | **全内核 0 次** | 上游路径使用，OEM 固定形式未使用 | 全 `k0.bin` movz/imm12 扫描 |
| `0x4334` RW_CMD / `0x433c` RW_DATA（18-word 间接写表） | 上游写 | **全内核 0 次**；kallsyms 含 `cla` 仅 `pp_cla_init` | 上游路径使用，OEM 固定形式无对应编程路径 | 全 `k0.bin` 扫描 + `kallsyms_file.tsv` |
| `SW_BRG_ISOLATE(0..9)` (`0x1c3c0..`) | 上游 `0x31e` / `0x001`（物理/IDM 端口全隔离，仅到 port0/PP） | SKD849 原厂 `switch_brg_init`@`0x378158` 仅写 `0x1c3dc=0x100`、`0x1c3e0=0x80` | **原厂软件策略差异（非硬件限制、非 bug）**；中兴系列原厂固件常做全端口隔离将设备锁为光猫 L3，但硬件 Switch 具备端口间转发能力 | eth.c:343-353 / `0x378158+0xf0,0xf4` |

## 三、兼容性判定（纠正：字面值不同 ≠ 硬件不兼容）
1. **共同基底**：DMA/USCH/RED 部分寄存器（`0x18004/20/24/28/2c/30/34`、`0x1c000`、`0x0c060`）逐值一致，说明两套代码针对同一 SoC 硬件基底，寄存器地址语义相同。
2. **两条不同的实现路径，不是"冲突"**：OEM stock 固件（SKD849 创维、F7610M/F7610U 中兴同系列）把 CLA/BRG 初始化写成厂商 SDK 的**固定形式**（`PP_CLA_CFG0=0x3812`、`CFG1=0x4`，静态序列无动态表编程）；上游 `lionderful/immortalwrt-wen` 则是基于挖出的数据、理解原理后**重新拼装实现的另一条路**（`CFG0`/`CFG2`/`OTH_IDX`/`OUTSPACE`/TTL + 按流动态改写 + 18-word `0x4334/0x433c` 间接写表 + `SW_BRG_ISOLATE` 端口矩阵，构成自洽整体）。同一硬件可以有多种正确实现方式，字面值不同本身不构成"不兼容"证据；尤其 F7610M 与 F7610U 本就是中兴同系列，不能把"上游源码"与"中兴官方"对立。
3. **已证实的问题是跨路径单值拼凑，不是上游路线本身错误**：把上游路径中的 `PP_CLA_CFG0` 单独替换成 OEM 固定值 `0x3812`（`164413e`/`0c50189`/`197b411`/`84dee65`），却保留上游的 `CFG2`/`OTH_IDX`/`OUTSPACE`/18-word 表/隔离策略上下文，等于把一条自洽路径的一个字面值硬塞进另一条自洽路径 → 硬件进入非预期状态，出现 `br-lan: received packet on lan1 with own address as source address (addr:00:41:71:00:00:50)`、L2 不通、LuCI 不可达；恢复上游完整上下文的 `af0d1cd` 基础网络可用。这只能证明**禁止跨路径搬单个字面值**，不能推出上游那条路不能用。
4. **后续方法论（二选一，不混搭）**：
   - **路线 A（优先）**：在 `af0d1cd` 上游完整路径内定位并修复其 bug（例如流表命中、IDM/Wi-Fi 交接、隔离矩阵），保持其 `CFG0/CFG2/OTH_IDX/OUTSPACE`/18-word 表的自洽性；OEM 反编译用于理解硬件语义（端口编号、寄存器含义、表项格式、交接时序）与交叉验证，而不是逐项覆盖字面值。
   - **路线 B**：完整移植 OEM 固定形式的整套 PP/BRG/IDM 初始化与转发逻辑，替换上游路径的整体，而非只替换某个寄存器。
   两条路均须逐层论证后在 `af0d1cd` 基线上单变量实机认证；全端口隔离（`SW_BRG_ISOLATE`）是固件层面的产品策略，不是硬件能力上限。

## 四、证据缺口与溯源闭环
- **已闭环**：上游 PP 来源经 GitHub API 核实为 `lionderful/immortalwrt-wen` commit
  `84c1e8f3b4`（2026-12-14 `zx279131/zx279132: add ZTE F7610U/F7610M0 and
  G7615/HX5-FM1Pro targets, xPON, WOE Wi-Fi offload, ...`）。ZX279131 对应机型是
  **ZTE F7610U / F7610M0**，**不是 SKD849**；因此两套反编译结果不默认兼容有直接来源证据。
- 原厂 stock 固件实际用什么路径完成 UNI↔UNI / Wi-Fi↔LAN 转发（`switch_brg_init` + `fast_add_l2entry`/`fast_add_l3v4entry` + `idm_T/X_fwd_*`/`wifi_fwd_Tx/Rx` 的完整交接，尚未逐层反编译完毕）。
- 原厂 `0x3812` 模式下硬件 CLA RAM 的实际组织与端口编号（原厂内核无软件写表代码，可能全部由 boot 阶段/固定映射决定）。

## 五、F7610M（中兴官方，上游 F7610U 兄弟机型）材料核查

备份目录：`/home/work/zx21973x/temp/a_backup/f7610m/`（用户 2026-12-29 提供）。

### 已证实
- `mtd1-u-boot.bin`（896 KiB）字符串表含 `F7610M0` / `F7610M` / `F7610U` / `F7600M` / `F7600U` / `F7010U` 等型号族 + `RSA Verify OK` / `verify vmlinuz success!!` / `zboot info init done!`，证实 F7610M 与上游反编译对象 F7610U 同属中兴 F76xx 官方平台，与创维 SKD849 为不同产品线。
- 分区清单：`mtd7-kernel1.bin` / `mtd8-kernel2.bin`（各 35 MiB，A/B 内核槽）、`mtd9-osgi1.bin`/`mtd10-osgi2.bin`（各 57 MiB，UBI）、`mtd11-plugin_data.bin`（65 MiB，UBI）、`mtd12-rootfs.bin`（35 MiB）、`mtd3-parameter_tags.bin`（全 0xFF）等。
- `f7610m-full-raw.bin`（272 MiB）几何：`UBI#` 间隔 `0x21000 = 64×2112` → 2K data + 64B OOB 交错；三种 OOB 剥离后 gzip/xz/squashfs 均无法提取有效内核。

### 阻塞已解除（2026-12-29 运行态 telnet 取证闭环）
调试机直连 F7610M telnet `192.168.1.1`（`root`/`Zte521`），设备 `/kmodule/` 下为**明文可加载 .ko**（内核 `4.1.25`，gcc 5.3.1 Buildroot 2017.05-svn1480，与 SKD849 stock 同代）。已传出并反编译：
- `/kmodule/plat-zxylzb_9131.ko`（236104 B，sha256 `71cfad6553abebc52877c0c7aaa85b8a6463a6553f4936aacf1f3211a6f854ca`）→ `pp_cla_init`@`0x87c8`
- `/kmodule/switch.ko`（258288 B，sha256 `13a5ce70fd025cf6e923d8d65860f637f34808f601235d11c67b89e122a3e935`）
- `/kmodule/tm.ko`（2187440 B，sha256 `61ed21cbd2d84a5c73c8e87ab5db7d06d4ae3a304b17f9f10305fc8022ae0c01`）→ `tm_pp_cla_initial`@`0x66ad0`、`cla_set_config`@`0x1ac0`
- 符号基址闭环：`/proc/kallsyms` `pp_cla_init = ffffffbffc0347c8` − `/proc/modules` `plat_zxylzb_9131 @ ffffffbffc02c000` = `0x87c8`，与 `.ko` 符号表完全一致。

**F7610M 官方运行态 `pp_cla_init` 逐指令**：
```
87c8: x1 = 0xffffffd01a01c004  (PP base 0x18000000 + 0x4048)
87cc: w0 = 0x3812 ; str w0, [x1]          -> PP_CLA_CFG0(0x18004048) = 0x3812
87dc: w0 = 0x4 ; x1 += 4 ; str w0, [x1]   -> PP_CLA_CFG1(0x1800404c) = 0x4
```

### 六、三方逐寄存器对照（上游 F7610U vs SKD849 stock vs F7610M 中兴官方）

| 寄存器 | 上游 `immortalwrt-wen` | SKD849 stock | F7610M 官方运行态 | 判定 |
|---|---|---|---|---|
| `PP_CLA_CFG0` `0x18004048` | `0x00037892` | **`0x3812`** | **`0x3812`** | 字面值不同（不同实现路径） |
| `PP_CLA_CFG1` `0x1800404c` | `0x2` | **`0x4`** | **`0x4`** | 字面值不同（不同实现路径） |
| `SW_BRG_EN` `0x1a01c004` | `0x002003ff` | `0x002003ff` | `0x002003ff` | 三方一致 |
| `SW_BRG_CFG340` `0x1a01c340` | `0x3d5ff7ff` | `0x155557ff` | `0x155557ff` | 两家 OEM 一致 |
| `SW_BRG_CFG344` `0x1a01c344` | `0x1e` | `0x18` | `0x18` | 两家 OEM 一致 |
| `SW_BRG_CFG380` `0x1a01c380` | `0x31f` | `0x319` | `0x319` | 两家 OEM 一致 |
| `SW_BRG_CFG63C` `0x1a01c63c` | `0xaaaaaaaa` | `0xaaaaaaaa` | `0xaaaaaaaa` | 三方一致 |
| `SW_BRG_CFG1C0` `0x1a01c1c0` | `0xff` | `0x3ff` | `0x3ff` | 两家 OEM 一致 |
| `SW_BRG_CFG1C4` `0x1a01c1c4` | `0x00055555` | `0x00055555` | `0x00055555` | 三方一致 |
| `SW_BRG_CFG2C0` `0x1a01c2c0` | `0xfffffcfe` | `0xffffffff` | `0xffffffff` | 两家 OEM 一致 |
| `SW_BRG_CFG300` `0x1a01c300` | `0x00ffffff` | `0xffffff` | `0xffffff` | 三方一致 |
| `SW_BRG_CFG304` `0x1a01c304` | `0xffffffff` | `0x18` | `0x18` | 两家 OEM 一致 |
| `0x1a01c050` | `0xffffffff` | `0xfffffffa` | `0xfffffffa` | 两家 OEM 一致 |
| `0x1a01c014` / `0x1c` / `0x8` | `0x1000000` / `0x78001` / `0x260000` | 同左 | 同左 | 三方一致 |
| 端口隔离 | `SW_BRG_ISOLATE(0..9)=0x31e/0x001` | `0x1c3dc=0x100`, `0x1c3e0=0x80` | `0x1c3e0 &= ~0x200`, `0x1c3e4 &= ~0x100` | 均为各厂软件策略，寄存器编码不同 |

F7610M `tm.ko` 的 `tm_pp_cla_initial` 走 ONU 寄存器表 `tmOnuRegWrite` + `cla_set_config` 位域打包配置，与 SKD849 stock 同属 OEM SDK 的**固定出厂形式**；上游 `immortalwrt-wen`（同样来自中兴 F7610U/F7610M0 同系列挖出的数据，但用理解原理重实现的另一条代码路径）在 `zx_pp_sync_cla_mode_locked` 动态改写 `CFG0/CFG2/OTH_IDX/OUTSPACE` 并写 18-word `0x4334/0x433c` 表，其寄存器组合与表项编码各自自洽。

**结论勘误与升级**：F7610M（中兴）与 SKD849（创维）stock 固件的 CLA/BRG 核心寄存器逐值一致，是同代 OEM SDK 固定形式的预期结果，**不能据此判定上游那条"理解原理后拼装实现"的路径与硬件不兼容**；同样，字面值不同也不是"冲突"。OEM 反编译的真正价值是提供硬件语义参照（端口矩阵、寄存器含义、表项格式、初始化与交接时序），用来独立检验和定位上游实现中的具体缺陷，或作为整条路线 B 移植的依据。此前四次失败的根因是**跨路径单值替换 `CFG0=0x3812`**，而非上游路线本身错误。后续按第三节路线 A（优先，在 `af0d1cd` 完整上游上下文中单变量修 bug）或路线 B（整套 OEM 初始化整体替换）推进，实机认证通过才算修好。
