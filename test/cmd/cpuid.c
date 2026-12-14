// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for cpuid command
 *
 * Copyright 2024 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <test/cmd.h>
#include <test/ut.h>

static int cmd_test_cpuid_base(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("cpuid 1"));
	ut_assert_nextline("eax 00060fb1");
	ut_assert_nextline("ebx 00000800");
	ut_assert_nextline("ecx 80002001");
	ut_assert_nextline("edx 078bfbfd");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_cpuid_base, UTF_CONSOLE);

/*
 * Check that the operation is read as hex: operation 0 names the vendor and
 * 80000000 is the first extended operation, which decimal 80000000 (0x4c4b40,
 * above the highest operation the CPU knows) could not reach
 */
static int cmd_test_cpuid_hex(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("cpuid 0"));
	ut_assert_nextline("eax 0000000d");
	ut_assert_nextline("ebx 68747541");
	ut_assert_nextline("ecx 444d4163");
	ut_assert_nextline("edx 69746e65");
	ut_assertok(run_commandf("cpuid 80000000"));
	ut_assert_nextline("eax 8000000a");
	ut_assert_nextline("ebx 68747541");
	ut_assert_nextline("ecx 444d4163");
	ut_assert_nextline("edx 69746e65");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_cpuid_hex, UTF_CONSOLE);

static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("cpuid - Show CPU Identification information");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("cpuid <op>");
	}
	ut_assert_console_end();

	return 0;
}

/* Check that an option is refused, since the command has none */
static int cmd_test_cpuid_opt(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("cpuid -1", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_cpuid_opt, UTF_CONSOLE);

/* Check that a missing operation shows the usage message */
static int cmd_test_cpuid_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("cpuid", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_cpuid_usage, UTF_CONSOLE);
