// SPDX-License-Identifier: GPL-2.0+
/*
 * Emulated CFI-conformant parallel NOR flash for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <errno.h>
#include <flash.h>
#include <malloc.h>
#include <mapmem.h>
#include <asm/io.h>
#include <asm/state.h>
#include <linux/kernel.h>
#include <linux/sizes.h>
#include <linux/string.h>
#include <mtd/cfi_flash.h>

/* number of erase sectors in the emulated chip */
#define SBF_SECTS		4

/* size of each erase sector */
#define SBF_SECT_SIZE		SZ_64K

/* total size of the emulated chip */
#define SBF_SIZE		(SBF_SECTS * SBF_SECT_SIZE)

/* the chip is 16 bits wide, so the driver addresses it a word at a time */
#define SBF_PORTWIDTH		2

/* JEDEC codes the chip returns in autoselect mode */
#define SBF_MANUFACTURER	0x01	/* AMD */
#define SBF_DEVICE		0x2249

/*
 * Word addresses of the unlock cycles. A real chip decodes only the low 11
 * bits of these, so the driver can send them relative to any sector
 */
#define SBF_UNLOCK1		0x555
#define SBF_UNLOCK2		0x2aa
#define SBF_ADDR_MASK		0x7ff

/* word address which starts a CFI query */
#define SBF_CFI_ADDR		0x55

/* chip-erase command, which follows the same cycles as a sector erase */
#define SBF_CMD_ERASE_CHIP	0x10

/**
 * enum sbf_mode - what the chip returns when it is read
 *
 * @SBF_MODE_READ: the contents of the array
 * @SBF_MODE_CFI: the CFI query table
 * @SBF_MODE_ID: the JEDEC manufacturer and device codes
 */
enum sbf_mode {
	SBF_MODE_READ,
	SBF_MODE_CFI,
	SBF_MODE_ID,
};

/**
 * enum sbf_state - how far through a command sequence the chip is
 *
 * @SBF_STATE_IDLE: waiting for the first cycle of a command
 * @SBF_STATE_UNLOCK1: the first unlock cycle has arrived
 * @SBF_STATE_UNLOCK2: the second one has arrived too
 * @SBF_STATE_PROGRAM: the next write programs a word
 * @SBF_STATE_ERASE: an erase command is being assembled
 * @SBF_STATE_ERASE1: ...and its first unlock cycle has arrived
 * @SBF_STATE_ERASE2: ...and its second, so the next write confirms it
 */
enum sbf_state {
	SBF_STATE_IDLE,
	SBF_STATE_UNLOCK1,
	SBF_STATE_UNLOCK2,
	SBF_STATE_PROGRAM,
	SBF_STATE_ERASE,
	SBF_STATE_ERASE1,
	SBF_STATE_ERASE2,
};

/**
 * struct sbf_priv - state of the emulated chip
 *
 * @buf: the flash array itself, which is also the memory-mapped window
 * @mode: what a read returns
 * @state: how far through a command sequence the chip is
 */
struct sbf_priv {
	u8 *buf;
	enum sbf_mode mode;
	enum sbf_state state;
};

static struct sbf_priv sbf;

/*
 * The CFI query table, as the chip presents it from word address 0x10. The
 * driver reads it a byte at a time, so each entry is one byte of the
 * structure which include/mtd/cfi_flash.h describes
 */
static const u8 sbf_cfi_table[] = {
	'Q', 'R', 'Y',		/* 0x10: the query signature */
	0x02, 0x00,		/* 0x13: AMD standard command set */
	0x00, 0x00,		/* 0x15: no extended query table */
	0x00, 0x00,		/* 0x17: no alternative command set */
	0x00, 0x00,		/* 0x19: nor an alternative query table */
	0x27, 0x36,		/* 0x1b: Vcc 2.7V to 3.6V */
	0x00, 0x00,		/* 0x1d: no Vpp */
	0x04, 0x00,		/* 0x1f: word write 16us, no buffered write */
	0x0a, 0x00,		/* 0x21: sector erase 1024ms, no chip erase */
	0x00, 0x00,		/* 0x23: and none of them take any longer */
	0x00, 0x00,		/* 0x25: */
	0x12,			/* 0x27: 2^18 bytes, so 256KB */
	0x01, 0x00,		/* 0x28: a 16-bit interface */
	0x00, 0x00,		/* 0x2a: no write buffer */
	0x01,			/* 0x2c: one erase region */
	0x03, 0x00, 0x00, 0x01,	/* 0x2d: four sectors of 64KB */
};

