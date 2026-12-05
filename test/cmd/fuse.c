// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the fuse command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <errno.h>
#include <mapmem.h>
#include <asm/sandbox_fuse.h>
#include <linux/string.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the line the writebuff sub-command prints before it starts */
#define WRITEBUFF_LINE	"Programming fuses using a structured buffer in " \
			"memory starting at addr 0x%lx"

/* the last line of the usage message, with and without writebuff */
#define USAGE_LAST	"    using a structured buffer in memory starting " \
			"at 'addr'"
#define USAGE_LAST_NO_WB	"    several fuse words, starting at 'word'"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("fuse - Fuse sub-system");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");

		/* the sub-commands are listed one per entry in the longhelp */
		if (IS_ENABLED(CONFIG_CMD_FUSE_WRITEBUFF))
			ut_assert_skip_to_line(USAGE_LAST);
		else
			ut_assert_skip_to_line(USAGE_LAST_NO_WB);

		/* the help text ends in a newline, so a blank line follows */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/**
 * prog_word() - Program a fuse word, dropping the output
 *
 * @uts: Test state
 * @bank: Fuse bank to program
 * @word: Word within the bank
 * @val: Bits to program
 * Return: 0 if OK, other value on error
 */
static int prog_word(struct unit_test_state *uts, uint bank, uint word,
		     uint val)
{
	ut_assertok(run_commandf("fuse prog -y %u %u %x", bank, word, val));
	console_record_reset();

	return 0;
}

/* Test reading fuse words */
static int cmd_test_fuse_base(struct unit_test_state *uts)
{
	sandbox_fuse_reset();

	/* a fuse which has not been programmed reads as zero */
	ut_assertok(run_command("fuse read 0 1", 0));
	ut_assert_nextline("Reading bank 0:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x: %.8x", 1, 0);
	ut_assert_console_end();

	/* a count asks for several words, which are shown four to a line */
	ut_assertok(run_command("fuse read 0 0 5", 0));
	ut_assert_nextline("Reading bank 0:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x: %.8x %.8x %.8x %.8x", 0, 0, 0, 0, 0);
	ut_assert_nextline("Word 0x%.8x: %.8x", 4, 0);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fuse_base, UTF_CONSOLE);

/* Test programming fuse words */
static int cmd_test_fuse_prog(struct unit_test_state *uts)
{
	sandbox_fuse_reset();

	/* -y answers the confirmation prompt, so nothing is asked */
	ut_assertok(run_command("fuse prog -y 1 2 12 34", 0));
	ut_assert_nextline("Programming bank 1 word 0x%.8x to 0x%.8x...",
			   2, 0x12);
	ut_assert_nextline("Programming bank 1 word 0x%.8x to 0x%.8x...",
			   3, 0x34);
	ut_assert_console_end();

	/* both words are now set, the value being read as hex */
	ut_assertok(run_command("fuse read 1 2 2", 0));
	ut_assert_nextline("Reading bank 1:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x: %.8x %.8x", 2, 0x12, 0x34);
	ut_assert_console_end();

	/* programming adds bits and never clears one */
	ut_assertok(prog_word(uts, 1, 2, 1));
	ut_assertok(run_command("fuse read 1 2", 0));
	ut_assert_nextline("Reading bank 1:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x: %.8x", 2, 0x13);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fuse_prog, UTF_CONSOLE);

/* Test overriding a fuse word in the shadow cache */
static int cmd_test_fuse_override(struct unit_test_state *uts)
{
	sandbox_fuse_reset();
	ut_assertok(prog_word(uts, 2, 0, 0xf0));

	ut_assertok(run_command("fuse override 2 0 5", 0));
	ut_assert_nextline("Overriding bank 2 word 0x%.8x with 0x%.8x...",
			   0, 5);
	ut_assert_console_end();

	/* a read comes from the shadow cache, so it shows the override */
	ut_assertok(run_command("fuse read 2 0", 0));
	ut_assert_nextline("Reading bank 2:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x: %.8x", 0, 5);
	ut_assert_console_end();

	/* a sense goes to the fusebox, which the override left alone */
	ut_assertok(run_command("fuse sense 2 0", 0));
	ut_assert_nextline("Sensing bank 2:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x: %.8x", 0, 0xf0);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fuse_override, UTF_CONSOLE);

