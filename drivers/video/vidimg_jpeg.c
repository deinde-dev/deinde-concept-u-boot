// SPDX-License-Identifier: GPL-2.0+
/*
 * Decoder for JPEG images
 *
 * This handles baseline JPEG, i.e. sequential images with Huffman coding and
 * eight bits per sample, which is what most tools write by default. Images
 * are grey or YCbCr, with any subsampling of the colour.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_VIDEO

#include <errno.h>
#include <log.h>
#include <vidimg.h>
#include <asm/unaligned.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <u-boot/schedule.h>

/* Markers, which follow a 0xff byte */
enum {
	JPEG_SOF0	= 0xc0,	/* start of frame: baseline */
	JPEG_SOF1	= 0xc1,	/* start of frame: extended sequential */
	JPEG_SOF2	= 0xc2,	/* start of frame: progressive */
	JPEG_DHT	= 0xc4,	/* define Huffman tables */
	JPEG_RST0	= 0xd0,	/* restart markers RST0-RST7 */
	JPEG_RST7	= 0xd7,
	JPEG_SOI	= 0xd8,	/* start of image */
	JPEG_EOI	= 0xd9,	/* end of image */
	JPEG_SOS	= 0xda,	/* start of scan */
	JPEG_DQT	= 0xdb,	/* define quantisation tables */
	JPEG_DRI	= 0xdd,	/* define restart interval */
	JPEG_APP14	= 0xee,	/* application data, used by Adobe */
};

/* Most components in an image which can be drawn: Y, Cb and Cr */
#define JPEG_MAX_COMPS		3

/* Number of quantisation tables, and of each kind of Huffman table */
#define JPEG_MAX_TABLES		4

/* Largest sampling factor which the format allows */
#define JPEG_MAX_SAMP		4

/* Largest width or height supported, the same as for PNG images */
#define JPEG_MAX_DIM		0x4000

/*
 * Most blocks in an MCU, which sets the size of the buffer for its samples.
 * The standard sets this limit for a scan with more than one component; with
 * one component, each MCU is a single block.
 */
#define JPEG_MCU_BLOCKS		10

/* Number of coefficients in a block of 8 x 8 samples */
#define JPEG_BLOCK		64

/*
 * Bits after the binary point in the cosine table and the colour conversion
 */
#define JPEG_COS_BITS		11
#define JPEG_COL_BITS		16

/*
 * Bits after the binary point in the constants for the fast inverse DCT, and
 * the extra bits kept between its two passes
 */
#define JPEG_FIX_BITS		13
#define JPEG_PASS_BITS		2

/*
 * Limit of the values between the two passes of the fast inverse DCT. The
 * values from an image are well within this, but coefficients which no image
 * would give could otherwise make a sum in the second pass overflow.
 */
#define JPEG_PASS_MAX		0x7fff

/* Constants for the fast inverse DCT, scaled by 2^JPEG_FIX_BITS */
enum {
	FIX_0_298631336	= 2446,
	FIX_0_390180644	= 3196,
	FIX_0_541196100	= 4433,
	FIX_0_765366865	= 6270,
	FIX_0_899976223	= 7373,
	FIX_1_175875602	= 9633,
	FIX_1_501321110	= 12299,
	FIX_1_847759065	= 15137,
	FIX_1_961570560	= 16069,
	FIX_2_053119869	= 16819,
	FIX_2_562915447	= 20995,
	FIX_3_072711026	= 25172,
};

/* Position in a block of each coefficient, taken in zigzag order */
static const u8 zigzag[JPEG_BLOCK] = {
	 0,  1,  8, 16,  9,  2,  3, 10, 17, 24, 32, 25, 18, 11,  4,  5,
	12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13,  6,  7, 14, 21, 28,
	35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
	58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};

/*
 * Cosine table for the inverse DCT: entry [x][u] is C(u) / 2 *
 * cos((2x + 1) * u * pi / 16), where C(0) is 1 / sqrt(2) and C(u) is 1
 * otherwise, scaled by 2^JPEG_COS_BITS
 */
static const s16 idct_cos[8][8] = {
	{ 724,  1004,  946,   851,  724,   569,  392,   200 },
	{ 724,   851,  392,  -200, -724, -1004, -946,  -569 },
	{ 724,   569, -392, -1004, -724,   200,  946,   851 },
	{ 724,   200, -946,  -569,  724,   851, -392, -1004 },
	{ 724,  -200, -946,   569,  724,  -851, -392,  1004 },
	{ 724,  -569, -392,  1004, -724,  -200,  946,  -851 },
	{ 724,  -851,  392,   200, -724,  1004, -946,   569 },
	{ 724, -1004,  946,  -851,  724,  -569,  392,  -200 },
};

