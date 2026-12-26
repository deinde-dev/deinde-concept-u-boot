# SPDX-License-Identifier: GPL-2.0+
#
# Copyright (c) 2013 Google, Inc
# Copyright 2022-2023 Arm Limited and/or its affiliates <open-source-office@arm.com>

obj-$(CONFIG_CMDLINE) += command.o
ifdef CONFIG_HUSH_PARSER
obj-$(CONFIG_CONSOLE_RECORD) += test.o test_echo.o
endif
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_HUSH_OLD_PARSER) += showvar.o
obj-$(CONFIG_ENV_SUPPORT) += setenv.o
obj-$(CONFIG_ENV_IS_IN_SANDBOX) += eraseenv.o
ifdef CONFIG_CMD_SAVEENV
obj-$(CONFIG_ENV_IS_IN_SANDBOX) += saveenv.o
endif
endif
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_SHIM) += shim.o
obj-$(CONFIG_CMD_PAUSE) += test_pause.o
endif
obj-$(CONFIG_HUSH_PARSER) += exit.o
obj-$(CONFIG_X86) += cpuid.o msr.o mtrr.o
obj-$(CONFIG_APIC) += ioapic.o
obj-$(CONFIG_ARCH_AMD_TURIN) += turin.o
obj-$(CONFIG_CMD_ADDR_FIND) += addr_find.o
obj-$(CONFIG_CMD_ADDRMAP) += addrmap.o
obj-$(CONFIG_CMD_BINOP) += binop.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_2048) += 2048.o
obj-$(CONFIG_CMD_ABOOTIMG) += abootimg.o
obj-$(CONFIG_CMD_ADTIMG) += adtimg.o
obj-$(CONFIG_CMD_ACPI) += acpi.o
obj-$(CONFIG_CFI_SANDBOX) += armflash.o
obj-$(CONFIG_CMD_ASKENV) += askenv.o
obj-$(CONFIG_CMD_AVB) += avb.o
obj-$(CONFIG_CMD_AXI) += axi.o
endif
obj-$(CONFIG_CMD_BACKTRACE) += backtrace.o
obj-$(CONFIG_CMD_BDI) += bdinfo.o
ifdef CONFIG_CONSOLE_RECORD
ifdef CONFIG_BLKMAP
obj-$(CONFIG_CMD_BCB) += bcb.o
obj-$(CONFIG_CMD_BLOCK_CACHE) += blkcache.o
obj-$(CONFIG_CMD_BLKMAP) += blkmap.o
endif
obj-$(CONFIG_CMD_BMP) += bmp.o
obj-$(CONFIG_CMD_VIDIMG) += vidimg.o
ifdef CONFIG_DM_BOOTCOUNT
obj-$(CONFIG_CMD_BOOTCOUNT) += bootcount.o
endif
obj-$(CONFIG_CMD_BOOTD) += bootd.o
obj-$(CONFIG_CMD_BOOTEFI) += bootefi.o
obj-$(CONFIG_CMD_BOOTMENU) += bootmenu.o
endif
obj-$(CONFIG_CMD_BOOTSTAGE) += bootstage.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_CACHE) += cache.o
obj-$(CONFIG_CMD_CBFS) += cbfs.o
obj-$(CONFIG_CMD_CHID) += chid.o
obj-$(CONFIG_HUSH_SELECTABLE) += cli.o
obj-$(CONFIG_CMD_CLK) += clk.o
ifdef CONFIG_BLKMAP
obj-$(CONFIG_CMD_CLONE) += clone.o
endif
obj-$(CONFIG_CMD_CLS) += cls.o
obj-$(CONFIG_CMD_DEMO) += demo.o
ifdef CONFIG_SANDBOX
ifdef CONFIG_DFU_SF
obj-$(CONFIG_CMD_DFU) += dfu.o
endif
endif
obj-$(CONFIG_CMD_DIAG) += diag.o
obj-$(CONFIG_CMD_DM) += dm.o
endif
obj-$(CONFIG_CMD_CONFIG) += config.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_CONSOLE) += coninfo.o
obj-$(CONFIG_CMD_CRC32) += crc32.o
ifdef CONFIG_CMD_CROS_EC
obj-$(CONFIG_CROS_EC_SANDBOX) += cros_ec.o
endif
obj-$(CONFIG_CMD_CYCLIC) += cyclic.o
endif
obj-$(CONFIG_COREBOOT_SYSINFO) += coreboot.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_E1000) += e1000.o
obj-$(CONFIG_CMD_EDITENV) += editenv.o
obj-$(CONFIG_EFI_CLIENT_SANDBOX) += efi.o
obj-$(CONFIG_EFI_CLIENT_SANDBOX_APP) += efi.o
obj-$(CONFIG_CMD_EFICONFIG) += eficonfig.o
obj-$(CONFIG_CMD_EFIDEBUG) += efidebug.o
obj-$(CONFIG_CMD_EFI_GET_ENV) += efigetenv.o
obj-$(CONFIG_ENV_SUPPORT) += env.o
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_EROFS) += erofsload.o erofsls.o
endif
obj-$(CONFIG_CMD_ETHSW) += ethsw.o
obj-$(CONFIG_CMD_EVENT) += event.o
obj-$(CONFIG_CMD_EXCEPTION) += exception.o
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_EXT4) += ext4ls.o
obj-$(CONFIG_CMD_EXT4_WRITE) += ext4write.o
endif
obj-$(CONFIG_CMD_EXTENSION) += extension.o
endif
ifdef CONFIG_CONSOLE_RECORD
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_FAT) += fatinfo.o fatload.o fatls.o fatsize.o
ifdef CONFIG_FAT_WRITE
obj-$(CONFIG_CMD_FAT) += fatmkdir.o fatrm.o fatwrite.o
endif
endif
endif
obj-$(CONFIG_CMD_FDT) += fdt.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_NOR_FLASH_SANDBOX) += flash.o
obj-$(CONFIG_CMD_FPGA) += fpga.o
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_FS_LEGACY) += fs_legacy.o
ifdef CONFIG_CMD_FS_LEGACY
# fsinfo lives in cmd/fs_legacy.c, so it needs that file as well as the
# option; the JFFS2 command of the same name has its tests in jffs2.o
obj-$(CONFIG_CMD_FSINFO) += fsinfo.o
endif
ifdef CONFIG_CMD_VFS
obj-y += fstype.o
else
obj-$(CONFIG_CMD_FS_LEGACY) += fstype.o
endif
endif
ifdef CONFIG_CMD_VFS
obj-y += fstypes.o
else
obj-$(CONFIG_CMD_FS_LEGACY) += fstypes.o
endif
obj-$(CONFIG_CMD_GETTIME) += gettime.o
obj-$(CONFIG_CMD_GREPENV) += grepenv.o
obj-$(CONFIG_CMD_HASH) += hash.o
obj-$(CONFIG_CMD_HELP) += help.o
obj-$(CONFIG_CMD_HISTORY) += history.o
endif
obj-$(CONFIG_CMD_I3C) += i3c.o
ifdef CONFIG_CONSOLE_RECORD
ifdef CONFIG_BLKMAP
obj-$(CONFIG_CMD_GPT) += gpt.o
endif
obj-$(CONFIG_CMD_IDE) += diskboot.o ide.o
obj-$(CONFIG_CMD_INI) += ini.o
obj-$(CONFIG_CMD_IRQ) += irq.o
ifdef CONFIG_CMD_JFFS2
# the test erases and writes the chip, so keep it to the emulated one
obj-$(CONFIG_NAND_SANDBOX) += jffs2.o
endif
endif
ifdef CONFIG_LEGACY_IMAGE_FORMAT
obj-$(CONFIG_CMD_IMI) += iminfo.o
endif
ifdef CONFIG_CONSOLE_RECORD
ifdef CONFIG_CMD_IMLS
# the test programs an image into the flash, so keep it to the emulated bank
obj-$(CONFIG_NOR_FLASH_SANDBOX) += imls.o
endif
obj-$(CONFIG_CMD_XIMG) += imxtract.o
obj-$(CONFIG_CMD_KASLRSEED) += kaslrseed.o
endif
obj-$(CONFIG_CMD_LICENSE) += license.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_LOADB) += loadb.o
endif
obj-$(CONFIG_CMD_LOADM) += loadm.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_LOADS) += loads.o
obj-$(CONFIG_CMD_LOG) += log.o
ifdef CONFIG_BLKMAP
obj-$(CONFIG_CMD_LUKS) += luks.o
endif
endif
obj-$(CONFIG_CMD_MALLOC) += malloc.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_MD5SUM) += md5sum.o
endif
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_MEMINFO) += meminfo.o
endif
obj-$(CONFIG_CMD_MEMORY) += mem_copy.o
obj-$(CONFIG_CMD_MEM_SEARCH) += mem_search.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_MEMORY) += cmp.o cp.o loop.o md.o mm.o mw.o nm.o
obj-$(CONFIG_LOOPW) += loopw.o
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_MDIO) += mdio.o
obj-$(CONFIG_CMD_MEMORY) += base.o
obj-$(CONFIG_CMD_MEMTEST) += mtest.o
obj-$(CONFIG_CMD_MII) += mii.o
obj-$(CONFIG_CMD_MTD) += mtd.o
obj-$(CONFIG_CMD_MTDPARTS) += chpart.o mtdparts.o
obj-$(CONFIG_CMD_NAND) += nand.o nboot.o
# the tests erase and write the chip, so keep them to the emulated one
obj-$(CONFIG_ONENAND_SANDBOX) += onenand.o
endif
obj-$(CONFIG_CMD_MX_CYCLIC) += mdc.o mwc.o
obj-$(CONFIG_CMD_RANDOM) += random.o
endif
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_NVME) += nvme.o
endif
ifdef CONFIG_CONSOLE_RECORD
ifdef CONFIG_BLKMAP
obj-$(CONFIG_CMD_PART) += part.o
endif
obj-$(CONFIG_CMD_OSD) += osd.o
obj-$(CONFIG_CMD_PMIC) += pmic.o
obj-$(CONFIG_CMD_PSTORE) += pstore.o
ifdef CONFIG_CMD_PVBLOCK
obj-$(CONFIG_PVBLOCK_SANDBOX) += pvblock.o
endif
obj-$(CONFIG_CMD_PXE) += pxe.o
endif
obj-$(CONFIG_CMD_PART_FIND) += part_find.o
ifdef CONFIG_CMD_PCI
obj-$(CONFIG_CMD_PCI_MPS) += pci_mps.o
obj-$(CONFIG_SANDBOX) += pci.o
endif
obj-$(CONFIG_CMD_QFW) += qfw.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_REGULATOR) += regulator.o
obj-$(CONFIG_SYSRESET_CMD_RESET) += reset.o
obj-$(CONFIG_CMD_RUN) += run.o
endif
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_SANDBOX_SBI) += sbi.o
obj-$(CONFIG_CMD_SEAMA) += seama.o
obj-$(CONFIG_CMD_SHA1SUM) += sha1sum.o
obj-$(CONFIG_CMD_SM3SUM) += sm3sum.o
obj-$(CONFIG_SANDBOX_SMCCC) += smccc.o
obj-$(CONFIG_CMD_TERMINAL) += terminal.o
obj-$(CONFIG_TEST_FDTDEC) += test_fdtdec.o
obj-$(CONFIG_CMD_TRACE) += trace.o
endif
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_ADC) += adc.o
obj-$(CONFIG_CMD_AES) += aes.o
obj-$(CONFIG_CMD_BIND) += bind.o
obj-$(CONFIG_CMD_BOOTCTL) += bootctl.o
obj-$(CONFIG_CMD_BOOTI) += booti.o
obj-$(CONFIG_CMD_BOOTM) += bootm.o
obj-$(CONFIG_CMD_BOOTZ) += bootz.o
obj-$(CONFIG_CMD_BUTTON) += button.o
obj-$(CONFIG_CMD_CPU) += cpu.o
obj-$(CONFIG_CMD_ELF) += bootelf.o
obj-$(CONFIG_CMD_ELF_BOOTVX) += bootvx.o
obj-$(CONFIG_CMD_DATE) += date.o
obj-$(CONFIG_CMD_DHRYSTONE) += dhry.o
obj-$(CONFIG_CMD_EEPROM) += eeprom.o
obj-$(CONFIG_CMD_FASTBOOT) += fastboot.o
obj-$(CONFIG_CONSOLE_TRUETYPE) += font.o
obj-$(CONFIG_SANDBOX_FUSE) += fuse.o
obj-$(CONFIG_CMD_GO) += go.o
obj-$(CONFIG_CMD_GPIO) += gpio.o
obj-$(CONFIG_CMD_I2C) += i2c.o
ifdef CONFIG_CMD_PCI
obj-$(CONFIG_CMD_IO) += io.o
endif
obj-$(CONFIG_CMD_IOTRACE) += iotrace.o
obj-$(CONFIG_CMD_ITEST) += itest.o
obj-$(CONFIG_CMD_LED) += led.o
obj-$(CONFIG_CMD_LSBLK) += lsblk.o
obj-$(CONFIG_CMD_MBR) += mbr.o
obj-$(CONFIG_CMD_MISC) += misc.o
obj-$(CONFIG_CMD_MMC) += mmc.o mmcinfo.o
obj-$(CONFIG_CMD_MOUSE) += mouse.o
obj-$(CONFIG_CMD_NET) += net.o
obj-$(CONFIG_CMD_OPTEE) += optee.o
obj-$(CONFIG_CMD_OPTEE_RPMB) += optee_rpmb.o
obj-$(CONFIG_CMD_PINMUX) += pinmux.o
obj-$(CONFIG_CMD_PMC) += pmc.o
obj-$(CONFIG_CMD_POWEROFF) += poweroff.o
obj-$(CONFIG_CMD_PWM) += pwm.o
obj-$(CONFIG_CMD_READ) += rw.o
ifdef CONFIG_SANDBOX_DISPLAY
obj-$(CONFIG_CMD_READ_EDID) += read_edid.o
endif
ifdef CONFIG_REMOTEPROC_SANDBOX
obj-$(CONFIG_CMD_REMOTEPROC) += rproc.o
endif
obj-$(CONFIG_CMD_ROCKUSB) += rockusb.o
obj-$(CONFIG_CMD_SATA) += sata.o
obj-y += sb.o
obj-$(CONFIG_CMD_SCP03) += scp03.o
obj-$(CONFIG_CMD_SCSI) += scsi.o scsiboot.o
obj-$(CONFIG_CMD_USB_SDP) += sdp.o
obj-$(CONFIG_CMD_SETEXPR) += setexpr.o
obj-$(CONFIG_CMD_SF) += sf.o
obj-$(CONFIG_CMD_SMBIOS) += smbios.o
ifdef CONFIG_SOUND_SANDBOX
obj-$(CONFIG_CMD_SOUND) += sound.o
endif
obj-$(CONFIG_CMD_SPI) += sspi.o
obj-$(CONFIG_CMD_SPL) += spl.o
obj-$(CONFIG_CMD_SQUASHFS) += sqfsload.o sqfsls.o
obj-$(CONFIG_CMD_TEMPERATURE) += temperature.o
ifdef CONFIG_DFU_SF
obj-$(CONFIG_CMD_THOR_DOWNLOAD) += thordown.o
endif
obj-$(CONFIG_CMD_TIMER) += timer.o
obj-$(CONFIG_CMD_TPM_V1) += tpm.o
obj-$(CONFIG_CMD_TPM_V2) += tpm2.o
obj-$(CONFIG_CMD_TPM_TEST) += tpmtest.o
obj-$(CONFIG_CMD_TKEY) += tkey.o
obj-$(CONFIG_CMD_TLV_EEPROM) += tlv_eeprom.o
obj-$(CONFIG_CMD_UFETCH) += ufetch.o
ifdef CONFIG_BLKMAP
obj-$(CONFIG_CMD_USB_MASS_STORAGE) += ums.o
endif
ifdef CONFIG_CMD_USB
obj-y += usb.o
obj-$(CONFIG_USB_STORAGE) += usbboot.o
endif
obj-$(CONFIG_CMD_VBE) += vbe.o
ifdef CONFIG_VIRTIO_SANDBOX_EMUL
obj-$(CONFIG_CMD_VIRTIO) += virtio.o
endif
obj-$(CONFIG_CMD_WDT) += wdt.o
obj-$(CONFIG_CMD_ZSTDWRITE) += zstdwrite.o
ifdef CONFIG_NET_LEGACY
obj-$(CONFIG_CMD_BOOTP) += bootp.o
obj-$(CONFIG_CMD_CDP) += cdp.o
obj-$(CONFIG_CMD_DHCP) += dhcp.o
obj-$(CONFIG_CMD_DHCP6) += dhcp6.o
obj-$(CONFIG_CMD_DNS) += dns.o
obj-$(CONFIG_CMD_LINK_LOCAL) += linklocal.o
obj-$(CONFIG_CMD_NFS) += nfs.o
obj-$(CONFIG_CMD_PCAP) += pcap.o
obj-$(CONFIG_CMD_PING) += ping.o
obj-$(CONFIG_CMD_PING6) += ping6.o
obj-$(CONFIG_CMD_RARP) += rarpboot.o
obj-$(CONFIG_CMD_SNTP) += sntp.o
obj-$(CONFIG_CMD_TFTPBOOT) += tftpboot.o
obj-$(CONFIG_CMD_TFTPPUT) += tftpput.o
obj-$(CONFIG_CMD_TFTPSRV) += tftpsrv.o
obj-$(CONFIG_CMD_WGET) += wget.o
endif
obj-$(CONFIG_ARM_FFA_TRANSPORT) += armffa.o
endif
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_SLEEP) += sleep.o
obj-$(CONFIG_CMD_SOURCE) += source.o
obj-$(CONFIG_CMD_STRINGS) += strings.o
obj-$(CONFIG_CMD_CPU) += subcmd.o
obj-$(CONFIG_CMD_SYSBOOT) += sysboot.o
endif
obj-$(CONFIG_CMD_SPAWN) += spawn.o
ifdef CONFIG_CMD_ZIP
obj-$(CONFIG_CMD_UNZIP) += unzip.o
endif
obj-$(CONFIG_CMD_LZMADEC) += lzmadec.o
obj-$(CONFIG_CMD_UNLZ4) += unlz4.o
ifdef CONFIG_CONSOLE_RECORD
obj-$(CONFIG_CMD_TCPM) += tcpm.o
obj-$(CONFIG_CMD_TIME) += time.o
obj-$(CONFIG_CMD_UBIFS) += ubifs.o
obj-$(CONFIG_CMD_UFS) += ufs.o
obj-$(CONFIG_CMD_UUID) += uuid.o
obj-$(CONFIG_CMDLINE) += version.o
obj-$(CONFIG_CMD_W1) += w1.o
ifdef CONFIG_SANDBOX
obj-$(CONFIG_CMD_XXD) += xxd.o
endif
obj-$(CONFIG_CMD_ZBOOT) += zboot.o
ifdef CONFIG_BLKMAP
obj-$(CONFIG_CMD_ZFS) += zfs.o
endif
endif
