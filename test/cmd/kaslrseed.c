// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the kaslrseed command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>
#include <linux/libfdt.h>

/* the notice the command shows every time, too long to write out in place */
#define NOTICE		"Notice: a /chosen/kaslr-seed is automatically added " \
			"to the device-tree when booted via booti/bootm/bootz " \
			"therefore using this command is likely no longer " \
			"needed"

/* the two lines of advice given when no working device tree is set */
#define NO_FDT_1	"No FDT memory address configured. Please configure"
#define NO_FDT_2	"the FDT address via \"fdt addr <address>\" command."

/* the first line of the usage message */
#define USAGE_1		"kaslrseed - feed bytes from the hardware random " \
			"number generator to the kaslr-seed"

/*
 * Space for a device tree with room to add the seed. It is static so that
 * working_fdt points at memory which is still there if a test stops part-way
 * through and does not reach the line which puts the old value back.
 */
static char test_fdt[256] __aligned(8);

/**
 * make_fdt() - Create a device tree with just a root node
 *
 * The whole buffer is given to the device tree, so there is room to add a
 * property. This also makes it the working device tree.
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int make_fdt(struct unit_test_state *uts)
{
	void *fdt = test_fdt;

	ut_assertok(fdt_create(fdt, sizeof(test_fdt)));
	ut_assertok(fdt_finish_reservemap(fdt));
	ut_assert(fdt_begin_node(fdt, "") >= 0);
	ut_assertok(fdt_end_node(fdt));
	ut_assertok(fdt_finish(fdt));

	/* allow properties to be added, using the rest of the buffer */
	ut_assertok(fdt_open_into(fdt, fdt, sizeof(test_fdt)));
	working_fdt = fdt;

	return 0;
}

/**
 * get_seed() - Read the seed which the command has written
 *
 * @uts: Test state
 * @seedp: Returns the seed found in the /chosen node
 * Return: 0 if OK, other value on error
 */
static int get_seed(struct unit_test_state *uts, u64 *seedp)
{
	const fdt64_t *prop;
	int node, len;

	node = fdt_path_offset(test_fdt, "/chosen");
	ut_assert(node > 0);

	prop = fdt_getprop(test_fdt, node, "kaslr-seed", &len);
	ut_assertnonnull(prop);
	ut_asserteq(8, len);
	*seedp = fdt64_to_cpu(*prop);

	return 0;
}

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline(USAGE_1);
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");

		/* the long help starts with a newline, so the name is alone */
		ut_assert_nextline("kaslrseed ");
		ut_assert_nextline(
			"  - append random bytes to chosen kaslr-seed node");

		/* the help text ends with a newline of its own */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test writing a seed, and replacing one which is already there */
static int cmd_test_kaslrseed_base(struct unit_test_state *uts)
{
	struct fdt_header *old_fdt = working_fdt;
	u64 first, second;

	ut_assertok(make_fdt(uts));

	ut_assertok(run_command("kaslrseed", 0));
	ut_assert_nextline(NOTICE);
	ut_assert_console_end();

	/* the seed is eight bytes from the generator */
	ut_assertok(get_seed(uts, &first));
	ut_assert(first);

	/* a second run overwrites it with a fresh value */
	ut_assertok(run_command("kaslrseed", 0));
	ut_assert_nextline(NOTICE);
	ut_assert_console_end();

	ut_assertok(get_seed(uts, &second));
	ut_assert(second != first);

	working_fdt = old_fdt;

	return 0;
}
CMD_TEST(cmd_test_kaslrseed_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the command with no working device tree to write to */
static int cmd_test_kaslrseed_nofdt(struct unit_test_state *uts)
{
	struct fdt_header *old_fdt = working_fdt;

	working_fdt = NULL;
	ut_asserteq(1, run_command("kaslrseed", 0));
	ut_assert_nextline(NOTICE);
	ut_assert_nextline(NO_FDT_1);
	ut_assert_nextline(NO_FDT_2);
	ut_assert_nextline("Aborting!");
	ut_assert_console_end();

	working_fdt = old_fdt;

	return 0;
}
CMD_TEST(cmd_test_kaslrseed_nofdt, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a working device tree which the command cannot use */
static int cmd_test_kaslrseed_bad(struct unit_test_state *uts)
{
	struct fdt_header *old_fdt = working_fdt;

	ut_assertok(make_fdt(uts));

	/* fdt_kaslrseed() checks the header before it does anything else */
	test_fdt[0] = 0;
	ut_asserteq(1, run_command("kaslrseed", 0));
	ut_assert_nextline(NOTICE);
	ut_assert_nextline("Cannot set the kaslr-seed (err=%d)",
			   -FDT_ERR_BADMAGIC);
	ut_assert_console_end();

	working_fdt = old_fdt;

	return 0;
}
CMD_TEST(cmd_test_kaslrseed_bad, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the command lines the command refuses */
static int cmd_test_kaslrseed_usage(struct unit_test_state *uts)
{
	/* the command takes no arguments */
	ut_asserteq(1, run_command("kaslrseed extra", 0));
	ut_assertok(check_usage(uts));

	/* nor any option */
	ut_asserteq(1, run_command("kaslrseed -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_kaslrseed_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
