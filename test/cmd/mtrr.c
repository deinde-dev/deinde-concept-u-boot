// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the mtrr command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>
#include <asm/msr.h>
#include <asm/mtrr.h>

/* register used by the tests which change one: the first spare one */
#define SPARE_REG	1

/* Check the listing, which is what the command does with no sub-command */
static int cmd_test_mtrr_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("mtrr", 0));
	ut_assert_nextline("CPU 65537:");
	ut_assert_nextlinen("Reg Valid Write-type");
	ut_assert_nextline(
		"0   Y     Back         0000000000000000 000000fff8000000 0000000008000000");
	ut_assert_nextline(
		"1   N     Uncacheable  0000000000000000 0000000000000000 0000010000000000");
	ut_assertok(console_record_reset_enable());

	/* the list sub-command does the same thing */
	ut_assertok(run_command("mtrr list", 0));
	ut_assert_nextline("CPU 65537:");
	ut_assert_nextlinen("Reg Valid Write-type");
	ut_assertok(console_record_reset_enable());

	return 0;
}
CMD_TEST(cmd_test_mtrr_base, UTF_CONSOLE);

/* Check that -c picks the CPU to act on */
static int cmd_test_mtrr_cpu(struct unit_test_state *uts)
{
	ut_assertok(run_command("mtrr -c all list", 0));
	ut_assert_nextlinen("CPU ");
	ut_assert_nextlinen("Reg Valid Write-type");
	ut_assertok(console_record_reset_enable());

	/* the CPU number is in hex */
	ut_assertok(run_command("mtrr -c 0 list", 0));
	ut_assert_nextlinen("CPU ");
	ut_assert_nextlinen("Reg Valid Write-type");
	ut_assertok(console_record_reset_enable());

	return 0;
}
CMD_TEST(cmd_test_mtrr_cpu, UTF_CONSOLE);

/* Check that enable and disable move the valid bit of one register */
static int cmd_test_mtrr_valid(struct unit_test_state *uts)
{
	struct msr_t saved;

	saved = msr_read(MTRR_PHYS_MASK_MSR(0));

	ut_assertok(run_command("mtrr disable 0", 0));
	ut_assert_console_end();
	ut_assertok(run_command("mtrr list", 0));
	ut_assert_skip_to_line(
		"0   N     Back         0000000000000000 000000fff8000000 0000000008000000");
	ut_assertok(console_record_reset_enable());

	ut_assertok(run_command("mtrr enable 0", 0));
	ut_assert_console_end();
	ut_assertok(run_command("mtrr list", 0));
	ut_assert_skip_to_line(
		"0   Y     Back         0000000000000000 000000fff8000000 0000000008000000");
	ut_assertok(console_record_reset_enable());

	/* every later test in the same U-Boot sees this register */
	msr_write(MTRR_PHYS_MASK_MSR(0), saved);

	return 0;
}
CMD_TEST(cmd_test_mtrr_valid, UTF_CONSOLE);

/* Check that set writes the base, the mask and the type of a register */
static int cmd_test_mtrr_set(struct unit_test_state *uts)
{
	struct msr_t saved_base, saved_mask;

	if (mtrr_get_var_count() <= SPARE_REG)
		return -EAGAIN;
	saved_base = msr_read(MTRR_PHYS_BASE_MSR(SPARE_REG));
	saved_mask = msr_read(MTRR_PHYS_MASK_MSR(SPARE_REG));

	ut_assertok(run_commandf("mtrr set %d Uncacheable 10000000 1000000",
				 SPARE_REG));
	ut_assert_console_end();
	ut_assertok(run_command("mtrr list", 0));
	ut_assert_skip_to_line(
		"1   N     Uncacheable  0000000010000000 000000ffff000000 0000000001000000");
	ut_assertok(console_record_reset_enable());

	/* only the first letter of the type is compared */
	ut_assertok(run_commandf("mtrr set %d Combine 10000000 1000000",
				 SPARE_REG));
	ut_assert_console_end();
	ut_assertok(run_command("mtrr list", 0));
	ut_assert_skip_to_line(
		"1   N     Combine      0000000010000000 000000ffff000000 0000000001000000");
	ut_assertok(console_record_reset_enable());

	msr_write(MTRR_PHYS_BASE_MSR(SPARE_REG), saved_base);
	msr_write(MTRR_PHYS_MASK_MSR(SPARE_REG), saved_mask);

	return 0;
}
CMD_TEST(cmd_test_mtrr_set, UTF_CONSOLE);

static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline(
		"mtrr - Use x86 memory type range registers (32-bit only)");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_skip_to_line("   mtrr -c all list; mtrr -c 2e list");
	}
	ut_assert_console_end();

	return 0;
}

/* Check the error paths */
static int cmd_test_mtrr_error(struct unit_test_state *uts)
{
	/* a register the CPU does not have */
	ut_asserteq(1, run_command("mtrr enable ff", 0));
	ut_assert_nextline("Invalid register number");
	ut_assertok(check_usage(uts));

	/* a sub-command which is none of the four */
	ut_asserteq(1, run_command("mtrr bogus 0", 0));
	ut_assertok(check_usage(uts));

	/* a type name matching none of the five */
	ut_asserteq(1, run_commandf("mtrr set %d Zebra 10000000 1000000",
				    SPARE_REG));
	ut_assert_nextline("Invalid type name Zebra");
	ut_assertok(check_usage(uts));

	/* set with the size left off */
	ut_asserteq(1, run_commandf("mtrr set %d Uncacheable 10000000",
				    SPARE_REG));
	ut_assertok(check_usage(uts));

	/* -c with no CPU after it */
	ut_asserteq(1, run_command("mtrr -c", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_mtrr_error, UTF_CONSOLE);
