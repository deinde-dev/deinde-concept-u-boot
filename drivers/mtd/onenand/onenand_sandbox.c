// SPDX-License-Identifier: GPL-2.0+
/*
 * Emulated OneNAND device for sandbox
 *
 * This presents the register window which drivers/mtd/onenand/onenand_base.c
 * expects, so that the real driver runs unchanged: the device and version IDs
 * read from BootRAM and from the registers, the load, program, erase and
 * unlock commands, and the BufferRAM the data passes through. Each erase
 * block is held in memory, allocated when something is written to it.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY UCLASS_MTD

#include <log.h>
#include <malloc.h>
#include <onenand_uboot.h>
#include <asm/io.h>
#include <asm/state.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/onenand.h>
#include <linux/sizes.h>

/* size of the window holding the BufferRAM and the registers */
#define SBO_WINDOW_SIZE		(ONENAND_REG_ECC_S3 + 2)

/* what the emulated chip reports */
#define SBO_DEVICE_ID		ONENAND_DEVICE_IS_DEMUX
/* the process field must be non-zero, so that the chip has no lock scheme */
#define SBO_VERSION_ID		0x0121
#define SBO_BOOT_SIZE		512

/*
 * Geometry. The density field of the device ID gives the chip size, so the
 * smallest chip which can be described is 16MB; the page size comes from the
 * data-buffer-size register and gives 64 bytes of spare area per page and 64
 * pages per erase block.
 */
#define SBO_PAGE_SIZE		2048
#define SBO_OOB_SIZE		(SBO_PAGE_SIZE / 32)
#define SBO_PAGES_PER_BLOCK	64
#define SBO_CHUNK_SIZE		(SBO_PAGE_SIZE + SBO_OOB_SIZE)
#define SBO_BLOCK_SIZE		(SBO_CHUNK_SIZE * SBO_PAGES_PER_BLOCK)
#define SBO_CHIP_SIZE		SZ_16M
#define SBO_BLOCKS		(SBO_CHIP_SIZE / \
				 (SBO_PAGE_SIZE * SBO_PAGES_PER_BLOCK))

/**
 * struct sbo_priv - state of the emulated chip
 *
 * @base: window holding the BufferRAM and the registers
 * @block: contents of each erase block, NULL until something is written to it
 */
struct sbo_priv {
	u8 *base;
	u8 *block[SBO_BLOCKS];
};

static struct sbo_priv sbo;

static uint sbo_reg(struct sbo_priv *priv, uint offset)
{
	return *(u16 *)(priv->base + offset);
}

static void sbo_set_reg(struct sbo_priv *priv, uint offset, uint val)
{
	*(u16 *)(priv->base + offset) = val;
}

/**
 * sbo_block() - Find the contents of an erase block
 *
 * @priv: emulator state
 * @block: block number
 * @alloc: true to allocate the block if it is not present, false to report it
 *	as erased
 * Return: pointer to the block contents, or NULL if there are none
 */
static u8 *sbo_block(struct sbo_priv *priv, uint block, bool alloc)
{
	u8 *buf = priv->block[block];

	if (!buf && alloc) {
		buf = malloc(SBO_BLOCK_SIZE);
		if (!buf)
			return NULL;
		memset(buf, 0xff, SBO_BLOCK_SIZE);
		priv->block[block] = buf;
	}

	return buf;
}

/* program @len bytes, which can only clear bits, as a real device does */
static void sbo_program(u8 *dest, const u8 *src, uint len)
{
	uint i;

	for (i = 0; i < len; i++)
		dest[i] &= src[i];
}

/**
 * sbo_command() - Carry out a command written to the command register
 *
 * The block, the page and the BufferRAM to use come from the address
 * registers, as they do on a real chip. This sets the interrupt and
 * controller-status registers which the driver then polls.
 *
 * @priv: emulator state
 * @cmd: command to carry out
 */
