# 项目定位定案（2026-12-30）

## 结论
- **主项目 = ZWRT** (`zx27913x-ZxWrt`)：zx279131 + zte/279132/279133 全系统一底座。
- **PonWrt = zx279131 实验分支**：仅作 SKD848/849 调通成果的移植来源，不再往其上添加新机型。

## 代码证据（实读）
| 维度 | ZWRT | PonWrt |
|---|---|---|
| ZTE 独立 target | `target/linux/zte/`, kernel 7.3, 77 个补丁 | 无，拆在 `zx279132`/`zx279133`，共 19 个补丁 |
| 279132/133 DTS | 14 个（含 `zx279133-star-sg350h.dts`、`zx279132-zte-g7615.dts`、`zx279133-zte-g7615v2.dts`） | 5 个，无 sg350h、无 g7615v2 |
| community board | 8 个（g7615v2 / g7615av5 / sk-d840n / sk-d849n-cu / f7015tv3 / f7015uv3b / f7615uv3b / g7715v5） | 0 |
| 279133 加速 | `428-net-zx279133-wifi-woe-offload`、`432-net-zx279133-qca-woe-offload`、`280/285/286` offload path、`300-netfilter-flowtable-lifecycle` | 无对应 WOE/NPU 全链路 |
| 279131 L2 硬件同步 | 原生 `zx_sw_l2_work`（patch 450 行 369–550） | 原无；`cfcbb49` 移植后实机生效 |

## 因果链
PonWrt 的 zx279131 起点是空壳；SKD848 机型 (`71f6098`)、PON 驱动/校准/插件 (`f26b8f3`) 均从 ZWRT 移植。
ZWRT 上 SKD848 的启动重启 / link up 网络不起 / Wi-Fi 无 IDM 绑定是加机型时适配未完成，不是底座缺陷。

## 需回搬 ZWRT 的 PonWrt 板级修复
- `add48cd` mt76 caldata hotplug 支持 `mediatek/mt7915_eeprom_dbdc.bin`
- `73f79af` stage mt7915 EEPROM before kmodloader + ucode NUL regex
- `dbb004a` PP pool/rings 0x9cc00000（避免与 kernel load 0x80200000 重叠）
- `54e8c88` mt7915e probe-failure panic in `mt7915_stop_hardware`
- `bbbfe7e` stage `MT7916_EEPROM.bin` as `mt7916_eeprom.bin`
- `9f6f6f8` squashfs single-thread decompressor（first-read corruption workaround）
- `cfcbb49` 的 L2 同步机制本身即源自 ZWRT，无需回搬

## 成本对比
选 ZWRT = 回搬上述少量板级提交 + 修 SKD848 板级适配；
选 PonWrt = 移植 ZWRT 77 个补丁 + 14 个 DTS + 8 个 board + WOE/NPU 加速链路。
