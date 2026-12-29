# SKD849 / ZX279131 原厂 PP + CLA + IDM 反编译契约

样本：`/home/work/zx21973x/temp/a_backup/skd849/backup/SKYWA88F4F6D/mtd3-kernel0.bin`
gzip @`0x2d8` 解压 → `/home/work/tmp/skd849-stock/k0.bin`（8,239,968 B，stock Linux `4.1.25+`）。

## 地址换算（重要勘误）

- `kallsyms_addresses` @ file `0x57c700`，49,470 项（VMA 基 `0xffffffc000000000`）。
- `kallsyms_num_syms` @ `0x5dd100` = `0xc13e` = 49,470。
- `kallsyms_names` @ `0x5dd200`，`kallsyms_token_table` @ `0x66a700`，`kallsyms_token_index` @ `0x66ab00`。
- 重建的完整符号表：`/home/work/tmp/skd849-stock/kallsyms_file.tsv`（**已换算成 file offset**）。
- **file offset = kallsyms_addresses 值 − `0xffffffc000000000` − `0x80000`**（`T_text` = `0xffffffc000080000` ↔ file `0x000000`）。
- 历史记录中出现的 `0x20000014`/`0x28000014`/`0x40480000` 等多写一个 0：真实是 `base+0x20014`、`base+0x28014`、`0x4048`。

## PP 初始化调用链（file offset）

`tm_pp_init` @ `0x36f09c` 在 `0x36f0bc..0x36f0d0` 依次调用：

| 调用点 | 函数 | 作用 |
|---|---|---|
| `0x36f0bc` | `pp_red_init` @ `0x372618` | RED 队列配置（`0xc014`/`0xc01c..0xc028` 4-word 写，264 + 9 项） |
| `0x36f0c0` | `pp_dma_init` @ `0x3722e4` | DMA 寄存器基线（`base+0x18000` 块） |
| `0x36f0c4` | `pp_usch_init` @ `0x372a3c` | **8 字节空桩**（详见 `SKD849-PP-COMPAT-AUDIT.md` 勘误） |
| `0x36f0c8` | `pp_uopc_init` @ `0x372b28` | **8 字节空桩** |
| `0x36f0cc` | `pp_dopc_init` @ `0x372c14` | **8 字节空桩** |

> 勘误：`0x372a24..0x372b28` 的 `base+0x20014/1c/20/24`、`base+0x28014/1c/20/24`
> 轮询写属于 `usch_set_pq_shp_max`(@`0x3729e0`) 与 `uopc_ram_get`(@`0x372aa8`) 的尾部，
> 不是 `pp_usch_init`/`pp_uopc_init` 的初始化序列。
| `0x36f0d0` | `pp_cla_init` @ `0x372c1c` | **仅写 `PP_CLA_CFG0(0x4048)=0x3812`、`PP_CLA_CFG1(0x404c)=0x4`** |

`pp_cla_init` 叶子函数完整反汇编（`0x372bfc..0x372c28`）：

```
mov x1, #0x4048 ; ldr x0,[0x529fa8] ; add x2,x0,x1 ; mov w1,#0x3812 ; str w1,[x2]
mov x2, #0x404c ; mov w1,#0x4      ; add x0,x0,x2                   ; str w1,[x0]
mov w0, #0 ; ret
```

## 全内核 CLA 控制寄存器扫描（8,239,968 B 全量 movz/movk + imm12）

| 寄存器 | 原厂出现次数 | 上游驱动 |
|---|---|---|
| `0x4048` CFG0 | 1（值 `0x3812`） | init 写 `0x3812`；流激活时重算为 `0x35810` |
| `0x404c` CFG1 | 1（值 `0x4`） | `0x4` |
| `0x4050` CFG2 | **0** | `0x7fff479e` |
| `0x4088` TTL_CFG | **0** | 动态计算 |
| `0x408c` OTH_IDX/EN | **0** | `0x1`（init）/ `0x372d`（激活，低2位=trap） |
| `0x4094` | **0** | `1` |
| `0x4098` RCL_OTH_IDX | **0** | `0x372c` |
| `0x4174` OUTSPACE | **0** | `3` |
| `0x4334` PP_CLA_RW_CMD | **0** | 18-word 间接写表 |
| `0x433c` PP_CLA_RW_DATA | **0**（唯一 `str [x,#0x33c]` 在 `machine_restart`） | 18-word 间接写表 |

kallsyms 中含 `cla` 的符号只有 `pp_cla_init`：**原厂 stock 内核没有动态 CLA 五元组流表编程代码**。
原厂硬件转发体系 = Switch（`switch_brg_init`/`switch_add_mac`/`switch_add_port_to_vlan`）
+ fast table（`fast_add_l2entry`/`fast_add_l3v4entry`）+ IDM/Wi-Fi 交接（`idm_T/X_fwd_*`、`wifi_fwd_Tx/Rx`、`switch_idm_init`）。

## 对上游 `immortalwrt-wen` 的修正结论

1. 上游默认 `PP_CLA_CFG0=0x7812`（bit14=1）时 CLA 处于 trap 模式，实际全靠 CPU 软件转发，因此其 18-word 间接写表路径从未在原厂 `CFG0=0x3812` 下验证过。
2. commit `164413e` 只把 eth init 的 CFG0 改成 `0x3812`，但漏改 `zx_pp_sync_cla_mode_locked`：一旦流激活，它把 CFG0 覆盖成 `0x35810`（bit16/17 置位、bit14 清、bit1 清），并写 `OTH_IDX=0x372d`（trap）、`OUTSPACE=3`、`CFG2=0x7fff479e`、`0x4094=1`、`sw_w(0x230)=0`、16 项 extra_index → 与原厂基线冲突，造成 `br-lan: received packet ... own address as source address` 环回。
3. commit `0c50189` 复用上游 PON-DN 出口编码（`0x21+out_port` / `0x20|out_port`，`queue_field=0`），环回从 lan4+lan1 缩到仅 lan1。
4. commit `197b411`（`2026-12-29-14-13-40`, sha `6909ae2b...`）：`zx_pp_sync_cla_mode_locked` 不再动态改 CLA 控制寄存器，eth init 去掉上游自创的 CFG2/OTH_IDX 写入，保持原厂 `CFG0=0x3812`/`CFG1=0x4` 静态。**待实机验证是否不再环回、流表是否真正命中。**

## 后续待挖

- 原厂 `CFG0=0x3812`（bit14=0）下 `0x4334/0x433c` 间接写表口是否仍接受上游 18-word 表项；若不接受，需按原厂 Switch/fast table 路径补齐 UNI↔UNI 与 Wi-Fi↔UNI 硬件交接。
- `switch_idm_init` @ `0x376620` 的 IDM slot ↔ 物理端口矩阵、`wifi_fwd_Tx/Rx` 交接时序。
- `idm_T/X_fwd_init` @ `0x37519c`/`0x375190` 与 `Idm_Flow_CTRL_Mode_Set/Clear` @ `0x37563c`/`0x375160`。