/**
 * sbf_value() - Work out what the chip returns for a word address
 *
 * This covers the modes in which the chip returns something other than the
 * contents of its array
 *
 * @priv: Emulator state
 * @word: Word address being read
 * Return: value the chip puts on the bus
 */
static uint sbf_value(const struct sbf_priv *priv, uint word)
{
	if (priv->mode == SBF_MODE_ID) {
		switch (word & SBF_ADDR_MASK) {
		case FLASH_OFFSET_MANUFACTURER_ID:
			return SBF_MANUFACTURER;
		case FLASH_OFFSET_DEVICE_ID:
			return SBF_DEVICE;
		}
		return 0;
	}

	/* SBF_MODE_CFI */
	word -= FLASH_OFFSET_CFI_RESP;
	if (word >= ARRAY_SIZE(sbf_cfi_table))
		return 0;

	return sbf_cfi_table[word];
}

static long sbf_read(void *ctx, const void *addr, enum sandboxio_size_t size)
{
	const struct sbf_priv *priv = ctx;
	uint offset = (const u8 *)addr - priv->buf;
	uint value;

	if (priv->mode == SBF_MODE_READ) {
		switch (size) {
		case SB_SIZE_8:
			return *(const u8 *)addr;
		case SB_SIZE_16:
			return *(const u16 *)addr;
		case SB_SIZE_32:
			return *(const u32 *)addr;
		case SB_SIZE_64:
			return *(const u64 *)addr;
		}
	}

	value = sbf_value(priv, offset / SBF_PORTWIDTH);

	/*
	 * A byte read picks one half of the word the chip presents, the low
	 * one first since sandbox is little-endian
	 */
	if (size == SB_SIZE_8)
		return (offset % SBF_PORTWIDTH ? value >> 8 : value) & 0xff;

	return value;
}

/**
 * sbf_program() - Program a word, as a write in programming mode does
 *
 * A NOR cell can only be taken from one to zero, so this clears bits rather
 * than storing the value. The driver checks that the word is erased enough
 * before it starts, so there is nothing to report here
 *
 * @priv: Emulator state
 * @offset: Byte offset into the array
 * @val: Value to program
 * @size: Width of the access
 */
static void sbf_program(struct sbf_priv *priv, uint offset, uint val,
			enum sandboxio_size_t size)
{
	switch (size) {
	case SB_SIZE_8:
		priv->buf[offset] &= val;
		break;
	case SB_SIZE_16:
		*(u16 *)(priv->buf + offset) &= val;
		break;
	case SB_SIZE_32:
		*(u32 *)(priv->buf + offset) &= val;
		break;
	case SB_SIZE_64:
		*(u64 *)(priv->buf + offset) &= val;
		break;
	}
}

static void sbf_write(void *ctx, void *addr, unsigned int val,
		      enum sandboxio_size_t size)
{
	struct sbf_priv *priv = ctx;
	uint offset = (u8 *)addr - priv->buf;
	uint word = (offset / SBF_PORTWIDTH) & SBF_ADDR_MASK;
	uint cmd = val & 0xff;

	/*
	 * In programming mode the bus carries data rather than a command, so
	 * this must come before anything looks at the value
	 */
	if (priv->state == SBF_STATE_PROGRAM) {
		sbf_program(priv, offset, val, size);
		priv->state = SBF_STATE_IDLE;
		return;
	}

	/* a reset returns the chip to reading its array, whatever it was at */
	if (cmd == AMD_CMD_RESET || cmd == FLASH_CMD_RESET) {
		priv->mode = SBF_MODE_READ;
		priv->state = SBF_STATE_IDLE;
		return;
	}

