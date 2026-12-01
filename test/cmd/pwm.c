// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for pwm command
 *
 * Copyright 2020 SiFive, Inc
 *
 * Authors:
 *   Pragnesh Patel <pragnesh.patel@sifive.com>
 */

#include <command.h>
#include <dm.h>
#include <errno.h>
#include <asm/test.h>
#include <dm/test.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* name of the sandbox PWM device, which has three channels */
#define DEV_NAME	"pwm"

/* a device number which no PWM device has */
#define BAD_DEV		99

/* the first channel which the sandbox PWM device does not provide */
#define BAD_CHAN	3

/* a channel of that device which no other test uses */
#define CHAN		1

/* the period and duty period of the example on the doc page, in ns */
#define PERIOD_NS	20000
#define DUTY_NS		14000

/* usage lines, too long to write out where they are used */
#define U_INVERT \
	"pwm invert <pwm_dev_num> <channel> <polarity> - invert polarity"
#define U_CONFIG \
	"pwm config <pwm_dev_num> <channel> <period_ns> <duty_ns> - config PWM"
#define U_ENABLE \
	"pwm enable <pwm_dev_num> <channel> - enable PWM output"
#define U_DISABLE \
	"pwm disable <pwm_dev_num> <channel> - disable PWM output"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("pwm - control pwm channels");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline(U_INVERT);
		ut_assert_nextline(U_CONFIG);
		ut_assert_nextline(U_ENABLE);
		ut_assert_nextline(U_DISABLE);
		ut_assert_nextline("Note: All input values are in decimal");
	}
	ut_assert_console_end();

	return 0;
}

/**
 * check_error() - Check what the command says about a failed operation
 *
 * @uts: Test state
 * @err: Error number the PWM device reports
 * Return: 0 if OK, other value on error
 */
static int check_error(struct unit_test_state *uts, int err)
{
	/* without the messages, cmd_process() reports the error instead */
	if (IS_ENABLED(CONFIG_CMD_ERR_MSG))
		ut_assert_nextline("error(%d)", err);
	else
		ut_assert_nextline("pwm: failed, err %d", err);
	ut_assert_console_end();

	return 0;
}

