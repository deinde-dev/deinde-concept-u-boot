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
