/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Emulated fusebox for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __SANDBOX_FUSE_H
#define __SANDBOX_FUSE_H

#include <linux/types.h>

/* number of fuse banks the emulation provides */
#define SANDBOX_FUSE_BANKS	4

/* number of fuse words in each bank */
#define SANDBOX_FUSE_WORDS	8

/* marks a buffer as holding fuse data, for fuse_writebuff() */
#define SANDBOX_FUSE_MAGIC	0x46555345	/* 'FUSE' */

/**
 * struct sandbox_fuse_word - a single fuse word to be programmed
 *
 * @bank: fuse bank to program
 * @word: word within the bank
 * @val: bits to program, which are added to those already programmed
 */
struct sandbox_fuse_word {
	u32 bank;
	u32 word;
	u32 val;
};

/**
 * struct sandbox_fuse_buff - the buffer which 'fuse writebuff' reads
 *
 * The real buffer layout is defined by each SoC's firmware. This is the one
 * sandbox uses, so that the command can be exercised.
 *
 * @magic: SANDBOX_FUSE_MAGIC, so that a buffer which is not one of these is
 *	refused rather than programmed
 * @count: number of words in @word
 * @word: the fuse words to program
 */
struct sandbox_fuse_buff {
	u32 magic;
	u32 count;
	struct sandbox_fuse_word word[];
};

/**
 * sandbox_fuse_reset() - Clear the fusebox and its shadow cache
 *
 * Programming a fuse cannot be undone, so a test which programs one must put
 * the emulation back as it was, or the next test sees the bits it set.
 */
void sandbox_fuse_reset(void);

#endif /* __SANDBOX_FUSE_H */