/**
 * struct jpeg_huff - A Huffman table
 *
 * The codes are canonical: those of each length are consecutive numbers, in
 * the order of their values in @vals
 *
 * @present: true if the image defines this table
 * @vals: Value of each code, in order of code length. This points into the
 *	image data, which stays in place while the image is drawn
 * @maxcode: Largest code of each length, or -1 if there are none
 * @mincode: Smallest code of each length
 * @valptr: Index in @vals of the value of the smallest code of each length
 */
struct jpeg_huff {
	bool present;
	const u8 *vals;
	int maxcode[17];
	u16 mincode[17];
	u16 valptr[17];
};

/**
 * struct jpeg_comp - A component of the image, such as Y, Cb or Cr
 *
 * @id: Identifier used by the scan
 * @h: Horizontal sampling factor, i.e. blocks across in each MCU
 * @v: Vertical sampling factor, i.e. blocks down in each MCU
 * @tq: Quantisation table to use
 * @td: Huffman table to use for the DC coefficient
 * @ta: Huffman table to use for the AC coefficients
 * @pred: Value of the DC coefficient of the previous block, which the next
 *	one is relative to
 * @hdup: Number of pixels across which each sample covers
 * @vdup: Number of pixels down which each sample covers
 * @stride: Number of samples in each line of @plane, i.e. @h * 8
 * @plane: Samples for the current MCU, @v * 8 lines of @stride samples each
 */
struct jpeg_comp {
	uint id;
	uint h;
	uint v;
	uint hdup;
	uint vdup;
	uint tq;
	uint td;
	uint ta;
	int pred;
	uint stride;
	u8 *plane;
};

/**
 * struct jpeg_layout - What is known about a JPEG image
 *
 * An MCU (minimum coded unit) holds the blocks of each component which cover
 * the same area of the image. With a single component, it is one block.
 *
 * @width: Width in pixels
 * @height: Height in pixels
 * @ncomps: Number of components: 1 for grey, 3 for colour
 * @comps: Information about each component
 * @hmax: Largest horizontal sampling factor
 * @vmax: Largest vertical sampling factor
 * @mcux: Number of MCUs across the image
 * @mcuy: Number of MCUs down the image
 * @restart: Number of MCUs between restart markers, or 0 for none
 * @rgb: true if the components are red, green and blue, rather than YCbCr
 * @scan: Offset of the entropy-coded data, after the start of the scan
 * @qt: Quantisation tables, with coefficients in zigzag order
 * @dc: Huffman tables for DC coefficients
 * @ac: Huffman tables for AC coefficients
 */
struct jpeg_layout {
	uint width;
	uint height;
	uint ncomps;
	struct jpeg_comp comps[JPEG_MAX_COMPS];
	uint hmax;
	uint vmax;
	uint mcux;
	uint mcuy;
	uint restart;
	bool rgb;
	ulong scan;
	u16 qt[JPEG_MAX_TABLES][JPEG_BLOCK];
	bool qt_present[JPEG_MAX_TABLES];
	struct jpeg_huff dc[JPEG_MAX_TABLES];
	struct jpeg_huff ac[JPEG_MAX_TABLES];
};

/**
 * struct jpeg_bits - State while reading the entropy-coded data
 *
 * The data has a zero byte after each 0xff byte, so that it cannot be taken
 * for a marker. Once a marker is reached, zero bits are returned, which
 * should only happen when padding the last byte before the marker.
 *
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @pos: Offset of the next byte to read
 * @buf: Bits which are read but not used, starting at the top bit
 * @count: Number of bits in @buf
 * @marker: true if a marker (or the end of the data) is reached
 * @extra: Number of zero bits added to @buf after reaching the marker
 */
struct jpeg_bits {
	const u8 *data;
	size_t size;
	ulong pos;
	u32 buf;
	int count;
	bool marker;
	int extra;
};

/* Check that @len bytes at @offset lie within the image */
static bool fits(size_t size, ulong offset, ulong len)
{
	return size == VIDIMG_SIZE_UNKNOWN ||
		(offset <= size && len <= size - offset);
}

/* Read the next byte of entropy-coded data, or zero at a marker */
static uint next_byte(struct jpeg_bits *bits)
{
	uint val;

	if (bits->marker || !fits(bits->size, bits->pos, 1)) {
		bits->marker = true;
		bits->extra += 8;
		return 0;
	}
	val = bits->data[bits->pos];
	if (val == 0xff) {
		if (!fits(bits->size, bits->pos + 1, 1) ||
		    bits->data[bits->pos + 1]) {
			bits->marker = true;
			bits->extra += 8;
			return 0;
		}
		bits->pos++;
	}
	bits->pos++;

	return val;
}

/* Make sure that there are at least 25 bits in the buffer */
static void fill(struct jpeg_bits *bits)
{
	while (bits->count <= 24) {
		bits->buf |= next_byte(bits) << (24 - bits->count);
		bits->count += 8;
	}
}

/* Read @n bits, where @n is 1 to 16 */
static uint get_bits(struct jpeg_bits *bits, uint n)
{
	uint val;

	fill(bits);
	val = bits->buf >> (32 - n);
	bits->buf <<= n;
	bits->count -= n;

	return val;
}

