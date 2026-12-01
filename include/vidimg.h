/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Drawing images on a video device
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __VIDIMG_H
#define __VIDIMG_H

#include <linux/types.h>

struct udevice;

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
