// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the button command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <errno.h>
#include <asm/gpio.h>
#include <test/cmd.h>
#include <test/ut.h>

/* button1 of the sandbox devicetree, which reads offset 3 of 'base-gpios' */
#define BTN1		"button1"
#define BTN1_GPIO	3

/* button5 is an adc-keys button, which sandbox's ADC reports as pressed */
#define BTN5		"button5"

/* the usage line which is too long to write out where it is used */
#define HELP_STATE	"button <button_label> \tGet button state"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("button - manage buttons");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline(HELP_STATE);
		ut_assert_nextline("button list\t\tShow a list of buttons");
		ut_assert_nextlinen("button monitor [timeout_ms]\t");
		ut_assert_skip_to_line("                             \t"
				       "0 = until Ctrl-C) or Ctrl-C");
	}
	ut_assert_console_end();

	return 0;
}

/**
 * press_button1() - Press or release button1 through its GPIO
 *
 * The sandbox GPIO driver reads back the value last written, so writing to
 * the pin button1 is wired to is how a test presses it.
 *
 * @uts: Test state
 * @press: true to press the button, false to release it
 * Return: 0 if OK, other value on error
 */
static int press_button1(struct unit_test_state *uts, bool press)
{
	struct udevice *gpio;

	ut_assertok(uclass_get_device_by_name(UCLASS_GPIO, "base-gpios", &gpio));
	ut_assertok(sandbox_gpio_set_value(gpio, BTN1_GPIO, press));

	return 0;
}

/* Test the state the command reports for a button, pressed and released */
static int cmd_test_button_base(struct unit_test_state *uts)
{
	/* the GPIO starts low, so the button it drives is released */
	ut_asserteq(1, run_command("button " BTN1, 0));
	ut_assert_nextline("off");
	ut_assert_console_end();

	/* a pressed button is reported as on, and the command succeeds */
	ut_assertok(press_button1(uts, true));
	ut_assertok(run_command("button " BTN1, 0));
	ut_assert_nextline("on");
	ut_assert_console_end();

	ut_assertok(press_button1(uts, false));
	ut_asserteq(1, run_command("button " BTN1, 0));
	ut_assert_nextline("off");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_button_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a button on another driver, which needs no pin to be driven */
static int cmd_test_button_adc(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_BUTTON_ADC))
		return -EAGAIN;

	/*
	 * sandbox's ADC gives a constant voltage on the channel the keys are
	 * on, which is below button5's threshold and above the others'
	 */
	ut_assertok(run_command("button " BTN5, 0));
	ut_assert_nextline("on");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_button_adc, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the list of buttons, which shows one line for each */
static int cmd_test_button_list(struct unit_test_state *uts)
{
	/*
	 * The list does not probe anything, so every button is inactive until
	 * something asks for one. The two devices holding the buttons of each
	 * driver have no label, so they are left out
	 */
	ut_assertok(run_command("button list", 0));
	ut_assert_nextline("button1         <inactive>");
	ut_assert_nextline("button2         <inactive>");
	ut_assert_nextline("button3         <inactive>");
	ut_assert_nextline("button4         <inactive>");
	ut_assert_nextline("button5         <inactive>");
	ut_assert_console_end();

	/* asking for a state probes that button, so the list then shows it */
	ut_assertok(press_button1(uts, true));
	ut_assertok(run_command("button " BTN1, 0));
	console_record_reset();
	ut_assertok(run_command("button list", 0));
	ut_assert_nextline("button1         on");
	ut_assert_nextline("button2         <inactive>");
	ut_assert_skip_to_line("button5         <inactive>");
	ut_assert_console_end();

	/* leave the pin as it was found, in case the state outlives the test */
	ut_assertok(press_button1(uts, false));

	return 0;
}
CMD_TEST(cmd_test_button_list, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a button label which no device has */
static int cmd_test_button_missing(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("button nobutton", 0));

	/* without the messages, cmd_process() reports the error instead */
	if (IS_ENABLED(CONFIG_CMD_ERR_MSG))
		ut_assert_nextline("Button 'nobutton' not found (err=%d)",
				   -ENODEV);
	else
		ut_assert_nextline("button: failed, err %d", -ENODEV);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_button_missing, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the arguments the command refuses */
static int cmd_test_button_usage(struct unit_test_state *uts)
{
	/* the command needs a label to work on */
	ut_asserteq(1, run_command("button", 0));
	ut_assertok(check_usage(uts));

	/* it takes at most two arguments, for 'button monitor' */
	ut_asserteq(1, run_command("button " BTN1 " extra more", 0));
	ut_assertok(check_usage(uts));

	/*
	 * The command takes no options, so one is refused before it runs,
	 * rather than being looked up as a label
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("button -x", 0));
		ut_assertok(check_usage(uts));
	}

	return 0;
}
CMD_TEST(cmd_test_button_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
