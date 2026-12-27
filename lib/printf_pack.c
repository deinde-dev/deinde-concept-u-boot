// SPDX-License-Identifier: GPL-2.0+
/*
 * Compressed printf() format strings
 *
 * The printf() and log() macros put each literal format string in the
 * .printf_fmt section, which is not part of the image. The build compresses that
 * section with tools/packstr and adds the result to the image. Here, the address
 * of a format string gives its position in the section, so is enough to find it
 * in the compressed data.
 *
 * Each byte of the compressed data is either a character or a code. The table
 * has an entry for each byte value: a code has the two bytes it expands to,
 * which may themselves be codes, while a character has zeroes. The second byte
 * of a code may be the terminator, but not the first, so check that one.
 *
 * The index gives the position in the compressed data of the start of each
 * block of text. This limits how much of the text before a string must be
 * expanded to find it.
 *
 * This does not use malloc() and has no state, so works before relocation.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <stdarg.h>
#include <stdio.h>	/* includes printf_pack.h */
#include <vsprintf.h>
#include <asm/sections.h>
#include <linux/types.h>

/* tools/packstr creates these */
extern const u8 __printf_fmt_table[256][2];
extern const s16 __printf_fmt_index[];
extern const u8 __printf_fmt_data[];

/**
 * expand_fmt() - Expand a format string into a buffer
 *
 * @fmt: Address of the string in the .printf_fmt section
 * @buf: Buffer to use, of size PRINTF_PACK_MAX_LEN. The build checks that no
 *	string is longer than this
 */
static void expand_fmt(const char *fmt, char *buf)
{
	ulong ofs = fmt - __printf_fmt_start;
	uint block = ofs >> PRINTF_PACK_BLOCK_SHIFT;
	const u8 *in = __printf_fmt_data + block * PRINTF_PACK_BLOCK_EXPECT +
		__printf_fmt_index[block];
	uint skip = ofs & (PRINTF_PACK_BLOCK_SIZE - 1);
	u8 stack[PRINTF_PACK_STACK];
	u8 *sp = stack;

	while (1) {
		uint ch = sp > stack ? *--sp : *in++;
		const u8 *pair = __printf_fmt_table[ch];

		if (*pair) {
			*sp++ = pair[1];
			*sp++ = pair[0];
		} else if (skip) {
			skip--;
		} else {
			*buf++ = ch;
			if (!ch)
				break;
		}
	}
}

int zprintf(const char *fmt, ...)
{
	char buf[PRINTF_PACK_MAX_LEN];
	va_list args;
	int ret;

	expand_fmt(fmt, buf);
	va_start(args, fmt);
	ret = vprintf(buf, args);
	va_end(args);

	return ret;
}

int zvsnprintf(char *buf, size_t size, const char *fmt, va_list args)
{
	char str[PRINTF_PACK_MAX_LEN];

	expand_fmt(fmt, str);

	return vsnprintf(buf, size, str, args);
}
