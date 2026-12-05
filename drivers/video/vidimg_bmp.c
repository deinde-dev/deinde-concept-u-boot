// SPDX-License-Identifier: GPL-2.0+
/*
 * Decoder for Windows bitmap (BMP) images
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_VIDEO

#include <bmp_layout.h>
#include <errno.h>
#include <log.h>
#include <video.h>
#include <vidimg.h>
#include <asm/unaligned.h>
#include <linux/bitops.h>
#include <linux/kernel.h>
#include <linux/string.h>

/* Offsets of fields in the file and information headers */
#define BMP_OFF_DATA		10
#define BMP_OFF_HDR_SIZE	14
#define BMP_OFF_WIDTH		18
#define BMP_OFF_HEIGHT		22
#define BMP_OFF_BIT_COUNT	28
#define BMP_OFF_COMPRESSION	30
#define BMP_OFF_COLOURS		46
#define BMP_OFF_MASKS		54

/* Smallest information header supported (BITMAPINFOHEADER) */
#define BMP_INFO_SIZE		40

/* Smallest information header which holds an alpha mask (BITMAPV3INFOHEADER) */
#define BMP_INFO_ALPHA_SIZE	56

/*
 * Largest width or height supported. This keeps the size of the pixel data
 * below 1GB, so the arithmetic cannot overflow
 */
#define BMP_MAX_DIM		0x4000

#define BMP_BI_BITFIELDS	3

/* RLE8 escape codes, which follow a zero byte */
#define BMP_RLE8_EOL		0
#define BMP_RLE8_EOBMP		1
#define BMP_RLE8_DELTA		2

/**
 * struct bmp_chan - Where one colour channel is in a 16- or 32-bit pixel
 *
 * @shift: Bit position of the channel's lowest bit
 * @bits: Number of bits in the channel, 0 if it is not present
 */
struct bmp_chan {
	u8 shift;
	u8 bits;
};

/* Channels in a mask table, in the order they appear in the file */
enum {
	BMP_CHAN_RED,
	BMP_CHAN_GREEN,
	BMP_CHAN_BLUE,
	BMP_CHAN_ALPHA,

	BMP_CHAN_COUNT,
};

/**
 * struct bmp_layout - Layout of an image, from its headers
 *
 * @width: Width in pixels
 * @height: Height in pixels
 * @top_down: true if the first row in the file is the top one
 * @bpp: Bits per pixel
 * @compression: Compression method (BMP_BI_...)
 * @stride: Bytes in each row of an uncompressed image, including padding
 * @pixels: Start of the pixel data
 * @palette: Start of the palette, for 8 bits per pixel
 * @colours: Number of palette entries
 * @chan: Position of each channel, for 16 and 32 bits per pixel
 */
struct bmp_layout {
	uint width;
	uint height;
	bool top_down;
	uint bpp;
	uint compression;
	uint stride;
	const u8 *pixels;
	const u8 *palette;
	uint colours;
	struct bmp_chan chan[BMP_CHAN_COUNT];
};

/**
 * fits() - Check that a region lies within the image data
 *
 * @size: Size of the image data, or VIDIMG_SIZE_UNKNOWN
 * @offset: Offset of the region
 * @len: Length of the region
 * Return: true if it fits
 */
static bool fits(size_t size, ulong offset, ulong len)
{
	return size == VIDIMG_SIZE_UNKNOWN ||
		(offset <= size && len <= size - offset);
}

/* Channels for 16-bit pixels without masks, which have five bits per colour */
static const struct bmp_chan chan_555[BMP_CHAN_COUNT] = {
	{ 10, 5 }, { 5, 5 }, { 0, 5 }, { 0, 0 }
};

/* Channels for 32-bit pixels without masks, which have no alpha */
static const struct bmp_chan chan_888[BMP_CHAN_COUNT] = {
	{ 16, 8 }, { 8, 8 }, { 0, 8 }, { 0, 0 }
};

