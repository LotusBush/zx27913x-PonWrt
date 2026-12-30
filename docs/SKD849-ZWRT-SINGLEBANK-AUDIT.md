# SKD849 ZWRT single-bank CLA 逐层对照审计（2026-12-30）

## 背景
PonWrt `zx_pp_flow_replace` 注释明确写：
"UNI<->UNI / Wi-Fi offload needs the ZWRT single-bank CLA layout;
 PonWrt's dual-bank dir=UP/DN encoding stalls USCH/IDM."

ZWRT (`/home/work/zx21973x/Project/openwrt/zx27913x-ZxWrt`,
`target/linux/zx279131/patches-7.3/450-net-zx279131-eth.patch`)
是同芯片已实现 UNI↔UNI / Wi-Fi 硬件流卸载的参考实现。

## 逐层对照（均有源码行证据）

### 1. 初始化 CLA 寄存器
| 寄存器 | PonWrt | ZWRT (行 1336-1339) |
|---|---|---|
| 0x4048 | 0x37892 | 0x37892 |
| 0x4050 | 0x7fff479e | 0 (延迟到激活) |
| 0x408c | 0x372d | 1 |

### 2. CLA 规则模板（行 1782-1810）
ZWRT 有 4 组：
- payload_t0 = `0x00002492,0x80000000,0x2100e0c0,0x00000001,...,0x00000fff` = PonWrt **原始 v4_l2**
- payload_t1 = `0xdb6db6db,0x60036db6,...,0x00000002,...,0x00000fff` = PonWrt **原始 v6_l2**
- payload_t2 = `0x0016a492,...,0x00002001,...,0xffffffff,0x00000fff` = PonWrt v4_l3 = OEM v4_l2
- payload_t3 = `0xdb6db6db,0x616b6db6,...,0x00002002,...,0xffffffff,0x00000fff` = PonWrt v6_l3 = OEM v6_l2

**结论**：我 68e4d8d 把 v4_l2/v6_l2 改成 OEM 实测值，等于把 ZWRT 的
payload_t0/t1 覆盖成 payload_t2/t3，破坏了 ZWRT 同源的 L2 规则集。

### 3. 11 组规则地址
- PonWrt: `for k=1..11: base=k*8`, 写 base+4..7 → addr 12..91 (44 条)
- ZWRT (行 1838): `for i=15..103 step 8: base=i-3`, 写 base..base+3 → addr 12..103 (44 条)
前 10 组 base = 12,20,...,84 一致；第 11 组 ZWRT base=100 vs PonWrt base=88。

### 4. 激活时 index 表（ram0）
- PonWrt: `buf[4] = 0x0014f0f0 / 0x0014f3f3 / 0x0014fcfc / 0x00140000`
- ZWRT (行 2358-2367): `buf[4] = 0x1400f0 / 0x1400f3 / 0x1400fc / 0x140000`
低 16 位不同（f0f0 vs 00f0）。

### 5. 激活时 CLA 寄存器
| 寄存器 | PonWrt | ZWRT (行 2381-2390) |
|---|---|---|
| 0x4050 | 0x7fff479e | 0x7fff479e |
| 0x408c | 0x372d (我试过 0x372c) | **1** |
| 0x4174 | 3 | **0** |
| 0x4048 | 0x37810 / 0x35810 | 0x37810 / 0x33810 |

### 6. 流表项编码
ZWRT (行 2588-2610, single-bank bank=0):
```
d[0] = (in_port<<9) | (out_port<<4) | 0x40000084
d[1] = (out_port<<31) | 0x38008000
d[2] = 0x040479e4 | (out_port>>1)
d[14] = rule<<16, rule = (in_port+1)*4+2   (IPv4) / +3 (IPv6)
d[15] = (egress_idx<<27) | (nh_idx<<18)
d[16] = ((hash+1)<<20) | 3 | 0x80000000
d[17] = 1
```
无 dir / tcont_field / queue_field / gem_field；out_port 可为任意物理口或 7(pon)。

## 移植方案（逐层、单变量、实机验证）
按用户要求「移植前逐层对照，不跨路径拼单值」，须成套移植 single-bank 的
寄存器组 + index 表 + 规则模板 + 流表编码，而非单改某一寄存器。

实测基线：729d4eb（90d1bf9 + pkt_trace，设备可用，LAN3↔LAN4 100% CPU）。
