include $(TOPDIR)/rules.mk
include $(INCLUDE_DIR)/image.mk

define Device/Default
  PROFILES := Default
  KERNEL_LOADADDR := 0x80200000
  DEVICE_DTS = $$(SOC)-$(lastword $(subst _, ,$(1)))
  DEVICE_DTS_CONFIG := config-1
  DEVICE_DTS_DIR := ../dts
  IMAGES := sysupgrade.bin
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
endef

define Build/fit-zx
	$(call Build/fit-its,$(1))
	sed -i -E 's/(load|entry) = <(0x[0-9a-fA-F]+)>;/\1 = <0x0 \2>;/g' $@.its
	$(call Build/fit-image,$(1))
endef

# SKD848 (ZX279131) kernel1 slot: ZTE 131 vendor header 0x1e0 (CRC @0x118)
# + FIT (conf@00080002, 2-cell load/entry).  Written to kernel1 @0x2200000.
define Build/skd848-kernel-slot
	$(STAGING_DIR_HOST)/bin/python3 \
		$(TOPDIR)/target/linux/zx279131/image/skd848/mk-slot.py \
		$(TOPDIR)/target/linux/zx279131/image/skd848/skd848_slot_hdr.bin \
		"$@" "$@.new"
	@mv "$@.new" "$@"
endef

# SKD849 (ZX279131) kernel1 slot: same ZTE 131 vendor header (own template).
define Build/skd849-kernel-slot
	$(STAGING_DIR_HOST)/bin/python3 \
		$(TOPDIR)/target/linux/zx279131/image/skd849/mk-slot.py \
		$(TOPDIR)/target/linux/zx279131/image/skd849/skd849_slot_hdr.bin \
		"$@" "$@.new"
	@mv "$@.new" "$@"
endef

define Device/FitImage
  KERNEL_SUFFIX := -uImage.itb
  KERNEL = kernel-bin | libdeflate-gzip | fit-zx gzip $$(KDIR)/image-$$(DEVICE_DTS).dtb
  KERNEL_INITRAMFS = kernel-bin | libdeflate-gzip | fit-zx gzip $$(KDIR)/image-$$(DEVICE_DTS).dtb
  KERNEL_NAME := Image
endef

include $(SUBTARGET).mk

$(eval $(call BuildImage))
