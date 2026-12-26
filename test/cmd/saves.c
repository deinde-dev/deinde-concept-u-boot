// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the saves command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <errno.h>
#include <mapmem.h>
#include <s_record.h>
#include <asm/global_data.h>
#include <test/cmd.h>
#include <test/ut.h>
#include <linux/string.h>

DECLARE_GLOBAL_DATA_PTR;

/* address the test fills with the bytes it asks saves to send */
#define SAVES_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0x1000)

/* number of bytes to save: one full record of 16 and a short one of 4 */
#define SAVES_LEN	20

/* data bytes in a full record from saves */
#define SAVES_PER_REC	16

/* the records saves writes before the data and after it */
#define SAVES_HEAD	"S0030000FC"
#define SAVES_TAIL	"S70500000000FA"

/*
 * saves_can_run() - check that the test can use the address it saves from
 *
 * The address appears in the record text as eight hex digits, so one above
 * 4GB produces a record which is not an S-record at all. A board with no
 * default load address leaves CONFIG_SYS_LOAD_ADDR at 0, which may be below
 * the memory the board has, as on qemu-arm-sbsa.
 */
static bool saves_can_run(void)
{
	return gd->ram_base <= SAVES_ADDR &&
		SAVES_ADDR + SAVES_LEN <= 0x100000000ULL;
}

/**
 * check_record() - read one data record and check its address and contents
 *
 * @uts: Test state
 * @addr: Address the record must name
 * @data: Bytes the record must carry
 * @len: Number of bytes in @data
 * Return: 0 if OK, other value on error
 */
static int check_record(struct unit_test_state *uts, ulong addr,
			const u8 *data, int len)
{
	char line[2 * SAVES_PER_REC + 16];
	char bin[SAVES_PER_REC];
	ulong rec_addr;
	int count;

	ut_assert(console_record_readline(line, sizeof(line)) > 0);

	/* srec_decode() checks the checksum, so a bad record is refused here */
	ut_asserteq(SREC_DATA4, srec_decode(line, &count, &rec_addr, bin));
	ut_asserteq(len, count);
	ut_asserteq(addr, rec_addr);
	ut_asserteq_mem(data, bin, len);

	return 0;
}

/* Test 'saves' with a region which does not fill its last record */
static int cmd_test_saves_base(struct unit_test_state *uts)
{
	u8 data[SAVES_LEN];
	u8 *ptr;
	int i;

	if (!saves_can_run())
		return -EAGAIN;

	for (i = 0; i < SAVES_LEN; i++)
		data[i] = i * 7 + 1;
	ptr = map_sysmem(SAVES_ADDR, SAVES_LEN);
	memcpy(ptr, data, SAVES_LEN);

	/* the command waits for ENTER before it sends anything */
	console_in_puts("\r");
	ut_assertok(run_commandf("saves %lx %x", SAVES_ADDR, SAVES_LEN));
	ut_assert_nextline(
		"## Ready for S-Record upload, press ENTER to proceed ...");
	ut_assert_nextline(SAVES_HEAD);
	ut_assertok(check_record(uts, SAVES_ADDR, data, SAVES_PER_REC));
	ut_assertok(check_record(uts, SAVES_ADDR + SAVES_PER_REC,
				 data + SAVES_PER_REC,
				 SAVES_LEN - SAVES_PER_REC));
	ut_assert_nextline(SAVES_TAIL);
	ut_assert_nextline("## S-Record upload complete");
	ut_assert_console_end();

	unmap_sysmem(ptr);

	return 0;
}
CMD_TEST(cmd_test_saves_base, UTF_CONSOLE);

/* Test that without a size saves sends no data at all */
static int cmd_test_saves_empty(struct unit_test_state *uts)
{
	console_in_puts("\r");
	ut_assertok(run_commandf("saves %lx", SAVES_ADDR));
	ut_assert_nextline(
		"## Ready for S-Record upload, press ENTER to proceed ...");
	ut_assert_nextline(SAVES_HEAD);
	ut_assert_nextline(SAVES_TAIL);
	ut_assert_nextline("## S-Record upload complete");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_saves_empty, UTF_CONSOLE);

/* Test that an option is refused rather than taken as an offset */
static int cmd_test_saves_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("saves -x", 0));
	ut_assert_nextline("saves - save S-Record file over serial line");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	if (IS_ENABLED(CONFIG_SYS_LOADS_BAUD_CHANGE))
		ut_assert_nextline("saves [ off ] [size] [ baud ]");
	else
		ut_assert_nextline("saves [ off ] [size]");
	ut_assert_nextlinen("    - save S-Record file over serial line");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_saves_usage, UTF_CONSOLE);

/* Test that Ctrl-C stops the upload and is reported as a failure */
static int cmd_test_saves_abort(struct unit_test_state *uts)
{
	int prev;

	if (!saves_can_run())
		return -EAGAIN;

	/*
	 * sandbox turns Ctrl-C off unless the terminal is in raw mode, so it
	 * has to be enabled for the command to see the key
	 */
	prev = disable_ctrlc(0);
	console_in_puts("\r\x03");
	ut_asserteq(1, run_commandf("saves %lx %x", SAVES_ADDR, SAVES_LEN));
	disable_ctrlc(prev);

	ut_assert_nextline(
		"## Ready for S-Record upload, press ENTER to proceed ...");

	/* the first record goes out before the command looks for the key */
	ut_assert_nextline(SAVES_HEAD);
	ut_assert_nextline("## S-Record upload aborted");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_saves_abort, UTF_CONSOLE);
