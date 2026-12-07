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
#include <malloc.h>
#include <splash.h>
#include <video.h>
#include <vidimg.h>
#include <watchdog.h>
#include <linux/err.h>

/**
 * find_decoder() - Find the decoder for an image
 *
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * Return: decoder, or NULL if none recognises the image
 */
static const struct vidimg_decoder *find_decoder(const void *data, size_t size)
{
	struct vidimg_decoder *dec =
		ll_entry_start(struct vidimg_decoder, vidimg_decoder);
	int count = ll_entry_count(struct vidimg_decoder, vidimg_decoder);
	int i;

	for (i = 0; i < count; i++, dec++) {
		if (dec->detect(data, size))
			return dec;
	}

	return NULL;
}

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

	/*
	 * An image larger than the buffer is cut short, which the decoder
	 * notices, since it checks the image against its size
	 */
	if (!abuf_init_size(bufp, CONFIG_VIDEO_LOGO_MAX_SIZE))
		return log_msg_ret("vum", -ENOMEM);
	len = size == VIDIMG_SIZE_UNKNOWN ? ULONG_MAX : size;
	if (gunzip(abuf_data(bufp), CONFIG_VIDEO_LOGO_MAX_SIZE, (uchar *)data,
		   &len)) {
		abuf_uninit(bufp);
		return log_msg_ret("vuz", -EINVAL);
	}
	if (!abuf_realloc(bufp, len)) {
		abuf_uninit(bufp);
		return log_msg_ret("vur", -ENOMEM);
	}

	return 0;
}

/**
 * probe_image() - Find the decoder for an image and read its information
 *
 * @data: Image data, not compressed
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @info: Returns information about the image
 * Return: decoder if OK, or an ERR_PTR() of the error from vidimg_probe()
 */
static const struct vidimg_decoder *probe_image(const void *data, size_t size,
						struct vidimg_info *info)
{
	const struct vidimg_decoder *dec;
	int ret;

	dec = find_decoder(data, size);
	if (!dec)
		return ERR_PTR(log_msg_ret("vpf", -ENOENT));
	memset(info, '\0', sizeof(*info));
	ret = dec->probe(data, size, info);
	if (ret)
		return ERR_PTR(log_msg_ret("vpp", ret));
	info->fmt = dec->fmt;

	return dec;
}

