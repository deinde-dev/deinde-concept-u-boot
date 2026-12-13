// SPDX-License-Identifier: GPL-2.0+
/*
 * Para-virtual block device emulator for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY UCLASS_PVBLOCK

#include <blk.h>
#include <dm.h>
#include <malloc.h>
#include <dm/device-internal.h>

/* block size of the emulated device, in bytes */
#define SANDBOX_PVBLOCK_BLKSZ		512

/* size of the emulated device in blocks, when the devicetree is silent */
#define SANDBOX_PVBLOCK_BLOCKS		0x1000

/* how the emulated device identifies itself */
#define SANDBOX_PVBLOCK_VENDOR		"Sandbox"
#define SANDBOX_PVBLOCK_REVISION	"1"
#define SANDBOX_PVBLOCK_PRODUCT		"Virtual disk"

/**
 * struct sandbox_pvblock_priv - state of the emulated block device
 *
 * The device lives in memory, so its contents last only as long as it is
 * probed: removing it and probing it again gives an empty device.
 *
 * @buf: Memory holding the contents of the device
 */
struct sandbox_pvblock_priv {
	u8 *buf;
};

static ulong sandbox_pvblock_read(struct udevice *dev, lbaint_t start,
				  lbaint_t blkcnt, void *dst)
{
	struct sandbox_pvblock_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc = dev_get_uclass_plat(dev);

	if (start + blkcnt > desc->lba)
		return -EINVAL;
	memcpy(dst, priv->buf + start * desc->blksz, blkcnt * desc->blksz);

	return blkcnt;
}

static ulong sandbox_pvblock_write(struct udevice *dev, lbaint_t start,
				   lbaint_t blkcnt, const void *src)
{
	struct sandbox_pvblock_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc = dev_get_uclass_plat(dev);

	if (start + blkcnt > desc->lba)
		return -EINVAL;
	memcpy(priv->buf + start * desc->blksz, src, blkcnt * desc->blksz);

	return blkcnt;
}

static int sandbox_pvblock_blk_probe(struct udevice *dev)
{
	struct sandbox_pvblock_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc = dev_get_uclass_plat(dev);

	priv->buf = calloc(desc->lba, desc->blksz);
	if (!priv->buf)
		return log_msg_ret("buf", -ENOMEM);

	return 0;
}

static int sandbox_pvblock_blk_remove(struct udevice *dev)
{
	struct sandbox_pvblock_priv *priv = dev_get_priv(dev);

	free(priv->buf);
	priv->buf = NULL;

	return 0;
}

static const struct blk_ops sandbox_pvblock_blk_ops = {
	.read	= sandbox_pvblock_read,
	.write	= sandbox_pvblock_write,
};

U_BOOT_DRIVER(sandbox_pvblock_blk) = {
	.name		= "sandbox_pvblock_blk",
	.id		= UCLASS_BLK,
	.ops		= &sandbox_pvblock_blk_ops,
	.probe		= sandbox_pvblock_blk_probe,
	.remove		= dm_remove_ptr(sandbox_pvblock_blk_remove),
	.priv_auto	= sizeof(struct sandbox_pvblock_priv),
};

static int sandbox_pvblock_bind(struct udevice *dev)
{
	struct blk_desc *desc;
	struct udevice *blk;
	ulong blocks;
	int ret;

	/*
	 * The block device is bound here rather than on probe, since the
	 * command has no sub-command which looks for devices: a guest expects
	 * the hypervisor to have provided them already
	 */
	blocks = dev_read_u32_default(dev, "sandbox,blocks",
				      SANDBOX_PVBLOCK_BLOCKS);
	ret = blk_create_devicef(dev, DM_DRIVER_REF(sandbox_pvblock_blk), "blk",
				 UCLASS_PVBLOCK, -1, SANDBOX_PVBLOCK_BLKSZ,
				 blocks, &blk);
	if (ret)
		return log_msg_ret("blk", ret);

	desc = dev_get_uclass_plat(blk);
	strlcpy(desc->vendor, SANDBOX_PVBLOCK_VENDOR, sizeof(desc->vendor));
	strlcpy(desc->revision, SANDBOX_PVBLOCK_REVISION,
		sizeof(desc->revision));
	strlcpy(desc->product, SANDBOX_PVBLOCK_PRODUCT, sizeof(desc->product));

	return 0;
}

static const struct udevice_id sandbox_pvblock_ids[] = {
	{ .compatible = "sandbox,pvblock" },
	{ }
};

U_BOOT_DRIVER(sandbox_pvblock) = {
	.name		= "sandbox_pvblock",
	.id		= UCLASS_PVBLOCK,
	.of_match	= sandbox_pvblock_ids,
	.bind		= sandbox_pvblock_bind,
};
