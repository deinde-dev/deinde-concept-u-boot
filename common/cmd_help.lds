/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Collect the long help in a section which is not loaded
 *
 * This adds to the linker script for the board. The section is not part of the
 * image, but a pointer to a help string must still give the offset of that
 * string, both before and after relocation. So use the address of the code:
 * this is always within the image, so is relocated like any other, and no
 * other string is there, so the address shows whether help is compressed.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

SECTIONS
{
	__cmd_help_dot = .;
	.cmd_help ADDR(.text) (INFO) : {
		__cmd_help_start = .;
		*(.cmd_help)
		__cmd_help_end = .;
	}
	. = __cmd_help_dot;
}
INSERT AFTER .bss;

ASSERT(__cmd_help_end <= ADDR(.rodata) ||
       __cmd_help_start >= ADDR(.rodata) + SIZEOF(.rodata),
       "long help overlaps the addresses of other strings");