/**
 * set_chan() - Work out where a channel is from its mask
 *
 * @chan: Returns the position of the channel
 * @mask: Mask from the file, 0 if the channel is not present
 * Return: 0 if OK, -EINVAL if the bits in the mask are not contiguous
 */
static int set_chan(struct bmp_chan *chan, u32 mask)
{
	u32 field;

	if (!mask)
		return 0;
	chan->shift = __ffs(mask);
	field = mask >> chan->shift;
	chan->bits = fls(field);

	/* adding one to a contiguous field leaves a single bit */
	return field & (field + 1) ? -EINVAL : 0;
}

/**
 * parse() - Read the headers of an image and check that it is valid
 *
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @lay: Returns the layout of the image
 * Return: 0 if OK, -EINVAL if not valid, -EPROTONOSUPPORT if not supported
 */
static int parse(const void *data, size_t size, struct bmp_layout *lay)
{
	const u8 *buf = data;
	uint hdr_size, data_offset;
	int width, height, i;
	bool ok;

	memset(lay, '\0', sizeof(*lay));
	if (!fits(size, 0, BMP_OFF_HDR_SIZE + BMP_INFO_SIZE))
		return log_msg_ret("bsz", -EINVAL);
	hdr_size = get_unaligned_le32(buf + BMP_OFF_HDR_SIZE);
	if (hdr_size < BMP_INFO_SIZE)
		return log_msg_ret("bhs", -EPROTONOSUPPORT);
	data_offset = get_unaligned_le32(buf + BMP_OFF_DATA);
	width = get_unaligned_le32(buf + BMP_OFF_WIDTH);
	height = get_unaligned_le32(buf + BMP_OFF_HEIGHT);
	lay->top_down = height < 0;
	if (lay->top_down)
		height = -height;
	if (width <= 0 || width > BMP_MAX_DIM || !height ||
	    height > BMP_MAX_DIM)
		return log_msg_ret("bdm", -EINVAL);
	lay->width = width;
	lay->height = height;
	lay->bpp = get_unaligned_le16(buf + BMP_OFF_BIT_COUNT);
	lay->compression = get_unaligned_le32(buf + BMP_OFF_COMPRESSION);

	switch (lay->bpp) {
	case 8:
		ok = lay->compression == BMP_BI_RGB ||
			(lay->compression == BMP_BI_RLE8 &&
			 IS_ENABLED(CONFIG_VIDEO_BMP_RLE8));
		break;
	case 16:
		ok = IS_ENABLED(CONFIG_BMP_16BPP) &&
			(lay->compression == BMP_BI_RGB ||
			 lay->compression == BMP_BI_BITFIELDS);
		break;
	case 24:
		ok = IS_ENABLED(CONFIG_BMP_24BPP) &&
			lay->compression == BMP_BI_RGB;
		break;
	case 32:
		ok = IS_ENABLED(CONFIG_BMP_32BPP) &&
			(lay->compression == BMP_BI_RGB ||
			 lay->compression == BMP_BI_BITFIELDS);
		break;
	default:
		ok = false;
		break;
	}
	if (!ok)
		return log_msg_ret("bfm", -EPROTONOSUPPORT);

	/* the rows of an RLE8 image always go from the bottom up */
	if (lay->compression == BMP_BI_RLE8 && lay->top_down)
		return log_msg_ret("btd", -EINVAL);

	if (lay->bpp == 8) {
		lay->colours = get_unaligned_le32(buf + BMP_OFF_COLOURS);
		if (!lay->colours)
			lay->colours = 256;
		if (lay->colours > 256 ||
		    !fits(size, BMP_OFF_HDR_SIZE + hdr_size, lay->colours * 4))
			return log_msg_ret("bpl", -EINVAL);
		lay->palette = buf + BMP_OFF_HDR_SIZE + hdr_size;
	}

	/*
	 * Only 16- and 32-bit pixels use masks. Without them in the file, the
	 * channels are fixed. The alpha mask is only in a larger header.
	 */
	if ((IS_ENABLED(CONFIG_BMP_16BPP) || IS_ENABLED(CONFIG_BMP_32BPP)) &&
	    (lay->bpp == 16 || lay->bpp == 32)) {
		if (lay->compression == BMP_BI_BITFIELDS) {
			int count = hdr_size >= BMP_INFO_ALPHA_SIZE ? 4 : 3;

			if (!fits(size, BMP_OFF_MASKS, count * sizeof(u32)))
				return log_msg_ret("bmk", -EINVAL);
			for (i = 0; i < count; i++) {
				u32 mask = get_unaligned_le32(buf +
							      BMP_OFF_MASKS +
							      i * sizeof(u32));

				if (set_chan(&lay->chan[i], mask))
					return log_msg_ret("bmc", -EINVAL);
			}
		} else {
			memcpy(lay->chan, lay->bpp == 16 ? chan_555 : chan_888,
			       sizeof(lay->chan));
		}
	}

	/* each row is padded to a multiple of four bytes */
	lay->stride = DIV_ROUND_UP(lay->width * lay->bpp, 32) * 4;
	if (lay->compression == BMP_BI_RLE8)
		ok = fits(size, data_offset, 2);
	else
		ok = fits(size, data_offset, lay->stride * lay->height);
	if (!ok)
		return log_msg_ret("bdt", -EINVAL);
	lay->pixels = buf + data_offset;

	return 0;
}

