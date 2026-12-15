// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the test_fdtdec command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <fdtdec.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the checks the command runs fdtdec_find_aliases_for_id() through */
static const struct alias_check {
	const char *aliases;
	const char *nodes;
	const char *expect;
} alias_checks[] = {
	/* basic checks */
	{ "", "", "" },
	{ "1e 3d", "", "" },
	{ "0a 1b", "ab", "ab" },
	{ "0a 1c", "ab", "ab" },
	{ "1c", "ab", "ab" },
	{ "1b", "ab", "ab" },
	{ "0b", "ab", "ba" },
	{ "0b 2d", "dbc", "bcd" },
	{ "0d 3a 1c 2b", "dbac", "dcba" },

	/* things with holes */
	{ "1b 3d", "dbc", "cb d" },
	{ "1e 3d", "dbc", "bc d" },

	/* no aliases */
	{ "", "dbac", "dbac" },

	/* disabled nodes */
	{ "0d 3a 1c 2b", "dBac", "dc a" },
	{ "0b 2d", "DBc", "c" },
	{ "0b 4d 2c", "DBc", "  c" },

	/* conflicting aliases - first one gets it */
	{ "2a 1a 0a", "a", "  a" },
	{ "0a 1a 2a", "a", "a" },
};

/**
 * check_output() - Check the line the command prints for each of its checks
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_output(struct unit_test_state *uts)
{
	/* the region the carveout checks write to the devicetree */
	struct fdt_memory carveout = {
#ifdef CONFIG_PHYS_64BIT
		.start = 0x180000000,
		.end = 0x18fffffff,
#else
		.start = 0x80000000,
		.end = 0x8fffffff,
#endif
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(alias_checks); i++) {
		const struct alias_check *check = &alias_checks[i];

		ut_assert_nextline("aliases=%s, nodes=%s, expect=%s: pass",
				   check->aliases, check->nodes, check->expect);
	}

	/*
	 * a region above 32 bits needs two address cells, so the one-cell
	 * checks expect to be refused and print nothing
	 */
	if (!IS_ENABLED(CONFIG_PHYS_64BIT)) {
		ut_assert_nextline("carveout: %pap-%pap na=1 ns=1: pass",
				   &carveout.start, &carveout.end);
		ut_assert_nextline("carveout: %pap-%pap na=1 ns=2: pass",
				   &carveout.start, &carveout.end);
	}
	ut_assert_nextline("carveout: %pap-%pap na=2 ns=1: pass",
			   &carveout.start, &carveout.end);
	ut_assert_nextline("carveout: %pap-%pap na=2 ns=2: pass",
			   &carveout.start, &carveout.end);

	return 0;
}

/* Test that the command runs every check and reports that they pass */
static int cmd_test_test_fdtdec_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("test_fdtdec", 0));
	ut_assertok(check_output(uts));
	ut_assert_nextline("Test passed");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_test_fdtdec_base, UTF_CONSOLE);

/* Test that the arguments the command ignores do not stop it */
static int cmd_test_test_fdtdec_args(struct unit_test_state *uts)
{
	ut_assertok(run_command("test_fdtdec extra", 0));
	ut_assertok(check_output(uts));
	ut_assert_nextline("Test passed");
	ut_assert_console_end();

	/* the command has no options, so the framework refuses one */
	ut_asserteq(1, run_command("test_fdtdec -x", 0));
	ut_assert_nextline("test_fdtdec - test_fdtdec");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("test_fdtdec Run tests for fdtdec library");
	}
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_test_fdtdec_args, UTF_CONSOLE);
