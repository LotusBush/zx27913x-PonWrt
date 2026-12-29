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
| `0x1803c` (`PP_DMA_CFG3C`) | **`0x00400040`** | **`0x200020`** | **冲突** | eth.c:675 / `0x3722e4+0xb8` |
| `0x0c004` (`PP_RED_CMD`) | **`0x0000001e`** | **`0x00000008`** | **冲突** | eth.c:590 / `0x372618+0x8c` |
| `0x4048` (`PP_CLA_CFG0`) | **`0x00037892`** (bit17/16/14=1) | **`0x00003812`** (bit17/16/14=0, bit1=1) | **冲突** | eth.c:594 / `0x372c20` |
| `0x404c` (`PP_CLA_CFG1`) | **`0x2`** | **`0x4`** | **冲突** | eth.c:595 / `0x372c34` |
| `0x4050` CFG2 / `0x4088` TTL / `0x408c` OTH_IDX / `0x4094` / `0x4098` / `0x4174` OUTSPACE | 上游写 | **全内核 0 次** | **上游独有** | 全 `k0.bin` movz/imm12 扫描 |
| `0x4334` RW_CMD / `0x433c` RW_DATA（18-word 间接写表） | 上游写 | **全内核 0 次**；kallsyms 含 `cla` 仅 `pp_cla_init` | **上游独有，原厂无对应编程路径** | 全 `k0.bin` 扫描 + `kallsyms_file.tsv` |
| `SW_BRG_ISOLATE(0..9)` (`0x1c3c0..`) | 上游 `0x31e` / `0x001`（物理/IDM 端口全隔离，仅到 port0/PP） | SKD849 原厂 `switch_brg_init`@`0x378158` 仅写 `0x1c3dc=0x100`、`0x1c3e0=0x80` | **原厂软件策略差异（非硬件限制、非 bug）**；中兴系列原厂固件常做全端口隔离将设备锁为光猫 L3，但硬件 Switch 具备端口间转发能力 | eth.c:343-353 / `0x378158+0xf0,0xf4` |

## 三、兼容性判定（有证据，不下超范围结论）
1. **共同基底**：DMA/USCH/RED 部分寄存器（`0x18004/20/24/28/2c/30/34`、`0x1c000`、`0x0c060`）逐值一致，说明两套代码确实针对同 SoC 家族，上游不是凭空捏造。
2. **CLA 关键配置冲突**：`CFG0` 相差 bit17/bit16/bit14/bit1，`CFG1` 不同；原厂在 `pp_cla_init` 写完后从不动态改写，上游在 `zx_pp_sync_cla_mode_locked` 按流激活动态改写 CFG0/CFG2/OTH_IDX/OUTSPACE 并写 18-word 表。
3. **无证据可合并**：原厂内核不存在 `0x4334/0x433c` 写表代码，也没有动态 CLA 五元组流表编程函数；上游表项语义无法用 SKD849 原厂样本交叉验证。
4. **实机反证**：把上游 `0x37892` 单独替换为原厂 `0x3812` 的四个版本（`164413e`/`0c50189`/`197b411`/`84dee65`）全部产生 `br-lan: received packet on lan1 with own address as source address (addr:00:41:71:00:00:50)`、L2 不通、LuCI 不可达；恢复上游 `0x37892` 的 `af0d1cd` 基础网络可用。

**结论**：在现有证据下，两套 PP 流程**不可拼接**。全端口隔离（`SW_BRG_ISOLATE`）是**原厂/上游固件层面的产品策略**，使 stock 设备定位为光猫 L3（PON↔LAN/Wi-Fi）；**它不是硬件限制**，ZX279131 Switch 端口矩阵 + fast table + IDM/Wi-Fi 交接具备端口间转发能力。OpenWrt 若要支持 UNI↔UNI 路由器/桥接用法，须按硬件契约逐层论证（端口编号、egress mask、表格式、交接时序）后自行配置，并在 `af0d1cd` 可用基线上单变量实机认证；既不得因「原厂如此」认定硬件做不到，也不得未论证就单向搬寄存器值（此前单独搬 `CFG0=0x3812` 四次打断基础网络）。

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

### 阻塞（三方数值比对未闭环）
`mtd7-kernel1.bin` / `mtd8-kernel2.bin` 头为 `999999994444444455555555aaaaaaaa 00010000 <高熵数据>`：
- 全 2 MiB 块熵 **7.94–7.98**（尾部 0xFF 填充），无 `Linux version`、无 `__ksymtab`、无 uImage magic；
- 仅 2 处 gzip 候选，deflate 均报 `invalid stored block lengths` / `invalid distance code`；
- U-Boot 含 `RSA Verify OK` 等安全启动路径，说明中兴官方内核槽为**加密/签名封装**，离线备份无明文 Image。

**因此无法从 F7610M 分区备份反编译 PP 寄存器与上游 F7610U 源码做三方数值比对**；当前只有「上游 F7610U 源码 vs SKD849 明文原厂」两方逐寄存器对照（9+ 处差异）+ F7610M 型号族旁证。若要闭环，需 F7610M 设备端验签解密后的明文 kernel（U-Boot 阶段 RAM dump 或运行态内核镜像导出），不靠猜测补第三方的寄存器值。