/*
 * Check whether any of the bits used so far are zero bits added after the
 * marker, which means that the data ran out before it should have
 */
static bool overrun(const struct jpeg_bits *bits)
{
	return bits->extra > bits->count;
}

/**
 * decode_huff() - Read a Huffman code and return its value
 *
 * @bits: Entropy-coded data
 * @huff: Table to use
 * Return: value of the code, or -EINVAL if it is not in the table
 */
static int decode_huff(struct jpeg_bits *bits, const struct jpeg_huff *huff)
{
	uint len;

	fill(bits);
	for (len = 1; len <= 16; len++) {
		int code = bits->buf >> (32 - len);

		if (code <= huff->maxcode[len]) {
			bits->buf <<= len;
			bits->count -= len;
			return huff->vals[huff->valptr[len] + code -
					  huff->mincode[len]];
		}
	}

	return -EINVAL;
}

/*
 * Turn the @s bits of a coefficient into its value. A value which is less
 * than half of the range is negative.
 */
static int extend(uint val, uint s)
{
	return val < BIT(s - 1) ? (int)val - (int)BIT(s) + 1 : (int)val;
}

/*
 * Divide a value by 2^@bits, rounding to nearest. This uses int arithmetic
 * throughout, since BIT() is unsigned and would make the shift logical
 */
static int descale(int val, uint bits)
{
	return (val + (1 << (bits - 1))) >> bits;
}

/* Limit a dequantised coefficient to the range which 8-bit samples give */
static int limit(int val)
{
	return clamp(val, -2048, 2047);
}

/**
 * decode_block() - Read the coefficients of a block
 *
 * The DC coefficient is coded as the difference from that of the previous
 * block in the component. Each AC coefficient which is not zero is coded with
 * the number of zero coefficients before it. The coefficients are taken in
 * zigzag order, so that those for the lowest frequencies come first.
 *
 * @lay: Layout of the image
 * @bits: Entropy-coded data
 * @comp: Component which the block belongs to
 * @coef: Returns the coefficients, dequantised, in their natural order
 * Return: 0 if OK, -EINVAL if the data is not valid
 */
static int decode_block(const struct jpeg_layout *lay, struct jpeg_bits *bits,
			struct jpeg_comp *comp, int *coef)
{
	const u16 *qt = lay->qt[comp->tq];
	int val;
	uint k;

	memset(coef, '\0', JPEG_BLOCK * sizeof(*coef));
	val = decode_huff(bits, &lay->dc[comp->td]);
	if (val < 0 || val > 11)
		return -EINVAL;
	if (val)
		comp->pred += extend(get_bits(bits, val), val);
	comp->pred = limit(comp->pred);
	coef[0] = limit(comp->pred * qt[0]);

	for (k = 1; k < JPEG_BLOCK; k++) {
		uint run, size;

		val = decode_huff(bits, &lay->ac[comp->ta]);
		if (val < 0)
			return -EINVAL;
		run = val >> 4;
		size = val & 0xf;
		if (!size) {
			/* end of block, or a run of 16 zeroes */
			if (run != 15)
				break;
			k += 15;
			continue;
		}
		k += run;
		if (k >= JPEG_BLOCK || size > 10)
			return -EINVAL;
		val = extend(get_bits(bits, size), size);
		coef[zigzag[k]] = limit(val * qt[k]);
	}

	return 0;
}

/**
 * idct_matrix() - Turn the coefficients of a block into samples, simply
 *
 * This applies the inverse DCT in one dimension to each row, then to each
 * column, by multiplying by a matrix of cosines. A row with no AC
 * coefficients, which is common, gives the same value at each position.
 *
 * @coef: Coefficients, dequantised, in their natural order
 * @out: Place to write the top-left sample of the block
 * @stride: Number of samples in each line of @out
 */
static void idct_matrix(const int *coef, u8 *out, uint stride)
{
	int tmp[JPEG_BLOCK];
	uint x, y, u;

	/* rows, keeping three more bits than the result needs */
	for (y = 0; y < 8; y++) {
		const int *in = coef + y * 8;
		int *row = tmp + y * 8;

		if (!(in[1] | in[2] | in[3] | in[4] | in[5] | in[6] | in[7])) {
			int val = descale(in[0] * idct_cos[0][0], 8);

			for (x = 0; x < 8; x++)
				row[x] = val;
			continue;
		}
		for (x = 0; x < 8; x++) {
			int sum = 0;

			for (u = 0; u < 8; u++)
				sum += in[u] * idct_cos[x][u];
			row[x] = descale(sum, 8);
		}
	}

	/* columns, then move back to the range of a sample */
	for (x = 0; x < 8; x++) {
		for (y = 0; y < 8; y++) {
			int sum = 0;

			for (u = 0; u < 8; u++)
				sum += tmp[u * 8 + x] * idct_cos[y][u];
			sum = descale(sum, JPEG_COS_BITS + 3) + 128;
			out[y * stride + x] = clamp(sum, 0, 255);
		}
	}
}

