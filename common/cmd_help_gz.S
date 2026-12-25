/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Compressed long help for all commands
 *
 * The Makefile creates cmd_help.gz when linking U-Boot
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

	.section .rodata.cmd_help_gz, "a"
	.globl	__cmd_help_gz_start, __cmd_help_gz_end
__cmd_help_gz_start:
	.incbin	"common/cmd_help.gz"
__cmd_help_gz_end:
