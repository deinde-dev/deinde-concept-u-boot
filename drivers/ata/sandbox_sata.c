// SPDX-License-Identifier: GPL-2.0+
/*
 * SATA controller emulator for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY UCLASS_AHCI

#include <ahci.h>
#include <blk.h>
#include <bootdev.h>
#include <dm.h>
#include <malloc.h>
#include <dm/device-internal.h>

/* block size of the emulated drive, in bytes */
#define SANDBOX_SATA_BLKSZ	512

/* size of the emulated drive in blocks, when the devicetree is silent */
#define SANDBOX_SATA_BLOCKS	0x1000

/* how the emulated drive identifies itself */
#define SANDBOX_SATA_MODEL	"SANDBOX SATA"
#define SANDBOX_SATA_FIRMWARE	"1.0"
#define SANDBOX_SATA_SERIAL	"0123456789"

/**
 * struct sandbox_sata_priv - state of the emulated controller
 *
 * The drive lives in memory, so its contents last only as long as the
 * controller is probed: a 'sata stop' followed by a 'sata init' gives an empty
 * drive again.
 *
 * @buf: Memory holding the contents of the drive
 * @blocks: Size of the drive in blocks
 */
struct sandbox_sata_priv {
	u8 *buf;
	ulong blocks;
};

static ulong sandbox_sata_read(struct udevice *dev, lbaint_t start,
			       lbaint_t blkcnt, void *dst)
{
	struct sandbox_sata_priv *priv = dev_get_priv(dev_get_parent(dev));

	if (start + blkcnt > priv->blocks)
		return -EINVAL;
	memcpy(dst, priv->buf + start * SANDBOX_SATA_BLKSZ,
	       blkcnt * SANDBOX_SATA_BLKSZ);

	return blkcnt;
}

static ulong sandbox_sata_write(struct udevice *dev, lbaint_t start,
				lbaint_t blkcnt, const void *src)
{
	struct sandbox_sata_priv *priv = dev_get_priv(dev_get_parent(dev));

	if (start + blkcnt > priv->blocks)
		return -EINVAL;
	memcpy(priv->buf + start * SANDBOX_SATA_BLKSZ, src,
	       blkcnt * SANDBOX_SATA_BLKSZ);

	return blkcnt;
}

static const struct blk_ops sandbox_sata_blk_ops = {
	.read	= sandbox_sata_read,
	.write	= sandbox_sata_write,
};

U_BOOT_DRIVER(sandbox_sata_blk) = {
	.name		= "sandbox_sata_blk",
	.id		= UCLASS_BLK,
	.ops		= &sandbox_sata_blk_ops,
};

static int sandbox_sata_scan(struct udevice *dev)
{
	struct sandbox_sata_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc;
	struct udevice *blk;
	int ret;

	/* a second scan finds the drive which the first one created */
	if (!device_find_first_child_by_uclass(dev, UCLASS_BLK, &blk))
		return 0;

	ret = blk_create_devicef(dev, DM_DRIVER_REF(sandbox_sata_blk), "blk",
				 UCLASS_AHCI, -1, SANDBOX_SATA_BLKSZ,
				 priv->blocks, &blk);
	if (ret)
		return log_msg_ret("blk", ret);

	desc = dev_get_uclass_plat(blk);
	strlcpy(desc->vendor, SANDBOX_SATA_MODEL, sizeof(desc->vendor));
	strlcpy(desc->revision, SANDBOX_SATA_FIRMWARE, sizeof(desc->revision));
	strlcpy(desc->product, SANDBOX_SATA_SERIAL, sizeof(desc->product));

	ret = blk_probe_or_unbind(blk);
	if (ret)
		return log_msg_ret("prb", ret);

	ret = bootdev_setup_for_sibling_blk(blk, "sata_bootdev");
	if (ret)
		return log_msg_ret("bd", ret);

	return 0;
}

static int sandbox_sata_probe(struct udevice *dev)
{
	struct sandbox_sata_priv *priv = dev_get_priv(dev);

	priv->blocks = dev_read_u32_default(dev, "sandbox,blocks",
					    SANDBOX_SATA_BLOCKS);
	priv->buf = calloc(priv->blocks, SANDBOX_SATA_BLKSZ);
	if (!priv->buf)
		return log_msg_ret("buf", -ENOMEM);

	return 0;
}

static int sandbox_sata_remove(struct udevice *dev)
{
	struct sandbox_sata_priv *priv = dev_get_priv(dev);

	free(priv->buf);
	priv->buf = NULL;

	return 0;
}

static const struct ahci_ops sandbox_sata_ops = {
	.scan		= sandbox_sata_scan,
};

static const struct udevice_id sandbox_sata_ids[] = {
	{ .compatible = "sandbox,sata" },
	{ }
};

U_BOOT_DRIVER(sandbox_sata) = {
	.name		= "sandbox_sata",
	.id		= UCLASS_AHCI,
	.of_match	= sandbox_sata_ids,
	.ops		= &sandbox_sata_ops,
	.probe		= sandbox_sata_probe,
	.remove		= dm_remove_ptr(sandbox_sata_remove),
	.priv_auto	= sizeof(struct sandbox_sata_priv),
};
