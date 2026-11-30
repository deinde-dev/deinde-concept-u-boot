// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the bootmenu command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <efi_loader.h>
#include <env.h>
#include <errno.h>
#include <malloc.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/**
 * struct bootmenu_env - Copies of the variables a test changes
 *
 * @entry: Value of 'bootmenu_0', or NULL if it is unset
 * @delay: Value of 'bootmenu_delay', or NULL if it is unset
 */
struct bootmenu_env {
	char *entry;
	char *delay;
};

/**
 * save_env() - Take a copy of the variables the menu reads
 *
 * The tests which follow, and the boot after them, read these, so they must
 * come back as they are.
 *
 * @uts: Test state
 * @save: Returns a copy of each value
 */
static int save_env(struct unit_test_state *uts, struct bootmenu_env *save)
{
	const char *val;

	save->entry = NULL;
	val = env_get("bootmenu_0");
	if (val) {
		save->entry = strdup(val);
		ut_assertnonnull(save->entry);
	}

	save->delay = NULL;
	val = env_get("bootmenu_delay");
	if (val) {
		save->delay = strdup(val);
		ut_assertnonnull(save->delay);
	}

	return 0;
}

/**
 * restore_env() - Put the variables back as they were
 *
 * @uts: Test state
 * @save: Values from save_env(), which this frees
 */
static int restore_env(struct unit_test_state *uts,
		       struct bootmenu_env *save)
{
	ut_assertok(env_set("bootmenu_0", save->entry));
	ut_assertok(env_set("bootmenu_delay", save->delay));
	free(save->entry);
	free(save->delay);

	return 0;
}

/* Test that a zero delay runs the commands of the first entry */
static int cmd_test_bootmenu_base(struct unit_test_state *uts)
{
	struct bootmenu_env save;

	/* the entries below boot an 'echo', so the command must be present */
	if (!IS_ENABLED(CONFIG_CMD_ECHO))
		return -EAGAIN;

	ut_assertok(save_env(uts, &save));
	ut_assertok(env_set("bootmenu_0", "Boot 1. kernel=echo booting one"));

	/* no menu is drawn, so the console holds only the command's output */
	ut_assertok(run_command("bootmenu 0", 0));
	ut_assert_nextline("booting one");
	ut_assert_console_end();

	/* the title ends at the first '=', so the rest is a list of commands */
	ut_assertok(env_set("bootmenu_0", "two=echo first; echo second"));
	ut_assertok(run_command("bootmenu 0", 0));
	ut_assert_nextline("first");
	ut_assert_nextline("second");
	ut_assert_console_end();

	/* without an argument the delay comes from 'bootmenu_delay' */
	ut_assertok(env_set("bootmenu_delay", "0"));
	ut_assertok(run_command("bootmenu", 0));
	ut_assert_nextline("first");
	ut_assert_nextline("second");
	ut_assert_console_end();

	ut_assertok(restore_env(uts, &save));

	return 0;
}
CMD_TEST(cmd_test_bootmenu_base, UTF_CONSOLE);

/* Test that the command reports success whatever the entry does */
static int cmd_test_bootmenu_result(struct unit_test_state *uts)
{
	struct bootmenu_env save;

	/* 'false' is a hush builtin, so only the hush parsers have it */
	if (!IS_ENABLED(CONFIG_HUSH_PARSER))
		return -EAGAIN;

	ut_assertok(save_env(uts, &save));

	/*
	 * do_bootmenu() discards what bootmenu_show() reports, so a failing
	 * entry is still a successful command
	 */
	ut_assertok(env_set("bootmenu_0", "failing=false"));
	ut_assertok(run_command("bootmenu 0", 0));
	ut_assert_console_end();

	ut_assertok(restore_env(uts, &save));

	return 0;
}
CMD_TEST(cmd_test_bootmenu_result, UTF_CONSOLE);

/* Test that the -e option can be given along with a delay */
static int cmd_test_bootmenu_uefi(struct unit_test_state *uts)
{
	struct bootmenu_env save;

	/* the entry below boots an 'echo', so the command must be present */
	if (!IS_ENABLED(CONFIG_CMD_ECHO))
		return -EAGAIN;

	/*
	 * the EFI console asks the terminal for its size, which nothing
	 * answers here, so turn that query off
	 */
	if (IS_ENABLED(CONFIG_EFI_LOADER))
		efi_console_set_ansi(false);

	ut_assertok(save_env(uts, &save));
	ut_assertok(env_set("bootmenu_0", "Boot 1. kernel=echo booting one"));

	/*
	 * with UEFI entries asked for, the command brings the EFI subsystem
	 * up before it looks at the delay, so skip whatever that reports
	 */
	ut_assertok(run_command("bootmenu -e 0", 0));
	ut_assert_skip_to_line("booting one");
	ut_assert_console_end();

	ut_assertok(restore_env(uts, &save));

	return 0;
}
CMD_TEST(cmd_test_bootmenu_uefi, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test the message a zero delay gives when there is no first entry */
static int cmd_test_bootmenu_missing(struct unit_test_state *uts)
{
	struct bootmenu_env save;

	ut_assertok(save_env(uts, &save));
	ut_assertok(env_set("bootmenu_0", NULL));

	ut_assertok(run_command("bootmenu 0", 0));
	ut_assert_nextline("bootmenu option 0 was not found");
	ut_assert_console_end();

	ut_assertok(restore_env(uts, &save));

	return 0;
}
CMD_TEST(cmd_test_bootmenu_missing, UTF_CONSOLE);

/**
 * expect_usage() - Check that a command line shows the usage message
 *
 * @uts: Test state
 * @cmd: Command line to run
 */
static int expect_usage(struct unit_test_state *uts, const char *cmd)
{
	ut_asserteq(1, run_command(cmd, 0));
	ut_assert_nextline("bootmenu - ANSI terminal bootmenu");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("bootmenu [-e] [delay]");
		ut_assert_nextline("-e    - show UEFI entries");
		ut_assert_nextline(
			"delay - show ANSI terminal bootmenu with autoboot delay");
	}
	ut_assert_console_end();

	return 0;
}

/* Test the command lines which show the usage message */
static int cmd_test_bootmenu_usage(struct unit_test_state *uts)
{
	/* -e is the only option the command has */
	ut_assertok(expect_usage(uts, "bootmenu -x"));

	/* a stray argument is refused only with CONFIG_CMD_ARG_CHECK */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK))
		ut_assertok(expect_usage(uts, "bootmenu 0 extra"));

	return 0;
}
CMD_TEST(cmd_test_bootmenu_usage, UTF_CONSOLE);

/* Test the message an entry with no command gives */
static int cmd_test_bootmenu_invalid(struct unit_test_state *uts)
{
	struct bootmenu_env save;

	ut_assertok(save_env(uts, &save));

	/* the '=' between the title and the commands is missing */
	ut_assertok(env_set("bootmenu_0", "no commands here"));
	ut_assertok(run_command("bootmenu 0", 0));
	ut_assert_nextline("bootmenu option 0 is invalid");
	ut_assert_console_end();

	ut_assertok(restore_env(uts, &save));

	return 0;
}
CMD_TEST(cmd_test_bootmenu_invalid, UTF_CONSOLE);
