// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for 'part_find' command
 *
 * Copyright 2024 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <env.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dm/ofnode.h>
#include <dm/test.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Type GUID of the EFI system partition, which mmc5 holds as partition 12 */
#define SYSTEM_GUID	"c12a7328-f81f-11d2-ba4b-00a0c93ec93b"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("part_find - Find a partition");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("part_find <guid>");
		ut_assert_skip_to_line(
			"  to the corresponding 'interface dev:part'.");

		/* the help text ends in a newline, so a blank line follows */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test 'part_find' command */
static int cmd_test_part_find_base(struct unit_test_state *uts)
{
	struct udevice *dev;
	ofnode root, node;

	/* Enable the requested mmc node since we need a second bootflow */
	root = oftree_root(oftree_default());
	node = ofnode_find_subnode(root, "mmc5");
	ut_assert(ofnode_valid(node));
	ut_assertok(lists_bind_fdt(gd->dm_root, node, &dev, NULL, false));

	ut_assertok(device_probe(dev));

	ut_assertok(env_set("target_part", NULL));
	ut_assertok(run_command("part_find " SYSTEM_GUID, 0));
	ut_assert_console_end();
	ut_asserteq_str("mmc 5:c", env_get("target_part"));

	ut_asserteq(1, run_command("part_find invalid", 0));
	ut_asserteq_str("mmc 5:c", env_get("target_part"));

	ut_assert_console_end();

	/* the GUID may be given in upper case, since the match ignores case */
	ut_assertok(env_set("target_part", NULL));
	ut_assertok(run_command("part_find C12A7328-F81F-11D2-BA4B-00A0C93EC93B",
				0));
	ut_asserteq_str("mmc 5:c", env_get("target_part"));
	ut_assert_console_end();

	ut_assertok(env_set("target_part", NULL));

	return 0;
}
CMD_TEST(cmd_test_part_find_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test that the command needs exactly one argument */
static int cmd_test_part_find_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("part_find", 0));
	ut_assertok(check_usage(uts));

	/* two arguments are more than the command's maxargs */
	ut_asserteq(1, run_command("part_find " SYSTEM_GUID " extra", 0));
	ut_assertok(check_usage(uts));

	/*
	 * The command takes no options, so one is refused before the handler
	 * runs, rather than being searched for as a type GUID
	 */
	ut_asserteq(1, run_command("part_find -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_part_find_usage, UTF_CONSOLE);