/* Test comparing a fuse word with a value */
static int cmd_test_fuse_cmp(struct unit_test_state *uts)
{
	sandbox_fuse_reset();
	ut_assertok(prog_word(uts, 3, 1, 7));

	ut_assertok(run_command("fuse cmp 3 1 7", 0));
	ut_assert_nextline("Comparing bank 3:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x:", 1);
	ut_assert_nextline("Value 0x%.8x:0x%.8x", 7, 7);
	ut_assert_nextline("passed");
	ut_assert_console_end();

	/* a word which differs makes the command fail */
	ut_asserteq(1, run_command("fuse cmp 3 1 8", 0));
	ut_assert_nextline("Comparing bank 3:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x:", 1);
	ut_assert_nextline("Value 0x%.8x:0x%.8x", 8, 7);
	ut_assert_nextline("failed");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fuse_cmp, UTF_CONSOLE);

/* Test reading fuse words into memory */
static int cmd_test_fuse_readm(struct unit_test_state *uts)
{
	u32 buf[2];
	ulong addr;

	sandbox_fuse_reset();
	ut_assertok(prog_word(uts, 0, 4, 0xaa));
	ut_assertok(prog_word(uts, 0, 5, 0xbb));

	memset(buf, '\0', sizeof(buf));
	addr = map_to_sysmem(buf);
	ut_assertok(run_commandf("fuse readm 0 4 %lx 2", addr));
	ut_assert_nextline("Reading bank 0 len %u to 0x%lx", 2, addr);
	ut_assert_console_end();

	/* the words are written to memory rather than shown */
	ut_asserteq(0xaa, buf[0]);
	ut_asserteq(0xbb, buf[1]);

	return 0;
}
CMD_TEST(cmd_test_fuse_readm, UTF_CONSOLE);

/* Test programming fuse words from a buffer in memory */
static int cmd_test_fuse_writebuff(struct unit_test_state *uts)
{
	struct sandbox_fuse_buff *buff;
	u32 data[8];
	ulong addr;

	if (!IS_ENABLED(CONFIG_CMD_FUSE_WRITEBUFF))
		return -EAGAIN;

	sandbox_fuse_reset();

	/* the layout is sandbox's own, since each SoC defines its own */
	buff = (struct sandbox_fuse_buff *)data;
	buff->magic = SANDBOX_FUSE_MAGIC;
	buff->count = 2;
	buff->word[0].bank = 1;
	buff->word[0].word = 0;
	buff->word[0].val = 0x11;
	buff->word[1].bank = 1;
	buff->word[1].word = 1;
	buff->word[1].val = 0x22;

	addr = map_to_sysmem(data);
	ut_assertok(run_commandf("fuse writebuff -y %lx", addr));
	ut_assert_nextline(WRITEBUFF_LINE, addr);
	ut_assert_console_end();

	ut_assertok(run_command("fuse read 1 0 2", 0));
	ut_assert_nextline("Reading bank 1:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x: %.8x %.8x", 0, 0x11, 0x22);
	ut_assert_console_end();

	/* a buffer which is not fuse data is refused */
	buff->magic = 0;
	ut_asserteq(1, run_commandf("fuse writebuff -y %lx", addr));
	ut_assert_nextline(WRITEBUFF_LINE, addr);
	ut_assert_nextline("ERROR");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fuse_writebuff, UTF_CONSOLE);

/* Test the command lines the command refuses */
static int cmd_test_fuse_err(struct unit_test_state *uts)
{
	sandbox_fuse_reset();

	/* the command needs a sub-command */
	ut_asserteq(1, run_command("fuse", 0));
	ut_assertok(check_usage(uts));

	/* an unknown sub-command shows the usage message too */
	ut_asserteq(1, run_command("fuse bad 0 1", 0));
	ut_assertok(check_usage(uts));

	/* every sub-command but writebuff needs a bank and a word */
	ut_asserteq(1, run_command("fuse read 0", 0));
	ut_assertok(check_usage(uts));

	/* read takes a count at most */
	ut_asserteq(1, run_command("fuse read 0 1 2 3", 0));
	ut_assertok(check_usage(uts));

	/* an option in the place of the sub-command is refused */
	ut_asserteq(1, run_command("fuse -y read 0 1", 0));
	ut_assertok(check_usage(uts));

	/* a bank which the fusebox does not have gives an error */
	ut_asserteq(1, run_commandf("fuse read %u 0", SANDBOX_FUSE_BANKS));
	ut_assert_nextline("Reading bank %u:", SANDBOX_FUSE_BANKS);
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x:ERROR", 0);
	ut_assert_console_end();

	/* so does a word outside the bank */
	ut_asserteq(1, run_commandf("fuse sense 0 %u", SANDBOX_FUSE_WORDS));
	ut_assert_nextline("Sensing bank 0:");
	ut_assert_nextline_empty();
	ut_assert_nextline("Word 0x%.8x:ERROR", SANDBOX_FUSE_WORDS);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fuse_err, UTF_CONSOLE);
