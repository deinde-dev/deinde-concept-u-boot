/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Drawing images on a video device
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __VIDIMG_H
#define __VIDIMG_H

#include <limits.h>
#include <linker_lists.h>
#include <linux/bitops.h>
#include <linux/types.h>

struct abuf;
struct udevice;
struct video_priv;

/**
 * enum vidimg_fmt - Image formats which can be drawn
 *
 * @VIDIMG_FMT_UNKNOWN: Not recognised
 * @VIDIMG_FMT_BMP: Windows bitmap
 * @VIDIMG_FMT_PNG: Portable Network Graphics
 * @VIDIMG_FMT_JPEG: Joint Photographic Experts Group
 */
enum vidimg_fmt {
	VIDIMG_FMT_UNKNOWN,
	VIDIMG_FMT_BMP,
	VIDIMG_FMT_PNG,
	VIDIMG_FMT_JPEG,
};

/*
 * Size to give an image when only its address is known, e.g. when it comes
 * from an environment variable. The image's own header is then trusted. This
 * is also the limit on the size of an image.
 */
#define VIDIMG_SIZE_UNKNOWN	UINT_MAX

/**
 * enum vidimg_flags - Flags for vidimg_draw()
 *
 * @VIDIMG_F_KEY: Treat pixels of the key colour as transparent
 * @VIDIMG_F_ALIGN: Work out the position with vidimg_align() first
 */
enum vidimg_flags {
	VIDIMG_F_KEY	= BIT(0),
	VIDIMG_F_ALIGN	= BIT(1),
};

/**
 * struct vidimg_info - Information about an image
 *
 * @fmt: Format of the image
 * @width: Width in pixels
 * @height: Height in pixels
 * @has_alpha: true if the image has an alpha channel
 */
struct vidimg_info {
	enum vidimg_fmt fmt;
	uint width;
	uint height;
	bool has_alpha;
};

/**
 * struct vidimg_ctx - State while drawing an image
 *
 * A decoder passes the image to the core one row at a time, with
 * vidimg_put_row(), which takes care of clipping, the colour key, blending and
 * the frame-buffer format
 *
 * @dev: Video device being drawn on
 * @priv: Private data of @dev
 * @data: Image data, after any decompression
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @info: Information about the image, from the decoder's probe() method
 * @x: X position of the image's left edge on the display; may be negative
 * @y: Y position of the image's top edge on the display; may be negative
 * @flags: Flags passed to vidimg_draw() (enum vidimg_flags)
 * @key: Colour treated as transparent with VIDIMG_F_KEY, as 0xRRGGBB
 * @col_start: First column of the image which is on the display
 * @col_end: Column after the last one which is on the display
 * @row_start: First row of the image which is on the display
 * @row_end: Row after the last one which is on the display
 * @row: Buffer of @info.width pixels which the decoder can use for a row
 */
struct vidimg_ctx {
	struct udevice *dev;
	struct video_priv *priv;
	const void *data;
	uint size;
	struct vidimg_info info;
	int x;
	int y;
	uint flags;
	u32 key;
	uint col_start;
	uint col_end;
	uint row_start;
	uint row_end;
	u32 *row;
};

/**
 * struct vidimg_decoder - A decoder for an image format
 *
 * @name: Name of the format, e.g. "bmp"
 * @desc: Description of the format, e.g. "Windows bitmap"
 * @fmt: Format which this decoder handles
 */
struct vidimg_decoder {
	const char *name;
	const char *desc;
	enum vidimg_fmt fmt;

	/**
	 * @detect: Check whether data is in this format
	 *
	 * This only needs to look at the signature
	 *
	 * @data: Image data
	 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
	 * Return: true if the data is in this format
	 */
	bool (*detect)(const void *data, size_t size);

	/**
	 * @probe: Check the header and read information about the image
	 *
	 * Everything which decode() relies on must be checked here, including
	 * that the image lies within @size
	 *
	 * @data: Image data
	 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
	 * @info: Returns information about the image
	 * Return: 0 if OK, -EINVAL if the header is not valid, or
	 * -EPROTONOSUPPORT if the image uses a feature which is not supported
	 */
	int (*probe)(const void *data, size_t size, struct vidimg_info *info);

	/**
	 * @decode: Decode the image and pass its rows to the core
	 *
	 * The image has already been probed. Rows may be passed in any order
	 * and any which are not passed are left as they are on the display.
	 *
	 * @ctx: Drawing state
	 * Return: 0 if OK, -ve on error
	 */
	int (*decode)(struct vidimg_ctx *ctx);
};

