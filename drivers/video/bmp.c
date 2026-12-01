// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2002
 * Detlev Zundel, DENX Software Engineering, dzu@denx.de.
 */

/*
 * BMP handling routines
 */

#include <abuf.h>
#include <bmp_layout.h>
#include <command.h>
#include <dm.h>
#include <mapmem.h>
#include <splash.h>
#include <video.h>
#include <vidimg.h>
#include <asm/unaligned.h>

int bmp_info(ulong addr)
{
	const struct bmp_header *hdr;
	struct abuf img, buf;

	abuf_init_const(&img, map_sysmem(addr, 0), VIDIMG_SIZE_UNKNOWN);
	vidimg_unpack(&img, &buf);
	hdr = abuf_data(&buf);
	if (!hdr || hdr->signature[0] != 'B' || hdr->signature[1] != 'M') {
		printf("There is no valid bmp file at the given address\n");
		abuf_uninit(&buf);
		return 1;
	}

	printf("Image size    : %d x %d\n", get_unaligned_le32(&hdr->width),
	       get_unaligned_le32(&hdr->height));
	printf("Bits per pixel: %d\n", get_unaligned_le16(&hdr->bit_count));
	printf("Compression   : %d\n", get_unaligned_le32(&hdr->compression));
	abuf_uninit(&buf);

	return 0;
}

int bmp_display(ulong addr, int x, int y)
{
	const struct bmp_header *hdr;
	struct udevice *dev;
	struct abuf img, buf;
	int ret;

	abuf_init_const(&img, map_sysmem(addr, 0), VIDIMG_SIZE_UNKNOWN);
	vidimg_unpack(&img, &buf);
	hdr = abuf_data(&buf);
	if (!hdr || hdr->signature[0] != 'B' || hdr->signature[1] != 'M') {
		printf("There is no valid bmp file at the given address\n");
		abuf_uninit(&buf);
		return 1;
	}

	ret = uclass_first_device_err(UCLASS_VIDEO, &dev);
	if (!ret) {
		bool align = false;

		if (x == BMP_ALIGN_CENTER || y == BMP_ALIGN_CENTER)
			align = true;

		ret = video_bmp_display(dev, map_to_sysmem(hdr), x, y, align);
	}
	abuf_uninit(&buf);

	return ret ? CMD_RET_FAILURE : 0;
}
