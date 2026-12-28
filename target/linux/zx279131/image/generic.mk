ZX279131_USB_PACKAGES := \
	block-mount usbutils \
	kmod-usb3 kmod-usb-dwc3 kmod-usb-dwc2 kmod-usb-ledtrig-usbport \
	kmod-usb-storage kmod-usb-storage-uas \
	kmod-fs-ext4 kmod-fs-vfat kmod-fs-exfat ntfs-3g

define Device/zte_f7610u
  $(call Device/FitImage)
  DEVICE_VENDOR := ZTE
  DEVICE_MODEL := F7610U / F4610U
  SOC := zx279131
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  KERNEL_IN_UBI := 1
  IMAGES := sysupgrade.bin factory-ubi.bin
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
  IMAGE/factory-ubi.bin := append-ubi
  DEVICE_PACKAGES += kmod-gpio-button-hotplug $(ZX279131_USB_PACKAGES) \
	kmod-mt7915e kmod-mt7916-firmware wpad-basic-mbedtls \
	kmod-nft-bridge kmod-nf-conntrack-bridge iperf3 \
	kmod-zx279131-xpon airoha-ponctl airoha-pond \
	luci luci-ssl default-settings-chn \
	luci-app-pon luci-i18n-pon-zh-cn \
	luci-app-zx279131-hw luci-i18n-zx279131-hw-zh-cn \
	htop
endef
TARGET_DEVICES += zte_f7610u

define Device/zte_f7610m0
  $(call Device/FitImage)
  DEVICE_VENDOR := ZTE
  DEVICE_MODEL := F7610M0
  SOC := zx279131
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  KERNEL_IN_UBI := 1
  IMAGES := sysupgrade.bin factory-ubi.bin
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
  IMAGE/factory-ubi.bin := append-ubi
  DEVICE_PACKAGES += kmod-gpio-button-hotplug $(ZX279131_USB_PACKAGES) \
	kmod-mt7915e kmod-mt7916-firmware wpad-basic-mbedtls \
	kmod-nft-bridge kmod-nf-conntrack-bridge iperf3 \
	kmod-zx279131-xpon airoha-ponctl airoha-pond \
	luci luci-ssl default-settings-chn \
	luci-app-pon luci-i18n-pon-zh-cn \
	luci-app-zx279131-hw luci-i18n-zx279131-hw-zh-cn \
	htop
endef
TARGET_DEVICES += zte_f7610m0

# SKD848 (ZX279131): kernel-slot mode only.
#   stock U-Boot -> BootImageNum=0 -> loader @kernel0 front 2M (ZTE 131 slot)
#   -> loader [0] -> kernel1 @0x2200000 (ZTE 131 slot + pure FIT)
#   -> concatenated 206 MiB shared UBI (ubiconcat0 30M + ubiconcat1 176M).
define Device/zte_skd848
  $(call Device/FitImage)
  DEVICE_VENDOR := ZTE
  DEVICE_MODEL := SKD848
  SOC := zx279131
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  DEVICE_DTS_CONFIG := conf@00080002
  KERNEL = kernel-bin | libdeflate-gzip | fit-zx gzip $$(KDIR)/image-$$(DEVICE_DTS).dtb | skd848-kernel-slot
  KERNEL_INITRAMFS = kernel-bin | libdeflate-gzip | fit-zx gzip $$(KDIR)/image-$$(DEVICE_DTS).dtb
  KERNEL_SIZE := 31744k
  IMAGES := sysupgrade.bin
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
  DEVICE_PACKAGES += kmod-gpio-button-hotplug $(ZX279131_USB_PACKAGES) \
	kmod-mt7915e kmod-mt7915-firmware wpad-basic-mbedtls \
	kmod-nft-bridge kmod-nf-conntrack-bridge iperf3 \
	kmod-zx279131-pon zx279131-pon-tools zte-pon-calibrate \
	luci luci-ssl default-settings-chn \
	luci-app-zx279131-pon luci-i18n-zx279131-pon-zh-cn \
	luci-app-zx279131-hw luci-i18n-zx279131-hw-zh-cn \
	luci-i18n-base-zh-cn luci-theme-carbon luci-i18n-carbon-zh-cn \
	luci-i18n-firewall-zh-cn luci-i18n-package-manager-zh-cn \
	luci-app-iptv luci-i18n-iptv-zh-cn \
	luci-app-passwall luci-i18n-passwall-zh-cn \
	htop
endef
TARGET_DEVICES += zte_skd848

# SKD849 (ZX279131): kernel-slot mode only (parallel NAND via Denali).
#   stock U-Boot -> BootImageNum=0 -> loader @kernel0 front 2M (ZTE 131 slot)
#   -> loader [0] -> kernel1 @0x2200000 (ZTE 131 slot + pure FIT)
#   -> concatenated 202 MiB shared UBI (ubiconcat0 30M + ubiconcat1 176M).
define Device/zte_skd849
  $(call Device/FitImage)
  DEVICE_VENDOR := ZTE
  DEVICE_MODEL := SKD849
  SOC := zx279131
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  DEVICE_DTS_CONFIG := conf@00080002
  KERNEL = kernel-bin | libdeflate-gzip | fit-zx gzip $$(KDIR)/image-$$(DEVICE_DTS).dtb | skd849-kernel-slot
  KERNEL_INITRAMFS = kernel-bin | libdeflate-gzip | fit-zx gzip $$(KDIR)/image-$$(DEVICE_DTS).dtb
  KERNEL_SIZE := 31744k
  IMAGES := sysupgrade.bin
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
  DEVICE_PACKAGES += kmod-gpio-button-hotplug $(ZX279131_USB_PACKAGES) \
	kmod-mt7915e kmod-mt7915-firmware kmod-mt7916-firmware wpad-basic-mbedtls \
	kmod-nft-bridge kmod-nf-conntrack-bridge iperf3 \
	kmod-zx279131-pon zx279131-pon-tools zte-pon-calibrate \
	luci luci-ssl default-settings-chn \
	luci-app-zx279131-pon luci-i18n-zx279131-pon-zh-cn \
	luci-app-zx279131-hw luci-i18n-zx279131-hw-zh-cn \
	luci-i18n-base-zh-cn luci-theme-carbon luci-i18n-carbon-zh-cn \
	luci-i18n-firewall-zh-cn luci-i18n-package-manager-zh-cn \
	luci-app-iptv luci-i18n-iptv-zh-cn \
	luci-app-passwall luci-i18n-passwall-zh-cn \
	htop
endef
TARGET_DEVICES += zte_skd849