	switch (priv->state) {
	case SBF_STATE_IDLE:
		if (word == SBF_CFI_ADDR && cmd == FLASH_CMD_CFI)
			priv->mode = SBF_MODE_CFI;
		else if (word == SBF_UNLOCK1 && cmd == AMD_CMD_UNLOCK_START)
			priv->state = SBF_STATE_UNLOCK1;
		break;
	case SBF_STATE_UNLOCK1:
		priv->state = word == SBF_UNLOCK2 && cmd == AMD_CMD_UNLOCK_ACK ?
			SBF_STATE_UNLOCK2 : SBF_STATE_IDLE;
		break;
	case SBF_STATE_UNLOCK2:
		priv->state = SBF_STATE_IDLE;
		if (word != SBF_UNLOCK1)
			break;
		switch (cmd) {
		case FLASH_CMD_READ_ID:
			priv->mode = SBF_MODE_ID;
			break;
		case AMD_CMD_WRITE:
			priv->mode = SBF_MODE_READ;
			priv->state = SBF_STATE_PROGRAM;
			break;
		case AMD_CMD_ERASE_START:
			priv->mode = SBF_MODE_READ;
			priv->state = SBF_STATE_ERASE;
			break;
		}
		break;
	case SBF_STATE_ERASE:
		priv->state = word == SBF_UNLOCK1 &&
			cmd == AMD_CMD_UNLOCK_START ?
			SBF_STATE_ERASE1 : SBF_STATE_IDLE;
		break;
	case SBF_STATE_ERASE1:
		priv->state = word == SBF_UNLOCK2 && cmd == AMD_CMD_UNLOCK_ACK ?
			SBF_STATE_ERASE2 : SBF_STATE_IDLE;
		break;
	case SBF_STATE_ERASE2:
		priv->state = SBF_STATE_IDLE;
		if (cmd == AMD_CMD_ERASE_SECTOR) {
			uint sect = offset / SBF_SECT_SIZE;

			memset(priv->buf + sect * SBF_SECT_SIZE, 0xff,
			       SBF_SECT_SIZE);
		} else if (cmd == SBF_CMD_ERASE_CHIP && word == SBF_UNLOCK1) {
			memset(priv->buf, 0xff, SBF_SIZE);
		}
		break;
	case SBF_STATE_PROGRAM:
		break;
	}
}

/**
 * sbf_init() - Create the emulated chip
 *
 * The array is also the window the driver reads and writes, so the emulator
 * only has to take a hand where the chip returns something else
 *
 * @priv: Emulator state
 * Return: 0 if OK, -ve on error
 */
static int sbf_init(struct sbf_priv *priv)
{
	int ret;

	priv->buf = memalign(SBF_SECT_SIZE, SBF_SIZE);
	if (!priv->buf)
		return -ENOMEM;

	/* an erased NOR chip reads as all ones */
	memset(priv->buf, 0xff, SBF_SIZE);
	priv->mode = SBF_MODE_READ;
	priv->state = SBF_STATE_IDLE;

	ret = sandbox_mmio_add(priv->buf, SBF_SIZE, sbf_read, sbf_write, priv);
	if (ret) {
		free(priv->buf);
		priv->buf = NULL;
		return ret;
	}

	return 0;
}

/*
 * The driver's own accessors are written in terms of the raw I/O forms, which
 * on sandbox reach memory directly and so never arrive at the emulation.
 * Override them with the ordinary ones, which go through sandbox_read() and
 * sandbox_write(). The chip is 16 bits wide, so the 64-bit pair is never
 * called and is left as the driver has it.
 */
u8 flash_read8(void *addr)
{
	return readb(addr);
}

u16 flash_read16(void *addr)
{
	return readw(addr);
}

u32 flash_read32(void *addr)
{
	return readl(addr);
}

void flash_write8(u8 value, void *addr)
{
	writeb(value, addr);
}

void flash_write16(u16 value, void *addr)
{
	writew(value, addr);
}

void flash_write32(u32 value, void *addr)
{
	writel(value, addr);
}

phys_addr_t cfi_flash_bank_addr(int i)
{
	struct sbf_priv *priv = &sbf;

	if (i)
		return 0;
	if (!priv->buf && sbf_init(priv))
		return 0;

	return map_to_sysmem(priv->buf);
}
