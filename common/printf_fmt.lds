/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Collect the printf() format strings in a section which is not loaded
 *
 * This adds to the linker script for the board. The section is not part of the
 * image, but a pointer to a string must still give the offset of that string,
 * both before and after relocation. So use the address of the code: this is
 * always within the image, so is relocated like any other.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

SECTIONS
{
	__printf_fmt_dot = .;
	.printf_fmt ADDR(.text) (INFO) : {
		__printf_fmt_start = .;
		*(.printf_fmt.*)
	}
	. = __printf_fmt_dot;
}
INSERT AFTER .bss;
