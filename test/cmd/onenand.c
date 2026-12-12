// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the onenand command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <malloc.h>
#include <mapmem.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Geometry of the chip which drivers/mtd/onenand/onenand_sandbox.c emulates */
#define CHIP_SIZE	0x1000000
#define BLOCK_SIZE	0x20000

/* lines of a page dump, which shows sixteen main bytes or eight spare ones */
#define DUMP_LINES	(0x800 / 16)
#define DUMP_OOB_LINES	(0x40 / 8)

/* what one line of each of those looks like with the pattern below in place */
#define DUMP_LINE	"\t5a 5a 5a 5a 5a 5a 5a 5a  5a 5a 5a 5a 5a 5a 5a 5a"
#define DUMP_OOB_LINE	"\tff ff ff ff ff ff ff ff"

/* the value the tests fill a block with */
#define PATTERN		0x5a

/* the block most tests work on, which is erased before each is used */
#define TEST_OFS	0x20000

/* the block the test sub-command is given, since it refuses the first two */
#define SCRATCH_OFS	0x40000

/* the last block, which cmd_test_onenand_markbad() marks bad for good */
#define LAST_OFS	(CHIP_SIZE - BLOCK_SIZE)

/**
 * erase_block() - Erase one block and check what the command reports
 *
 * @uts: Test state
 * @ofs: Offset of the block to erase
 * Return: 0 if OK, 1 on failure
 */
