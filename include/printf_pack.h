/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Compressed printf() format strings
 *
 * See lib/printf_pack.c for how this works
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __PRINTF_PACK_H
#define __PRINTF_PACK_H

/* These are shared with tools/packstr.c */

/* log2 of the number of bytes of format text covered by each index entry */
#define PRINTF_PACK_BLOCK_SHIFT	8
#define PRINTF_PACK_BLOCK_SIZE	(1 << PRINTF_PACK_BLOCK_SHIFT)

/*
 * Expected compressed size of a block. The index holds the difference from this,
 * so that 16 bits is enough even with a lot of text
 */
#define PRINTF_PACK_BLOCK_EXPECT	(PRINTF_PACK_BLOCK_SIZE / 2)

/*
 * Maximum size of a format string, including its terminator. The printf() macro
 * does not compress anything longer
 */
#define PRINTF_PACK_MAX_LEN	256

/* Maximum number of bytes waiting to be expanded */
#define PRINTF_PACK_STACK	16

#ifndef USE_HOSTCC

#include <stdarg.h>
#include <linux/compiler.h>
#include <linux/stringify.h>
#include <linux/types.h>

/*
 * Ask the linker to merge strings which are the same, to save space. There is no
 * way to tell GCC about this, so add the section flags to the name and comment
 * out the flags which GCC adds. The comment character depends on the machine that
 * the code is built for, which for sandbox is the host.
 */
#if defined(__clang__)
#define _PRINTF_PACK_FLAGS	""
#elif defined(__aarch64__)
#define _PRINTF_PACK_FLAGS	",\"aMS\",%progbits,1 //"
#elif defined(__arm__)
#define _PRINTF_PACK_FLAGS	",\"aMS\",%progbits,1 @"
#else
#define _PRINTF_PACK_FLAGS	",\"aMS\",%progbits,1 #"
#endif

/*
 * Each string must have its own section. For one thing, this allows the linker to
 * drop strings which are not used. Also, some architectures use section anchors,
 * where the compiler refers to each variable in a section as an offset from the
 * first. That offset is wrong once the linker has merged the strings. The line
 * number is not enough, since a macro can use several strings and LTO builds many
 * files together.
 */
#define _PRINTF_PACK_SECTION(_num)					\
	__section(".printf_fmt." KBUILD_MODFILE "." KBUILD_BASENAME "."	\
		  __stringify(_num) _PRINTF_PACK_FLAGS)

/*
 * Check for a string literal which is not too long. The first line rejects an
 * array variable. The second rejects a pointer, including an expression which
 * selects between two literals.
 */
#define _PRINTF_PACK_OK(_fmt)						\
	(__builtin_constant_p(_fmt) &&					\
	 __builtin_types_compatible_p(typeof(_fmt), char[sizeof(_fmt)]) && \
	 sizeof(_fmt) <= PRINTF_PACK_MAX_LEN)

/*
 * Put a format string in the .printf_fmt section, as a variable called _zfmt
 * followed by _num, which must be a number, not a macro. The string is empty if
 * it cannot be compressed.
 *
 * The variable name includes the number since one of the arguments may have a
 * printf() of its own. GCC ignores the section of a variable if it differs from
 * that of a variable with the same name in an outer block
 */
#define _PRINTF_PACK_DECLARE(_num, _fmt)				\
	static const char __maybe_unused __aligned(1)			\
		_PRINTF_PACK_SECTION(_num) _zfmt##_num[] =		\
		__builtin_choose_expr(_PRINTF_PACK_OK(_fmt), _fmt, "")

/**
 * zprintf() - Print formatted output, using a compressed format string
 *
 * This is only for use by the printf() macro. It has no format attribute since
 * the compiler checks the arguments using the call to printf() there, even when
 * that call is not used
 *
 * @fmt: Address of the format string in the .printf_fmt section. This is not in
 *	memory, so the address only gives the position of the string
 * Return: Number of characters printed, or -ve on error
 */
int zprintf(const char *fmt, ...);

/**
 * zvsnprintf() - Format a string into a buffer, using a compressed format string
 *
 * This is the same as vsnprintf() except for @fmt
 *
 * @buf: Buffer to put the result in
 * @size: Size of the buffer, including space for the terminator
 * @fmt: Address of the format string in the .printf_fmt section, as for
 *	zprintf()
 * @args: Arguments for the format string
 * Return: Number of characters written to @buf, excluding the terminator
 */
int zvsnprintf(char *buf, size_t size, const char *fmt, va_list args);

#define __PRINTF_PACK(_num, _fmt, _args...) ({				\
	_PRINTF_PACK_DECLARE(_num, _fmt);				\
	__builtin_choose_expr(_PRINTF_PACK_OK(_fmt),			\
			      zprintf(_zfmt##_num, ##_args),		\
			      (printf)(_fmt, ##_args));			\
})

#define _PRINTF_PACK(_num, _args...)	__PRINTF_PACK(_num, _args)

/*
 * Put the format string in the .printf_fmt section if possible. If not, call the
 * printf() function as normal. To skip this macro, use (printf)(...)
 *
 * The extra macro is needed since the format may itself be a macro which
 * includes some arguments, e.g. pr_fmt()
 */
#define printf(_args...)	_PRINTF_PACK(__COUNTER__, _args)

#endif /* USE_HOSTCC */

#endif /* __PRINTF_PACK_H */
