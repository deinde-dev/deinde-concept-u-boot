// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Texas Instruments Incorporated - https://www.ti.com/
 *	Anshul Dalal <anshuld@ti.com>
 *
 */

#include <cli_hush.h>
 #include <command.h>
 #include <test/ut.h>
 #include <test/hush.h>

#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

/**
 * select_modern_parser() - Make the modern parser the active one
 *
 * Where both parsers are built the old one is normally active, so these
 * tests have to switch over before they can check anything.
 *
 * Return: parser flags as they are on entry, for restore_parser()
 */
static ulong select_modern_parser(void)
{
	ulong parser = gd->flags & (GD_FLG_HUSH_OLD_PARSER |
				    GD_FLG_HUSH_MODERN_PARSER);

	if (parser & GD_FLG_HUSH_MODERN_PARSER)
		return parser;

	gd->flags &= ~GD_FLG_HUSH_OLD_PARSER;
	gd->flags |= GD_FLG_HUSH_MODERN_PARSER;
	u_boot_hush_start_modern();

	return parser;
}

/**
 * restore_parser() - Put the active parser back
 *
 * @parser: parser flags returned by select_modern_parser()
 */
static void restore_parser(ulong parser)
{
	if (parser & GD_FLG_HUSH_MODERN_PARSER)
		return;

	gd->flags &= ~GD_FLG_HUSH_MODERN_PARSER;
	gd->flags |= parser;
	if (parser & GD_FLG_HUSH_OLD_PARSER)
		u_boot_hush_start();
}

static int check_negation(struct unit_test_state *uts)
{
	ut_asserteq(0, run_command("! false", 0));
	ut_asserteq(1, run_command("! true", 0));

	return 0;
}

static int hush_test_negation(struct unit_test_state *uts)
{
	ulong parser = select_modern_parser();
	int ret;

	ret = check_negation(uts);
	restore_parser(parser);

	return ret;
}
HUSH_TEST(hush_test_negation, 0);

static int check_for(struct unit_test_state *uts)
{
	ut_assertok(run_command(
		"for modern_i in foo bar quux; do echo $modern_i; done", 0));
	ut_assert_nextline("foo");
	ut_assert_nextline("bar");
	ut_assert_nextline("quux");
	ut_assert_console_end();

	/* Reset the local variable, which the modern parser permits */
	ut_assertok(run_command("modern_i=", 0));

	return 0;
}

static int hush_test_modern_for(struct unit_test_state *uts)
{
	ulong parser = select_modern_parser();
	int ret;

	ret = check_for(uts);
	restore_parser(parser);

	return ret;
}
HUSH_TEST(hush_test_modern_for, UTF_CONSOLE);
