// SPDX-License-Identifier: GPL-2.0+
/*
 * Command to show which image formats and options are available
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <vidimg.h>

/**
 * struct vidimg_opt - An option which affects how images are drawn
 *
 * @name: Name of the Kconfig option, without the CONFIG_ prefix
 * @enabled: true if the option is enabled
 * @desc: What the option does
 */
struct vidimg_opt {
	const char *name;
	bool enabled;
	const char *desc;
};

static const struct vidimg_opt vidimg_opts[] = {
	{ "VIDEO_BMP_GZIP", IS_ENABLED(CONFIG_VIDEO_BMP_GZIP),
		"Images compressed with gzip" },
	{ "VIDEO_BMP_RLE8", IS_ENABLED(CONFIG_VIDEO_BMP_RLE8),
		"BMP images with 8-bit run-length encoding" },
	{ "BMP_16BPP", IS_ENABLED(CONFIG_BMP_16BPP),
		"BMP images with 16 bits per pixel" },
	{ "BMP_24BPP", IS_ENABLED(CONFIG_BMP_24BPP),
		"BMP images with 24 bits per pixel" },
	{ "BMP_32BPP", IS_ENABLED(CONFIG_BMP_32BPP),
		"BMP images with 32 bits per pixel" },
	{ "VIDEO_BLEND", IS_ENABLED(CONFIG_VIDEO_BLEND),
		"Blending images which have an alpha channel" },
};

static int do_vidimg_info(struct cmd_tbl *cmdtp, int flag, int argc,
			  char *const argv[])
{
	struct vidimg_decoder *start, *dec;
	const struct vidimg_opt *opt;
	int count;

	start = ll_entry_start(struct vidimg_decoder, vidimg_decoder);
	count = ll_entry_count(struct vidimg_decoder, vidimg_decoder);

	printf("Formats:\n");
	for (dec = start; dec < start + count; dec++)
		printf("   %-5s %s\n", dec->name, dec->desc);

	printf("\nOptions:\n");
	for (opt = vidimg_opts; opt < vidimg_opts + ARRAY_SIZE(vidimg_opts);
	     opt++)
		printf("   %c  %-15s %s\n", opt->enabled ? 'y' : 'n', opt->name,
		       opt->desc);
	if (IS_ENABLED(CONFIG_VIDEO_BMP_GZIP))
		printf("\nLargest image after decompression: %#x bytes\n",
		       CONFIG_VIDEO_LOGO_MAX_SIZE);

	return 0;
}

U_BOOT_LONGHELP(vidimg,
	"info - show the image formats and options which are available");

U_BOOT_CMD_WITH_SUBCMDS(vidimg, "Image drawing", vidimg_help_text,
	U_BOOT_SUBCMD_MKENT(info, 1, 1, do_vidimg_info));
