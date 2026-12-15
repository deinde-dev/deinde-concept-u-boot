// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the ioapic command, as run on QEMU
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>

#define IOAPIC_HEADER	"I/O APIC at fec00000: ID 0, version 20, 24 entries"
#define IOAPIC_COLUMNS	"Pin  Vector  Dest  Delivery  Polarity  Trigger  Mask"

static int cmd_test_ioapic_base(struct unit_test_state *uts)
{
	/* U-Boot leaves every pin masked, so none is shown */
	ut_assertok(run_command("ioapic", 0));
	ut_assert_nextline(IOAPIC_HEADER);
	ut_assert_nextline(IOAPIC_COLUMNS);
	ut_assert_console_end();

	/* the same I/O APIC, given by address, showing masked pins too */
	ut_assertok(run_command("ioapic -a fec00000", 0));
	ut_assert_nextline(IOAPIC_HEADER);
	ut_assert_nextline(IOAPIC_COLUMNS);
	ut_assert_nextline("  0  00      00    fixed         high      edge     masked");
	ut_assert_skip_to_line(" 23  00      00    fixed         high      edge     masked");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ioapic_base, UTF_CONSOLE);

static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("ioapic - Show an I/O APIC's redirection table");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline(
			"ioapic [-a] [addr]  - show the I/O APIC at addr (default fec00000)");
		ut_assert_nextline("    -a  show masked entries too");
	}
	ut_assert_console_end();

	return 0;
}

/* Check that an unknown option is refused, rather than read as an address */
static int cmd_test_ioapic_opt(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("ioapic -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_ioapic_opt, UTF_CONSOLE);

/* Check that a third argument shows the usage message */
static int cmd_test_ioapic_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("ioapic -a fec00000 fec00000", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_ioapic_usage, UTF_CONSOLE);
