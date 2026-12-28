# SPDX-License-Identifier: GPL-2.0-only
include $(TOPDIR)/rules.mk

PKG_NAME:=zte-pon-calibrate
PKG_VERSION:=1.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only
PKG_FILE_DEPENDS:=$(CURDIR)/src

include $(INCLUDE_DIR)/package.mk

define Package/zte-pon-calibrate
  SECTION:=net
  CATEGORY:=Network
  SUBMENU:=ZTE ZX279131
  TITLE:=ZWRT native BOSA optical calibration (GN28L95/GN28L96/GN28L97/UX3360/UX3361)
  DEPENDS:=@TARGET_zx279131 +kmod-i2c-core
endef

define Package/zte-pon-calibrate/description
  ZWRT native zte-core/src/pon_calibrate.c + zte_core_common.c compiled
  standalone for ZX279131: full OEM partition discovery, BOB chip auto
  detection, BOSA calibration and /var/run/zte-pon-calib.state reporting.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
	mkdir -p $(PKG_BUILD_DIR)/linux
	$(CP) ./src/zte_pon.h $(PKG_BUILD_DIR)/linux/zte_pon.h
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) -DZTE_CORE_ENABLE_PON=1 -Dloff_t=off_t -o $(PKG_BUILD_DIR)/zte-pon-calibrate \
		$(PKG_BUILD_DIR)/pon_calibrate.c $(PKG_BUILD_DIR)/zte_core_common.c \
		$(PKG_BUILD_DIR)/uci_cfg.c $(PKG_BUILD_DIR)/main.c -I$(PKG_BUILD_DIR)
endef

define Package/zte-pon-calibrate/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/zte-pon-calibrate $(1)/usr/sbin/zte-pon-calibrate
endef

$(eval $(call BuildPackage,zte-pon-calibrate))
