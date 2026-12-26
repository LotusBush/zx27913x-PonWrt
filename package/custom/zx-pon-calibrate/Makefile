include $(TOPDIR)/rules.mk

PKG_NAME:=zx-pon-calibrate
PKG_VERSION:=1.0
PKG_RELEASE:=1

include $(INCLUDE_DIR)/package.mk

define Package/zx-pon-calibrate
  SECTION:=utils
  CATEGORY:=Utilities
  TITLE:=ZX279131 GN28L95 BOSA optical calibration programmer
  DEPENDS:=@TARGET_zx279131 +kmod-i2c-core
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./files/* $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) -O2 -Wall -o $(PKG_BUILD_DIR)/zx-pon-calibrate $(PKG_BUILD_DIR)/zx-pon-calibrate.c
endef

define Package/zx-pon-calibrate/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/zx-pon-calibrate $(1)/usr/sbin/zx-pon-calibrate
endef

$(eval $(call BuildPackage,zx-pon-calibrate))
