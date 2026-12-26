// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Executes tests for temperature command
 *
 * Copyright (C) 2022 Sartura Ltd.
 */

#include <command.h>
#include <dm.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the thermal device comes from the devicetree, as DM_TEST assumed */
#define TEMPERATURE_TEST_FLAGS	(UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT)

/* the last line of the help text, which ends the usage message */
#define TEMPERATURE_USAGE_LAST \
	"get [thermal device name]\tprint temperature in degrees C"

/* Check the usage message, which every bad command line produces */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("temperature - thermal sensor temperature");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_skip_to_line(TEMPERATURE_USAGE_LAST);
	ut_assert_console_end();

	return 0;
}

static int cmd_test_temperature_base(struct unit_test_state *uts)
{
	struct udevice *dev;

	ut_assertok(uclass_get_device(UCLASS_THERMAL, 0, &dev));
	ut_assertnonnull(dev);

	/* Test that "temperature list" shows the thermal devices */
	ut_assertok(run_command("temperature list", 0));
	ut_assert_nextline("| Device                        | Driver                        | Parent");
	ut_assert_nextline("| thermal                       | thermal-sandbox               | root_driver");
	if (IS_ENABLED(CONFIG_SCMI_THERMAL)) {
		ut_assert_nextline("| scmi-test-high-bit            | scmi_thermal                  | protocol@15");
		ut_assert_nextline("| scmi-test-second              | scmi_thermal                  | protocol@15");
	}
	ut_assert_console_end();

	/* Test that "temperature get thermal" returns expected value */
	console_record_reset();
	ut_assertok(run_command("temperature get thermal", 0));
	ut_assert_nextline("thermal: 100000 mC");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_temperature_base, TEMPERATURE_TEST_FLAGS);

/* Test 'temperature' with a bad command line */
static int cmd_test_temperature_usage(struct unit_test_state *uts)
{
	/* a sub-command is needed */
	ut_asserteq(1, run_command("temperature", 0));
	ut_assertok(check_usage(uts));

	/* and it must be one the command knows */
	ut_asserteq(1, run_command("temperature bogus", 0));
	ut_assertok(check_usage(uts));

	/* list takes no argument */
	ut_asserteq(1, run_command("temperature list extra", 0));
	ut_assertok(check_usage(uts));

	/* get needs a device and reports a missing one */
	ut_asserteq(1, run_command("temperature get", 0));
	ut_assert_nextline("thermal device not selected");
	ut_assert_console_end();

	ut_asserteq(1, run_command("temperature get nosuch", 0));
	ut_assert_nextline("thermal device not found");
	ut_assert_console_end();

	/* no sub-command takes an option, refused only with CMD_ARG_CHECK */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("temperature get -x", 0));
		ut_assertok(check_usage(uts));
	}

	return 0;
}
CMD_TEST(cmd_test_temperature_usage, TEMPERATURE_TEST_FLAGS);
