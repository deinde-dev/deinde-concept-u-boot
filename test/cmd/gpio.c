// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the gpio command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <env.h>
#include <errno.h>
#include <asm/gpio.h>
#include <test/cmd.h>
#include <test/ut.h>

/* a pin of bank 'a' which nothing in the sandbox devicetree uses */
#define PIN		"a0"

/* a pin name which no bank provides */
#define BAD_PIN		"zz9"

/* a pin of bank 'a' which the gpio-delay device claims when it probes */
#define DELAY_PIN	"a9"
#define DELAY_LABEL	"gpio-delay-test.gpios"

/* bank 'c' of the test devicetree, whose ten pins have no user */
#define BANK		"c"
#define BANK_PINS	10

/* a variable for 'gpio read' to write, which no other test uses */
#define VAR		"gpio_test_value"

/* the usage lines which are too long to write out where they are used */
#define HELP_PIN	"    - input/set/clear/toggle the specified pin"
#define HELP_READ	"    - set environment variable 'name' to the specified pin"
#define HELP_STATUS	"gpio status [-a] [<bank> | <pin>]  - show [all/claimed] GPIOs"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("gpio - query and control gpio pins");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("gpio <input|set|clear|toggle> <pin>");
		ut_assert_nextline(HELP_PIN);
		if (IS_ENABLED(CONFIG_CMD_GPIO_READ)) {
			ut_assert_nextline("gpio read <name> <pin>");
			ut_assert_nextline(HELP_READ);
		}
		ut_assert_nextline(HELP_STATUS);
	}
	ut_assert_console_end();

	return 0;
}

/**
 * check_missing() - Check what the command says about a pin it cannot find
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_missing(struct unit_test_state *uts)
{
	/* without the messages, cmd_process() reports the error instead */
	if (IS_ENABLED(CONFIG_CMD_ERR_MSG))
		ut_assert_nextline("GPIO: '%s' not found", BAD_PIN);
	else
		ut_assert_nextline("gpio: failed, err %d", -EINVAL);
	ut_assert_console_end();

	return 0;
}

