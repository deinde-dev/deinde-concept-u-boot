// SPDX-License-Identifier: GPL-2.0+
/*
 * Drawing images on a video device
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_VIDEO

#include <abuf.h>
#include <dm.h>
#include <gzip.h>
#include <log.h>
#include <splash.h>
#include <video.h>
#include <vidimg.h>

int vidimg_unpack(const struct abuf *img, struct abuf *bufp)
{
	const u8 *data = abuf_data(img);
	size_t size = abuf_size(img);
	ulong len;

	abuf_init_const(bufp, data, size);
	if (!IS_ENABLED(CONFIG_VIDEO_BMP_GZIP) ||
	    (size != VIDIMG_SIZE_UNKNOWN && size < 2) || data[0] != 0x1f ||
	    data[1] != 0x8b)
		return 0;

	if (!abuf_init_size(bufp, CONFIG_VIDEO_LOGO_MAX_SIZE))
		return log_msg_ret("vum", -ENOMEM);
	len = size == VIDIMG_SIZE_UNKNOWN ? ULONG_MAX : size;
	if (gunzip(abuf_data(bufp), CONFIG_VIDEO_LOGO_MAX_SIZE, (uchar *)data,
		   &len)) {
		abuf_uninit(bufp);
		return log_msg_ret("vuz", -EINVAL);
	}
	if (len == CONFIG_VIDEO_LOGO_MAX_SIZE)
		puts("Image could be truncated (increase CONFIG_VIDEO_LOGO_MAX_SIZE)!\n");
	if (!abuf_realloc(bufp, len)) {
		abuf_uninit(bufp);
		return log_msg_ret("vur", -ENOMEM);
	}

	return 0;
}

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
