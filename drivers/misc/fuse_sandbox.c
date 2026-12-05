// SPDX-License-Identifier: GPL-2.0+
/*
 * Emulated fusebox for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <fuse.h>
#include <mapmem.h>
#include <asm/sandbox_fuse.h>
#include <linux/errno.h>
#include <linux/string.h>

/* the fusebox itself, whose bits can only ever be set */
static u32 fusebox[SANDBOX_FUSE_BANKS][SANDBOX_FUSE_WORDS];

/* the volatile shadow cache, which an override changes */
static u32 shadow[SANDBOX_FUSE_BANKS][SANDBOX_FUSE_WORDS];

/**
 * check_word() - Check that a bank and word exist
 *
 * @bank: fuse bank
 * @word: word within the bank
 * Return: 0 if the word exists, -EINVAL if not
 */
static int check_word(u32 bank, u32 word)
{
	if (bank >= SANDBOX_FUSE_BANKS || word >= SANDBOX_FUSE_WORDS)
		return -EINVAL;

	return 0;
}

int fuse_read(u32 bank, u32 word, u32 *valp)
{
	int ret;

	ret = check_word(bank, word);
	if (ret)
		return ret;
	*valp = shadow[bank][word];

	return 0;
}

int fuse_sense(u32 bank, u32 word, u32 *valp)
{
	int ret;

	ret = check_word(bank, word);
	if (ret)
		return ret;
	*valp = fusebox[bank][word];

	return 0;
}

int fuse_prog(u32 bank, u32 word, u32 val)
{
	int ret;

	ret = check_word(bank, word);
	if (ret)
		return ret;

	/* a fuse which has been blown cannot be cleared again */
	fusebox[bank][word] |= val;
	shadow[bank][word] |= val;

	return 0;
}

int fuse_override(u32 bank, u32 word, u32 val)
{
	int ret;

	ret = check_word(bank, word);
	if (ret)
		return ret;

	/* the fusebox is untouched, so 'fuse sense' still sees the old value */
	shadow[bank][word] = val;

	return 0;
}

#ifdef CONFIG_CMD_FUSE_WRITEBUFF
int fuse_writebuff(ulong addr)
{
	const struct sandbox_fuse_buff *buff;
	int ret = 0;
	uint i;

	buff = map_sysmem(addr, sizeof(*buff));
	if (buff->magic != SANDBOX_FUSE_MAGIC) {
		unmap_sysmem(buff);
		return -EPROTO;
	}

	for (i = 0; i < buff->count; i++) {
		const struct sandbox_fuse_word *fw = &buff->word[i];

		ret = fuse_prog(fw->bank, fw->word, fw->val);
		if (ret)
			break;
	}
	unmap_sysmem(buff);

	return ret;
}
#endif /* CONFIG_CMD_FUSE_WRITEBUFF */

void sandbox_fuse_reset(void)
{
	memset(fusebox, '\0', sizeof(fusebox));
	memset(shadow, '\0', sizeof(shadow));
}
