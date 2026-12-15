// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the sbi command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <asm/sbi.h>
#include <linux/sbi.h>
#include <test/cmd.h>
#include <test/ut.h>

/* The line of the usage message which comes from the long help text */
static const char usage_line[] =
	"sbi - display SBI spec version, implementation, and available extensions";

/* Implementation IDs which the command knows, from the SBI specification */
#define IMPL_OPENSBI	1
#define IMPL_XVISOR	2
#define IMPL_KVM	3

/**
 * restore_impl() - Put back what the emulated implementation reports
 */
static void restore_impl(void)
{
	sandbox_sbi_set_impl(SANDBOX_SBI_SPEC_VERSION, SANDBOX_SBI_IMPL_ID,
			     SANDBOX_SBI_IMPL_VERSION);
}

/**
 * check_machine() - Check the Machine and Extensions sections
 *
 * Both are the same whatever the implementation reports about itself: sandbox
 * has no machine information registers and answers the base extension alone.
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_machine(struct unit_test_state *uts)
{
	ut_assert_nextline("Machine:");
	ut_assert_nextline("  Vendor ID 0");
	ut_assert_nextline("  Architecture ID 0");
	ut_assert_nextline("  Implementation ID 0");
	ut_assert_nextline("Extensions:");
	ut_assert_nextline("  SBI Base Functionality");
	ut_assert_console_end();

	return 0;
}

/* Test the ordinary operation of the sbi command */
static int cmd_test_sbi_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("sbi", 0));

	/* the specification version, 0x02000000 being SBI 2.0 */
	ut_assert_nextline("SBI 2.0");

	/*
	 * sandbox is none of the implementations the specification assigns an
	 * ID to, so the command reports the ID rather than a name
	 */
	ut_assert_nextline("Unknown implementation ID 0x%x",
			   SANDBOX_SBI_IMPL_ID);
	ut_assertok(check_machine(uts));

	return 0;
}
CMD_TEST(cmd_test_sbi_base, UTF_CONSOLE);

/* Test the minor part of the specification version */
static int cmd_test_sbi_version(struct unit_test_state *uts)
{
	sandbox_sbi_set_impl(sbi_mk_version(0, 2), SANDBOX_SBI_IMPL_ID,
			     SANDBOX_SBI_IMPL_VERSION);
	ut_assertok(run_command("sbi", 0));
	restore_impl();

	ut_assert_nextline("SBI 0.2");
	ut_assert_nextline("Unknown implementation ID 0x%x",
			   SANDBOX_SBI_IMPL_ID);
	ut_assertok(check_machine(uts));

	return 0;
}
CMD_TEST(cmd_test_sbi_version, UTF_CONSOLE);

/*
 * Test the three ways the command writes an implementation version. Each
 * implementation packs the version into its own fields, so the command has a
 * case for the ones it knows about and a plain hex value for the rest.
 */
static int cmd_test_sbi_impl(struct unit_test_state *uts)
{
	/* OpenSBI puts the major version in the top half word */
	sandbox_sbi_set_impl(SANDBOX_SBI_SPEC_VERSION, IMPL_OPENSBI,
			     0x00010007);
	ut_assertok(run_command("sbi", 0));
	restore_impl();

	ut_assert_nextline("SBI 2.0");
	ut_assert_nextline("OpenSBI 1.7");
	ut_assertok(check_machine(uts));

	/* KVM uses three fields */
	sandbox_sbi_set_impl(SANDBOX_SBI_SPEC_VERSION, IMPL_KVM, 0x00010203);
	ut_assertok(run_command("sbi", 0));
	restore_impl();

	ut_assert_nextline("SBI 2.0");
	ut_assert_nextline("KVM 1.2.3");
	ut_assertok(check_machine(uts));

	/* an implementation with a name but no known version format */
	sandbox_sbi_set_impl(SANDBOX_SBI_SPEC_VERSION, IMPL_XVISOR, 0x1234);
	ut_assertok(run_command("sbi", 0));
	restore_impl();

	ut_assert_nextline("SBI 2.0");
	ut_assert_nextline("Xvisor 0x1234");
	ut_assertok(check_machine(uts));

	return 0;
}
CMD_TEST(cmd_test_sbi_impl, UTF_CONSOLE);

/**
 * check_usage() - Check that the usage message is shown
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("sbi - display SBI information");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("%s", usage_line);
	ut_assert_console_end();

	return 0;
}

/* Test that the command takes neither an argument nor an option */
static int cmd_test_sbi_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("sbi extra", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("sbi -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_sbi_usage, UTF_CONSOLE);

/*
 * Test an implementation which answers no call about itself. The version call
 * returning zero is how an implementation older than SBI 0.2 behaves, since
 * the base extension arrived with that version.
 */
static int cmd_test_sbi_missing(struct unit_test_state *uts)
{
	int ret;

	sandbox_sbi_set_impl(0, SANDBOX_SBI_IMPL_ID, SANDBOX_SBI_IMPL_VERSION);
	ret = run_command("sbi", 0);
	restore_impl();

	ut_asserteq(1, ret);
	ut_assert_nextline("No SBI 0.2+");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sbi_missing, UTF_CONSOLE);
