// SPDX-License-Identifier: GPL-2.0+
/*
 * Decoder for Portable Network Graphics (PNG) images
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_VIDEO

#include <errno.h>
#include <log.h>
#include <malloc.h>
#include <vidimg.h>
#include <asm/unaligned.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <u-boot/zlib.h>

/* Signature at the start of every PNG file */
static const u8 png_sig[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };

/* Size of a chunk's length and type, before its data */
#define PNG_CHUNK_HDR		8

/* Size of the CRC after a chunk's data */
#define PNG_CHUNK_CRC		4

/* Largest chunk length allowed by the specification */
#define PNG_MAX_CHUNK		0x7fffffff

/* Size of the data in the IHDR chunk */
#define PNG_IHDR_SIZE		13

/*
 * Largest width or height supported. This keeps the size of a row below
 * 128KB, so the arithmetic cannot overflow
 */
#define PNG_MAX_DIM		0x4000

/* Most entries in a palette */
#define PNG_MAX_COLOURS		256

#define PNG_TYPE(a, b, c, d)	((a) << 24 | (b) << 16 | (c) << 8 | (d))
#define PNG_IHDR		PNG_TYPE('I', 'H', 'D', 'R')
#define PNG_PLTE		PNG_TYPE('P', 'L', 'T', 'E')
#define PNG_TRNS		PNG_TYPE('t', 'R', 'N', 'S')
#define PNG_IDAT		PNG_TYPE('I', 'D', 'A', 'T')
#define PNG_IEND		PNG_TYPE('I', 'E', 'N', 'D')

/**
 * enum png_colour - Bits of the colour type
 *
 * @PNG_COLOUR_PALETTE: Each pixel is an index into the palette
 * @PNG_COLOUR_RGB: Each pixel has red, green and blue, rather than grey
 * @PNG_COLOUR_ALPHA: Each pixel has an alpha sample
 */
enum png_colour {
	PNG_COLOUR_PALETTE	= BIT(0),
	PNG_COLOUR_RGB		= BIT(1),
	PNG_COLOUR_ALPHA	= BIT(2),
};

/* Filter type at the start of each row */
enum png_filter {
	PNG_FILTER_NONE,
	PNG_FILTER_SUB,
	PNG_FILTER_UP,
	PNG_FILTER_AVERAGE,
	PNG_FILTER_PAETH,
};

/**
 * struct png_layout - Where things are in a PNG image
 *
 * @width: Width in pixels
 * @height: Height in pixels
 * @depth: Bits in each sample: 1, 2, 4, 8 or 16
 * @colour: Colour type (enum png_colour)
 * @chans: Number of samples in each pixel
 * @stride: Number of bytes in each row, not counting its filter type
 * @bpp: Number of bytes in each pixel, rounded up to 1, as filters use it
 * @plte: Offset of the palette, or 0 if there is none
 * @num_colours: Number of entries in the palette
 * @trns: Offset of the transparency data, or 0 if there is none
 * @trns_len: Length of the transparency data in bytes
 * @idat: Offset of the first IDAT chunk
 */
struct png_layout {
	uint width;
	uint height;
	uint depth;
	uint colour;
	uint chans;
	uint stride;
	uint bpp;
	ulong plte;
	uint num_colours;
	ulong trns;
	uint trns_len;
	ulong idat;
};

/* Check that @len bytes at @offset lie within the image */
static bool fits(size_t size, ulong offset, ulong len)
{
	return size == VIDIMG_SIZE_UNKNOWN ||
		(offset <= size && len <= size - offset);
}

/**
 * check_format() - Check the colour type and depth, and work out the layout
 *
 * @lay: Layout with the width, height, depth and colour type; the number of
 *	samples per pixel, stride and bytes per pixel are set on exit
 * Return: 0 if OK, -EINVAL if the combination is not valid
 */