/**
 * check_missing() - Check what the command says about a device it cannot find
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_missing(struct unit_test_state *uts)
{
	if (IS_ENABLED(CONFIG_CMD_ERR_MSG))
		ut_assert_nextline("pwm: '%d' not found", BAD_DEV);
	else
		ut_assert_nextline("pwm: failed, err %d", -ENODEV);
	ut_assert_console_end();

	return 0;
}

/* Basic test of 'pwm' command */
static int cmd_test_pwm_base(struct unit_test_state *uts)
{
	struct udevice *dev;

	/* cros-ec-pwm */
	ut_assertok(uclass_get_device(UCLASS_PWM, 0, &dev));
	ut_assertnonnull(dev);

	/* pwm <invert> <pwm_dev_num> <channel> <polarity> */
	/* cros-ec-pwm doesn't support invert */
	ut_asserteq(1, run_command("pwm invert 0 0 1", 0));
	ut_assertok(check_error(uts, -ENOSYS));

	ut_asserteq(1, run_command("pwm invert 0 0 0", 0));
	ut_assertok(check_error(uts, -ENOSYS));

	/* pwm <config> <pwm_dev_num> <channel> <period_ns> <duty_ns> */
	ut_assertok(run_command("pwm config 0 0 10 50", 0));
	ut_assert_console_end();

	/* pwm <enable/disable> <pwm_dev_num> <channel> */
	ut_assertok(run_command("pwm enable 0 0", 0));
	ut_assert_console_end();

	ut_assertok(run_command("pwm disable 0 0", 0));
	ut_assert_console_end();

	/* sandbox-pwm */
	ut_assertok(uclass_get_device(UCLASS_PWM, 1, &dev));
	ut_assertnonnull(dev);

	/* pwm <invert> <pwm_dev_num> <channel> <polarity> */
	ut_assertok(run_command("pwm invert 1 0 1", 0));
	ut_assert_console_end();

	ut_assertok(run_command("pwm invert 1 0 0", 0));
	ut_assert_console_end();

	/* pwm <config> <pwm_dev_num> <channel> <period_ns> <duty_ns> */
	ut_assertok(run_command("pwm config 1 0 10 50", 0));
	ut_assert_console_end();

	/* pwm <enable/disable> <pwm_dev_num> <channel> */
	ut_assertok(run_command("pwm enable 1 0", 0));
	ut_assert_console_end();

	ut_assertok(run_command("pwm disable 1 0", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pwm_base,
	 UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test that the command reaches the channel it names */
static int cmd_test_pwm_state(struct unit_test_state *uts)
{
	uint period_ns, duty_ns;
	bool enable, polarity;
	struct udevice *dev;
	int seq;

	ut_assertok(uclass_get_device_by_name(UCLASS_PWM, DEV_NAME, &dev));
	seq = dev_seq(dev);

	/* the period and the duty period arrive as they are given */
	ut_assertok(run_commandf("pwm config %d %d %d %d", seq, CHAN,
				 PERIOD_NS, DUTY_NS));
	ut_assertok(sandbox_pwm_get_config(dev, CHAN, &period_ns, &duty_ns,
					   &enable, &polarity));
	ut_asserteq(PERIOD_NS, period_ns);
	ut_asserteq(DUTY_NS, duty_ns);

	/* configuring a channel does not start it */
	ut_asserteq(false, enable);
	ut_asserteq(false, polarity);

	ut_assertok(run_commandf("pwm enable %d %d", seq, CHAN));
	ut_assertok(sandbox_pwm_get_config(dev, CHAN, &period_ns, &duty_ns,
					   &enable, &polarity));
	ut_asserteq(true, enable);

	/* a polarity of 1 inverts the signal and 0 puts it back */
	ut_assertok(run_commandf("pwm invert %d %d 1", seq, CHAN));
	ut_assertok(sandbox_pwm_get_config(dev, CHAN, &period_ns, &duty_ns,
					   &enable, &polarity));
	ut_asserteq(true, polarity);

	ut_assertok(run_commandf("pwm invert %d %d 0", seq, CHAN));
	ut_assertok(sandbox_pwm_get_config(dev, CHAN, &period_ns, &duty_ns,
					   &enable, &polarity));
	ut_asserteq(false, polarity);

	ut_assertok(run_commandf("pwm disable %d %d", seq, CHAN));
	ut_assertok(sandbox_pwm_get_config(dev, CHAN, &period_ns, &duty_ns,
					   &enable, &polarity));
	ut_asserteq(false, enable);

	/* the sub-command is recognised by its first letter alone */
	ut_assertok(run_commandf("pwm e %d %d", seq, CHAN));
	ut_assertok(sandbox_pwm_get_config(dev, CHAN, &period_ns, &duty_ns,
					   &enable, &polarity));
	ut_asserteq(true, enable);

	/* none of this says anything */
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pwm_state,
	 UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test the usage message, which an unusable argument list shows */
static int cmd_test_pwm_usage(struct unit_test_state *uts)
{
	struct udevice *dev;
	int seq;

	ut_assertok(uclass_get_device_by_name(UCLASS_PWM, DEV_NAME, &dev));
	seq = dev_seq(dev);

	/* the command needs a sub-command, a device and a channel */
	ut_asserteq(1, run_command("pwm", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("pwm enable %d", seq));
	ut_assertok(check_usage(uts));

	/* only the sub-commands of the help text are understood */
	ut_asserteq(1, run_commandf("pwm zonk %d %d", seq, CHAN));
	ut_assertok(check_usage(uts));

	/* invert needs a polarity and config a period and a duty period */
	ut_asserteq(1, run_commandf("pwm invert %d %d", seq, CHAN));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("pwm config %d %d %d", seq, CHAN,
				    PERIOD_NS));
	ut_assertok(check_usage(uts));

	/* enable and disable take nothing after the channel */
	ut_asserteq(1, run_commandf("pwm enable %d %d extra", seq, CHAN));
	ut_assertok(check_usage(uts));

	/*
	 * The command takes no options, so one is refused before the handler
	 * runs, rather than reaching its unknown-sub-command case
	 */
	ut_asserteq(1, run_commandf("pwm -x %d %d", seq, CHAN));
	ut_assertok(check_usage(uts));

	/* the command takes no more than five arguments */
	ut_asserteq(1, run_commandf("pwm config %d %d %d %d extra", seq, CHAN,
				    PERIOD_NS, DUTY_NS));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_pwm_usage,
	 UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test a device number which no PWM device has */
static int cmd_test_pwm_missing(struct unit_test_state *uts)
{
	ut_asserteq(1, run_commandf("pwm enable %d %d", BAD_DEV, CHAN));
	ut_assertok(check_missing(uts));

	/* the device is looked up before the operation is attempted */
	ut_asserteq(1, run_commandf("pwm config %d %d %d %d", BAD_DEV, CHAN,
				    PERIOD_NS, DUTY_NS));
	ut_assertok(check_missing(uts));

	return 0;
}
CMD_TEST(cmd_test_pwm_missing,
	 UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test a channel which the device does not provide */
static int cmd_test_pwm_channel(struct unit_test_state *uts)
{
	struct udevice *dev;
	int seq;

	ut_assertok(uclass_get_device_by_name(UCLASS_PWM, DEV_NAME, &dev));
	seq = dev_seq(dev);

	ut_asserteq(1, run_commandf("pwm enable %d %d", seq, BAD_CHAN));
	ut_assertok(check_error(uts, -ENOSPC));

	ut_asserteq(1, run_commandf("pwm disable %d %d", seq, BAD_CHAN));
	ut_assertok(check_error(uts, -ENOSPC));

	ut_asserteq(1, run_commandf("pwm config %d %d %d %d", seq, BAD_CHAN,
				    PERIOD_NS, DUTY_NS));
	ut_assertok(check_error(uts, -ENOSPC));

	ut_asserteq(1, run_commandf("pwm invert %d %d 1", seq, BAD_CHAN));
	ut_assertok(check_error(uts, -ENOSPC));

	return 0;
}
CMD_TEST(cmd_test_pwm_channel,
	 UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);
