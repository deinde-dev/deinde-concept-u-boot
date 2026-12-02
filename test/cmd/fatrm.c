// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the fatrm command
 *
 * These are manual tests, since they need a filesystem image. The Python side
 * makes one image per test, since each test writes to it, and passes its path
 * in; see test/py/tests/test_fatrm.py
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <env.h>
#include <mapmem.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

#define ARG_IMAGE	0	/* fs_image: path to the filesystem image */

/* where the tests build the data for the files they create */
#define SRC_ADDR	(CONFIG_SYS_LOAD_ADDR + 0x1000)

/* sizes of the files the tests create, and the byte they hold */
#define DOOMED_SIZE	0x20
#define KEEPER_SIZE	0x10
#define NOTE_SIZE	0x8
#define FILL_BYTE	'a'

/*
 * The name of the function which logs a missing file, right-aligned in
 * CONFIG_LOGF_FUNC_PAD (20) characters as the log emits it
 */
#define FUNC_REMOVE	"          fat_remove"

/**
 * check_log() - Check the next console line, which the fat code logs
 *
 * The log format shows the function name only when CONFIG_LOGF_FUNC is
 * enabled. That is true of sandbox but of none of the other sandbox
 * variants, so the expected line differs between them.
 *
 * @uts: Test state
 * @msg: Rest of the line
 * Return: 0 if OK, 1 on failure
 */
static int check_log(struct unit_test_state *uts, const char *msg)
{
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline("%s() %s", FUNC_REMOVE, msg);
	else
		ut_assert_nextline("%s", msg);

	return 0;
}

/**
 * check_usage() - Check the console holds the fatrm usage message
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("fatrm - delete a file");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("fatrm <interface> <dev[:part]> <filename>");
	ut_assert_nextline("    - delete a file from 'dev' on 'interface'");
	ut_assert_console_end();

	return 0;
}

/**
 * check_summary() - Check the summary line at the end of a fatls listing
 *
 * @uts: Test state
 * @nfiles: Expected number of files
 * @ndirs: Expected number of directories
 * Return: 0 if OK, 1 on failure
 */
static int check_summary(struct unit_test_state *uts, int nfiles, int ndirs)
{
	ut_assert_skip_to_line("%d file(s), %d dir(s)", nfiles, ndirs);
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}

/**
 * bind_image() - Attach the image which the Python side made
 *
 * The image starts out empty, so each test makes the files it deletes and
 * deletes the ones it makes. That leaves the filesystem as it found it, which
 * is what lets a test be repeated against one image.
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int bind_image(struct unit_test_state *uts)
{
	const char *fs_image = ut_str(ARG_IMAGE);

	ut_assertnonnull(fs_image);
	ut_assertok(run_commandf("host bind 0 %s", fs_image));
	console_record_reset();

	return 0;
}

/**
 * make_file() - Create a file for the command to delete
 *
 * @uts: Test state
 * @name: Name of the file, which may be a path
 * @size: Number of bytes to write to it
 * Return: 0 if OK, other value on error
 */
static int make_file(struct unit_test_state *uts, const char *name, uint size)
{
	u8 *buf = map_sysmem(SRC_ADDR, size);

	memset(buf, FILL_BYTE, size);
	unmap_sysmem(buf);

	ut_assertok(run_commandf("fatwrite host 0 %lx %s %x",
				 (ulong)SRC_ADDR, name, size));
	ut_assert_nextlinen("%u bytes written in ", size);
	ut_assert_console_end();

	return 0;
}