static int check_format(struct png_layout *lay)
{
	uint depths;

	switch (lay->colour) {
	case 0:
		lay->chans = 1;
		depths = BIT(1) | BIT(2) | BIT(4) | BIT(8) | BIT(16);
		break;
	case PNG_COLOUR_RGB:
		lay->chans = 3;
		depths = BIT(8) | BIT(16);
		break;
	case PNG_COLOUR_RGB | PNG_COLOUR_PALETTE:
		lay->chans = 1;
		depths = BIT(1) | BIT(2) | BIT(4) | BIT(8);
		break;
	case PNG_COLOUR_ALPHA:
		lay->chans = 2;
		depths = BIT(8) | BIT(16);
		break;
	case PNG_COLOUR_RGB | PNG_COLOUR_ALPHA:
		lay->chans = 4;
		depths = BIT(8) | BIT(16);
		break;
	default:
		return -EINVAL;
	}
	if (lay->depth > 16 || !(depths & BIT(lay->depth)))
		return -EINVAL;
	lay->stride = DIV_ROUND_UP(lay->width * lay->chans * lay->depth, 8);
	lay->bpp = max(lay->chans * lay->depth / 8, 1U);

	return 0;
}

/**
 * parse() - Check the chunks of an image and find the ones which are needed
 *
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @lay: Returns the layout of the image
 * Return: 0 if OK, -EINVAL if the image is not valid, -EPROTONOSUPPORT if it
 *	is interlaced or too large
 */
static int parse(const void *data, size_t size, struct png_layout *lay)
{
	ulong pos = sizeof(png_sig);
	const u8 *ihdr;
	int ret;

	memset(lay, '\0', sizeof(*lay));
	if (!fits(size, pos, PNG_CHUNK_HDR + PNG_IHDR_SIZE + PNG_CHUNK_CRC))
		return -EINVAL;
	ihdr = data + pos + PNG_CHUNK_HDR;
	if (get_unaligned_be32(data + pos) != PNG_IHDR_SIZE ||
	    get_unaligned_be32(data + pos + 4) != PNG_IHDR)
		return -EINVAL;
	lay->width = get_unaligned_be32(ihdr);
	lay->height = get_unaligned_be32(ihdr + 4);
	lay->depth = ihdr[8];
	lay->colour = ihdr[9];
	if (!lay->width || !lay->height || ihdr[10] || ihdr[11] || ihdr[12] > 1)
		return -EINVAL;
	if (lay->width > PNG_MAX_DIM || lay->height > PNG_MAX_DIM || ihdr[12])
		return -EPROTONOSUPPORT;
	ret = check_format(lay);
	if (ret)
		return ret;
	pos += PNG_CHUNK_HDR + PNG_IHDR_SIZE + PNG_CHUNK_CRC;

	while (true) {
		ulong len, start;
		u32 type;

		if (!fits(size, pos, PNG_CHUNK_HDR))
			return -EINVAL;
		len = get_unaligned_be32(data + pos);
		type = get_unaligned_be32(data + pos + 4);
		start = pos + PNG_CHUNK_HDR;
		if (len > PNG_MAX_CHUNK || !fits(size, start, len + PNG_CHUNK_CRC))
			return -EINVAL;

		switch (type) {
		case PNG_PLTE:
			if (lay->plte || lay->idat || !len || len % 3 ||
			    len > PNG_MAX_COLOURS * 3)
				return -EINVAL;
			lay->plte = start;
			lay->num_colours = len / 3;
			break;
		case PNG_TRNS:
			/* An image with an alpha channel has no use for this */
			if (lay->colour & PNG_COLOUR_ALPHA)
				break;
			if ((lay->colour & PNG_COLOUR_PALETTE) ?
			    !lay->plte || len > lay->num_colours :
			    len != lay->chans * 2)
				return -EINVAL;
			lay->trns = start;
			lay->trns_len = len;
			break;
		case PNG_IDAT:
			if (!lay->idat)
				lay->idat = pos;
			break;
		case PNG_IEND:
			if (!lay->idat ||
			    ((lay->colour & PNG_COLOUR_PALETTE) && !lay->plte))
				return -EINVAL;
			return 0;
		}
		pos = start + len + PNG_CHUNK_CRC;
	}
}

static bool png_detect(const void *data, size_t size)
{
	return fits(size, 0, sizeof(png_sig)) &&
		!memcmp(data, png_sig, sizeof(png_sig));
}

static int png_probe(const void *data, size_t size, struct vidimg_info *info)
{
	struct png_layout lay;
	int ret;

	ret = parse(data, size, &lay);
	if (ret)
		return log_msg_ret("ppp", ret);
	info->width = lay.width;
	info->height = lay.height;
	info->has_alpha = (lay.colour & PNG_COLOUR_ALPHA) || lay.trns;

	return 0;
}

