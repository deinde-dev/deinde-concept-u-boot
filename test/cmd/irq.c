// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the interrupts and irqinfo commands
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <test/cmd.h>
#include <test/ut.h>

/**
 * check_irqinfo() - Run irqinfo and check what it shows
 *
 * Only sandbox's output is known here: each architecture reports something
 * different and 64-bit x86 reports nothing at all.
 *
 * @uts: Unit-test state
 * @on: true if interrupts are expected to be enabled
 * Return: 0 if OK, -ve on error
 */
static int check_irqinfo(struct unit_test_state *uts, bool on)
{
	ut_assertok(run_command("irqinfo", 0));
	if (IS_ENABLED(CONFIG_SANDBOX)) {
		ut_assert_nextline("Interrupts are %sabled", on ? "en" : "dis");
		ut_assert_nextline("Sandbox has no interrupt handlers");
		ut_assert_console_end();
	} else {
		console_record_reset();
	}

	return 0;
}

/* Test enabling and disabling interrupts, with irqinfo showing the setting */
static int cmd_test_irq_base(struct unit_test_state *uts)
{
	/*
	 * Only sandbox is toggled here, since it has no interrupts to deliver.
	 * On a real board one may arrive while they are enabled, with no
	 * handler installed to deal with it.
	 */
	if (IS_ENABLED(CONFIG_SANDBOX)) {
		/* start from a known setting, whatever an earlier test left */
		ut_assertok(run_command("interrupts off", 0));
		ut_assert_console_end();
		ut_assertok(check_irqinfo(uts, false));

		ut_assertok(run_command("interrupts on", 0));
		ut_assert_console_end();
		ut_assertok(check_irqinfo(uts, true));

		ut_assertok(run_command("interrupts off", 0));
		ut_assert_console_end();
	}
	ut_assertok(check_irqinfo(uts, false));

	return 0;
}
CMD_TEST(cmd_test_irq_base, UTF_CONSOLE);

/* Check the usage message which the interrupts command prints */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("interrupts - enable or disable interrupts");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("interrupts [on, off]");
	ut_assert_console_end();

	return 0;
}

/* Test the command line which each command refuses */
static int cmd_test_irq_usage(struct unit_test_state *uts)
{
	/* the command must be told what to do */
	ut_asserteq(CMD_RET_FAILURE, run_command("interrupts", 0));
	ut_assertok(check_usage(uts));

	/* only 'on' and 'off' are understood, not a word starting with one */
	ut_asserteq(CMD_RET_FAILURE, run_command("interrupts onwards", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(CMD_RET_FAILURE, run_command("interrupts nonsense", 0));
	ut_assertok(check_usage(uts));

	/* a single argument is all the command takes */
	ut_asserteq(CMD_RET_FAILURE, run_command("interrupts on off", 0));
	ut_assertok(check_usage(uts));

	/* irqinfo takes no arguments at all */
	ut_asserteq(CMD_RET_FAILURE, run_command("irqinfo extra", 0));
	ut_assert_nextline("irqinfo - print information about IRQs");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("irqinfo ");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_irq_usage, UTF_CONSOLE);