static int erase_block(struct unit_test_state *uts, uint ofs)
{
	ut_assertok(run_commandf("onenand erase %x %x", ofs, BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND erase: offset 0x%x, size 0x%x", ofs,
			   BLOCK_SIZE);
	ut_assert_nextline("OK");
	ut_assert_console_end();

	return 0;
}

/**
 * read_block() - Read one block into memory and check what the command reports
 *
 * @uts: Test state
 * @addr: U-Boot address to read into
 * @ofs: Offset of the block to read
 * Return: 0 if OK, 1 on failure
 */
static int read_block(struct unit_test_state *uts, ulong addr, uint ofs)
{
	ut_assertok(run_commandf("onenand read %lx %x %x", addr, ofs,
				 BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND read: offset 0x%x, size 0x%x", ofs,
			   BLOCK_SIZE);
	ut_assert_nextline(" %d bytes read: OK", BLOCK_SIZE);
	ut_assert_console_end();

	return 0;
}

/**
 * write_block() - Write one block from memory and check what is reported
 *
 * @uts: Test state
 * @addr: U-Boot address to write from
 * @ofs: Offset of the block to write
 * Return: 0 if OK, 1 on failure
 */
static int write_block(struct unit_test_state *uts, ulong addr, uint ofs)
{
	ut_assertok(run_commandf("onenand write %lx %x %x", addr, ofs,
				 BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND write: offset 0x%x, size 0x%x", ofs,
			   BLOCK_SIZE);
	ut_assert_nextline(" %d bytes written: OK", BLOCK_SIZE);
	ut_assert_console_end();

	return 0;
}

/**
 * check_buf() - Check that a buffer holds one value throughout
 *
 * @uts: Test state
 * @buf: Buffer to check
 * @len: Number of bytes to check
 * @val: Value every byte should have
 * Return: 0 if OK, 1 on failure
 */
static int check_buf(struct unit_test_state *uts, const u8 *buf, uint len,
		     u8 val)
{
	uint i;

	for (i = 0; i < len; i++)
		ut_assertf(buf[i] == val, "byte %x is %02x, expected %02x", i,
			   buf[i], val);

	return 0;
}

/**
 * check_lines() - Check that a number of console lines are all the same
 *
 * @uts: Test state
 * @count: Number of lines to check
 * @line: Text each line should have
 * Return: 0 if OK, 1 on failure
 */
static int check_lines(struct unit_test_state *uts, uint count,
		       const char *line)
{
	uint i;

	for (i = 0; i < count; i++)
		ut_assert_nextline("%s", line);

	return 0;
}

/* Test that info names the chip the emulator provides */
static int cmd_test_onenand_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("onenand info", 0));
	ut_assert_nextline("onenand0");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_onenand_base, UTF_CONSOLE);

/* Test dumping a page, with and without the spare area */
static int cmd_test_onenand_dump(struct unit_test_state *uts)
{
	void *buf;
	ulong addr;

	buf = malloc(BLOCK_SIZE);
	ut_assertnonnull(buf);
	memset(buf, PATTERN, BLOCK_SIZE);
	addr = map_to_sysmem(buf);

	ut_assertok(erase_block(uts, TEST_OFS));
	ut_assertok(write_block(uts, addr, TEST_OFS));

	/* the main area comes sixteen bytes to a line, the spare area eight */
	ut_assertok(run_commandf("onenand dump %x", TEST_OFS));
	ut_assert_nextline("Page %08x dump:", TEST_OFS);
	ut_assertok(check_lines(uts, DUMP_LINES, DUMP_LINE));
	ut_assert_nextline("OOB:");
	ut_assertok(check_lines(uts, DUMP_OOB_LINES, DUMP_OOB_LINE));
	ut_assert_console_end();

	/* the .oob form leaves the main area out */
	ut_assertok(run_commandf("onenand dump.oob %x", TEST_OFS));
	ut_assert_nextline("Page %08x dump:", TEST_OFS);
	ut_assert_nextline("OOB:");
	ut_assertok(check_lines(uts, DUMP_OOB_LINES, DUMP_OOB_LINE));
	ut_assert_console_end();

	/* an offset within a page dumps the page holding it */
	ut_assertok(run_commandf("onenand dump.oob %x", TEST_OFS + 1));
	ut_assert_nextline("Page %08x dump:", TEST_OFS);
	ut_assert_nextline("OOB:");
	ut_assertok(check_lines(uts, DUMP_OOB_LINES, DUMP_OOB_LINE));
	ut_assert_console_end();

	free(buf);

	return 0;
}
CMD_TEST(cmd_test_onenand_dump, UTF_CONSOLE);

/* Test erasing a block, which leaves every bit set */
static int cmd_test_onenand_erase(struct unit_test_state *uts)
{
	void *wbuf, *rbuf;
	ulong src, dest;

	wbuf = malloc(BLOCK_SIZE);
	ut_assertnonnull(wbuf);
	rbuf = malloc(BLOCK_SIZE);
	ut_assertnonnull(rbuf);
	memset(wbuf, PATTERN, BLOCK_SIZE);
	memset(rbuf, 0, BLOCK_SIZE);
	src = map_to_sysmem(wbuf);
	dest = map_to_sysmem(rbuf);

	ut_assertok(erase_block(uts, TEST_OFS));
	ut_assertok(read_block(uts, dest, TEST_OFS));
	ut_assertok(check_buf(uts, rbuf, BLOCK_SIZE, 0xff));

	/* erasing a block which holds data puts it back to all ones */
	ut_assertok(write_block(uts, src, TEST_OFS));
	ut_assertok(erase_block(uts, TEST_OFS));
	ut_assertok(read_block(uts, dest, TEST_OFS));
	ut_assertok(check_buf(uts, rbuf, BLOCK_SIZE, 0xff));

	free(rbuf);
	free(wbuf);

	return 0;
}
CMD_TEST(cmd_test_onenand_erase, UTF_CONSOLE);

/* Test the error paths of the command */
static int cmd_test_onenand_err(struct unit_test_state *uts)
{
	/* the command needs a sub-command, and refuses one it does not know */
	ut_asserteq(1, run_command("onenand", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	ut_asserteq(1, run_command("onenand frob", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	/* it takes no options at all */
	ut_asserteq(1, run_command("onenand -x", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	/* a sub-command refuses an argument it has no use for */
	ut_asserteq(1, run_command("onenand info extra", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	/* read and write both want an address, an offset and a size */
	ut_asserteq(1, run_command("onenand read 1000000", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	ut_asserteq(1, run_command("onenand write 1000000", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	/* dump wants an offset */
	ut_asserteq(1, run_command("onenand dump", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	/* markbad wants at least one offset */
	ut_asserteq(1, run_command("onenand markbad", 0));
	ut_assert_nextline("onenand - OneNAND sub-system");
	console_record_reset();

	/* the offset and the size must be numbers */
	ut_asserteq(1, run_commandf("onenand read 1000000 zz %x", BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND read: 'zz' is not a number");
	ut_assert_console_end();

	ut_asserteq(1, run_command("onenand read 1000000 0 zz", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND read: 'zz' is not a number");
	ut_assert_console_end();

	/* the range must fit inside the chip */
	ut_asserteq(1, run_commandf("onenand read 1000000 %x %x",
				    CHIP_SIZE - BLOCK_SIZE, BLOCK_SIZE * 2));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND read: total chip size (0x%x) exceeded!",
			   CHIP_SIZE);
	ut_assert_console_end();

	/* a write must start on a page boundary */
	ut_asserteq(1, run_commandf("onenand write 1000000 %x %x", TEST_OFS + 1,
				    BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND write: offset 0x%x, size 0x%x",
			   TEST_OFS + 1, BLOCK_SIZE);
	ut_assert_nextline("Attempt to write non block-aligned data");
	ut_assert_nextline(" 0 bytes written: ERROR");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_onenand_err, UTF_CONSOLE);

/* Test marking a block bad, which bad then lists and read then skips */
static int cmd_test_onenand_markbad(struct unit_test_state *uts)
{
	/* marking a block which is already bad succeeds, so this can repeat */
	ut_assertok(run_commandf("onenand markbad %x", LAST_OFS));
	ut_assert_nextline("block 0x%08x successfully marked as bad", LAST_OFS);
	ut_assert_console_end();

	ut_assertok(run_command("onenand bad", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("Device 0 bad blocks:");
	ut_assert_nextline("  %08x", LAST_OFS);
	ut_assert_console_end();

	/*
	 * A read looks for the size it was asked for in the blocks which
	 * follow, so reading the last block finds nothing to read
	 */
	ut_assertok(run_commandf("onenand read 1000000 %x %x", LAST_OFS,
				 BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND read: offset 0x%x, size 0x%x", LAST_OFS,
			   BLOCK_SIZE);
	ut_assert_nextline("Bad blocks %d at 0x%x", LAST_OFS / BLOCK_SIZE,
			   LAST_OFS);
	ut_assert_nextline(" 0 bytes read: OK");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_onenand_markbad, UTF_CONSOLE);

/* Test reading the spare area, which an erased block leaves at all ones */
static int cmd_test_onenand_oob(struct unit_test_state *uts)
{
	void *buf;
	ulong addr;

	buf = malloc(BLOCK_SIZE);
	ut_assertnonnull(buf);
	memset(buf, 0, BLOCK_SIZE);
	addr = map_to_sysmem(buf);

	ut_assertok(erase_block(uts, TEST_OFS));

	/*
	 * The size is a count of spare-area bytes, so this reads the spare
	 * area of the pages which follow the given offset, not just those of
	 * the one block
	 */
	ut_assertok(run_commandf("onenand read.oob %lx %x %x", addr, TEST_OFS,
				 BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND read: offset 0x%x, size 0x%x", TEST_OFS,
			   BLOCK_SIZE);
	ut_assert_nextline(" %d bytes read: OK", BLOCK_SIZE);
	ut_assert_console_end();
	ut_assertok(check_buf(uts, buf, BLOCK_SIZE, 0xff));

	free(buf);

	return 0;
}
CMD_TEST(cmd_test_onenand_oob, UTF_CONSOLE);

/* Test that pressing Enter does not repeat a sub-command */
static int cmd_test_onenand_repeat(struct unit_test_state *uts)
{
	char *const args[] = { "onenand", "info", NULL };
	int repeatable = 1;	/* cmd_process() only clears this */

	/*
	 * The command itself is marked repeatable, so the dispatcher has to
	 * narrow that to the sub-command, none of which may be repeated
	 */
	ut_assertok(cmd_process(0, 2, args, &repeatable, NULL));
	ut_assert_nextline("onenand0");
	ut_asserteq(0, repeatable);
	ut_assert_console_end();

	/* a repeat is then refused before the sub-command runs */
	ut_assertok(cmd_process(CMD_FLAG_REPEAT, 2, args, &repeatable, NULL));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_onenand_repeat, UTF_CONSOLE);

/* Test the test sub-command, which erases, writes and reads back each block */
static int cmd_test_onenand_test(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("onenand test %x %x", SCRATCH_OFS,
				 BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND test: offset 0x%x, size 0x%x", SCRATCH_OFS,
			   BLOCK_SIZE);
	ut_assert_nextline("\rTesting block %d at 0x%x...Done",
			   SCRATCH_OFS / BLOCK_SIZE, SCRATCH_OFS);
	ut_assert_nextline("OK");
	ut_assert_console_end();

	/* the first two blocks are left alone, so this tests nothing */
	ut_assertok(run_commandf("onenand test 0 %x", BLOCK_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("OneNAND test: offset 0x0, size 0x%x", BLOCK_SIZE);
	ut_assert_nextline("...Done");
	ut_assert_nextline("OK");
	ut_assert_console_end();

	ut_assertok(erase_block(uts, SCRATCH_OFS));

	return 0;
}
CMD_TEST(cmd_test_onenand_test, UTF_CONSOLE);

/* Test writing a block, which can only clear bits */
static int cmd_test_onenand_write(struct unit_test_state *uts)
{
	void *wbuf, *rbuf;
	ulong src, dest;

	wbuf = malloc(BLOCK_SIZE);
	ut_assertnonnull(wbuf);
	rbuf = malloc(BLOCK_SIZE);
	ut_assertnonnull(rbuf);
	memset(wbuf, PATTERN, BLOCK_SIZE);
	memset(rbuf, 0, BLOCK_SIZE);
	src = map_to_sysmem(wbuf);
	dest = map_to_sysmem(rbuf);

	/* an erased block takes any value */
	ut_assertok(erase_block(uts, TEST_OFS));
	ut_assertok(write_block(uts, src, TEST_OFS));
	ut_assertok(read_block(uts, dest, TEST_OFS));
	ut_assertok(check_buf(uts, rbuf, BLOCK_SIZE, PATTERN));

	/* writing the same value again clears no further bits */
	ut_assertok(write_block(uts, src, TEST_OFS));
	ut_assertok(read_block(uts, dest, TEST_OFS));
	ut_assertok(check_buf(uts, rbuf, BLOCK_SIZE, PATTERN));

	/* a write with no erase first can only clear bits, never set them */
	memset(wbuf, ~PATTERN, BLOCK_SIZE);
	ut_assertok(write_block(uts, src, TEST_OFS));
	ut_assertok(read_block(uts, dest, TEST_OFS));
	ut_assertok(check_buf(uts, rbuf, BLOCK_SIZE, PATTERN & ~PATTERN));

	ut_assertok(erase_block(uts, TEST_OFS));

	free(rbuf);
	free(wbuf);

	return 0;
}
CMD_TEST(cmd_test_onenand_write, UTF_CONSOLE);