int vidimg_probe(const struct abuf *img, struct vidimg_info *infop)
{
	const struct vidimg_decoder *dec;
	struct abuf buf;
	int ret;

	ret = vidimg_unpack(img, &buf);
	if (ret)
		return ret;
	dec = probe_image(abuf_data(&buf), abuf_size(&buf), infop);
	abuf_uninit(&buf);

	return PTR_ERR_OR_ZERO(dec);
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

/**
 * blend() - Blend a colour with one on the display
 *
 * @col: Colour of the image pixel, as 0xRRGGBB
 * @dst: Colour on the display, as 0xRRGGBB
 * @alpha: Opacity of @col, from 0 to 255
 * Return: blended colour, as 0xRRGGBB
 */
static u32 blend(u32 col, u32 dst, uint alpha)
{
	u32 out = 0;
	int shift;

	for (shift = 0; shift < 24; shift += 8) {
		uint c = (col >> shift) & 0xff;
		uint d = (dst >> shift) & 0xff;
		uint val = c * alpha + d * (255 - alpha) + 128;

		/* divide by 255, rounding to the nearest, without a division */
		out |= ((val + (val >> 8)) >> 8) << shift;
	}

	return out;
}

/**
 * pixel_addr() - Get the frame-buffer address of a pixel of the image
 *
 * @ctx: Drawing state
 * @x: Column within the image
 * @y: Row within the image
 * Return: address in the frame buffer
 */
static void *pixel_addr(struct vidimg_ctx *ctx, uint x, uint y)
{
	struct video_priv *priv = ctx->priv;

	return priv->fb + (ctx->y + y) * priv->line_length +
		(ctx->x + x) * VNBYTES(priv->bpix);
}

/* This is called once per row or part of a row, so not worth inlining */
noinline void vidimg_put_pixels(struct vidimg_ctx *ctx, uint x, uint y,
				uint count, const u32 *argb)
{
	struct video_priv *priv = ctx->priv;
	bool is32 = IS_ENABLED(CONFIG_VIDEO_BPP32) && priv->bpix == VIDEO_BPP32;
	bool is16 = IS_ENABLED(CONFIG_VIDEO_BPP16) && priv->bpix == VIDEO_BPP16;
	bool use_key = ctx->flags & VIDIMG_F_KEY;
	bool same32;
	uint i, start, end;
	void *fb;

	if (!vidimg_row_wanted(ctx, y) || (!is16 && !is32))
		return;
	start = max(x, ctx->col_start);
	end = min(x + count, ctx->col_end);
	fb = pixel_addr(ctx, start, y);

	/*
	 * video_rgb_to_pixel() leaves the colour as it is for these 32-bit
	 * formats and always uses RGB565 for 16 bits. Handle opaque pixels in
	 * those formats here, since a call for each pixel is slow.
	 */
	same32 = is32 && priv->format != VIDEO_X2R10G10B10 &&
		priv->format != VIDEO_RGBA8888;
	for (i = start; i < end; i++) {
		u32 col = argb[i - x];
		uint alpha = col >> 24;
		void *pos = fb;

		fb += is32 ? 4 : 2;
		col &= 0xffffff;
		if (alpha == 0xff && !use_key) {
			if (same32) {
				*(u32 *)pos = col;
				continue;
			}
			if (is16) {
				*(u16 *)pos = (col >> 8 & 0xf800) |
					(col >> 5 & 0x7e0) | (col >> 3 & 0x1f);
				continue;
			}
		}
		if (!alpha || (use_key && col == ctx->key))
			continue;
		if (IS_ENABLED(CONFIG_VIDEO_BLEND) && alpha != 0xff) {
			u32 dst = is32 ? *(u32 *)pos : *(u16 *)pos;

			col = blend(col, video_pixel_to_rgb(priv, dst), alpha);
		}
		col = video_rgb_to_pixel(priv, col);
		if (is32)
			*(u32 *)pos = col;
		else
			*(u16 *)pos = col;
	}
}

void vidimg_put_row(struct vidimg_ctx *ctx, uint y, const u32 *argb)
{
	if (!vidimg_row_wanted(ctx, y))
		return;
	schedule();
	vidimg_put_pixels(ctx, 0, y, ctx->info.width, argb);
}

void vidimg_put_raw_row(struct vidimg_ctx *ctx, uint y, const void *pix)
{
	uint bytes = VNBYTES(ctx->priv->bpix);

	if (!vidimg_row_wanted(ctx, y))
		return;
	schedule();
	memcpy(pixel_addr(ctx, ctx->col_start, y), pix + ctx->col_start * bytes,
	       (ctx->col_end - ctx->col_start) * bytes);
}

void vidimg_get_raw_row(struct vidimg_ctx *ctx, uint y, void *pix)
{
	uint bytes = VNBYTES(ctx->priv->bpix);

	if (!vidimg_row_wanted(ctx, y))
		return;
	memcpy(pix + ctx->col_start * bytes, pixel_addr(ctx, ctx->col_start, y),
	       (ctx->col_end - ctx->col_start) * bytes);
}

/**
 * draw_image() - Draw an image which is not compressed
 *
 * @dev: Video device to draw on
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @x: X position of the image's left edge
 * @y: Y position of the image's top edge
 * @flags: Flags controlling drawing (enum vidimg_flags)
 * @key: Colour to treat as transparent with VIDIMG_F_KEY, as 0xRRGGBB
 * Return: 0 if OK, -ve on error, see vidimg_draw()
 */
static int draw_image(struct udevice *dev, const void *data, size_t size,
		      int x, int y, uint flags, u32 key)
{
	struct video_priv *priv = dev_get_uclass_priv(dev);
	const struct vidimg_decoder *dec;
	struct vidimg_ctx ctx = {};
	struct vidimg_info *info = &ctx.info;
	int ret;

	if (size > VIDIMG_SIZE_UNKNOWN)
		return log_msg_ret("vds", -EFBIG);
	dec = probe_image(data, size, info);
	if (IS_ERR(dec))
		return PTR_ERR(dec);
	if (flags & VIDIMG_F_ALIGN)
		vidimg_align(dev, info, &x, &y);

	if (priv->bpix != VIDEO_BPP8 && priv->bpix != VIDEO_BPP16 &&
	    priv->bpix != VIDEO_BPP32)
		return log_msg_ret("vdb", -EPROTONOSUPPORT);

	/* work out which part of the image is on the display */
	if (x >= priv->xsize || y >= priv->ysize || x + (int)info->width <= 0 ||
	    y + (int)info->height <= 0)
		return -ERANGE;
	ctx.col_start = x < 0 ? -x : 0;
	ctx.col_end = min_t(int, info->width, priv->xsize - x);
	ctx.row_start = y < 0 ? -y : 0;
	ctx.row_end = min_t(int, info->height, priv->ysize - y);

	ctx.dev = dev;
	ctx.priv = priv;
	ctx.data = data;
	ctx.size = size;
	ctx.x = x;
	ctx.y = y;
	ctx.flags = flags;
	ctx.key = key;
	ctx.row = malloc(info->width * sizeof(u32));
	if (!ctx.row)
		return log_msg_ret("vdm", -ENOMEM);

	ret = dec->decode(&ctx);
	free(ctx.row);
	if (ret)
		return log_msg_ret("vdd", ret);

	video_damage(dev, x + ctx.col_start, y + ctx.row_start,
		     ctx.col_end - ctx.col_start, ctx.row_end - ctx.row_start);

	return video_sync(dev, false);
}

int vidimg_draw(struct udevice *dev, const struct abuf *img, int x, int y,
		uint flags, u32 key)
{
	struct abuf buf;
	int ret;

	ret = vidimg_unpack(img, &buf);
	if (ret)
		return ret;
	ret = draw_image(dev, abuf_data(&buf), abuf_size(&buf), x, y, flags,
			 key);
	abuf_uninit(&buf);

	return ret;
}