static bool bmp_detect(const void *data, size_t size)
{
	const u8 *buf = data;

	return (size == VIDIMG_SIZE_UNKNOWN || size >= 2) && buf[0] == 'B' &&
		buf[1] == 'M';
}

static int bmp_probe(const void *data, size_t size, struct vidimg_info *info)
{
	struct bmp_layout lay;
	int ret;

	ret = parse(data, size, &lay);
	if (ret)
		return ret;
	info->width = lay.width;
	info->height = lay.height;
	info->has_alpha = lay.chan[BMP_CHAN_ALPHA].bits;

	return 0;
}

/**
 * chan_value() - Extract a channel from a pixel and scale it to eight bits
 *
 * Narrow channels are scaled by repeating their bits, so that the largest value
 * becomes 0xff
 *
 * @chan: Position of the channel
 * @pix: Pixel value
 * Return: value of the channel, from 0 to 0xff, or 0 if it is not present
 */
static uint chan_value(const struct bmp_chan *chan, u32 pix)
{
	uint val, out;
	int shift;

	if (!chan->bits)
		return 0;
	val = (pix >> chan->shift) & GENMASK(chan->bits - 1, 0);
	if (chan->bits >= 8)
		return val >> (chan->bits - 8);
	out = 0;
	for (shift = 8 - chan->bits; shift > -chan->bits; shift -= chan->bits)
		out |= shift >= 0 ? val << shift : val >> -shift;

	return out & 0xff;
}

/**
 * masked_to_argb() - Convert a 16- or 32-bit pixel to a colour
 *
 * @lay: Layout of the image
 * @pix: Pixel value
 * Return: colour, as 0xAARRGGBB
 */
static u32 masked_to_argb(const struct bmp_layout *lay, u32 pix)
{
	const struct bmp_chan *chan = lay->chan;
	uint alpha = 0xff;

	if (chan[BMP_CHAN_ALPHA].bits)
		alpha = chan_value(&chan[BMP_CHAN_ALPHA], pix);

	return alpha << 24 | chan_value(&chan[BMP_CHAN_RED], pix) << 16 |
		chan_value(&chan[BMP_CHAN_GREEN], pix) << 8 |
		chan_value(&chan[BMP_CHAN_BLUE], pix);
}

