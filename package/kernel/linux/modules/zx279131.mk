# SPDX-License-Identifier: GPL-2.0-only
# KernelPackage for the ZX279131 standalone XPON driver (ZWRT PON stack).

define KernelPackage/zx279131-pon
  SUBMENU:=Network Devices
  TITLE:=ZTE ZX279131 standalone XPON support
  DEPENDS:=@TARGET_zx279131 +kmod-i2c-core
  FILES:=$(LINUX_DIR)/drivers/net/ethernet/zte/zx279131-pon.ko
  KCONFIG:=CONFIG_ZX279131_PON
endef

define KernelPackage/zx279131-pon/description
  Standalone XPON driver for ZTE ZX279131 SoCs (XMAC XG-PON / PLOAM,
  board DT BOSA GPIO and I2C wiring).
endef

$(eval $(call KernelPackage,zx279131-pon))
