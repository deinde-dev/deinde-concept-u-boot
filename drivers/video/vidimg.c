// SPDX-License-Identifier: GPL-2.0+
/*
 * Drawing images on a video device
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_VIDEO

#include <dm.h>
#include <splash.h>
#include <video.h>
#include <vidimg.h>

/**
 * align_axis() - Work out the position of an image in one direction
 *
 * @pos: Position requested (see vidimg_align())
 * @display: Size of the display in pixels in this direction
 * @image: Size of the image in pixels in this direction
 * Return: position to use
 */
static int align_axis(int pos, int display, int image)
{
	int delta = display - image;

	if (pos == BMP_ALIGN_CENTER)
		pos = delta / 2;
	else if (pos < 0)
		pos = delta + pos + 1;

	return max(0, pos);
}

void vidimg_align(struct udevice *dev, const struct vidimg_info *info,
		  int *xp, int *yp)
{
	struct video_priv *priv = dev_get_uclass_priv(dev);

	*xp = align_axis(*xp, priv->xsize, info->width);
	*yp = align_axis(*yp, priv->ysize, info->height);
}