/**
 * idct_1d() - Apply the inverse DCT to eight values
 *
 * This uses the factorisation of Loeffler, Ligtenberg and Moschytz, which
 * needs 12 multiplications rather than 64. The even coefficients (0, 2, 4
 * and 6) form a four-point inverse DCT, giving the parts of the outputs
 * which are symmetric about the centre of the block. The odd coefficients
 * give the parts which are antisymmetric, so each pair of outputs at the
 * same distance from the centre is the sum and the difference of the two.
 *
 * The outputs are 2 * sqrt(2) times those of idct_matrix(), scaled by
 * 2^JPEG_FIX_BITS more than the inputs.
 *
 * @in: Coefficients, @step apart
 * @step: Distance between the coefficients in @in
 * @out: Returns the eight outputs
 */
static inline void idct_1d(const int *in, uint step, int *out)
{
	int even0, even1, even2, even3, odd0, odd1, odd2, odd3;
	int c1 = in[step], c2 = in[2 * step], c3 = in[3 * step];
	int c5 = in[5 * step], c6 = in[6 * step], c7 = in[7 * step];
	int a, b, sum15, sum37;

	/* even part: rotate coefficients 2 and 6, then add 0 and 4 */
	a = (c2 + c6) * FIX_0_541196100;
	b = a - c6 * FIX_1_847759065;
	a += c2 * FIX_0_765366865;
	even0 = (in[0] + in[4 * step]) * (1 << JPEG_FIX_BITS);
	even1 = (in[0] - in[4 * step]) * (1 << JPEG_FIX_BITS);
	even3 = even0 - a;
	even0 += a;
	even2 = even1 - b;
	even1 += b;

	/* odd part: a rotation of the sums, then of each coefficient */
	a = (c1 + c3 + c5 + c7) * FIX_1_175875602;
	sum15 = (c1 + c5) * -FIX_0_390180644 + a;
	sum37 = (c3 + c7) * -FIX_1_961570560 + a;
	a = (c1 + c7) * -FIX_0_899976223;
	b = (c3 + c5) * -FIX_2_562915447;
	odd0 = c7 * FIX_0_298631336 + a + sum37;
	odd1 = c5 * FIX_2_053119869 + b + sum15;
	odd2 = c3 * FIX_3_072711026 + b + sum37;
	odd3 = c1 * FIX_1_501321110 + a + sum15;

	out[0] = even0 + odd3;
	out[7] = even0 - odd3;
	out[1] = even1 + odd2;
	out[6] = even1 - odd2;
	out[2] = even2 + odd1;
	out[5] = even2 - odd1;
	out[3] = even3 + odd0;
	out[4] = even3 - odd0;
}

/**
 * idct_fast() - Turn the coefficients of a block into samples, quickly
 *
 * This applies idct_1d() to each row, then to each column. Like
 * idct_matrix(), it takes a short cut for a row with no AC coefficients.
 *
 * @coef: Coefficients, dequantised, in their natural order
 * @out: Place to write the top-left sample of the block
 * @stride: Number of samples in each line of @out
 */
static void idct_fast(const int *coef, u8 *out, uint stride)
{
	const int shift = JPEG_FIX_BITS + JPEG_PASS_BITS + 3;
	int tmp[JPEG_BLOCK], vals[8];
	uint x, y;

	/* rows, keeping JPEG_PASS_BITS more bits than the result needs */
	for (y = 0; y < 8; y++) {
		const int *in = coef + y * 8;
		int *row = tmp + y * 8;

		if (!(in[1] | in[2] | in[3] | in[4] | in[5] | in[6] | in[7])) {
			for (x = 0; x < 8; x++)
				row[x] = in[0] * (1 << JPEG_PASS_BITS);
			continue;
		}
		idct_1d(in, 1, vals);
		for (x = 0; x < 8; x++) {
			int val = descale(vals[x],
					  JPEG_FIX_BITS - JPEG_PASS_BITS);

			row[x] = clamp(val, -JPEG_PASS_MAX - 1, JPEG_PASS_MAX);
		}
	}

	/* columns, then move back to the range of a sample */
	for (x = 0; x < 8; x++) {
		idct_1d(tmp + x, 8, vals);
		for (y = 0; y < 8; y++) {
			int val = descale(vals[y], shift) + 128;

			out[y * stride + x] = clamp(val, 0, 255);
		}
	}
}

/**
 * idct() - Turn the coefficients of a block into samples
 *
 * @coef: Coefficients, dequantised, in their natural order
 * @out: Place to write the top-left sample of the block
 * @stride: Number of samples in each line of @out
 */
