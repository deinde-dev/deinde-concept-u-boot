// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the smc, smc64 and hvc commands
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <asm/smccc.h>
#include <linux/arm-smccc.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Function ID which the emulated monitor answers with its arguments */
#define ECHO_FID	((ulong)SANDBOX_SMCCC_FN_ECHO)

/* What the monitor returns for a function it does not implement */
#define NO_FN		((ulong)ARM_SMCCC_RET_NOT_SUPPORTED)

/* The fourteen result registers which the earlier form of the call lacks */
#define ZERO_14 " : 0x0 0x0 0x0 0x0 : 0x0 0x0 0x0 0x0 : 0x0 0x0 0x0 0x0 : 0x0 0x0"

/* What the echo function returns when given the arguments 1 to 0x11 */
static const char echo_all[] =
	"Res:  0x0 0x1 0x2 0x3 : 0x4 0x5 0x6 0x7 : 0x8 0x9 0xa 0xb : 0xc 0xd 0xe 0xf : 0x10 0x11";

/* The same with the last eight arguments left out */
static const char echo_nine[] =
	"Res:  0x0 0x1 0x2 0x3 : 0x4 0x5 0x6 0x7 : 0x8 0x9 0x0 0x0 : 0x0 0x0 0x0 0x0 : 0x0 0x0";

/* Test the ordinary operation of the smc command */
static int cmd_test_smc_base(struct unit_test_state *uts)
{
	/* the version of the calling convention, which 0x10002 is 1.2 */
	ut_assertok(run_commandf("smc %x", ARM_SMCCC_VERSION));
	ut_assert_nextline("Res:  0x%x 0x0 0x0 0x0", ARM_SMCCC_VERSION_1_2);
	ut_assert_console_end();

	/* the first argument of a features call names the function asked about */
	ut_assertok(run_commandf("smc %x %x", ARM_SMCCC_ARCH_FEATURES,
				 ARM_SMCCC_VERSION));
	ut_assert_nextline("Res:  0x0 0x0 0x0 0x0");
	ut_assert_console_end();

	ut_assertok(run_commandf("smc %x 12345", ARM_SMCCC_ARCH_FEATURES));
	ut_assert_nextline("Res:  0x%lx 0x0 0x0 0x0", NO_FN);
	ut_assert_console_end();

	/* a function nobody implements is refused in the same way */
	ut_assertok(run_commandf("smc 12345"));
	ut_assert_nextline("Res:  0x%lx 0x0 0x0 0x0", NO_FN);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_smc_base, UTF_CONSOLE);

/*
 * Test that each argument reaches the register the help text names. Only the
 * first three can be checked here, a call of this form returning four
 * registers; cmd_test_smc64_args covers the rest.
 */
static int cmd_test_smc_args(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("smc %lx 11 22 33 44 55 66 77", ECHO_FID));
	ut_assert_nextline("Res:  0x0 0x11 0x22 0x33");
	ut_assert_console_end();

	/* an argument which is left out defaults to zero */
	ut_assertok(run_commandf("smc %lx 11", ECHO_FID));
	ut_assert_nextline("Res:  0x0 0x11 0x0 0x0");
	ut_assert_console_end();

	/* the arguments are hex, with or without the prefix */
	ut_assertok(run_commandf("smc %lx 0x1f 1f", ECHO_FID));
	ut_assert_nextline("Res:  0x0 0x1f 0x1f 0x0");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_smc_args, UTF_CONSOLE);

/* Test the ordinary operation of the smc64 command */
static int cmd_test_smc64_base(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("smc64 %x", ARM_SMCCC_VERSION));
	ut_assert_nextline("Res:  0x%x 0x0 0x0 0x0" ZERO_14,
			   ARM_SMCCC_VERSION_1_2);
	ut_assert_console_end();

	ut_assertok(run_commandf("smc64 12345"));
	ut_assert_nextline("Res:  0x%lx 0x0 0x0 0x0" ZERO_14, NO_FN);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_smc64_base, UTF_CONSOLE);

/* Test that all seventeen arguments reach the registers the help text names */
static int cmd_test_smc64_args(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("smc64 %lx 1 2 3 4 5 6 7 8 9 a b c d e f 10 11",
				 ECHO_FID));
	ut_assert_nextline("%s", echo_all);
	ut_assert_console_end();

	/* the arguments which are left out default to zero */
	ut_assertok(run_commandf("smc64 %lx 1 2 3 4 5 6 7 8 9", ECHO_FID));
	ut_assert_nextline("%s", echo_nine);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_smc64_args, UTF_CONSOLE);

/*
 * Test the hvc command. Sandbox has no hypervisor below it, so every call is
 * refused; that the refusal differs from the monitor's answer shows that the
 * command picks its conduit by the name it is invoked under.
 */
static int cmd_test_hvc_base(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("hvc %x", ARM_SMCCC_VERSION));
	ut_assert_nextline("Res:  0x%lx 0x0 0x0 0x0", NO_FN);
	ut_assert_console_end();

	/* the echo function belongs to the monitor, so the hypervisor has none */
	ut_assertok(run_commandf("hvc %lx 11 22 33", ECHO_FID));
	ut_assert_nextline("Res:  0x%lx 0x0 0x0 0x0", NO_FN);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_hvc_base, UTF_CONSOLE);

/* Test the command lines each of the three commands refuses */
static int cmd_test_smc_usage(struct unit_test_state *uts)
{
	/* the function ID is required */
	ut_asserteq(1, run_command("smc", 0));
	ut_assert_nextline("smc - Issue a Secure Monitor Call");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("smc <fid> [arg1 ... arg6] [id]");
	ut_assert_nextline("  - fid Function ID");
	ut_assert_nextline("  - arg SMC arguments, passed to X1-X6 (default to zero)");
	ut_assert_nextline("  - id  Secure OS ID / Session ID, passed to W7 (defaults to zero)");
	ut_assert_nextline_empty();
	ut_assert_console_end();

	/* there is no register beyond the one the session ID goes in */
	ut_asserteq(1, run_commandf("smc %lx 1 2 3 4 5 6 7 8", ECHO_FID));
	ut_assert_nextline("smc - Issue a Secure Monitor Call");
	console_record_reset();

	ut_asserteq(1, run_command("smc64", 0));
	ut_assert_nextline("smc64 - Issue a Secure Monitor Call v1.2");
	console_record_reset();

	ut_asserteq(1, run_command("hvc", 0));
	ut_assert_nextline("hvc - Issue a Hypervisor Call");
	console_record_reset();

	/* none of the three has an option, so one is refused before it runs */
	ut_asserteq(1, run_commandf("smc -z %x", ARM_SMCCC_VERSION));
	ut_assert_nextline("smc - Issue a Secure Monitor Call");
	console_record_reset();

	ut_asserteq(1, run_commandf("smc64 -z %x", ARM_SMCCC_VERSION));
	ut_assert_nextline("smc64 - Issue a Secure Monitor Call v1.2");
	console_record_reset();

	ut_asserteq(1, run_commandf("hvc -z %x", ARM_SMCCC_VERSION));
	ut_assert_nextline("hvc - Issue a Hypervisor Call");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_smc_usage, UTF_CONSOLE);
