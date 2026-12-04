// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for history command
 *
 * Copyright 2023 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <cli.h>
#include <command.h>
#include <env.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* HIST_MAX in common/cli_readline.c: number of lines the history holds */
#define HIST_MAX	20

/* number of filler lines entered to push out anything already held */
#define NUM_FILL	(HIST_MAX - 2)

/**
 * enter_line() - Type a line on the command line, as a user would
 *
 * @uts: Test state
 * @line: Line to type, without the newline
 * Return: 0 if OK, -ve on error
 */
static int enter_line(struct unit_test_state *uts, const char *line)
{
	console_in_puts(line);
	console_in_puts("\n");
	ut_asserteq(strlen(line), cli_readline(""));
	ut_assert_nextline("%s", line);

	return 0;
}

static int cmd_test_history_base(struct unit_test_state *uts)
{
	static const char cmd1[] = "setenv fred hello";
	static const char cmd2[] = "print fred";
	char line[20];
	int i;

	/* running commands directly does not add to history */
	ut_assertok(run_command(cmd1, 0));
	ut_assert_console_end();

	/*
	 * Fill the history, so that the list holds nothing from an earlier
	 * test, nor from an earlier run of this one
	 */
	for (i = 0; i < NUM_FILL; i++) {
		snprintf(line, sizeof(line), "echo line %d", i);
		ut_assertok(enter_line(uts, line));
	}

	/* enter two more commands via the console */
	ut_assertok(enter_line(uts, cmd1));
	ut_assertok(enter_line(uts, cmd2));

	ut_assertok(run_command(cmd2, 0));
	ut_assert_nextline("fred=hello");
	ut_assert_console_end();

	/*
	 * The list shows the newest HIST_MAX - 1 lines, oldest first, so the
	 * first filler line has dropped off the end. Neither command run
	 * directly appears.
	 */
	ut_assertok(run_command("history", 0));
	for (i = 1; i < NUM_FILL; i++) {
		snprintf(line, sizeof(line), "echo line %d", i);
		ut_assert_nextline("%s", line);
	}
	ut_assert_nextline(cmd1);
	ut_assert_nextline(cmd2);
	ut_assert_console_end();

	ut_assertok(env_set("fred", NULL));

	return 0;
}
CMD_TEST(cmd_test_history_base, UTF_CONSOLE);

/* Check that an option is refused before the command runs */
static int cmd_test_history_opt(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("history -x", 0));
	ut_assert_nextline("history - print command history");

	/* the rest is the usage message */
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_history_opt, UTF_CONSOLE);
