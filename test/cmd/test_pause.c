// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for pause command
 *
 * Copyright 2022, Samuel Dionne-Riel <samuel@dionne-riel.com>
 */

#include <command.h>
#include <console.h>
#include <test/cmd.h>
#include <test/ut.h>

static int cmd_test_pause_base(struct unit_test_state *uts)
{
	/* Test default message */
	/* Cook a newline when the command is expected to pause */
	console_in_puts("\n");
	ut_assertok(run_command("pause", 0));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_asserteq_str("Press any key to continue...", uts->actual_str);
	ut_assert_console_end();

	/* Test provided message */
	/* Cook a newline when the command is expected to pause */
	console_in_puts("\n");
	ut_assertok(run_command("pause 'Prompt for pause...'", 0));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_asserteq_str("Prompt for pause...", uts->actual_str);
	ut_assert_console_end();

	/* Test providing more than one params */
	/* No newline cooked here since the command is expected to fail */
	ut_asserteq(1, run_command("pause a b", 0));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_asserteq_str("pause - delay until user input", uts->actual_str);
	ut_asserteq(1, ut_check_console_end(uts));

	return 0;
}
CMD_TEST(cmd_test_pause_base, UTF_CONSOLE);

/* Test that a prompt which looks like an option is shown as it is */
static int cmd_test_pause_dash(struct unit_test_state *uts)
{
	/* Cook a newline when the command is expected to pause */
	console_in_puts("\n");
	ut_assertok(run_command("pause '-- press a key --'", 0));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_asserteq_str("-- press a key --", uts->actual_str);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pause_dash, UTF_CONSOLE);