/**
 * next_idat() - Pass the data in the next IDAT chunk to zlib
 *
 * The chunks have already been checked by parse(), so this stops at IEND
 *
 * @data: Image data
 * @posp: Offset of the chunk to start looking at, updated to the one after
 *	the IDAT chunk on exit
 * @zs: zlib stream to update
 * Return: true if an IDAT chunk was found, false if the image has no more
 */
static bool next_idat(const void *data, ulong *posp, z_stream *zs)
{
	ulong pos = *posp;

	while (true) {
		ulong len = get_unaligned_be32(data + pos);
		u32 type = get_unaligned_be32(data + pos + 4);

		if (type == PNG_IEND)
			return false;
		pos += PNG_CHUNK_HDR;
		*posp = pos + len + PNG_CHUNK_CRC;
		if (type == PNG_IDAT) {
			zs->next_in = (Bytef *)data + pos;
			zs->avail_in = len;
			return true;
		}
		pos = *posp;
	}
}

/**
 * paeth() - Predict a byte from its neighbours, for the Paeth filter
 *
 * The Paeth filter, named after Alan W. Paeth, stores each byte as the
 * difference from a prediction, so the decoder must make the same prediction
 * to recover the byte. The prediction is whichever of three neighbours is
 * closest to left + up - up_left, which is the value the byte would have if
 * the image changed at a constant rate across that patch. So in an area with a
 * smooth gradient the prediction is usually right and the stored differences
 * are small, which deflate compresses well.
 *
 * Ties go to @left, then @up, as the PNG specification requires. Any other
 * order gives a different prediction from the one the encoder made.
 *
 * At the left edge, @left and @up_left are zero, so the prediction is @up
 *
 * @left: Corresponding byte of the pixel to the left
 * @up: Corresponding byte of the pixel above
 * @up_left: Corresponding byte of the pixel above and to the left
 * Return: the predicted value of the byte
 */
static u8 paeth(u8 left, u8 up, u8 up_left)
{
	int pred = left + up - up_left;
	int dl = abs(pred - left);
	int du = abs(pred - up);
	int dul = abs(pred - up_left);

	if (dl <= du && dl <= dul)
		return left;

	return du <= dul ? up : up_left;
}

/**
 * unfilter() - Undo the filter which was applied to a row
 *
 * Before compressing an image, the encoder filters each row: it replaces each
 * byte with the difference between that byte and a prediction based on its
 * neighbours. Nearby pixels are usually similar, so most of the differences
 * are small and repeat often, which helps deflate compress the image. The
 * encoder can choose a different filter for each row and records it in a byte
 * at the start of the row.
 *
 * This adds the prediction back to each byte, modulo 256. The filters work on
 * bytes, not pixels: the neighbour to the left is the byte @lay->bpp bytes
 * earlier, i.e. the same byte of the previous pixel, or simply the previous
 * byte when a pixel is smaller than a byte. A neighbour outside the image
 * counts as zero. The filter types are:
 *
 * None: no prediction, the byte is stored as it is
 * Sub: the byte to the left
 * Up: the byte above
 * Average: the average of the byte to the left and the byte above, rounded
 *	down
 * Paeth: the byte to the left, above or above-left, chosen by paeth()
 *
 * The predictions use bytes which are already unfiltered, so this works from
 * left to right and needs the previous row in its unfiltered form.
 *
 * @lay: Layout of the image
 * @type: Filter type
 * @row: Row to update, @lay->stride bytes
 * @prev: Previous row, already unfiltered, or zeroes for the first row
 * Return: 0 if OK, -EINVAL if the filter type is not valid
 */