/**
 * setup_palette() - Convert the palette to colours
 *
 * Entries beyond those in the file are black
 *
 * @lay: Layout of the image
 * @lut: Returns 256 colours, as 0xAARRGGBB
 */
static void setup_palette(const struct bmp_layout *lay, u32 *lut)
{
	const u8 *ent = lay->palette;
	uint i;

	for (i = 0; i < 256; i++, ent += 4) {
		lut[i] = 0xff000000;
		if (i < lay->colours)
			lut[i] |= ent[2] << 16 | ent[1] << 8 | ent[0];
	}
}

/**
 * decode_row() - Convert a row of an uncompressed image to colours
 *
 * Only the columns which are on the display are converted
 *
 * @ctx: Drawing state
 * @lay: Layout of the image
 * @lut: Colours for each palette entry, for 8 bits per pixel
 * @src: Pixel data for the row
 */
static void decode_row(struct vidimg_ctx *ctx, const struct bmp_layout *lay,
		       const u32 *lut, const u8 *src)
{
	u32 *row = ctx->row;
	uint i;

	for (i = ctx->col_start; i < ctx->col_end; i++) {
		const u8 *pix = src + i * lay->bpp / 8;

		/* parse() only allows the depths which are enabled */
		if (lay->bpp == 8)
			row[i] = lut[*pix];
		else if (IS_ENABLED(CONFIG_BMP_16BPP) && lay->bpp == 16)
			row[i] = masked_to_argb(lay, get_unaligned_le16(pix));
		else if (IS_ENABLED(CONFIG_BMP_24BPP) && lay->bpp == 24)
			row[i] = 0xff000000 | pix[2] << 16 | pix[1] << 8 |
				pix[0];
		else if (IS_ENABLED(CONFIG_BMP_32BPP))
			row[i] = masked_to_argb(lay, get_unaligned_le32(pix));
	}
}

/**
 * struct rle_state - State while decoding an RLE8 image
 *
 * Rows are built in a buffer and passed to the core at the end of each row.
 * Pixels which the image does not set are left as they are on the display.
 *
 * @ctx: Drawing state
 * @lay: Layout of the image
 * @lut: Colours for each palette entry
 * @raw: Buffer for a row of palette indices, if the display has a palette,
 *	else NULL to build the row in @ctx->row
 * @x: Current column
 * @y: Current row, counting from the bottom
 */
struct rle_state {
	struct vidimg_ctx *ctx;
	const struct bmp_layout *lay;
	const u32 *lut;
	u8 *raw;
	uint x;
	uint y;
};

/* Get the row within the image, counting from the top */
static uint rle_row(const struct rle_state *rle)
{
	return rle->lay->height - 1 - rle->y;
}

/* Start a new row, which leaves the display as it is */
static void rle_start_row(struct rle_state *rle)
{
	if (IS_ENABLED(CONFIG_VIDEO_BPP8) && rle->raw)
		vidimg_get_raw_row(rle->ctx, rle_row(rle), rle->raw);
	else
		memset(rle->ctx->row, '\0', rle->lay->width * sizeof(u32));
}

/* Pass the current row to the core */
static void rle_end_row(struct rle_state *rle)
{
	if (IS_ENABLED(CONFIG_VIDEO_BPP8) && rle->raw)
		vidimg_put_raw_row(rle->ctx, rle_row(rle), rle->raw);
	else
		vidimg_put_row(rle->ctx, rle_row(rle), rle->ctx->row);
}

/* Set the next pixel in the row, ignoring any beyond the right edge */
static void rle_put(struct rle_state *rle, uint idx)
{
	if (rle->x < rle->lay->width) {
		if (IS_ENABLED(CONFIG_VIDEO_BPP8) && rle->raw)
			rle->raw[rle->x] = idx;
		else
			rle->ctx->row[rle->x] = rle->lut[idx];
	}
	rle->x++;
}