static void idct(const int *coef, u8 *out, uint stride)
{
	if (IS_ENABLED(CONFIG_VIDEO_JPEG_FAST_IDCT))
		idct_fast(coef, out, stride);
	else
		idct_matrix(coef, out, stride);
}

/**
 * read_huff() - Read the Huffman tables in a DHT segment
 *
 * @lay: Layout to update
 * @seg: Data of the segment
 * @len: Length of @seg in bytes
 * Return: 0 if OK, -EINVAL if the tables are not valid
 */
static int read_huff(struct jpeg_layout *lay, const u8 *seg, uint len)
{
	while (len) {
		struct jpeg_huff *huff;
		uint total, code, idx;

		if (len < 17 || (seg[0] >> 4) > 1 ||
		    (seg[0] & 0xf) >= JPEG_MAX_TABLES)
			return -EINVAL;
		huff = (seg[0] >> 4 ? lay->ac : lay->dc) + (seg[0] & 0xf);
		for (total = 0, idx = 1; idx <= 16; idx++)
			total += seg[idx];
		if (total > 256 || len < 17 + total)
			return -EINVAL;

		code = 0;
		for (idx = 1, total = 0; idx <= 16; idx++) {
			uint count = seg[idx];

			huff->valptr[idx] = total;
			huff->mincode[idx] = code;
			code += count;
			total += count;
			huff->maxcode[idx] = count ? code - 1 : -1;
			if (code > BIT(idx))
				return -EINVAL;
			code <<= 1;
		}
		huff->vals = seg + 17;
		huff->present = true;
		seg += 17 + total;
		len -= 17 + total;
	}

	return 0;
}

/**
 * read_quant() - Read the quantisation tables in a DQT segment
 *
 * @lay: Layout to update
 * @seg: Data of the segment
 * @len: Length of @seg in bytes
 * Return: 0 if OK, -EINVAL if the tables are not valid
 */
static int read_quant(struct jpeg_layout *lay, const u8 *seg, uint len)
{
	while (len) {
		uint wide = seg[0] >> 4, tq = seg[0] & 0xf, k;
		uint size = 1 + JPEG_BLOCK * (wide + 1);

		if (wide > 1 || tq >= JPEG_MAX_TABLES || len < size)
			return -EINVAL;
		for (k = 0; k < JPEG_BLOCK; k++) {
			lay->qt[tq][k] = wide ?
				get_unaligned_be16(seg + 1 + k * 2) :
				seg[1 + k];
		}
		lay->qt_present[tq] = true;
		seg += size;
		len -= size;
	}

	return 0;
}

/**
 * read_frame() - Read the start of the frame
 *
 * This gives the size of the image and its components
 *
 * @lay: Layout to update
 * @seg: Data of the segment
 * @len: Length of @seg in bytes
 * Return: 0 if OK, -EINVAL if it is not valid, -EPROTONOSUPPORT if the image
 *	is not one which can be drawn
 */
static int read_frame(struct jpeg_layout *lay, const u8 *seg, uint len)
{
	uint i, blocks;

	if (len < 6 || lay->ncomps)
		return -EINVAL;
	lay->height = get_unaligned_be16(seg + 1);
	lay->width = get_unaligned_be16(seg + 3);
	lay->ncomps = seg[5];
	if (!lay->width || !lay->ncomps || len < 6 + lay->ncomps * 3)
		return -EINVAL;

	/* 12-bit samples, a height given later, or CMYK */
	if (seg[0] != 8 || !lay->height || lay->width > JPEG_MAX_DIM ||
	    lay->height > JPEG_MAX_DIM ||
	    (lay->ncomps != 1 && lay->ncomps != JPEG_MAX_COMPS))
		return -EPROTONOSUPPORT;

	for (i = 0; i < lay->ncomps; i++) {
		struct jpeg_comp *comp = &lay->comps[i];
		const u8 *p = seg + 6 + i * 3;

		comp->id = p[0];
		comp->h = p[1] >> 4;
		comp->v = p[1] & 0xf;
		comp->tq = p[2];
		if (!comp->h || comp->h > JPEG_MAX_SAMP || !comp->v ||
		    comp->v > JPEG_MAX_SAMP || comp->tq >= JPEG_MAX_TABLES)
			return -EINVAL;
		lay->hmax = max(lay->hmax, comp->h);
		lay->vmax = max(lay->vmax, comp->v);
	}

	/* with one component, each MCU is a single block */
	if (lay->ncomps == 1) {
		lay->comps[0].h = 1;
		lay->comps[0].v = 1;
		lay->hmax = 1;
		lay->vmax = 1;
	}
	for (i = 0, blocks = 0; i < lay->ncomps; i++) {
		struct jpeg_comp *comp = &lay->comps[i];

		if (lay->hmax % comp->h || lay->vmax % comp->v)
			return -EPROTONOSUPPORT;
		comp->hdup = lay->hmax / comp->h;
		comp->vdup = lay->vmax / comp->v;
		blocks += comp->h * comp->v;
	}
	if (blocks > JPEG_MCU_BLOCKS)
		return -EINVAL;
	lay->mcux = DIV_ROUND_UP(lay->width, lay->hmax * 8);
	lay->mcuy = DIV_ROUND_UP(lay->height, lay->vmax * 8);

	/* components called R, G and B hold those colours */
	if (lay->ncomps == JPEG_MAX_COMPS && lay->comps[0].id == 'R' &&
	    lay->comps[1].id == 'G' && lay->comps[2].id == 'B')
		lay->rgb = true;

	return 0;
}

/**
 * read_scan() - Read the start of the scan
 *
 * This says which Huffman tables each component uses. The scan must hold
 * every component, with all of the coefficients.
 *
 * @lay: Layout to update
 * @seg: Data of the segment
 * @len: Length of @seg in bytes
 * Return: 0 if OK, -EINVAL if it is not valid, -EPROTONOSUPPORT if there is
 *	more than one scan
 */
static int read_scan(struct jpeg_layout *lay, const u8 *seg, uint len)
{
	uint i, j;

	if (!lay->ncomps || len < 1 || len < 4 + seg[0] * 2)
		return -EINVAL;
	if (seg[0] != lay->ncomps)
		return -EPROTONOSUPPORT;
	for (i = 0; i < lay->ncomps; i++) {
		const u8 *p = seg + 1 + i * 2;
		struct jpeg_comp *comp = NULL;

		for (j = 0; j < lay->ncomps; j++) {
			if (lay->comps[j].id == p[0])
				comp = &lay->comps[j];
		}
		if (!comp || comp != &lay->comps[i])
			return -EINVAL;
		comp->td = p[1] >> 4;
		comp->ta = p[1] & 0xf;
		if (comp->td >= JPEG_MAX_TABLES ||
		    comp->ta >= JPEG_MAX_TABLES ||
		    !lay->dc[comp->td].present || !lay->ac[comp->ta].present ||
		    !lay->qt_present[comp->tq])
			return -EINVAL;
	}

	/* the spectral selection and approximation are fixed for baseline */
	seg += 1 + lay->ncomps * 2;
	if (seg[0] || seg[1] != 63 || seg[2])
		return -EINVAL;

	return 0;
}

/**
 * parse() - Read the segments before the image data
 *
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @lay: Returns the layout of the image
 * Return: 0 if OK, -EINVAL if the image is not valid, -EPROTONOSUPPORT if it
 *	is not one which can be drawn, e.g. a progressive image
 */
static int parse(const u8 *data, size_t size, struct jpeg_layout *lay)
{
	ulong pos = 2;
	int ret;

	memset(lay, '\0', sizeof(*lay));
	while (true) {
		const u8 *seg;
		uint marker, len;

		if (!fits(size, pos, 2) || data[pos] != 0xff)
			return -EINVAL;
		marker = data[pos + 1];

		/* any number of 0xff bytes can come before a marker */
		if (marker == 0xff) {
			pos++;
			continue;
		}
		if (marker == JPEG_SOI || marker == JPEG_EOI ||
		    (marker >= JPEG_RST0 && marker <= JPEG_RST7) ||
		    !fits(size, pos + 2, 2))
			return -EINVAL;
		len = get_unaligned_be16(data + pos + 2);
		if (len < 2 || !fits(size, pos + 2, len))
			return -EINVAL;
		seg = data + pos + 4;
		len -= 2;

		switch (marker) {
		case JPEG_SOF0:
		case JPEG_SOF1:
			ret = read_frame(lay, seg, len);
			break;
		case JPEG_DHT:
			ret = read_huff(lay, seg, len);
			break;
		case JPEG_DQT:
			ret = read_quant(lay, seg, len);
			break;
		case JPEG_DRI:
			ret = len < 2 ? -EINVAL : 0;
			if (!ret)
				lay->restart = get_unaligned_be16(seg);
			break;
		case JPEG_APP14:
			/* Adobe's transform flag is zero for an RGB image */
			if (len >= 12 && !memcmp(seg, "Adobe", 5))
				lay->rgb = !seg[11];
			ret = 0;
			break;
		case JPEG_SOS:
			ret = read_scan(lay, seg, len);
			if (ret)
				return ret;
			lay->scan = pos + 4 + len;
			return 0;
		default:
			/* other start-of-frame markers, e.g. progressive */
			if (marker > JPEG_SOF1 && marker <= 0xcf &&
			    marker != JPEG_DHT && marker != 0xc8 &&
			    marker != 0xcc)
				return -EPROTONOSUPPORT;
			ret = 0;
			break;
		}
		if (ret)
			return ret;
		pos += 2 + len + 2;
	}
}

static bool jpeg_detect(const void *data, size_t size)
{
	const u8 *p = data;

	return fits(size, 0, 3) && p[0] == 0xff && p[1] == JPEG_SOI &&
		p[2] == 0xff;
}

static int jpeg_probe(const void *data, size_t size, struct vidimg_info *info)
{
	struct jpeg_layout lay;
	int ret;

	ret = parse(data, size, &lay);
	if (ret)
		return log_msg_ret("jpp", ret);
	info->width = lay.width;
	info->height = lay.height;
	info->has_alpha = false;

	return 0;
}

/**
 * restart() - Move past a restart marker
 *
 * The data before the marker is padded to a whole byte. After the marker, the
 * DC coefficient of each component starts again from zero.
 *
 * @lay: Layout of the image
 * @bits: Entropy-coded data, which must be at a marker
 * Return: 0 if OK, -EINVAL if the marker is not a restart marker
 */
static int restart(struct jpeg_layout *lay, struct jpeg_bits *bits)
{
	uint i;

	if (overrun(bits) || !fits(bits->size, bits->pos, 2))
		return -EINVAL;
	while (bits->data[bits->pos + 1] == 0xff) {
		bits->pos++;
		if (!fits(bits->size, bits->pos, 2))
			return -EINVAL;
	}
	if (bits->data[bits->pos] != 0xff ||
	    bits->data[bits->pos + 1] < JPEG_RST0 ||
	    bits->data[bits->pos + 1] > JPEG_RST7)
		return -EINVAL;
	bits->pos += 2;
	bits->buf = 0;
	bits->count = 0;
	bits->marker = false;
	bits->extra = 0;
	for (i = 0; i < lay->ncomps; i++)
		lay->comps[i].pred = 0;

	return 0;
}

/**
 * decode_mcu() - Decode an MCU into the plane of each component
 *
 * @lay: Layout of the image
 * @bits: Entropy-coded data
 * Return: 0 if OK, -EINVAL if the data is not valid
 */
static int decode_mcu(struct jpeg_layout *lay, struct jpeg_bits *bits)
{
	int coef[JPEG_BLOCK];
	uint i, bx, by;
	int ret;

	for (i = 0; i < lay->ncomps; i++) {
		struct jpeg_comp *comp = &lay->comps[i];

		for (by = 0; by < comp->v; by++) {
			for (bx = 0; bx < comp->h; bx++) {
				ret = decode_block(lay, bits, comp, coef);
				if (ret)
					return ret;
				idct(coef, comp->plane +
				     by * 8 * comp->stride + bx * 8,
				     comp->stride);
			}
		}
	}

	return 0;
}

/**
 * ycc_pixel() - Convert a pixel from YCbCr to RGB
 *
 * @y: Luma, scaled by 2^JPEG_COL_BITS
 * @dr: What the chroma adds to red, scaled likewise and including rounding
 * @dg: What the chroma adds to green, likewise
 * @db: What the chroma adds to blue, likewise
 * Return: the pixel, as 0xAARRGGBB, opaque
 */
static inline u32 ycc_pixel(int y, int dr, int dg, int db)
{
	return 0xff000000 | clamp((y + dr) >> JPEG_COL_BITS, 0, 255) << 16 |
		clamp((y + dg) >> JPEG_COL_BITS, 0, 255) << 8 |
		clamp((y + db) >> JPEG_COL_BITS, 0, 255);
}

/**
 * ycc_line() - Convert a line of YCbCr samples to pixels
 *
 * Each chroma sample covers @step pixels, so what it adds to each colour is
 * worked out once for all of them
 *
 * @ys: Luma samples, one for each pixel
 * @cbs: Blue-difference samples
 * @crs: Red-difference samples
 * @step: Number of pixels covered by each chroma sample
 * @width: Number of pixels to convert
 * @argb: Returns @width pixels, as 0xAARRGGBB
 */
static void ycc_line(const u8 *ys, const u8 *cbs, const u8 *crs, uint step,
		     uint width, u32 *argb)
{
	const int half = 1 << (JPEG_COL_BITS - 1);
	uint x = 0;

	while (x < width) {
		int cb = *cbs++ - 128, cr = *crs++ - 128;
		int dr = half + 91881 * cr;
		int dg = half - 22553 * cb - 46802 * cr;
		int db = half + 116130 * cb;
		uint end = min(x + step, width);

		for (; x < end; x++)
			argb[x] = ycc_pixel(ys[x] << JPEG_COL_BITS, dr, dg, db);
	}
}

/**
 * decode_line() - Convert a line of the current MCU to pixels
 *
 * Components with fewer samples than others are scaled up by repeating each
 * sample. YCbCr is converted to RGB.
 *
 * Usually the luma is at full resolution and the two chroma components have
 * the same resolution as each other, which ycc_line() handles directly.
 * Otherwise the scaling is done for the whole line of the MCU first, so that
 * finding each sample does not need a division, which is slow on small cores.
 *
 * @lay: Layout of the image
 * @line: Line within the MCU
 * @width: Number of pixels to convert
 * @argb: Returns @width pixels, as 0xAARRGGBB, i.e. alpha in bits 31:24
 *	(always 0xff, opaque), then red, green and blue
 */
