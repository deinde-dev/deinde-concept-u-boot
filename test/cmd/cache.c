// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the icache and dcache commands
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <errno.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Test the state the icache command reports, and flushing the cache */
static int cmd_test_icache_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("icache", 0));
	ut_assert_nextlinen("Instruction Cache is ");
	ut_assert_console_end();

	/* flushing says nothing and leaves the state alone */
	ut_assertok(run_command("icache flush", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_icache_base, UTF_CONSOLE);

/* Test turning the instruction cache off and on again */
static int cmd_test_icache_onoff(struct unit_test_state *uts)
{
	/*
	 * The state a cache is left in outlives the test, and on a real board
	 * it is the processor's own rather than a flag, so only sandbox is
	 * asked to turn a cache off and on again
	 */
	if (!IS_ENABLED(CONFIG_SANDBOX))
		return -EAGAIN;

	ut_assertok(run_command("icache off", 0));
	ut_assert_console_end();

	ut_assertok(run_command("icache", 0));
	ut_assert_nextline("Instruction Cache is OFF");
	ut_assert_console_end();

	/* a flush does not bring the cache back */
	ut_assertok(run_command("icache flush", 0));
	ut_assertok(run_command("icache", 0));
	ut_assert_nextline("Instruction Cache is OFF");
	ut_assert_console_end();

	ut_assertok(run_command("icache on", 0));
	ut_assertok(run_command("icache", 0));
	ut_assert_nextline("Instruction Cache is ON");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_icache_onoff, UTF_CONSOLE);

/* Test what the icache command refuses */
static int cmd_test_icache_usage(struct unit_test_state *uts)
{
	/* a word which is none of the three it knows */
	ut_asserteq(1, run_command("icache fred", 0));
	ut_assert_nextline("icache - enable or disable instruction cache");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("icache [on, off, flush]");
	ut_assert_nextline("    - enable, disable, or flush instruction cache");
	ut_assert_console_end();

	/* the command takes one argument at most */
	ut_asserteq(1, run_command("icache on flush", 0));
	ut_assert_nextline("icache - enable or disable instruction cache");
	console_record_reset();

	/* the command has no options */
	ut_asserteq(1, run_command("icache -x", 0));
	ut_assert_nextline("icache - enable or disable instruction cache");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_icache_usage, UTF_CONSOLE);

/* Test the state the dcache command reports, and flushing the cache */
static int cmd_test_dcache_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("dcache", 0));
	ut_assert_nextlinen("Data (writethrough) Cache is ");
	ut_assert_console_end();

	/* flushing says nothing and leaves the state alone */
	ut_assertok(run_command("dcache flush", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_dcache_base, UTF_CONSOLE);

/* Test turning the data cache off and on again */
static int cmd_test_dcache_onoff(struct unit_test_state *uts)
{
	/* only sandbox is asked to switch a cache; see the icache test */
	if (!IS_ENABLED(CONFIG_SANDBOX))
		return -EAGAIN;

	ut_assertok(run_command("dcache off", 0));
	ut_assert_console_end();

	ut_assertok(run_command("dcache", 0));
	ut_assert_nextline("Data (writethrough) Cache is OFF");
	ut_assert_console_end();

	/* a flush does not bring the cache back */
	ut_assertok(run_command("dcache flush", 0));
	ut_assertok(run_command("dcache", 0));
	ut_assert_nextline("Data (writethrough) Cache is OFF");
	ut_assert_console_end();

	ut_assertok(run_command("dcache on", 0));
	ut_assertok(run_command("dcache", 0));
	ut_assert_nextline("Data (writethrough) Cache is ON");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_dcache_onoff, UTF_CONSOLE);

/* Test what the dcache command refuses */
static int cmd_test_dcache_usage(struct unit_test_state *uts)
{
	/* a word which is none of the three it knows */
	ut_asserteq(1, run_command("dcache fred", 0));
	ut_assert_nextline("dcache - enable or disable data cache");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("dcache [on, off, flush]");
	ut_assert_nextline(
		"    - enable, disable, or flush data (writethrough) cache");
	ut_assert_console_end();

	/* the command takes one argument at most */
	ut_asserteq(1, run_command("dcache on flush", 0));
	ut_assert_nextline("dcache - enable or disable data cache");
	console_record_reset();

	/* the command has no options */
	ut_asserteq(1, run_command("dcache -x", 0));
	ut_assert_nextline("dcache - enable or disable data cache");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_dcache_usage, UTF_CONSOLE);