/* Test that fatrm deletes a file and leaves the rest of them alone */
static int cmd_test_fatrm_base_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));
	ut_assertok(make_file(uts, "doomed.txt", DOOMED_SIZE));
	ut_assertok(make_file(uts, "keeper.txt", KEEPER_SIZE));

	/* the command says nothing at all when it deletes the file */
	ut_assertok(run_command("fatrm host 0 doomed.txt", 0));
	ut_assert_console_end();

	/* the file has gone */
	ut_asserteq(1, run_command("fatsize host 0 doomed.txt", 0));
	ut_assert_console_end();

	/* and the other one is untouched */
	ut_assertok(run_command("fatsize host 0 keeper.txt", 0));
	ut_assert_console_end();
	ut_asserteq(KEEPER_SIZE, env_get_hex("filesize", 0));

	ut_assertok(run_command("fatls host 0", 0));
	ut_assertok(check_summary(uts, 1, 0));

	ut_assertok(run_command("fatrm host 0 keeper.txt", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatrm_base_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that a path reaches into a directory, with or without a slash */
static int cmd_test_fatrm_path_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));
	ut_assertok(run_command("fatmkdir host 0 docs", 0));
	ut_assert_console_end();
	ut_assertok(make_file(uts, "docs/note.txt", NOTE_SIZE));
	ut_assertok(make_file(uts, "keeper.txt", KEEPER_SIZE));

	/* the path is relative to the root of the filesystem */
	ut_assertok(run_command("fatrm host 0 docs/note.txt", 0));
	ut_assert_console_end();

	/* so a leading slash makes no difference */
	ut_assertok(run_command("fatrm host 0 /keeper.txt", 0));
	ut_assert_console_end();

	ut_assertok(run_command("fatls host 0", 0));
	ut_assertok(check_summary(uts, 0, 1));

	ut_assertok(run_command("fatrm host 0 docs", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatrm_path_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that a directory goes only once it is empty */
static int cmd_test_fatrm_dir_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));
	ut_assertok(run_command("fatmkdir host 0 docs", 0));
	ut_assert_console_end();
	ut_assertok(make_file(uts, "docs/note.txt", NOTE_SIZE));

	/* a directory which holds a file cannot be deleted */
	ut_asserteq(1, run_command("fatrm host 0 docs", 0));
	ut_assert_nextline("Error: directory is not empty: 3");
	ut_assert_console_end();

	/* once it is empty it can */
	ut_assertok(run_command("fatrm host 0 docs/note.txt", 0));
	ut_assert_console_end();
	ut_assertok(run_command("fatrm host 0 docs", 0));
	ut_assert_console_end();

	ut_assertok(run_command("fatls host 0", 0));
	ut_assertok(check_summary(uts, 0, 0));

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatrm_dir_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that a file which is not there is reported */
static int cmd_test_fatrm_missing_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));
	ut_assertok(make_file(uts, "keeper.txt", KEEPER_SIZE));

	ut_asserteq(1, run_command("fatrm host 0 missing.txt", 0));
	ut_assertok(check_log(uts, "missing.txt: doesn't exist (-2)"));
	ut_assert_console_end();

	/* a missing directory on the way to the file reads differently */
	ut_asserteq(1, run_command("fatrm host 0 nodir/missing.txt", 0));
	ut_assert_nextline("nodir: doesn't exist (-2)");
	ut_assert_console_end();

	/* and the file which is there is untouched */
	ut_assertok(run_command("fatsize host 0 keeper.txt", 0));
	ut_assert_console_end();
	ut_asserteq(KEEPER_SIZE, env_get_hex("filesize", 0));

	ut_assertok(run_command("fatrm host 0 keeper.txt", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatrm_missing_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that the root directory cannot be deleted */
static int cmd_test_fatrm_root_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));
	ut_assertok(make_file(uts, "keeper.txt", KEEPER_SIZE));

	ut_asserteq(1, run_command("fatrm host 0 /", 0));
	ut_assert_nextline("Error: cannot remove root");
	ut_assert_console_end();

	/* the filesystem is still there, with its file */
	ut_assertok(run_command("fatls host 0", 0));
	ut_assertok(check_summary(uts, 1, 0));

	ut_assertok(run_command("fatrm host 0 keeper.txt", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatrm_root_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that fatrm shows its usage message when it cannot go on */
static int cmd_test_fatrm_usage_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));

	/* none of the three arguments has a default */
	ut_asserteq(1, run_command("fatrm host 0", 0));
	ut_assertok(check_usage(uts));

	/* and there is nothing to give beyond the filename */
	ut_asserteq(1, run_command("fatrm host 0 keeper.txt extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatrm_usage_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that fatrm refuses an option, since it has none */
static int cmd_test_fatrm_badopt_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));
	ut_assertok(make_file(uts, "-x", KEEPER_SIZE));

	/*
	 * an option is refused even where the three arguments it needs are
	 * not all there, since the check comes before the handler runs
	 */
	ut_asserteq(1, run_command("fatrm -x host 0", 0));
	ut_assertok(check_usage(uts));

	/* a filename which looks like an option is still a filename */
	ut_assertok(run_command("fatrm host 0 -x", 0));
	ut_assert_console_end();

	ut_assertok(run_command("fatls host 0", 0));
	ut_assertok(check_summary(uts, 0, 0));

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatrm_badopt_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });
