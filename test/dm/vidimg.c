// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for drawing images on a video device
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <abuf.h>
#include <dm.h>
#include <gzip.h>
#include <malloc.h>
#include <os.h>
#include <splash.h>
#include <video.h>
#include <vidimg.h>
#include <asm/sdl.h>
#include <asm/unaligned.h>
#include <u-boot/crc.h>
#include <dm/device-internal.h>
#include <dm/test.h>
#include <dm/uclass-internal.h>
#include <test/test.h>
#include <test/ut.h>
#include <test/video.h>

/* Space for the images built by these tests */
#define BUF_SIZE	0x1000

/* Largest uncompressed size of the logo files used by these tests */
#define FILE_SIZE	0x20000

/**
 * get_video() - Set up the video device with a given depth
 *
 * The logo is not shown, so the display starts out blank
 *
 * @uts: Test state
 * @l2bpp: Depth to use
 * @devp: Returns the video device
 * Return: 0 if OK, -ve on error
 */
static int get_video(struct unit_test_state *uts, enum video_log2_bpp l2bpp,
		     struct udevice **devp)
{
	struct udevice *dev;

	ut_assertok(uclass_find_first_device(UCLASS_VIDEO, &dev));
	ut_assertnonnull(dev);
	if (device_active(dev))
		ut_assertok(device_remove(dev, DM_REMOVE_NORMAL));
	ut_assertok(sandbox_sdl_set_bpp(dev, l2bpp));
	*devp = dev;

	return 0;
}

/* Check that images of each depth can be drawn, since the tests need them */
static bool all_depths(void)
{
	return IS_ENABLED(CONFIG_BMP_16BPP) && IS_ENABLED(CONFIG_BMP_24BPP) &&
		IS_ENABLED(CONFIG_BMP_32BPP) &&
		IS_ENABLED(CONFIG_VIDEO_BMP_RLE8);
}

/**
 * probe_img() - Probe an image given its address and size *
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @infop: Returns information about the image
 * Return: result of vidimg_probe()
 */
static int probe_img(const void *data, size_t size, struct vidimg_info *infop)
{
	struct abuf img;

	abuf_init_const(&img, data, size);

	return vidimg_probe(&img, infop);
}

/**
 * draw_img() - Draw an image given its address and size *
 * @dev: Video device to draw on
 * @data: Image data
 * @size: Size of @data in bytes, or VIDIMG_SIZE_UNKNOWN
 * @x: X position
 * @y: Y position
 * @flags: Flags controlling drawing (enum vidimg_flags)
 * @key: Colour to treat as transparent with VIDIMG_F_KEY
 * Return: result of vidimg_draw()
 */
static int draw_img(struct udevice *dev, const void *data, size_t size, int x,
		    int y, uint flags, u32 key)
{
	struct abuf img;

	abuf_init_const(&img, data, size);

	return vidimg_draw(dev, &img, x, y, flags, key);
}

/* Read a pixel from the display */
static u32 get_pix(struct udevice *dev, int x, int y)
{
	struct video_priv *priv = dev_get_uclass_priv(dev);
	void *ptr = priv->fb + y * priv->line_length + x * VNBYTES(priv->bpix);

	return priv->bpix == VIDEO_BPP32 ? *(u32 *)ptr : *(u16 *)ptr;
}

/**
 * make_bmp() - Write a BMP image
 *
 * 16-bit images have five bits per colour and no masks; 32-bit images have
 * masks, including one for alpha
 *
 * @buf: Buffer to write to, at least BUF_SIZE bytes
 * @width: Width in pixels
 * @height: Height in pixels
 * @bpp: Bits per pixel: 16, 24 or 32
 * @top_down: true to store the top row first
 * @argb: Pixels, as 0xAARRGGBB, from the top row down
 * Return: size of the image in bytes
 */
static size_t make_bmp(u8 *buf, uint width, uint height, uint bpp,
		       bool top_down, const u32 *argb)
{
	uint stride = DIV_ROUND_UP(width * bpp, 32) * 4;
	uint hdr_size = bpp == 32 ? 56 : 40;
	uint offset = 14 + hdr_size;
	size_t size = offset + stride * height;
	uint x, y;

	memset(buf, '\0', size);
	buf[0] = 'B';
	buf[1] = 'M';
	put_unaligned_le32(size, buf + 2);
	put_unaligned_le32(offset, buf + 10);
	put_unaligned_le32(hdr_size, buf + 14);
	put_unaligned_le32(width, buf + 18);
	put_unaligned_le32(top_down ? -(int)height : height, buf + 22);
	put_unaligned_le16(1, buf + 26);
	put_unaligned_le16(bpp, buf + 28);
	if (bpp == 32) {
		put_unaligned_le32(3, buf + 30);	/* BI_BITFIELDS */
		put_unaligned_le32(0x00ff0000, buf + 54);
		put_unaligned_le32(0x0000ff00, buf + 58);
		put_unaligned_le32(0x000000ff, buf + 62);
		put_unaligned_le32(0xff000000, buf + 66);
	}

	for (y = 0; y < height; y++) {
		u8 *dst = buf + offset +
			(top_down ? y : height - 1 - y) * stride;

		for (x = 0; x < width; x++) {
			u32 col = argb[y * width + x];
			uint r = (col >> 16) & 0xff, g = (col >> 8) & 0xff;
			uint b = col & 0xff;

			switch (bpp) {
			case 16:
				put_unaligned_le16((r >> 3) << 10 |
						   (g >> 3) << 5 | b >> 3,
						   dst + x * 2);
				break;
			case 24:
				dst[x * 3] = b;
				dst[x * 3 + 1] = g;
				dst[x * 3 + 2] = r;
				break;
			case 32:
				put_unaligned_le32(col, dst + x * 4);
				break;
			}
		}
	}

	return size;
}

/* A 4x4 image where each pixel has its own colour */
static void fill_pattern(u32 *argb)
{
	uint x, y;

	for (y = 0; y < 4; y++) {
		for (x = 0; x < 4; x++)
			argb[y * 4 + x] = 0xff000000 | (x + 1) << 20 |
				(y + 1) << 4;
	}
}

/* Test reading information about images */
static int dm_test_vidimg_probe(struct unit_test_state *uts)
{
	struct vidimg_info info;
	u32 argb[16];
	ulong size;
	void *logo;
	u8 *buf;

	if (!all_depths())
		return -EAGAIN;

	logo = video_image_get(deinde, &size);
	ut_assertok(probe_img(logo, size, &info));
	ut_asserteq(VIDIMG_FMT_BMP, info.fmt);
	ut_asserteq(160, info.width);
	ut_asserteq(160, info.height);
	ut_assert(!info.has_alpha);

	/* the header can be trusted when the size is not known */
	ut_assertok(probe_img(logo, VIDIMG_SIZE_UNKNOWN, &info));
	ut_asserteq(160, info.width);

	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);
	fill_pattern(argb);
	size = make_bmp(buf, 3, 2, 24, false, argb);
	ut_assertok(probe_img(buf, size, &info));
	ut_asserteq(3, info.width);
	ut_asserteq(2, info.height);

	/* the pixel data must all be there, as well as the header */
	ut_asserteq(-EINVAL, probe_img(buf, size - 1, &info));
	ut_asserteq(-EINVAL, probe_img(buf, 20, &info));

	size = make_bmp(buf, 3, 2, 32, true, argb);
	ut_assertok(probe_img(buf, size, &info));
	ut_asserteq(2, info.height);
	ut_assert(info.has_alpha);

	/* four bits per pixel is not supported */
	put_unaligned_le16(4, buf + 28);
	ut_asserteq(-EPROTONOSUPPORT, probe_img(buf, size, &info));
	put_unaligned_le16(32, buf + 28);

	put_unaligned_le32(0, buf + 18);
	ut_asserteq(-EINVAL, probe_img(buf, size, &info));

	memcpy(buf, "not an image", 12);
	ut_asserteq(-ENOENT, probe_img(buf, size, &info));
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_probe, 0);

/**
 * check_file() - Draw an image from a file and check the display
 *
 * @uts: Test state
 * @dev: Video device, which is cleared first
 * @fname: File to read, which may be compressed with gzip
 * @expect: Expected size of the compressed frame buffer
 * Return: 0 if OK, -ve on error
 */
static int check_file(struct unit_test_state *uts, struct udevice *dev,
		      const char *fname, int expect)
{
	ulong len;
	void *buf;
	int size;
	u8 *img;

	ut_assertok(os_read_file(fname, &buf, &size));
	img = buf;
	if (img[0] == 0x1f && img[1] == 0x8b) {
		img = malloc(FILE_SIZE);
		ut_assertnonnull(img);
		len = size;
		ut_assertok(gunzip(img, FILE_SIZE, buf, &len));
		size = len;
	}

	ut_assertok(video_clear(dev));
	ut_assertok(draw_img(dev, img, size, 0, 0, 0, 0));
	ut_asserteq(expect, video_compress_fb(uts, dev, false));
	ut_assertok(video_check_copy_fb(uts, dev));

	if (img != buf)
		free(img);
	os_free(buf);

	return 0;
}

