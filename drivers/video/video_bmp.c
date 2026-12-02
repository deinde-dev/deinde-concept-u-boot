// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2015 Google, Inc
 */

#include <abuf.h>
#include <bmp_layout.h>
#include <dm.h>
#include <mapmem.h>
#include <video.h>
#include <vidimg.h>
#include <asm/unaligned.h>

void video_bmp_get_info(const void *bmp_image, ulong *widthp, ulong *heightp,
			uint *bpixp)
{
	const struct bmp_image *bmp = bmp_image;

	*widthp = get_unaligned_le32(&bmp->header.width);
	*heightp = get_unaligned_le32(&bmp->header.height);
	*bpixp = get_unaligned_le16(&bmp->header.bit_count);
}

/**
 * draw_bmp() - Draw an image whose size is not known
 *
 * @dev: Video device
 * @bmp_image: Address of the image
 * @x: X position, see video_bmp_display()
 * @y: Y position, see video_bmp_display()
 * @align: true to align the image, see video_bmp_display()
 * @flags: Flags for vidimg_draw()
 * @key: Colour to treat as transparent with VIDIMG_F_KEY
 * Return: 0 if OK, -ve on error
 */
static int draw_bmp(struct udevice *dev, ulong bmp_image, int x, int y,
		    bool align, uint flags, u32 key)
{
	struct abuf img;
	int ret;

	if (align)
		flags |= VIDIMG_F_ALIGN;
	abuf_init_const(&img, map_sysmem(bmp_image, 0), VIDIMG_SIZE_UNKNOWN);
	ret = vidimg_draw(dev, &img, x, y, flags, key);
	if (ret == -ENOENT)
		printf("Error: no valid bmp image at %lx\n", bmp_image);

	return ret;
}

int video_bmp_display(struct udevice *dev, ulong bmp_image, int x, int y,
		      bool align)
{
	return draw_bmp(dev, bmp_image, x, y, align, 0, 0);
}

int video_bmp_displaya(struct udevice *dev, ulong bmp_image, int x, int y,
		       bool align, bool alpha, u32 acolour)
{
	return draw_bmp(dev, bmp_image, x, y, align,
			alpha ? VIDIMG_F_KEY : 0, acolour);
}