/* Test reading a pin and driving it high and low */
static int cmd_test_gpio_base(struct unit_test_state *uts)
{
	struct udevice *dev;
	unsigned int offset, gpio;

	/* the command gives the number of the pin as well as its name */
	ut_assertok(gpio_lookup_name(PIN, &dev, &offset, &gpio));

	/* the pin starts as an input reading low */
	ut_assertok(run_command("gpio input " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 0", PIN, gpio);
	ut_assert_console_end();

	ut_assertok(run_command("gpio set " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 1", PIN, gpio);
	ut_assert_console_end();

	/*
	 * Input reports the value of the pin as the result of the command, so
	 * a pin which is high looks like a failure. That is what 4dbc107f4683
	 * ("cmd: gpio: Correct do_gpio() return value") settled on
	 */
	ut_asserteq(1, run_command("gpio input " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 1", PIN, gpio);
	ut_assert_console_end();

	ut_assertok(run_command("gpio clear " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 0", PIN, gpio);
	ut_assert_console_end();

	/* toggle reports the value it has just written */
	ut_assertok(run_command("gpio toggle " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 1", PIN, gpio);
	ut_assert_console_end();

	ut_assertok(run_command("gpio toggle " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 0", PIN, gpio);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_gpio_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a pin which a driver has already claimed */
static int cmd_test_gpio_claimed(struct unit_test_state *uts)
{
	struct udevice *dev;
	unsigned int offset, gpio;

	/* the pin this test uses is claimed by the gpio-delay device */
	if (!IS_ENABLED(CONFIG_GPIO_DELAY))
		return -EAGAIN;

	/*
	 * Nothing is probed when the test starts, so show the status first:
	 * that probes every GPIO device, leaving the delay device holding the
	 * two pins it drives
	 */
	ut_assertok(run_command("gpio status", 0));
	console_record_reset();

	ut_assertok(gpio_lookup_name(DELAY_PIN, &dev, &offset, &gpio));

	/* the command says who has the pin and then does as it is asked */
	ut_assertok(run_command("gpio input " DELAY_PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) already claimed by '%s'",
			   DELAY_PIN, gpio, DELAY_LABEL);
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 0", DELAY_PIN,
			   gpio);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_gpio_claimed, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a pin which no bank provides */
static int cmd_test_gpio_missing(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("gpio input " BAD_PIN, 0));
	ut_assertok(check_missing(uts));

	return 0;
}
CMD_TEST(cmd_test_gpio_missing, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test writing the value of a pin to an environment variable */
static int cmd_test_gpio_read(struct unit_test_state *uts)
{
	struct udevice *dev;
	unsigned int offset, gpio;

	if (!IS_ENABLED(CONFIG_CMD_GPIO_READ))
		return -EAGAIN;

	ut_assertok(gpio_lookup_name(PIN, &dev, &offset, &gpio));

	/* read shows the value as input does, as well as storing it */
	ut_assertok(run_command("gpio read " VAR " " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 0", PIN, gpio);
	ut_assert_console_end();
	ut_asserteq_str("0", env_get(VAR));

	ut_assertok(run_command("gpio set " PIN, 0));
	console_record_reset();
	ut_assertok(run_command("gpio read " VAR " " PIN, 0));
	ut_assert_nextline("gpio: pin %s (gpio %u) value is 1", PIN, gpio);
	ut_assert_console_end();
	ut_asserteq_str("1", env_get(VAR));

	/* a pin which cannot be found leaves the variable as it was */
	ut_asserteq(1, run_command("gpio read " VAR " " BAD_PIN, 0));
	ut_assertok(check_missing(uts));
	ut_asserteq_str("1", env_get(VAR));

	/* leave the environment as it was found */
	ut_assertok(env_set(VAR, NULL));

	return 0;
}
CMD_TEST(cmd_test_gpio_read, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the status of a bank and of a single pin */
static int cmd_test_gpio_status(struct unit_test_state *uts)
{
	int i;

	/* the listing shows the delay device's pins and its unnamed bank */
	if (!IS_ENABLED(CONFIG_GPIO_DELAY))
		return -EAGAIN;

	/* with nothing claimed and nothing probed, there is nothing to show */
	ut_assertok(run_command("gpio status", 0));
	ut_assert_console_end();

	/*
	 * That has probed every GPIO device, so the pins which the delay
	 * device drives are claimed now. The delay device is a bank of its
	 * own with no name, hence the unknown pins at the end
	 */
	ut_assertok(run_command("gpio status", 0));
	ut_assert_nextline("Bank a:");
	ut_assert_nextline("%s: input: 0 [x] %s", DELAY_PIN, DELAY_LABEL);
	ut_assert_nextline("a18: input: 0 [x] %s1", DELAY_LABEL);
	ut_assert_console_end();

	/* a bank with nothing claimed shows nothing of its own */
	ut_assertok(run_command("gpio status " BANK, 0));
	ut_assert_nextline("0: unknown");
	ut_assert_console_end();

	/* with -a the whole bank is shown, claimed or not */
	ut_assertok(run_command("gpio status -a " BANK, 0));
	ut_assert_nextline("Bank " BANK ":");
	for (i = 0; i < BANK_PINS; i++)
		ut_assert_nextline(BANK "%d: input: 0 [ ]", i);
	ut_assert_nextline("0: unknown");
	ut_assert_console_end();

	/* a single pin is shown whether it is claimed or not */
	ut_assertok(run_command("gpio status " PIN, 0));
	ut_assert_nextline("Bank a:");
	ut_assert_nextline("%s: input: 0 [ ]", PIN);
	ut_assert_nextline("0: unknown");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_gpio_status, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the arguments the command refuses */
static int cmd_test_gpio_usage(struct unit_test_state *uts)
{
	/* the command needs something to do */
	ut_asserteq(1, run_command("gpio", 0));
	ut_assertok(check_usage(uts));

	/* only the sub-commands of the help text are understood */
	ut_asserteq(1, run_command("gpio bogus " PIN, 0));
	ut_assertok(check_usage(uts));

	/* each of those needs a pin to work on */
	ut_asserteq(1, run_command("gpio input", 0));
	ut_assertok(check_usage(uts));

	/* read needs a variable to write as well as a pin */
	if (IS_ENABLED(CONFIG_CMD_GPIO_READ)) {
		ut_asserteq(1, run_command("gpio read " VAR, 0));
		ut_assertok(check_usage(uts));
	}

	/* the command takes no more than three arguments */
	ut_asserteq(1, run_command("gpio status -a " BANK " extra", 0));
	ut_assertok(check_usage(uts));

	/* an argument after the pin is refused rather than ignored */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("gpio input " PIN " extra", 0));
		ut_assertok(check_usage(uts));
	}

	return 0;
}
CMD_TEST(cmd_test_gpio_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