/**
 * VIDIMG_DECODER() - Declare a decoder for an image format
 *
 * The decoders are held in a linker list, which vidimg searches in turn
 *
 * @_name: Name of the decoder, e.g. bmp
 */
#define VIDIMG_DECODER(_name) \
	ll_entry_declare(struct vidimg_decoder, _name, vidimg_decoder)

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
 * vidimg_probe() - Find out the format and size of an image
 *
 * An image compressed with gzip is decompressed first, so this can be slow
 *
 * @img: Image data, whose size may be VIDIMG_SIZE_UNKNOWN
 * @infop: Returns information about the image
 * Return: 0 if OK, -ENOENT if the format is not recognised, -EINVAL if the
 *	header is not valid, -EPROTONOSUPPORT if the image uses a feature which
 *	is not supported
 */
int vidimg_probe(const struct abuf *img, struct vidimg_info *infop);

/**
 * vidimg_draw() - Draw an image on a video device
 *
 * The image is clipped to the display, so it can be partly off any edge. The
 * image's alpha channel, if it has one, is used to blend it with what is on
 * the display. An image compressed with gzip is decompressed first.
 *
 * @dev: Video device to draw on
 * @img: Image data, whose size may be VIDIMG_SIZE_UNKNOWN
 * @x: X position of the image's left edge, or see vidimg_align() with
 *	VIDIMG_F_ALIGN
 * @y: Y position of the image's top edge, or see vidimg_align() with
 *	VIDIMG_F_ALIGN
 * @flags: Flags controlling drawing (enum vidimg_flags)
 * @key: Colour to treat as transparent with VIDIMG_F_KEY, as 0xRRGGBB
 * Return: 0 if OK, -EFBIG if @img is larger than VIDIMG_SIZE_UNKNOWN, -ERANGE
 *	if no part of the image is on the display, -ENOMEM if out of memory,
 *	-EPROTONOSUPPORT if the display's depth or format is not supported, or
 *	another error from vidimg_probe()
 */
int vidimg_draw(struct udevice *dev, const struct abuf *img, int x, int y,
		uint flags, u32 key);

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

/**
 * vidimg_row_wanted() - Check whether a row of the image is on the display
 *
 * @ctx: Drawing state
 * @y: Row within the image
 * Return: true if the row is visible, so a decoder must pass it
 */
static inline bool vidimg_row_wanted(const struct vidimg_ctx *ctx, uint y)
{
	return y >= ctx->row_start && y < ctx->row_end;
}

/**
 * vidimg_put_row() - Draw a row of the image
 *
 * This only works for displays with 16 or 32 bits per pixel. A pixel with an
 * alpha of zero is not drawn. Other pixels which are partly transparent are
 * blended with the display if CONFIG_VIDEO_BLEND is enabled, else drawn as
 * they are.
 *
 * @ctx: Drawing state
 * @y: Row within the image
 * @argb: The row's pixels, as 0xAARRGGBB, with @ctx->info.width entries
 */
void vidimg_put_row(struct vidimg_ctx *ctx, uint y, const u32 *argb);

/**
 * vidimg_put_pixels() - Draw part of a row of the image
 *
 * This is like vidimg_put_row() but draws only @count pixels, starting at
 * column @x. It suits a decoder which produces the image in tiles, such as the
 * blocks of a JPEG image. Unlike vidimg_put_row(), it does not call
 * schedule(), since it is called many times for each row, so the decoder
 * should do that from time to time.
 *
 * @ctx: Drawing state
 * @x: Column within the image of the first pixel
 * @y: Row within the image
 * @count: Number of pixels
 * @argb: The pixels, as 0xAARRGGBB, with @count entries
 */
void vidimg_put_pixels(struct vidimg_ctx *ctx, uint x, uint y, uint count,
		       const u32 *argb);

/**
 * vidimg_put_raw_row() - Copy a row of the image to the display unchanged
 *
 * This is for a decoder which already has pixels in the display's format, such
 * as an 8-bit image with the display's palette. The colour key is not used.
 *
 * @ctx: Drawing state
 * @y: Row within the image
 * @pix: The row's pixels, with @ctx->info.width entries
 */
void vidimg_put_raw_row(struct vidimg_ctx *ctx, uint y, const void *pix);

/**
 * vidimg_get_raw_row() - Read a row of the display where the image will go
 *
 * This is for a decoder which uses vidimg_put_raw_row() but leaves some pixels
 * untouched, so that it can start from what is on the display. Only the part
 * of @pix which is on the display is updated.
 *
 * @ctx: Drawing state
 * @y: Row within the image
 * @pix: Buffer with @ctx->info.width entries, in the display's format
 */
void vidimg_get_raw_row(struct vidimg_ctx *ctx, uint y, void *pix);

#endif