static int unfilter(const struct png_layout *lay, uint type, u8 *row,
		    const u8 *prev)
{
	uint bpp = lay->bpp;
	uint i;

	switch (type) {
	case PNG_FILTER_NONE:
		break;
	case PNG_FILTER_SUB:
		for (i = bpp; i < lay->stride; i++)
			row[i] += row[i - bpp];
		break;
	case PNG_FILTER_UP:
		for (i = 0; i < lay->stride; i++)
			row[i] += prev[i];
		break;
	case PNG_FILTER_AVERAGE:
		for (i = 0; i < lay->stride; i++)
			row[i] += ((i >= bpp ? row[i - bpp] : 0) + prev[i]) / 2;
		break;
	case PNG_FILTER_PAETH:
		for (i = 0; i < lay->stride; i++) {
			if (i >= bpp)
				row[i] += paeth(row[i - bpp], prev[i],
						prev[i - bpp]);
			else
				row[i] += prev[i];
		}
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

/**
 * sample() - Read a sample from a row
 *
 * A sample is one channel of a pixel, such as its red value, or a palette
 * index. Samples are stored big-endian and packed with no padding, so with a
 * depth below 8, the first sample in each byte is in its top bits.
 *
 * @lay: Layout of the image
 * @row: Unfiltered row
 * @idx: Index of the sample within the row, i.e. x * @lay->chans plus the
 *	channel number
 * Return: value of the sample, from 0 to 2^@lay->depth - 1, with
 *	(2^@lay->depth - 1) meaning full intensity or opaque. For a palette
 *	image it is the index of the palette entry
 */
static uint sample(const struct png_layout *lay, const u8 *row, uint idx)
{
	uint bit;

	if (lay->depth == 16)
		return get_unaligned_be16(row + idx * 2);
	if (lay->depth == 8)
		return row[idx];
	bit = idx * lay->depth;

	return row[bit / 8] >> (8 - lay->depth - bit % 8) &
		(BIT(lay->depth) - 1);
}

/**
 * to8() - Scale a sample to 8 bits
 *
 * The largest value scales to 0xff, so full intensity stays full. A 16-bit
 * sample keeps its top byte.
 *
 * @val: Sample value, from sample()
 * @depth: Bits in the sample: 1, 2, 4, 8 or 16
 * Return: sample value from 0 to 0xff
 */
static uint to8(uint val, uint depth)
{
	/* avoid a division, which is slow on small cores */
	if (depth == 8)
		return val;
	if (depth == 16)
		return val >> 8;

	return val * 0xff / (BIT(depth) - 1);
}

/**
 * setup_palette() - Work out the colour of each palette entry
 *
 * Entries which the image does not have are black
 *
 * @lay: Layout of the image
 * @data: Image data
 * @lut: Returns PNG_MAX_COLOURS colours, as 0xAARRGGBB, i.e. alpha in bits
 *	31:24 (0 is transparent, 0xff is opaque), then red, green and blue. The
 *	colours are not premultiplied by the alpha
 */
static void setup_palette(const struct png_layout *lay, const u8 *data,
			  u32 *lut)
{
	const u8 *plte = data + lay->plte;
	uint i;

	for (i = 0; i < PNG_MAX_COLOURS; i++) {
		u32 alpha = 0xff;

		if (i >= lay->num_colours) {
			lut[i] = 0xff000000;
			continue;
		}
		if (i < lay->trns_len)
			alpha = data[lay->trns + i];
		lut[i] = alpha << 24 | plte[i * 3] << 16 | plte[i * 3 + 1] << 8 |
			plte[i * 3 + 2];
	}
}

/**
 * decode_row() - Convert an unfiltered row to pixels
 *
 * Grey samples are copied to red, green and blue. Samples are scaled to 8
 * bits. Pixels are opaque unless the image has an alpha channel, or the
 * pixel matches the colour in the tRNS chunk, which makes it transparent
 *
 * @lay: Layout of the image
 * @data: Image data
 * @lut: Palette from setup_palette(), for an image which has one
 * @row: Unfiltered row
 * @argb: Returns @lay->width pixels, as 0xAARRGGBB, i.e. alpha in bits 31:24
 *	(0 is transparent, 0xff is opaque), then red, green and blue. The
 *	colours are not premultiplied by the alpha
 */
static void decode_row(const struct png_layout *lay, const u8 *data,
		       const u32 *lut, const u8 *row, u32 *argb)
{
	const u8 *trns = lay->trns ? data + lay->trns : NULL;
	bool rgb = lay->colour & PNG_COLOUR_RGB;
	uint x;

	/*
	 * Most images are RGB or RGBA with 8 bits per sample, so handle these
	 * directly, rather than reading each sample with sample() and to8()
	 */
	if (lay->depth == 8 && !trns) {
		if (lay->colour == PNG_COLOUR_RGB) {
			for (x = 0; x < lay->width; x++, row += 3)
				argb[x] = 0xff000000 | row[0] << 16 |
					row[1] << 8 | row[2];
			return;
		}
		if (lay->colour == (PNG_COLOUR_RGB | PNG_COLOUR_ALPHA)) {
			for (x = 0; x < lay->width; x++, row += 4)
				argb[x] = (u32)row[3] << 24 | row[0] << 16 |
					row[1] << 8 | row[2];
			return;
		}
	}

	for (x = 0; x < lay->width; x++) {
		uint idx = x * lay->chans;
		uint r, g, b, alpha;

		if (lay->colour & PNG_COLOUR_PALETTE) {
			argb[x] = lut[sample(lay, row, idx)];
			continue;
		}
		r = sample(lay, row, idx);
		g = rgb ? sample(lay, row, idx + 1) : r;
		b = rgb ? sample(lay, row, idx + 2) : r;
		if (lay->colour & PNG_COLOUR_ALPHA)
			alpha = to8(sample(lay, row, idx + lay->chans - 1),
				    lay->depth);
		else if (trns && r == get_unaligned_be16(trns) &&
			 (!rgb || (g == get_unaligned_be16(trns + 2) &&
				   b == get_unaligned_be16(trns + 4))))
			alpha = 0;
		else
			alpha = 0xff;
		argb[x] = alpha << 24 | to8(r, lay->depth) << 16 |
			to8(g, lay->depth) << 8 | to8(b, lay->depth);
	}
}

static int png_decode(struct vidimg_ctx *ctx)
{
	const u8 *data = ctx->data;
	struct png_layout lay;
	u8 *buf, *cur, *prev;
	u32 *lut = NULL;
	z_stream zs;
	ulong pos;
	uint y;
	int ret;

	ret = parse(data, ctx->size, &lay);
	if (ret)
		return log_msg_ret("ppd", ret);

	/* Two rows, each with its filter type, then the palette if needed */
	buf = malloc(2 * (lay.stride + 1) + (lay.plte ?
		     PNG_MAX_COLOURS * sizeof(u32) : 0));
	if (!buf)
		return log_msg_ret("ppm", -ENOMEM);
	cur = buf;
	prev = buf + lay.stride + 1;
	memset(prev, '\0', lay.stride + 1);
	if (lay.plte) {
		lut = (u32 *)(buf + 2 * (lay.stride + 1));
		setup_palette(&lay, data, lut);
	}

	memset(&zs, '\0', sizeof(zs));
	if (inflateInit(&zs) != Z_OK) {
		free(buf);
		return log_msg_ret("ppi", -ENOMEM);
	}
	pos = lay.idat;
	for (y = 0; y < lay.height && y < ctx->row_end; y++) {
		zs.next_out = cur;
		zs.avail_out = lay.stride + 1;
		while (zs.avail_out) {
			if (!zs.avail_in && !next_idat(data, &pos, &zs)) {
				ret = log_msg_ret("ppe", -EINVAL);
				goto out;
			}
			ret = inflate(&zs, Z_SYNC_FLUSH);
			if (ret == Z_STREAM_END && zs.avail_out) {
				ret = log_msg_ret("pps", -EINVAL);
				goto out;
			}
			if (ret != Z_OK && ret != Z_STREAM_END &&
			    (ret != Z_BUF_ERROR || zs.avail_in)) {
				ret = log_msg_ret("ppz", -EINVAL);
				goto out;
			}
		}
		ret = unfilter(&lay, cur[0], cur + 1, prev + 1);
		if (ret) {
			ret = log_msg_ret("ppf", ret);
			goto out;
		}
		if (vidimg_row_wanted(ctx, y)) {
			decode_row(&lay, data, lut, cur + 1, ctx->row);
			vidimg_put_row(ctx, y, ctx->row);
		}
		swap(cur, prev);
	}
	ret = 0;
out:
	inflateEnd(&zs);
	free(buf);

	return ret;
}

VIDIMG_DECODER(png) = {
	.name		= "png",
	.desc		= "Portable Network Graphics",
	.fmt		= VIDIMG_FMT_PNG,
	.detect		= png_detect,
	.probe		= png_probe,
	.decode		= png_decode,
};
