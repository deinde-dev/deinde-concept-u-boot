// SPDX-License-Identifier: GPL-2.0+
/*
 * Display emulator for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <display.h>
#include <dm.h>
#include <edid.h>
#include <asm/test.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/string.h>

/**
 * struct sandbox_display_priv - private data for the display emulator
 *
 * @detached: true if nothing is plugged in, so the EDID cannot be read
 */
struct sandbox_display_priv {
	bool detached;
};

/*
 * EDID 1.3 block for an imaginary 1920x1080 monitor. It carries a preferred
 * detailed timing of 1920x1080 at 60Hz, two standard timings, three
 * established ones, a monitor name and the range limits. The last byte is the
 * checksum, chosen so that the whole block adds up to zero modulo 256.
 */
static const u8 sandbox_display_edid[EDID_SIZE] = {
	/* header */
	0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00,

	/* manufacturer 'SBX', product 0x1234, serial 0x12345678 */
	0x4c, 0x58, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12,

	/* made in week 10 of 2026, EDID version 1.3 */
	0x0a, 0x24, 0x01, 0x03,

	/* digital input, 60cm x 34cm, gamma 2.2, RGB with active off */
	0x80, 0x3c, 0x22, 0x78, 0x2e,

	/* colour characteristics */
	0xee, 0x95, 0xa3, 0x54, 0x4c, 0x99, 0x26, 0x0f, 0x50, 0x54,

	/* established timings: 640x480, 800x600 and 1024x768, all at 60Hz */
	0x21, 0x08, 0x00,

	/* standard timings: 1920x1080 and 1280x1024, both at 60Hz */
	0xd1, 0xc0, 0x81, 0x80, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,

	/* detailed timing: 1920x1080 at 60Hz, 148.5MHz pixel clock */
	0x02, 0x3a, 0x80, 0x18, 0x71, 0x38, 0x2d, 0x40,
	0x58, 0x2c, 0x45, 0x00, 0x56, 0x50, 0x21, 0x00,
	0x00, 0x1e,

	/* monitor name 'Sandbox LCD' */
	0x00, 0x00, 0x00, 0xfc, 0x00, 0x53, 0x61, 0x6e,
	0x64, 0x62, 0x6f, 0x78, 0x20, 0x4c, 0x43, 0x44,
	0x0a, 0x20,

	/* range limits: 30-85kHz, 50-75Hz, up to 150MHz */
	0x00, 0x00, 0x00, 0xfd, 0x00, 0x32, 0x4b, 0x1e,
	0x55, 0x0f, 0x00, 0x0a, 0x20, 0x20, 0x20, 0x20,
	0x20, 0x20,

	/* unused descriptor */
	0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00,

	/* no extension block, then the checksum */
	0x00, 0xfd,
};

void sandbox_display_set_detached(struct udevice *dev, bool detached)
{
	struct sandbox_display_priv *priv = dev_get_priv(dev);

	priv->detached = detached;
}

static int sandbox_display_read_edid(struct udevice *dev, u8 *buf, int buf_size)
{
	struct sandbox_display_priv *priv = dev_get_priv(dev);
	int size = min_t(int, buf_size, (int)sizeof(sandbox_display_edid));

	if (priv->detached)
		return -ENOTCONN;
	memcpy(buf, sandbox_display_edid, size);

	return size;
}

static int sandbox_display_enable(struct udevice *dev, int panel_bpp,
				  const struct display_timing *timing)
{
	return 0;
}

static const struct dm_display_ops sandbox_display_ops = {
	.read_edid	= sandbox_display_read_edid,
	.enable		= sandbox_display_enable,
};

static const struct udevice_id sandbox_display_ids[] = {
	{ .compatible = "sandbox,display" },
	{ }
};

U_BOOT_DRIVER(sandbox_display) = {
	.name		= "sandbox_display",
	.id		= UCLASS_DISPLAY,
	.of_match	= sandbox_display_ids,
	.ops		= &sandbox_display_ops,
	.priv_auto	= sizeof(struct sandbox_display_priv),
};
