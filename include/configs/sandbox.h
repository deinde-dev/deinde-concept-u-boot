/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (c) 2011 The Chromium OS Authors.
 */

#ifndef __CONFIG_H
#define __CONFIG_H

#define CFG_MALLOC_F_ADDR		0x000f4000

/* Size of our emulated memory */
#define SB_CONCAT(x, y) x ## y
#define SB_TO_UL(s) SB_CONCAT(s, UL)
#define CFG_SYS_SDRAM_BASE		0
#define CFG_SYS_SDRAM_SIZE \
		(SB_TO_UL(CONFIG_SANDBOX_RAM_SIZE_MB) << 20)

#define CFG_SYS_BAUDRATE_TABLE	{4800, 9600, 19200, 38400, 57600,\
					115200}

/* Unused but necessary to build */
#define CFG_SYS_UBOOT_BASE	CONFIG_PPL_TEXT_BASE

/*
 * The emulated CFI chip is allocated at start-up, so the CFI driver gets the
 * bank address from cfi_flash_bank_addr() rather than from this list
 */
#define CFG_SYS_FLASH_BANKS_LIST	{ 0 }

/* The POST word lives in a variable, not at a fixed address */
#define CFG_POST_EXTERNAL_WORD_FUNCS

/*
 * Scan the emulated I2C bus, so that the diag command has a test to run. Only
 * run it on request: a scan at every boot would bind a device for each of the
 * 127 addresses and say so on the console.
 */
#define CFG_POST			CFG_SYS_POST_I2C
#define CFG_SYS_POST_I2C_FLAGS		(POST_RAM | POST_MANUAL)

#endif
