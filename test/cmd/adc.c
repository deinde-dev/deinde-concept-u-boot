// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the adc command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <env.h>
#include <errno.h>
#include <sandbox-adc.h>
#include <power/sandbox_pmic.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the only ADC device of the sandbox devicetree */
#define DEV		SANDBOX_ADC_DEVNAME

/* a device name which nothing provides */
#define NODEV		"nodev"

/* the first channel the sandbox device does not have */
#define BAD_CHAN	"4"

/* the variable the single sub-command is asked to write */
#define VARNAME		"adc_chan3"

/* the two usage lines which are too long to write out where they are used */
#define HELP_SINGLE	"adc single <name> <channel> [varname] - Get Single " \
			"data of ADC device channel"
#define HELP_SCAN	"adc scan <name> [channel mask] - Scan all [or " \
			"masked] ADC channels"

/* the messages which are too long to write out where they are used */
#define ERR_SINGLE	"Error getting single shot for device %s channel %s " \
			"(ret=%d)"
#define ERR_SCAN	"Can't get the ADC %s: %d"

/* do_adc_scan(), padded as the log system pads a function name */
#define SCAN_FUNC	"         do_adc_scan"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("adc - ADC sub-system");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("adc list - list ADC devices");
		ut_assert_nextline("adc info <name> - Get ADC device info");
		ut_assert_nextline(HELP_SINGLE);
		ut_assert_nextline(HELP_SCAN);

		/* the help text ends with a newline of its own */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test the list of devices and the information shown for one of them */
static int cmd_test_adc_base(struct unit_test_state *uts)
{
	/* the listing probes each device and shows the result */
	ut_assertok(run_command("adc list", 0));
	ut_assert_nextline("- %s status: 0", DEV);
	ut_assert_console_end();

	/*
	 * The sandbox device has four 16-bit channels and takes its reference
	 * voltage from buck2, which starts at 3V
	 */
	ut_assertok(run_commandf("adc info %s", DEV));
	ut_assert_nextline("ADC Device '%s' :", DEV);
	ut_assert_nextline("channel mask: %x",
			   (1 << SANDBOX_ADC_CHANNELS) - 1);
	ut_assert_nextline("data mask: %x", SANDBOX_ADC_DATA_MASK);
	ut_assert_nextline("vdd: %duV", SANDBOX_BUCK2_INITIAL_EXPECTED_UV);
	ut_assert_nextline("vss: %duV", SANDBOX_ADC_VSS_VALUE);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_adc_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/*
 * Test converting a single channel, with and without a variable to write.
 * The sandbox device reports 0x1000 times the channel number, which the
 * command also shows as a voltage of data * vdd / data mask.
 */
static int cmd_test_adc_single(struct unit_test_state *uts)
{
	ut_assertok(run_commandf("adc single %s 0", DEV));
	ut_assert_nextline("0, 0 uV");
	ut_assert_console_end();

	ut_assertok(run_commandf("adc single %s 3", DEV));
	ut_assert_nextline("12288, 562508 uV");
	ut_assert_console_end();

	/* with a variable named, the voltage is written to it as well */
	ut_assertok(run_commandf("adc single %s 3 " VARNAME, DEV));
	ut_assert_nextline("12288, 562508 uV");
	ut_assert_console_end();
	ut_asserteq_str("562508", env_get(VARNAME));

	/* leave nothing behind for a later test to find */
	ut_assertok(env_set(VARNAME, NULL));

	return 0;
}
CMD_TEST(cmd_test_adc_single, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test converting several channels at once */
static int cmd_test_adc_scan(struct unit_test_state *uts)
{
	/* with no mask, every channel the device offers is converted */
	ut_assertok(run_commandf("adc scan %s", DEV));
	ut_assert_nextline("[00]: 0, 0 uV");
	ut_assert_nextline("[01]: 4096, 187502 uV");
	ut_assert_nextline("[02]: 8192, 375005 uV");
	ut_assert_nextline("[03]: 12288, 562508 uV");
	ut_assert_console_end();

	/* a mask selects the channels, so this asks for 0 and 2 */
	ut_assertok(run_commandf("adc scan %s 0x5", DEV));
	ut_assert_nextline("[00]: 0, 0 uV");
	ut_assert_nextline("[02]: 8192, 375005 uV");
	ut_assert_console_end();

	/* a mask of zero means all of them, as if it were left out */
	ut_assertok(run_commandf("adc scan %s 0", DEV));
	ut_assert_nextline("[00]: 0, 0 uV");
	ut_assert_skip_to_line("[03]: 12288, 562508 uV");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_adc_scan, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a device which does not exist and a channel the device lacks */
static int cmd_test_adc_err(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("adc info " NODEV, 0));
	ut_assert_nextline("Unknown ADC device " NODEV);
	ut_assert_console_end();

	ut_asserteq(1, run_command("adc single " NODEV " 0", 0));
	ut_assert_nextline(ERR_SINGLE, NODEV, "0", -ENODEV);
	ut_assert_console_end();

	/* scan reports through the log system, which may add the function */
	ut_asserteq(1, run_command("adc scan " NODEV, 0));
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline(SCAN_FUNC "() " ERR_SCAN, NODEV, -ENODEV);
	else
		ut_assert_nextline(ERR_SCAN, NODEV, -ENODEV);
	ut_assert_console_end();

	/*
	 * The uclass prints two lines of its own about the channel before the
	 * command reports the failure
	 */
	ut_asserteq(1, run_commandf("adc single %s " BAD_CHAN, DEV));
	ut_assert_skip_to_line(ERR_SINGLE, DEV, BAD_CHAN, -EINVAL);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_adc_err, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the command lines the command refuses */
static int cmd_test_adc_usage(struct unit_test_state *uts)
{
	/* the command needs a sub-command */
	ut_asserteq(1, run_command("adc", 0));
	ut_assertok(check_usage(uts));

	/* each of these needs a device name */
	ut_asserteq(1, run_command("adc info", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("adc scan", 0));
	ut_assertok(check_usage(uts));

	/* single needs a channel as well */
	ut_asserteq(1, run_commandf("adc single %s", DEV));
	ut_assertok(check_usage(uts));

	/* an unknown sub-command shows the usage message too */
	ut_asserteq(1, run_command("adc bad", 0));
	ut_assertok(check_usage(uts));

	/* and so does an argument more than a sub-command takes */
	ut_asserteq(1, run_command("adc list extra", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("adc info %s extra", DEV));
	ut_assertok(check_usage(uts));

	/*
	 * No sub-command takes an option, so one in the place of the first
	 * argument is refused before the handler runs, rather than being
	 * taken for a device name
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("adc info -x", 0));
		ut_assertok(check_usage(uts));

		ut_asserteq(1, run_command("adc single -x 0", 0));
		ut_assertok(check_usage(uts));
	}

	return 0;
}
CMD_TEST(cmd_test_adc_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