/**
 * decode_rle8() - Decode an image with RLE8 compression
 *
 * @ctx: Drawing state
 * @lay: Layout of the image
 * @lut: Colours for each palette entry
 * @raw: Buffer for a row of palette indices, if the display has a palette,
 *	else NULL
 * Return: 0 if OK, -EINVAL if the data runs off the end of the image
 */
static int decode_rle8(struct vidimg_ctx *ctx, const struct bmp_layout *lay,
		       const u32 *lut, u8 *raw)
{
	const u8 *start = ctx->data;
	const u8 *ptr = lay->pixels;
	struct rle_state rle = {
		.ctx = ctx, .lay = lay, .lut = lut, .raw = raw,
	};
	uint count, i;

	rle_start_row(&rle);
	while (rle.y < lay->height) {
		if (!fits(ctx->size, ptr - start, 2))
			return log_msg_ret("bre", -EINVAL);
		count = ptr[0];
		if (count) {
			/* a run of one palette entry */
			for (i = 0; i < count; i++)
				rle_put(&rle, ptr[1]);
			ptr += 2;
			continue;
		}

		switch (ptr[1]) {
		case BMP_RLE8_EOL:
			ptr += 2;
			rle_end_row(&rle);
			rle.x = 0;
			if (++rle.y < lay->height)
				rle_start_row(&rle);
			break;
		case BMP_RLE8_EOBMP:
			rle_end_row(&rle);
			return 0;
		case BMP_RLE8_DELTA:
			if (!fits(ctx->size, ptr - start, 4))
				return log_msg_ret("brd", -EINVAL);
			rle.x += ptr[2];
			if (ptr[3]) {
				/* rows which are skipped are left untouched */
				rle_end_row(&rle);
				rle.y += ptr[3];
				if (rle.y < lay->height)
					rle_start_row(&rle);
			}
			ptr += 4;
			break;
		default:
			/* pixels which are not compressed, padded to 16 bits */
			count = ptr[1];
			if (!fits(ctx->size, ptr - start, 2 + count))
				return log_msg_ret("bru", -EINVAL);
			for (i = 0; i < count; i++)
				rle_put(&rle, ptr[2 + i]);
			ptr += 2 + ALIGN(count, 2);
			break;
		}
	}

	return 0;
}

static int bmp_decode(struct vidimg_ctx *ctx)
{
	struct bmp_layout lay;
	u32 lut[256];
	u8 *raw = NULL;
	uint y;
	int ret;

	ret = parse(ctx->data, ctx->size, &lay);
	if (ret)
		return ret;

	/* a display with a palette can only show an image with a palette */
	if (IS_ENABLED(CONFIG_VIDEO_BPP8) && ctx->priv->bpix == VIDEO_BPP8) {
		if (lay.bpp != 8)
			return log_msg_ret("bdp", -EPROTONOSUPPORT);

		/* the core's row buffer is big enough for the indices */
		raw = (u8 *)ctx->row;
	}
	if (lay.bpp == 8)
		setup_palette(&lay, lut);

	if (IS_ENABLED(CONFIG_VIDEO_BMP_RLE8) &&
	    lay.compression == BMP_BI_RLE8)
		return decode_rle8(ctx, &lay, lut, raw);

	for (y = ctx->row_start; y < ctx->row_end; y++) {
		uint file_row = lay.top_down ? y : lay.height - 1 - y;
		const u8 *src = lay.pixels + file_row * lay.stride;

		if (raw) {
			vidimg_put_raw_row(ctx, y, src);
		} else {
			decode_row(ctx, &lay, lut, src);
			vidimg_put_row(ctx, y, ctx->row);
		}
	}

	return 0;
}

VIDIMG_DECODER(bmp) = {
	.name		= "bmp",
	.desc		= "Windows bitmap",
	.fmt		= VIDIMG_FMT_BMP,
	.detect		= bmp_detect,
	.probe		= bmp_probe,
	.decode		= bmp_decode,
};