static void sbo_command(struct sbo_priv *priv, uint cmd)
{
	uint block, page, dataram, intr, ctrl;
	u8 *data, *oob, *chunk;

	block = sbo_reg(priv, ONENAND_REG_START_ADDRESS1);
	page = (sbo_reg(priv, ONENAND_REG_START_ADDRESS8) >>
		ONENAND_FPA_SHIFT) & ONENAND_FPA_MASK;
	dataram = (sbo_reg(priv, ONENAND_REG_START_BUFFER) >>
		   (ONENAND_BSA_SHIFT + 2)) & 1;
	data = priv->base + ONENAND_DATARAM + dataram * SBO_PAGE_SIZE;
	oob = priv->base + ONENAND_SPARERAM + dataram * SBO_OOB_SIZE;
	intr = ONENAND_INT_MASTER;
	ctrl = 0;

	if (block >= SBO_BLOCKS || page >= SBO_PAGES_PER_BLOCK) {
		log_debug("block %x page %x out of range\n", block, page);
		sbo_set_reg(priv, ONENAND_REG_INTERRUPT, intr);
		sbo_set_reg(priv, ONENAND_REG_CTRL_STATUS, ONENAND_CTRL_ERROR);
		return;
	}

	switch (cmd) {
	case ONENAND_CMD_READ:
	case ONENAND_CMD_READOOB:
		chunk = sbo_block(priv, block, false);
		if (chunk) {
			chunk += page * SBO_CHUNK_SIZE;
			if (cmd == ONENAND_CMD_READ)
				memcpy(data, chunk, SBO_PAGE_SIZE);
			memcpy(oob, chunk + SBO_PAGE_SIZE, SBO_OOB_SIZE);
		} else {
			if (cmd == ONENAND_CMD_READ)
				memset(data, 0xff, SBO_PAGE_SIZE);
			memset(oob, 0xff, SBO_OOB_SIZE);
		}
		intr |= ONENAND_INT_READ;
		break;
	case ONENAND_CMD_PROG:
	case ONENAND_CMD_PROGOOB:
		chunk = sbo_block(priv, block, true);
		if (!chunk) {
			ctrl = ONENAND_CTRL_ERROR;
			break;
		}
		chunk += page * SBO_CHUNK_SIZE;
		if (cmd == ONENAND_CMD_PROG)
			sbo_program(chunk, data, SBO_PAGE_SIZE);
		sbo_program(chunk + SBO_PAGE_SIZE, oob, SBO_OOB_SIZE);
		intr |= ONENAND_INT_WRITE;
		break;
	case ONENAND_CMD_ERASE:
		chunk = sbo_block(priv, block, false);
		if (chunk)
			memset(chunk, 0xff, SBO_BLOCK_SIZE);
		intr |= ONENAND_INT_ERASE;
		break;
	case ONENAND_CMD_RESET:
		intr |= ONENAND_INT_RESET;
		break;
	case ONENAND_CMD_UNLOCK:
	case ONENAND_CMD_UNLOCK_ALL:
		sbo_set_reg(priv, ONENAND_REG_WP_STATUS, ONENAND_WP_US);
		break;
	case ONENAND_CMD_LOCK:
		sbo_set_reg(priv, ONENAND_REG_WP_STATUS, ONENAND_WP_LS);
		break;
	case ONENAND_CMD_LOCK_TIGHT:
		sbo_set_reg(priv, ONENAND_REG_WP_STATUS, ONENAND_WP_LTS);
		break;
	default:
		log_debug("unknown command %x\n", cmd);
		ctrl = ONENAND_CTRL_ERROR;
		break;
	}

	sbo_set_reg(priv, ONENAND_REG_INTERRUPT, intr);
	sbo_set_reg(priv, ONENAND_REG_CTRL_STATUS, ctrl);
}

/* BootRAM takes only the two commands used to identify the chip */
static void sbo_bootram(struct sbo_priv *priv, uint cmd)
{
	switch (cmd) {
	case ONENAND_CMD_READID:
		sbo_set_reg(priv, ONENAND_BOOTRAM, ONENAND_MFR_SAMSUNG);
		sbo_set_reg(priv, ONENAND_BOOTRAM + 2, SBO_DEVICE_ID);
		break;
	case ONENAND_CMD_RESET:
		sbo_set_reg(priv, ONENAND_REG_INTERRUPT,
			    ONENAND_INT_MASTER | ONENAND_INT_RESET);
		break;
	}
}

static long sbo_read(void *ctx, const void *addr, enum sandboxio_size_t size)
{
	if (size != SB_SIZE_16)
		return 0;

	return *(const u16 *)addr;
}

static void sbo_write(void *ctx, void *addr, unsigned int val,
		      enum sandboxio_size_t size)
{
	struct sbo_priv *priv = ctx;
	uint offset = (u8 *)addr - priv->base;

	if (size != SB_SIZE_16)
		return;

	*(u16 *)addr = val;
	if (offset < ONENAND_DATARAM)
		sbo_bootram(priv, val);
	else if (offset == ONENAND_REG_COMMAND)
		sbo_command(priv, val);
}

int onenand_board_init(struct mtd_info *mtd)
{
	struct onenand_chip *this = mtd->priv;
	struct sbo_priv *priv = &sbo;
	int ret;

	priv->base = memalign(SZ_4K, SBO_WINDOW_SIZE);
	if (!priv->base)
		return log_msg_ret("sbb", -ENOMEM);
	memset(priv->base, '\0', SBO_WINDOW_SIZE);

	sbo_set_reg(priv, ONENAND_REG_MANUFACTURER_ID, ONENAND_MFR_SAMSUNG);
	sbo_set_reg(priv, ONENAND_REG_DEVICE_ID, SBO_DEVICE_ID);
	sbo_set_reg(priv, ONENAND_REG_VERSION_ID, SBO_VERSION_ID);
	sbo_set_reg(priv, ONENAND_REG_DATA_BUFFER_SIZE, SBO_PAGE_SIZE);
	sbo_set_reg(priv, ONENAND_REG_BOOT_BUFFER_SIZE, SBO_BOOT_SIZE);
	sbo_set_reg(priv, ONENAND_REG_NUM_BUFFERS, MAX_BUFFERRAM);
	sbo_set_reg(priv, ONENAND_REG_WP_STATUS, ONENAND_WP_US);

	ret = sandbox_mmio_add(priv->base, SBO_WINDOW_SIZE, sbo_read, sbo_write,
			       priv);
	if (ret) {
		free(priv->base);
		priv->base = NULL;
		return log_msg_ret("sbm", ret);
	}

	this->base = priv->base;
	this->priv = priv;

	return 0;
}
