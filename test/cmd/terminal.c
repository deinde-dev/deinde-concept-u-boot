// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the terminal command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <dm.h>
#include <serial.h>
#include <test/cmd.h>
#include <test/ut.h>

/**
 * drain_port() - Read everything waiting in the loopback port
 *
 * @uts: Test state
 * @buf: Returns the characters read, nul-terminated
 * @size: Size of @buf
 * Return: 0 if OK, -ve on error
 */
static int drain_port(struct unit_test_state *uts, char *buf, int size)
{
	struct dm_serial_ops *ops;
	struct udevice *dev;
	int len = 0;

	ut_assertok(uclass_get_device_by_name(UCLASS_SERIAL, "serial-loop",
					      &dev));
	ops = serial_get_ops(dev);
	while (ops->pending(dev, true) && len < size - 1)
		buf[len++] = ops->getc(dev);
	buf[len] = '\0';

	return 0;
}

/*
 * Connect to the loopback port, whose output comes back as its input, so
 * what is typed comes back to the console
 */
static int cmd_test_terminal_base(struct unit_test_state *uts)
{
	char buf[16];

	ut_assertok(drain_port(uts, buf, sizeof(buf)));

	/*
	 * Type a character for the port, then '~.' to leave. All of it must
	 * be queued before the command runs, since the terminal only stops
	 * reading when it sees the period.
	 */
	console_in_puts("A~.");
	ut_assertok(run_command("terminal serial-loop", 0));
	ut_assert_nextline("Entering terminal mode for port serial-loop");
	ut_assert_nextline("Use '~.' to leave the terminal and get back to u-boot");

	/* the 'A' comes back from the port; the tilde never reaches it */
	ut_assert_nextline("A[u-boot]~.");
	ut_assert_console_end();

	ut_assertok(drain_port(uts, buf, sizeof(buf)));
	ut_asserteq_str("", buf);

	return 0;
}
CMD_TEST(cmd_test_terminal_base, UTF_CONSOLE);

/* Check that a tilde which is not followed by a period is passed through */
static int cmd_test_terminal_tilde(struct unit_test_state *uts)
{
	char buf[16];

	ut_assertok(drain_port(uts, buf, sizeof(buf)));

	console_in_puts("~A~.");
	ut_assertok(run_command("terminal serial-loop", 0));
	ut_assert_nextline("Entering terminal mode for port serial-loop");
	ut_assert_nextline("Use '~.' to leave the terminal and get back to u-boot");

	/*
	 * The first tilde shows the reminder and is held back, then 'A'
	 * releases it to the port, followed by the 'A'. The terminal shows
	 * one character from the port for each one typed, so the tilde comes
	 * back before the second reminder and the 'A' is still in the port
	 * when the session ends.
	 */
	ut_assert_nextline("[u-boot]~~[u-boot]~.");
	ut_assert_console_end();

	ut_assertok(drain_port(uts, buf, sizeof(buf)));
	ut_asserteq_str("A", buf);

	return 0;
}
CMD_TEST(cmd_test_terminal_tilde, UTF_CONSOLE);

/* Check the arguments the command refuses */
static int cmd_test_terminal_missing(struct unit_test_state *uts)
{
	/* no device is named */
	ut_asserteq(1, run_command("terminal", 0));
	ut_assert_nextline("terminal - start terminal emulator");

	/* the rest is the usage message */
	console_record_reset();

	/* the device does not exist */
	ut_asserteq(1, run_command("terminal nosuchdev", 0));
	ut_assert_nextline("terminal - start terminal emulator");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_terminal_missing, UTF_CONSOLE);