static void decode_line(const struct jpeg_layout *lay, uint line, uint width,
			u32 *argb)
{
	const struct jpeg_comp *comps = lay->comps;
	u8 wide[JPEG_MAX_COMPS][JPEG_MAX_SAMP * 8];
	const u8 *src[JPEG_MAX_COMPS];
	uint ncomps = lay->ncomps;
	bool rgb = lay->rgb;
	uint x, i;

	for (i = 0; i < ncomps; i++) {
		src[i] = comps[i].plane +
			line / comps[i].vdup * comps[i].stride;
	}
	if (ncomps == 1) {
		for (x = 0; x < width; x++)
			argb[x] = 0xff000000 | src[0][x] * 0x010101;
		return;
	}
	if (!rgb && comps[0].hdup == 1 && comps[1].hdup == comps[2].hdup) {
		ycc_line(src[0], src[1], src[2], comps[1].hdup, width, argb);
		return;
	}

	for (i = 0; i < ncomps; i++) {
		const u8 *in = src[i];
		u8 *out = wide[i];
		uint s, d;

		if (comps[i].hdup == 1)
			continue;
		for (s = 0; s < comps[i].stride; s++) {
			for (d = 0; d < comps[i].hdup; d++)
				*out++ = in[s];
		}
		src[i] = wide[i];
	}
	if (!rgb) {
		ycc_line(src[0], src[1], src[2], 1, width, argb);
		return;
	}
	for (x = 0; x < width; x++) {
		argb[x] = 0xff000000 | src[0][x] << 16 | src[1][x] << 8 |
			src[2][x];
	}
}

/**
 * put_mcu() - Draw the current MCU
 *
 * @ctx: Drawing state
 * @lay: Layout of the image
 * @mx: Column of the MCU
 * @my: Row of the MCU
 */
static void put_mcu(struct vidimg_ctx *ctx, const struct jpeg_layout *lay,
		    uint mx, uint my)
{
	uint left = mx * lay->hmax * 8, top = my * lay->vmax * 8;
	uint width = min(lay->hmax * 8, lay->width - left);
	uint height = min(lay->vmax * 8, lay->height - top);
	u32 argb[JPEG_MAX_SAMP * 8];
	uint line;

	for (line = 0; line < height; line++) {
		if (vidimg_row_wanted(ctx, top + line)) {
			decode_line(lay, line, width, argb);
			vidimg_put_pixels(ctx, left, top + line, width, argb);
		}
	}
}

/*
 * A JPEG image is a sequence of MCUs, running across the image and then down.
 * Each line of pixels passes through a whole row of MCUs, so drawing whole
 * lines with vidimg_put_row() would mean keeping a row of MCUs, which is 24
 * bytes for each pixel of width with 4:2:0 subsampling. Instead, each MCU is
 * drawn as soon as it is decoded, a line at a time with vidimg_put_pixels().
 * Only the samples of one MCU are needed, so they fit on the stack with the
 * layout, about 3.3KB on 64-bit ARM, and they stay in the cache.
 */
static int jpeg_decode(struct vidimg_ctx *ctx)
{
	struct jpeg_bits bits = {
		.data = ctx->data,
		.size = ctx->size,
	};
	u8 samples[JPEG_MCU_BLOCKS * JPEG_BLOCK];
	uint mx, my, i, count = 0;
	struct jpeg_layout lay;
	u8 *plane = samples;
	int ret;

	ret = parse(ctx->data, ctx->size, &lay);
	if (ret)
		return log_msg_ret("jdp", ret);

	/* the blocks of each component in the MCU, one after the other */
	for (i = 0; i < lay.ncomps; i++) {
		struct jpeg_comp *comp = &lay.comps[i];

		comp->stride = comp->h * 8;
		comp->plane = plane;
		plane += comp->stride * comp->v * 8;
	}

	bits.pos = lay.scan;
	for (my = 0; my < lay.mcuy && my * lay.vmax * 8 < ctx->row_end; my++) {
		schedule();
		for (mx = 0; mx < lay.mcux; mx++) {
			if (lay.restart && count == lay.restart) {
				ret = restart(&lay, &bits);
				if (ret)
					return log_msg_ret("jdr", ret);
				count = 0;
			}
			ret = decode_mcu(&lay, &bits);
			if (ret)
				return log_msg_ret("jdd", ret);
			put_mcu(ctx, &lay, mx, my);
			count++;
		}
	}
	if (my == lay.mcuy && overrun(&bits))
		return log_msg_ret("jdo", -EINVAL);

	return 0;
}

VIDIMG_DECODER(jpeg) = {
	.name		= "jpeg",
	.desc		= "Joint Photographic Experts Group",
	.fmt		= VIDIMG_FMT_JPEG,
	.detect		= jpeg_detect,
	.probe		= jpeg_probe,
	.decode		= jpeg_decode,
};
