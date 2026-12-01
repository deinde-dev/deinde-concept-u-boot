/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Drawing images on a video device
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __VIDIMG_H
#define __VIDIMG_H

#include <limits.h>
#include <linux/types.h>

struct abuf;
struct udevice;

/*
 * Size to give an image when only its address is known, e.g. when it comes
 * from an environment variable. The image's own header is then trusted.
 */
#define VIDIMG_SIZE_UNKNOWN	UINT_MAX

/**
 * struct vidimg_info - Information about an image
 *
 * @width: Width in pixels
 * @height: Height in pixels
 */
struct vidimg_info {
	uint width;
	uint height;
};

/**
 * vidimg_unpack() - Decompress an image if it is compressed
 *
 * An image compressed with gzip is decompressed into a new buffer, if
 * CONFIG_VIDEO_BMP_GZIP is enabled. Other images are left as they are.
 *
 * @img: Image data, whose size may be VIDIMG_SIZE_UNKNOWN
 * @bufp: Returns the image, decompressed if needed, to be passed to
 *	abuf_uninit() when done; this is left empty on error
 * Return: 0 if OK, -ENOMEM if out of memory, -EINVAL if decompression fails
 */
int vidimg_unpack(const struct abuf *img, struct abuf *bufp);

/**
 * vidimg_align() - Work out where to put an image on the display
 *
 * For each coordinate:
 *
 * - BMP_ALIGN_CENTER centres the image in that direction
 * - a negative value puts the image that many pixels (less one) from the right
 *   or bottom edge, so -1 puts it against the edge
 * - any other value is left as it is
 *
 * The result is never negative.
 *
 * @dev: Video device
 * @info: Information about the image
 * @xp: X position, updated on exit
 * @yp: Y position, updated on exit
 */
void vidimg_align(struct udevice *dev, const struct vidimg_info *info,
		  int *xp, int *yp);

#endif