/* Test that the BMP files used by the video tests come out the same */
static int dm_test_vidimg_bmp_files(struct unit_test_state *uts)
{
	struct udevice *dev;

	if (!all_depths())
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP16, &dev));
	ut_assertok(check_file(uts, dev, "tools/logos/denx.bmp", 1368));
	ut_assertok(check_file(uts, dev, "tools/logos/denx-comp.bmp", 1368));
	ut_assertok(check_file(uts, dev, "tools/logos/u-boot_logo-16bpp.bmp.gz",
			       3700));
	ut_assertok(check_file(uts, dev, "tools/logos/u-boot_logo-24bpp.bmp.gz",
			       3656));

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(check_file(uts, dev, "tools/logos/denx.bmp", 2024));
	ut_assertok(check_file(uts, dev, "tools/logos/u-boot_logo-24bpp.bmp.gz",
			       6827));

	ut_assertok(get_video(uts, VIDEO_BPP8, &dev));
	ut_assertok(check_file(uts, dev, "tools/logos/denx.bmp", 1247));

	return 0;
}
DM_TEST(dm_test_vidimg_bmp_files, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test images compressed with gzip */
static int dm_test_vidimg_gzip(struct unit_test_state *uts)
{
	struct vidimg_info info;
	struct udevice *dev;
	void *buf;
	int size;

	if (!all_depths() || !IS_ENABLED(CONFIG_VIDEO_BMP_GZIP))
		return -EAGAIN;

	ut_assertok(os_read_file("tools/logos/u-boot_logo-24bpp.bmp.gz", &buf,
				 &size));
	ut_assertok(probe_img(buf, size, &info));
	ut_asserteq(VIDIMG_FMT_BMP, info.fmt);
	ut_asserteq(160, info.width);

	/* this comes out the same as the image which is not compressed */
	ut_assertok(get_video(uts, VIDEO_BPP16, &dev));
	ut_assertok(draw_img(dev, buf, size, 0, 0, 0, 0));
	ut_asserteq(3656, video_compress_fb(uts, dev, false));
	ut_assertok(draw_img(dev, buf, VIDIMG_SIZE_UNKNOWN, 0, 0, 0, 0));
	ut_asserteq(3656, video_compress_fb(uts, dev, false));

	/* compressed data which is cut short cannot be decompressed */
	ut_asserteq(-EINVAL, draw_img(dev, buf, size / 2, 0, 0, 0, 0));
	os_free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_gzip, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test drawing an image which is partly off each edge of the display */
static int dm_test_vidimg_clip(struct unit_test_state *uts)
{
	struct video_priv *priv;
	struct udevice *dev;
	int xmax, ymax;
	u32 argb[16];
	size_t size;
	u8 *buf;

	if (!all_depths())
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(video_fill(dev, 0));
	priv = dev_get_uclass_priv(dev);
	xmax = priv->xsize - 1;
	ymax = priv->ysize - 1;
	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);
	fill_pattern(argb);
	size = make_bmp(buf, 4, 4, 24, false, argb);

	/* off the top left, so the corner of the display has pixel (2, 1) */
	ut_assertok(draw_img(dev, buf, size, -2, -1, 0, 0));
	ut_asserteq(argb[1 * 4 + 2] & 0xffffff, get_pix(dev, 0, 0));
	ut_asserteq(argb[3 * 4 + 3] & 0xffffff, get_pix(dev, 1, 2));
	ut_asserteq(0, get_pix(dev, 2, 0));
	ut_asserteq(0, get_pix(dev, 0, 3));

	/* off the bottom right */
	ut_assertok(draw_img(dev, buf, size, xmax, ymax - 1, 0, 0));
	ut_asserteq(argb[0] & 0xffffff, get_pix(dev, xmax, ymax - 1));
	ut_asserteq(argb[4] & 0xffffff, get_pix(dev, xmax, ymax));
	ut_asserteq(0, get_pix(dev, xmax - 1, ymax));

	/* entirely off the display */
	ut_asserteq(-ERANGE, draw_img(dev, buf, size, -4, 0, 0, 0));
	ut_asserteq(-ERANGE, draw_img(dev, buf, size, 0, -4, 0, 0));
	ut_asserteq(-ERANGE, draw_img(dev, buf, size, xmax + 1, 0, 0, 0));
	ut_asserteq(-ERANGE, draw_img(dev, buf, size, 0, ymax + 1, 0, 0));
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_clip, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test drawing parts of rows, as a decoder which works in tiles does */
static int dm_test_vidimg_put_pixels(struct unit_test_state *uts)
{
	static const u32 argb[] = { 0xff112233, 0xff445566, 0xff778899 };
	struct vidimg_ctx ctx = {};
	struct udevice *dev;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(video_fill(dev, 0));

	/* a 10 x 4 image at (5, 2), with columns 2-7 and rows 1-2 visible */
	ctx.dev = dev;
	ctx.priv = dev_get_uclass_priv(dev);
	ctx.info.width = 10;
	ctx.info.height = 4;
	ctx.x = 5;
	ctx.y = 2;
	ctx.col_start = 2;
	ctx.col_end = 8;
	ctx.row_start = 1;
	ctx.row_end = 3;

	/* the first pixel is clipped on the left */
	vidimg_put_pixels(&ctx, 1, 1, 3, argb);
	ut_asserteq(0, get_pix(dev, 6, 3));
	ut_asserteq(0x445566, get_pix(dev, 7, 3));
	ut_asserteq(0x778899, get_pix(dev, 8, 3));

	/* the last pixel is clipped on the right */
	vidimg_put_pixels(&ctx, 6, 2, 3, argb);
	ut_asserteq(0x112233, get_pix(dev, 11, 4));
	ut_asserteq(0x445566, get_pix(dev, 12, 4));
	ut_asserteq(0, get_pix(dev, 13, 4));

	/* nothing is drawn in a hidden row, nor past the right edge */
	vidimg_put_pixels(&ctx, 3, 0, 3, argb);
	vidimg_put_pixels(&ctx, 8, 1, 2, argb);
	ut_asserteq(0, get_pix(dev, 8, 2));
	ut_asserteq(0, get_pix(dev, 13, 3));

	return 0;
}
DM_TEST(dm_test_vidimg_put_pixels, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test row order, row padding and 16-bit pixels without masks */
static int dm_test_vidimg_layout(struct unit_test_state *uts)
{
	/* these survive five bits per colour unchanged */
	static const u32 argb[] = {
		0xff844221, 0xff218442, 0xff422184,
		0xff000084, 0xff840000, 0xff008400,
	};
	struct udevice *dev;
	size_t size;
	u8 *buf;
	int bpp, i;

	if (!all_depths())
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);

	/* three pixels per row needs padding at 16 and 24 bits per pixel */
	for (bpp = 16; bpp <= 32; bpp += 8) {
		for (i = 0; i < 2; i++) {
			size = make_bmp(buf, 3, 2, bpp, i, argb);
			ut_assertok(video_fill(dev, 0));
			ut_assertok(draw_img(dev, buf, size, 0, 0, 0, 0));
			ut_asserteq(0x844221, get_pix(dev, 0, 0));
			ut_asserteq(0x422184, get_pix(dev, 2, 0));
			ut_asserteq(0x000084, get_pix(dev, 0, 1));
			ut_asserteq(0x008400, get_pix(dev, 2, 1));
		}
	}
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_layout, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test blending an image with an alpha channel */
static int dm_test_vidimg_alpha(struct unit_test_state *uts)
{
	/* half-transparent black and fully transparent red */
	static const u32 argb[] = { 0x80000000, 0x00ff0000 };
	struct video_priv *priv;
	struct udevice *dev;
	size_t size;
	u8 *buf;

	if (!all_depths())
		return -EAGAIN;

	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);
	size = make_bmp(buf, 2, 1, 32, false, argb);

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	priv = dev_get_uclass_priv(dev);
	ut_assertok(video_fill(dev, video_rgb_to_pixel(priv, 0xffffff)));
	ut_assertok(draw_img(dev, buf, size, 0, 0, 0, 0));
	ut_asserteq(0x7f7f7f, get_pix(dev, 0, 0));
	ut_asserteq(0xffffff, get_pix(dev, 1, 0));

	ut_assertok(get_video(uts, VIDEO_BPP16, &dev));
	priv = dev_get_uclass_priv(dev);
	ut_assertok(video_fill(dev, video_rgb_to_pixel(priv, 0xffffff)));
	ut_assertok(draw_img(dev, buf, size, 0, 0, 0, 0));
	ut_asserteq(0x7bef, get_pix(dev, 0, 0));
	ut_asserteq(0xffff, get_pix(dev, 1, 0));
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_alpha, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test treating a colour as transparent */
static int dm_test_vidimg_key(struct unit_test_state *uts)
{
	static const u32 argb[] = { 0xffff0000, 0xff0000ff };
	struct udevice *dev;
	size_t size;
	u8 *buf;
	int bpp;

	if (!all_depths())
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);

	/* red is the key, so only the blue pixel is drawn */
	for (bpp = 24; bpp <= 32; bpp += 8) {
		size = make_bmp(buf, 2, 1, bpp, false, argb);
		ut_assertok(video_fill(dev, 0));
		ut_assertok(draw_img(dev, buf, size, 0, 0, VIDIMG_F_KEY,
				     0xff0000));
		ut_asserteq(0, get_pix(dev, 0, 0));
		ut_asserteq(0x0000ff, get_pix(dev, 1, 0));
	}
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_key, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test drawing on a display with red at the lowest address */
static int dm_test_vidimg_rgba(struct unit_test_state *uts)
{
	static const u32 argb[] = { 0xffc06010 };
	struct video_priv *priv;
	struct udevice *dev;
	size_t size;
	u32 pix;
	u8 *buf;

	if (!all_depths())
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	priv = dev_get_uclass_priv(dev);
	priv->format = VIDEO_RGBA8888;
	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);
	size = make_bmp(buf, 1, 1, 24, false, argb);
	ut_assertok(draw_img(dev, buf, size, 0, 0, 0, 0));
	pix = cpu_to_le32(get_pix(dev, 0, 0));
	ut_asserteq_mem("\xc0\x60\x10\xff", &pix, 4);
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_rgba, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* An RLE8 image, 4x3, which uses each escape */
static const u8 rle8_bmp[] = {
	'B', 'M',			/* signature */
	0x4e, 0x00, 0x00, 0x00,		/* file size */
	0x00, 0x00, 0x00, 0x00,		/* reserved */
	0x3e, 0x00, 0x00, 0x00,		/* data offset (62) */
	0x28, 0x00, 0x00, 0x00,		/* info header size (40) */
	0x04, 0x00, 0x00, 0x00,		/* width (4) */
	0x03, 0x00, 0x00, 0x00,		/* height (3) */
	0x01, 0x00,			/* planes */
	0x08, 0x00,			/* bit count (8) */
	0x01, 0x00, 0x00, 0x00,		/* compression (BI_RLE8) */
	0x00, 0x00, 0x00, 0x00,		/* image size */
	0x00, 0x00, 0x00, 0x00,		/* x pixels per m */
	0x00, 0x00, 0x00, 0x00,		/* y pixels per m */
	0x02, 0x00, 0x00, 0x00,		/* colours used */
	0x00, 0x00, 0x00, 0x00,		/* colours important */
	0xff, 0x00, 0x00, 0x00,		/* palette entry 0: blue */
	0x00, 0x00, 0xff, 0x00,		/* palette entry 1: red */
	/* bottom row: two blue pixels, then the rest left alone */
	0x02, 0x00,			/* run of two of entry 0 */
	0x00, 0x00,			/* end of line */
	/* middle row: skip one pixel, then down a row */
	0x00, 0x02, 0x01, 0x01,		/* delta of one across, one down */
	/* top row, from x=1: red, blue, red, then one past the edge */
	0x00, 0x04,			/* unencoded run of four pixels */
	0x01, 0x00, 0x01, 0x01,		/* pixel data */
	0x00, 0x01,			/* end of bitmap */
};

/* Test drawing an RLE8 image */
static int dm_test_vidimg_rle8(struct unit_test_state *uts)
{
	struct video_priv *priv;
	struct udevice *dev;
	int line;
	u8 *fb;

	if (!all_depths())
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(video_fill(dev, 0));
	ut_assertok(draw_img(dev, rle8_bmp, sizeof(rle8_bmp), 0, 0, 0, 0));

	/* top row */
	ut_asserteq(0, get_pix(dev, 0, 0));
	ut_asserteq(0xff0000, get_pix(dev, 1, 0));
	ut_asserteq(0x0000ff, get_pix(dev, 2, 0));
	ut_asserteq(0xff0000, get_pix(dev, 3, 0));
	ut_asserteq(0, get_pix(dev, 4, 0));

	/* the middle row is skipped */
	ut_asserteq(0, get_pix(dev, 0, 1));
	ut_asserteq(0, get_pix(dev, 3, 1));

	/* bottom row */
	ut_asserteq(0x0000ff, get_pix(dev, 0, 2));
	ut_asserteq(0x0000ff, get_pix(dev, 1, 2));
	ut_asserteq(0, get_pix(dev, 2, 2));

	/* data which stops before the end of the bitmap is rejected */
	ut_asserteq(-EINVAL, draw_img(dev, rle8_bmp, sizeof(rle8_bmp) - 2,
				      0, 0, 0, 0));
	ut_asserteq(-EINVAL, draw_img(dev, rle8_bmp, sizeof(rle8_bmp) - 5,
				      0, 0, 0, 0));

	/* a display with a palette gets the palette entries */
	ut_assertok(get_video(uts, VIDEO_BPP8, &dev));
	priv = dev_get_uclass_priv(dev);
	fb = priv->fb;
	line = priv->line_length;
	memset(fb, 0x55, priv->fb_size);
	ut_assertok(draw_img(dev, rle8_bmp, sizeof(rle8_bmp), 0, 0, 0, 0));
	ut_asserteq(0x55, fb[0]);
	ut_asserteq(1, fb[1]);
	ut_asserteq(0, fb[2]);
	ut_asserteq(1, fb[3]);
	ut_asserteq(0x55, fb[4]);
	ut_asserteq(0x55, fb[line]);
	ut_asserteq(0, fb[line * 2]);
	ut_asserteq(0, fb[line * 2 + 1]);
	ut_asserteq(0x55, fb[line * 2 + 2]);

	return 0;
}
DM_TEST(dm_test_vidimg_rle8, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test which images can be drawn on a display with a palette */
static int dm_test_vidimg_palette(struct unit_test_state *uts)
{
	static const u32 argb[] = { 0xffc06010 };
	struct udevice *dev;
	size_t size;
	u8 *buf;

	if (!all_depths())
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP8, &dev));
	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);
	size = make_bmp(buf, 1, 1, 24, false, argb);
	ut_asserteq(-EPROTONOSUPPORT, draw_img(dev, buf, size, 0, 0, 0, 0));
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_palette, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test working out where to put an image */
static int dm_test_vidimg_align(struct unit_test_state *uts)
{
	struct vidimg_info info = { .width = 100, .height = 50 };
	struct video_priv *priv;
	struct udevice *dev;
	int x, y;

	ut_assertok(get_video(uts, VIDEO_BPP16, &dev));
	priv = dev_get_uclass_priv(dev);

	x = BMP_ALIGN_CENTER;
	y = BMP_ALIGN_CENTER;
	vidimg_align(dev, &info, &x, &y);
	ut_asserteq((priv->xsize - 100) / 2, x);
	ut_asserteq((priv->ysize - 50) / 2, y);

	/* -1 puts the image against the right or bottom edge */
	x = -1;
	y = -5;
	vidimg_align(dev, &info, &x, &y);
	ut_asserteq(priv->xsize - 100, x);
	ut_asserteq(priv->ysize - 54, y);

	/* other positions are left alone, but never go negative */
	x = 7;
	y = -priv->ysize;
	vidimg_align(dev, &info, &x, &y);
	ut_asserteq(7, x);
	ut_asserteq(0, y);

	/* drawing with VIDIMG_F_ALIGN puts the image in the same place */
	if (all_depths()) {
		static const u32 argb[] = { 0xffc06010 };
		size_t size;
		u8 *buf;

		buf = malloc(BUF_SIZE);
		ut_assertnonnull(buf);
		size = make_bmp(buf, 1, 1, 24, false, argb);
		ut_assertok(video_fill(dev, 0));
		ut_assertok(draw_img(dev, buf, size, -1, -1, VIDIMG_F_ALIGN,
				     0));
		ut_asserteq(video_rgb_to_pixel(priv, 0xc06010),
			    get_pix(dev, priv->xsize - 1, priv->ysize - 1));
		free(buf);
	}

	return 0;
}
DM_TEST(dm_test_vidimg_align, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* PNG colour types used by the tests */
#define PNG_GREY	0
#define PNG_RGB		2
#define PNG_PALETTE	3
#define PNG_GREY_ALPHA	4
#define PNG_RGBA	6

/**
 * put_chunk() - Write a PNG chunk, with its CRC
 *
 * @p: Place to write the chunk
 * @type: Chunk type, e.g. "IHDR"
 * @data: Chunk data
 * @len: Length of @data in bytes
 * Return: pointer to the byte after the chunk
 */
static u8 *put_chunk(u8 *p, const char *type, const void *data, uint len)
{
	put_unaligned_be32(len, p);
	memcpy(p + 4, type, 4);
	if (len)
		memcpy(p + 8, data, len);
	put_unaligned_be32(crc32(0, p + 4, len + 4), p + 8 + len);

	return p + 12 + len;
}

/**
 * struct png_img - Description of a PNG image to build
 *
 * @width: Width in pixels
 * @height: Height in pixels
 * @depth: Bits per sample
 * @colour: Colour type
 * @interlace: Interlace method
 * @rows: Pixel data, each row starting with its filter type
 * @rows_len: Length of @rows in bytes
 * @plte: Palette data, or NULL for none
 * @plte_len: Length of @plte in bytes
 * @trns: Transparency data, or NULL for none
 * @trns_len: Length of @trns in bytes
 */
struct png_img {
	uint width;
	uint height;
	uint depth;
	uint colour;
	uint interlace;
	const u8 *rows;
	uint rows_len;
	const u8 *plte;
	uint plte_len;
	const u8 *trns;
	uint trns_len;
};

/**
 * make_png() - Write a PNG image
 *
 * The pixel data is held in a single stored (uncompressed) deflate block
 *
 * @buf: Buffer to write to, at least BUF_SIZE bytes
 * @img: Image to write
 * Return: size of the image in bytes
 */
static size_t make_png(u8 *buf, const struct png_img *img)
{
	u8 ihdr[13], zdata[BUF_SIZE / 2];
	uint a = 1, b = 0, i, zlen;
	u8 *p = buf;

	memcpy(p, "\x89PNG\r\n\x1a\n", 8);
	p += 8;
	put_unaligned_be32(img->width, ihdr);
	put_unaligned_be32(img->height, ihdr + 4);
	ihdr[8] = img->depth;
	ihdr[9] = img->colour;
	ihdr[10] = 0;
	ihdr[11] = 0;
	ihdr[12] = img->interlace;
	p = put_chunk(p, "IHDR", ihdr, sizeof(ihdr));
	if (img->plte)
		p = put_chunk(p, "PLTE", img->plte, img->plte_len);
	if (img->trns)
		p = put_chunk(p, "tRNS", img->trns, img->trns_len);

	/* zlib header, then a final stored block, then the Adler-32 */
	zdata[0] = 0x78;
	zdata[1] = 0x01;
	zdata[2] = 1;
	put_unaligned_le16(img->rows_len, zdata + 3);
	put_unaligned_le16(~img->rows_len, zdata + 5);
	memcpy(zdata + 7, img->rows, img->rows_len);
	for (i = 0; i < img->rows_len; i++) {
		a = (a + img->rows[i]) % 65521;
		b = (b + a) % 65521;
	}
	zlen = 7 + img->rows_len;
	put_unaligned_be32(b << 16 | a, zdata + zlen);
	zlen += 4;
	p = put_chunk(p, "IDAT", zdata, zlen);
	p = put_chunk(p, "IEND", NULL, 0);

	return p - buf;
}

/* Test that PNG files come out the same as the BMP files they came from */
static int dm_test_vidimg_png_files(struct unit_test_state *uts)
{
	struct udevice *dev;

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;

	/* each file uses the five filter types in turn, on successive rows */
	ut_assertok(get_video(uts, VIDEO_BPP16, &dev));
	ut_assertok(check_file(uts, dev, "tools/logos/denx.png", 1368));
	ut_assertok(check_file(uts, dev, "tools/logos/u-boot_logo-24bpp.png",
			       3656));

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(check_file(uts, dev, "tools/logos/denx.png", 2024));
	ut_assertok(check_file(uts, dev, "tools/logos/u-boot_logo-24bpp.png",
			       6827));

	return 0;
}
DM_TEST(dm_test_vidimg_png_files, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test reading information about PNG images, and images which are not valid */
static int dm_test_vidimg_png_probe(struct unit_test_state *uts)
{
	static const u8 rows[] = { 0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };
	static const u8 plte[] = { 0, 0, 0, 0xff, 0xff, 0xff };
	static const u8 trns[] = { 0 };
	struct png_img img = {
		.width = 2, .height = 1, .depth = 8, .colour = PNG_RGB,
		.rows = rows, .rows_len = sizeof(rows),
	};
	struct vidimg_info info;
	struct udevice *dev;
	size_t size;
	u8 *buf;

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;

	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);
	size = make_png(buf, &img);
	ut_assertok(probe_img(buf, size, &info));
	ut_asserteq(VIDIMG_FMT_PNG, info.fmt);
	ut_asserteq(2, info.width);
	ut_asserteq(1, info.height);
	ut_assert(!info.has_alpha);
	ut_assertok(probe_img(buf, VIDIMG_SIZE_UNKNOWN, &info));

	/* the image must end with an IEND chunk */
	ut_asserteq(-EINVAL, probe_img(buf, size - 1, &info));

	/* RGB with a depth of four is not valid */
	img.depth = 4;
	size = make_png(buf, &img);
	ut_asserteq(-EINVAL, probe_img(buf, size, &info));

	/* interlaced images are not supported */
	img.depth = 8;
	img.interlace = 1;
	size = make_png(buf, &img);
	ut_asserteq(-EPROTONOSUPPORT, probe_img(buf, size, &info));

	/* a palette image needs a palette; with tRNS it has alpha */
	img.interlace = 0;
	img.colour = PNG_PALETTE;
	size = make_png(buf, &img);
	ut_asserteq(-EINVAL, probe_img(buf, size, &info));
	img.plte = plte;
	img.plte_len = sizeof(plte);
	img.trns = trns;
	img.trns_len = sizeof(trns);
	size = make_png(buf, &img);
	ut_assertok(probe_img(buf, size, &info));
	ut_assert(info.has_alpha);

	/* problems in the pixel data show up when drawing */
	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	img.plte = NULL;
	img.trns = NULL;
	img.colour = PNG_RGB;
	size = make_png(buf, &img);
	ut_assertok(draw_img(dev, buf, size, 0, 0, 0, 0));

	/* a filter type which is not valid */
	memcpy(buf + BUF_SIZE / 2, rows, sizeof(rows));
	buf[BUF_SIZE / 2] = 5;
	img.rows = buf + BUF_SIZE / 2;
	size = make_png(buf, &img);
	ut_asserteq(-EINVAL, draw_img(dev, buf, size, 0, 0, 0, 0));

	/* too little pixel data */
	img.rows = rows;
	img.rows_len = sizeof(rows) - 1;
	size = make_png(buf, &img);
	ut_asserteq(-EINVAL, draw_img(dev, buf, size, 0, 0, 0, 0));

	memcpy(buf, "not an image", 12);
	ut_asserteq(-ENOENT, probe_img(buf, size, &info));
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_png_probe, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/**
 * check_png() - Draw a PNG image of one row and check its pixels
 *
 * The image is drawn on a display at 32 bits per pixel, which is cleared
 * first, so a pixel which is not drawn has the background colour
 *
 * @uts: Test state
 * @img: Image to draw
 * @expect: Expected colour of each pixel as 0xRRGGBB, or ~0 if the pixel is
 *	transparent, so the background shows
 * Return: 0 if OK, -ve on error
 */
static int check_png(struct unit_test_state *uts, const struct png_img *img,
		     const u32 *expect)
{
	struct udevice *dev;
	size_t size;
	u32 bg;
	uint x;
	u8 *buf;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	buf = malloc(BUF_SIZE);
	ut_assertnonnull(buf);
	size = make_png(buf, img);
	ut_assertok(video_clear(dev));
	bg = get_pix(dev, 0, 0);
	ut_assertok(draw_img(dev, buf, size, 0, 0, 0, 0));
	for (x = 0; x < img->width; x++) {
		u32 want = expect[x] == ~0U ? bg : expect[x];

		ut_asserteq(want, get_pix(dev, x, 0) & 0xffffff);
	}
	free(buf);

	return 0;
}

/* Test drawing a grey PNG image with one bit per pixel, so eight in a byte */
static int dm_test_vidimg_png_grey(struct unit_test_state *uts)
{
	static const u8 rows[] = { 0, 0xa0 };
	static const u32 expect[] = { 0xffffff, 0, 0xffffff, 0 };
	struct png_img img = {
		.width = 4, .height = 1, .depth = 1, .colour = PNG_GREY,
		.rows = rows, .rows_len = sizeof(rows),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_grey, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test 16-bit grey, where a tRNS value makes one level transparent */
static int dm_test_vidimg_png_grey16(struct unit_test_state *uts)
{
	static const u8 rows[] = { 0, 0x12, 0x34, 0x80, 0x00 };
	static const u8 trns[] = { 0x80, 0x00 };
	static const u32 expect[] = { 0x121212, ~0 };
	struct png_img img = {
		.width = 2, .height = 1, .depth = 16, .colour = PNG_GREY,
		.rows = rows, .rows_len = sizeof(rows),
		.trns = trns, .trns_len = sizeof(trns),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_grey16, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test RGB, where a tRNS colour is transparent */
static int dm_test_vidimg_png_rgb(struct unit_test_state *uts)
{
	static const u8 rows[] = { 0, 0x11, 0x22, 0x33, 1, 2, 3 };
	static const u8 trns[] = { 0, 1, 0, 2, 0, 3 };
	static const u32 expect[] = { 0x112233, ~0 };
	struct png_img img = {
		.width = 2, .height = 1, .depth = 8, .colour = PNG_RGB,
		.rows = rows, .rows_len = sizeof(rows),
		.trns = trns, .trns_len = sizeof(trns),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_rgb, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test RGB with no tRNS chunk, which the decoder handles separately */
static int dm_test_vidimg_png_rgb_opaque(struct unit_test_state *uts)
{
	static const u8 rows[] = { 0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };
	static const u32 expect[] = { 0x112233, 0x445566 };
	struct png_img img = {
		.width = 2, .height = 1, .depth = 8, .colour = PNG_RGB,
		.rows = rows, .rows_len = sizeof(rows),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_rgb_opaque, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test a two-bit palette, where index 2 is transparent */
static int dm_test_vidimg_png_palette(struct unit_test_state *uts)
{
	static const u8 rows[] = { 0, 0x1b };
	static const u8 plte[] = {
		0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90,
		0xa0, 0xb0, 0xc0,
	};
	static const u8 trns[] = { 0xff, 0xff, 0 };
	static const u32 expect[] = { 0x102030, 0x405060, ~0, 0xa0b0c0 };
	struct png_img img = {
		.width = 4, .height = 1, .depth = 2, .colour = PNG_PALETTE,
		.rows = rows, .rows_len = sizeof(rows),
		.plte = plte, .plte_len = sizeof(plte),
		.trns = trns, .trns_len = sizeof(trns),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_palette, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test grey with an alpha channel */
static int dm_test_vidimg_png_grey_alpha(struct unit_test_state *uts)
{
	static const u8 rows[] = { 0, 0x44, 0xff, 0x55, 0 };
	static const u32 expect[] = { 0x444444, ~0 };
	struct png_img img = {
		.width = 2, .height = 1, .depth = 8, .colour = PNG_GREY_ALPHA,
		.rows = rows, .rows_len = sizeof(rows),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_grey_alpha, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test RGBA with 8 bits per sample, which the decoder handles separately */
static int dm_test_vidimg_png_rgba(struct unit_test_state *uts)
{
	static const u8 rows[] = {
		0, 0x12, 0x34, 0x56, 0xff, 0x78, 0x9a, 0xbc, 0,
	};
	static const u32 expect[] = { 0x123456, ~0 };
	struct png_img img = {
		.width = 2, .height = 1, .depth = 8, .colour = PNG_RGBA,
		.rows = rows, .rows_len = sizeof(rows),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_rgba, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test RGBA with 16 bits per sample */
static int dm_test_vidimg_png_rgba16(struct unit_test_state *uts)
{
	static const u8 rows[] = {
		0, 0x12, 0, 0x34, 0, 0x56, 0, 0xff, 0xff,
		0xff, 0, 0xff, 0, 0xff, 0, 0, 0,
	};
	static const u32 expect[] = { 0x123456, ~0 };
	struct png_img img = {
		.width = 2, .height = 1, .depth = 16, .colour = PNG_RGBA,
		.rows = rows, .rows_len = sizeof(rows),
	};

	if (!IS_ENABLED(CONFIG_VIDEO_PNG))
		return -EAGAIN;
	ut_assertok(check_png(uts, &img, expect));

	return 0;
}
DM_TEST(dm_test_vidimg_png_rgba16, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/*
 * A 16 x 16 JPEG image with red, green, blue and white quarters, written by
 * cjpeg with no subsampling of the colour
 */
static const u8 quad_jpeg[] = {
	0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01,
	0x01, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0xff, 0xdb, 0x00, 0x43,
	0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0xff, 0xdb, 0x00, 0x43, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0xff, 0xc0, 0x00, 0x11, 0x08, 0x00, 0x10, 0x00, 0x10, 0x03,
	0x01, 0x11, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11, 0x01, 0xff, 0xc4, 0x00,
	0x16, 0x00, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x09, 0x0b, 0xff, 0xc4, 0x00,
	0x14, 0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xc4, 0x00, 0x17, 0x01,
	0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x09, 0x0a, 0x0b, 0x08, 0xff, 0xc4, 0x00, 0x14,
	0x11, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xda, 0x00, 0x0c, 0x03, 0x01,
	0x00, 0x02, 0x11, 0x03, 0x11, 0x00, 0x3f, 0x00, 0x8b, 0xe1, 0x4e, 0x7f,
	0x82, 0x50, 0x0b, 0x74, 0x2b, 0xc0, 0xdd, 0x69, 0x83, 0x58, 0x37, 0x10,
	0x20, 0x3b, 0x54, 0x3f, 0xff, 0xd9,
};

/* The same image in grey */
static const u8 quad_grey_jpeg[] = {
	0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01,
	0x01, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0xff, 0xdb, 0x00, 0x43,
	0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
	0x01, 0x01, 0x01, 0x01, 0x01, 0xff, 0xc0, 0x00, 0x0b, 0x08, 0x00, 0x10,
	0x00, 0x10, 0x01, 0x01, 0x11, 0x00, 0xff, 0xc4, 0x00, 0x16, 0x00, 0x01,
	0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x0a, 0x09, 0x0b, 0xff, 0xc4, 0x00, 0x14, 0x10, 0x01,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0xff, 0xda, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00,
	0x3f, 0x00, 0x8b, 0xe4, 0xa0, 0x06, 0xed, 0xc4, 0x1f, 0xff, 0xd9,
};

/*
 * Test that a JPEG file comes out the same each time. The two inverse DCTs
 * round differently, so each gives its own result.
 */
static int dm_test_vidimg_jpeg_files(struct unit_test_state *uts)
{
	bool fast = IS_ENABLED(CONFIG_VIDEO_JPEG_FAST_IDCT);
	struct udevice *dev;

	if (!IS_ENABLED(CONFIG_VIDEO_JPEG))
		return -EAGAIN;

	/* the colour has half the resolution and there are restart markers */
	ut_assertok(get_video(uts, VIDEO_BPP16, &dev));
	ut_assertok(check_file(uts, dev, "tools/logos/u-boot_logo-24bpp.jpg",
			       fast ? 13823 : 13789));

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(check_file(uts, dev, "tools/logos/u-boot_logo-24bpp.jpg",
			       fast ? 32135 : 32075));

	return 0;
}
DM_TEST(dm_test_vidimg_jpeg_files, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Check that two colours, as 0xRRGGBB, differ by at most @tol in each part */
static bool colour_near(u32 col, u32 expect, uint tol)
{
	uint shift;

	for (shift = 0; shift < 24; shift += 8) {
		int diff = (int)(col >> shift & 0xff) -
			(int)(expect >> shift & 0xff);

		if (abs(diff) > tol)
			return false;
	}

	return true;
}

/**
 * check_quad() - Draw a 16 x 16 JPEG image and check the colour of each quarter
 *
 * JPEG is lossy, so each colour may be a little out
 *
 * @uts: Test state
 * @data: Image data
 * @size: Size of @data in bytes
 * @expect: Expected colour of the top-left, top-right, bottom-left and
 *	bottom-right quarters, as 0xRRGGBB
 * Return: 0 if OK, -ve on error
 */
static int check_quad(struct unit_test_state *uts, const u8 *data, uint size,
		      const u32 *expect)
{
	struct udevice *dev;
	uint i;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(video_clear(dev));
	ut_assertok(draw_img(dev, data, size, 0, 0, 0, 0));
	for (i = 0; i < 4; i++) {
		uint x = i & 1 ? 13 : 2, y = i & 2 ? 13 : 2;
		u32 col = get_pix(dev, x, y) & 0xffffff;

		if (!colour_near(col, expect[i], 2))
			ut_reportf("pixel %d,%d is %06x, expected %06x", x, y,
				   col, expect[i]);
	}

	return 0;
}

/* Test the colours in a JPEG image */
static int dm_test_vidimg_jpeg_colour(struct unit_test_state *uts)
{
	static const u32 expect[] = { 0xff0000, 0x00ff00, 0x0000ff, 0xffffff };

	if (!IS_ENABLED(CONFIG_VIDEO_JPEG))
		return -EAGAIN;
	ut_assertok(check_quad(uts, quad_jpeg, sizeof(quad_jpeg), expect));

	return 0;
}
DM_TEST(dm_test_vidimg_jpeg_colour, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test a grey JPEG image */
static int dm_test_vidimg_jpeg_grey(struct unit_test_state *uts)
{
	static const u32 expect[] = { 0x4c4c4c, 0x969696, 0x1d1d1d, 0xffffff };

	if (!IS_ENABLED(CONFIG_VIDEO_JPEG))
		return -EAGAIN;
	ut_assertok(check_quad(uts, quad_grey_jpeg, sizeof(quad_grey_jpeg),
			       expect));

	return 0;
}
DM_TEST(dm_test_vidimg_jpeg_grey, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test drawing a JPEG image which is partly off each edge of the display */
static int dm_test_vidimg_jpeg_clip(struct unit_test_state *uts)
{
	struct video_priv *priv;
	struct udevice *dev;
	int xmax, ymax;

	if (!IS_ENABLED(CONFIG_VIDEO_JPEG))
		return -EAGAIN;

	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_assertok(video_fill(dev, 0));
	priv = dev_get_uclass_priv(dev);
	xmax = priv->xsize - 1;
	ymax = priv->ysize - 1;

	/* off the top left, so the display shows the green and white parts */
	ut_assertok(draw_img(dev, quad_jpeg, sizeof(quad_jpeg), -10, -3, 0, 0));
	ut_assert(colour_near(get_pix(dev, 0, 0), 0x00ff00, 2));
	ut_assert(colour_near(get_pix(dev, 5, 12), 0xffffff, 2));
	ut_asserteq(0, get_pix(dev, 6, 0));
	ut_asserteq(0, get_pix(dev, 0, 13));

	/* off the bottom right, so only the red part shows */
	ut_assertok(draw_img(dev, quad_jpeg, sizeof(quad_jpeg), xmax - 1,
			     ymax - 1, 0, 0));
	ut_assert(colour_near(get_pix(dev, xmax - 1, ymax - 1), 0xff0000, 2));
	ut_assert(colour_near(get_pix(dev, xmax, ymax), 0xff0000, 2));
	ut_asserteq(0, get_pix(dev, xmax - 2, ymax));

	return 0;
}
DM_TEST(dm_test_vidimg_jpeg_clip, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/**
 * find_marker() - Find a segment in a JPEG image
 *
 * @data: Image data
 * @size: Size of @data in bytes
 * @marker: Marker of the segment to find, e.g. 0xc0 for the start of frame
 * Return: offset of the 0xff byte before the marker, or 0 if not found
 */
static uint find_marker(const u8 *data, uint size, uint marker)
{
	uint pos;

	pos = 2;
	while (pos + 4 <= size) {
		if (data[pos + 1] == marker)
			return pos;
		if (data[pos + 1] == 0xda)
			break;
		pos += 2 + get_unaligned_be16(data + pos + 2);
	}

	return 0;
}

/* Test reading information about JPEG images, and images which are not valid */
static int dm_test_vidimg_jpeg_probe(struct unit_test_state *uts)
{
	uint size = sizeof(quad_jpeg), sof, sos;
	struct vidimg_info info;
	struct udevice *dev;
	u8 *buf;

	if (!IS_ENABLED(CONFIG_VIDEO_JPEG))
		return -EAGAIN;

	buf = malloc(size);
	ut_assertnonnull(buf);
	memcpy(buf, quad_jpeg, size);
	ut_assertok(probe_img(buf, size, &info));
	ut_asserteq(VIDIMG_FMT_JPEG, info.fmt);
	ut_asserteq(16, info.width);
	ut_asserteq(16, info.height);
	ut_assert(!info.has_alpha);
	ut_assertok(probe_img(buf, VIDIMG_SIZE_UNKNOWN, &info));
	sof = find_marker(buf, size, 0xc0);
	sos = find_marker(buf, size, 0xda);
	ut_assert(sof);
	ut_assert(sos);

	/* progressive and arithmetic coding are not supported */
	buf[sof + 1] = 0xc2;
	ut_asserteq(-EPROTONOSUPPORT, probe_img(buf, size, &info));
	buf[sof + 1] = 0xc9;
	ut_asserteq(-EPROTONOSUPPORT, probe_img(buf, size, &info));
	buf[sof + 1] = 0xc0;

	/* nor are 12-bit samples */
	buf[sof + 4] = 12;
	ut_asserteq(-EPROTONOSUPPORT, probe_img(buf, size, &info));
	buf[sof + 4] = 8;

	/* an MCU may have ten blocks: 4 x 2 for Y, one each for Cb and Cr */
	buf[sof + 11] = 0x42;
	ut_assertok(probe_img(buf, size, &info));
	buf[sof + 11] = 0x44;
	ut_asserteq(-EINVAL, probe_img(buf, size, &info));
	buf[sof + 11] = 0x11;

	/* the scan must use Huffman tables which the image has */
	buf[sos + 6] = 0x33;
	ut_asserteq(-EINVAL, probe_img(buf, size, &info));
	memcpy(buf, quad_jpeg, size);

	/* the image must have the segments before the image data */
	ut_asserteq(-EINVAL, probe_img(buf, sos, &info));

	/* problems in the image data show up when drawing */
	ut_assertok(get_video(uts, VIDEO_BPP32, &dev));
	ut_asserteq(-EINVAL, draw_img(dev, buf, size - 40, 0, 0, 0, 0));

	memcpy(buf, "not an image", 12);
	ut_asserteq(-ENOENT, probe_img(buf, size, &info));
	free(buf);

	return 0;
}
DM_TEST(dm_test_vidimg_jpeg_probe, UTF_SCAN_PDATA | UTF_SCAN_FDT);
