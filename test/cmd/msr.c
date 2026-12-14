// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for msr command
 *
 * Copyright 2024 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <test/cmd.h>
#include <test/ut.h>
#include <asm/msr.h>
#include <asm/mtrr.h>

static int cmd_test_msr_base(struct unit_test_state *uts)
{
	struct msr_t saved;

	ut_assertok(run_commandf("msr read 200"));
	ut_assert_nextlinen("0000");
	ut_assert_console_end();

	/* the write below changes the first variable MTRR, so keep its value */
	saved = msr_read(MTRR_PHYS_BASE_MSR(0));

	/* change the first variable msr and see it reflected in the mtrr cmd */
	ut_assertok(run_commandf("mtrr"));
	ut_assert_nextline("CPU 65537:");
	ut_assert_nextlinen("Reg");
	ut_assert_nextlinen("0   Y     Back");
	ut_assertok(console_record_reset_enable());

	/* change the type from 6 to 5 */
	ut_assertok(run_commandf("msr write 200 0 ffe00005"));
	ut_assert_console_end();

	/* Now it shows 'Protect' */
	ut_assertok(run_commandf("mtrr"));
	ut_assert_nextline("CPU 65537:");
	ut_assert_nextlinen("Reg");
	ut_assert_nextlinen("0   Y     Protect      00000000ffe00000");
	ut_assertok(console_record_reset_enable());

	/*
	 * put the register back, since every later test in the same U-Boot
	 * sees it, the mtrr tests among them
	 */
	msr_write(MTRR_PHYS_BASE_MSR(0), saved);

	return 0;
}
CMD_TEST(cmd_test_msr_base, UTF_CONSOLE);

static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("msr - Machine Status Registers");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline(
			"msr read <op>         - read a machine-status register (MSR) as <hi 32-bits> <lo 32-bits>");
		ut_assert_nextline("write <op> <hi> <lo>  - write an MSR");
	}
	ut_assert_console_end();

	return 0;
}

/* Check the error paths, each of which shows the usage message */
static int cmd_test_msr_usage(struct unit_test_state *uts)
{
	/* no sub-command at all */
	ut_asserteq(1, run_command("msr", 0));
	ut_assertok(check_usage(uts));

	/* a sub-command which does not exist */
	ut_asserteq(1, run_command("msr bogus", 0));
	ut_assertok(check_usage(uts));

	/* read with no register */
	ut_asserteq(1, run_command("msr read", 0));
	ut_assertok(check_usage(uts));

	/* write with only two of its three arguments */
	ut_asserteq(1, run_command("msr write 1b0 0", 0));
	ut_assertok(check_usage(uts));

	/* an option, which neither sub-command has */
	ut_asserteq(1, run_command("msr read -1", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_msr_usage, UTF_CONSOLE);
