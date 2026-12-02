// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the fatmkdir command
 *
 * These are manual tests, since they need a filesystem image. The Python side
 * makes one image per test, since each test writes to it, and passes its path
 * in; see test/py/tests/test_fatmkdir.py
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <mapmem.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

#define ARG_IMAGE	0	/* fs_image: path to the filesystem image */

/* where the tests build the data for the file they write */
#define SRC_ADDR	(CONFIG_SYS_LOAD_ADDR + 0x1000)

/* size of the file the base test writes, and the byte it holds */
#define NOTE_SIZE	0x10
#define FILL_BYTE	'a'

/*
 * The name of the function which logs a directory it cannot create,
 * right-aligned in CONFIG_LOGF_FUNC_PAD (20) characters as the log emits it
 */
#define FUNC_MKDIR	"            do_mkdir"

/**
 * check_log() - Check the next console line, which the fs code logs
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
		ut_assert_nextline("%s() %s", FUNC_MKDIR, msg);
	else
		ut_assert_nextline("%s", msg);

	return 0;
}

/**
 * check_usage() - Check the console holds the fatmkdir usage message
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("fatmkdir - create a directory");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("fatmkdir <interface> <dev[:part]> <directory>");
	ut_assert_nextline("    - create a directory in 'dev' on 'interface'");
	ut_assert_console_end();

	return 0;
}

/**
 * check_summary() - Check the summary line at the end of a fatls listing
 *
 * fatls prints a blank line on either side of the summary.
 *
 * @uts: Test state
 * @nfiles: Expected number of files
 * @ndirs: Expected number of directories
 * Return: 0 if OK, 1 on failure
 */
static int check_summary(struct unit_test_state *uts, int nfiles, int ndirs)
{
	ut_assert_nextline_empty();
	ut_assert_nextline("%d file(s), %d dir(s)", nfiles, ndirs);
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}

/**
 * bind_image() - Attach the image which the Python side made
 *
 * The image starts out empty, so each test deletes the directories it makes.
 * That leaves the filesystem as it found it, which is what lets a test be
 * repeated against one image.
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

/* Test that fatmkdir creates a directory which can then be written to */
static int cmd_test_fatmkdir_base_norun(struct unit_test_state *uts)
{
	u8 *buf;

	ut_assertok(bind_image(uts));

	/* the command says nothing at all when it creates the directory */
	ut_assertok(run_command("fatmkdir host 0 docs", 0));
	ut_assert_console_end();

	/* the new directory is listed with a trailing slash and no size */
	ut_assertok(run_command("fatls host 0", 0));
	ut_assert_nextline("            docs/");
	ut_assertok(check_summary(uts, 0, 1));

	/* it starts out holding only the . and .. entries */
	ut_assertok(run_command("fatls host 0 docs", 0));
	ut_assert_nextline("            ./");
	ut_assert_nextline("            ../");
	ut_assertok(check_summary(uts, 0, 2));

	/* a file can be written into it */
	buf = map_sysmem(SRC_ADDR, NOTE_SIZE);
	memset(buf, FILL_BYTE, NOTE_SIZE);
	unmap_sysmem(buf);
	ut_assertok(run_commandf("fatwrite host 0 %lx docs/note.txt %x",
				 (ulong)SRC_ADDR, NOTE_SIZE));
	ut_assert_nextlinen("16 bytes written in ");
	ut_assert_console_end();

	ut_assertok(run_command("fatls host 0 docs", 0));
	ut_assert_nextline("            ./");
	ut_assert_nextline("            ../");
	ut_assert_nextline("       16   note.txt");
	ut_assertok(check_summary(uts, 1, 2));

	/* put the filesystem back as it was found */
	ut_assertok(run_command("fatrm host 0 docs/note.txt", 0));
	ut_assert_console_end();
	ut_assertok(run_command("fatrm host 0 docs", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatmkdir_base_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that a directory which is already there is refused */
static int cmd_test_fatmkdir_exists_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));
	ut_assertok(run_command("fatmkdir host 0 docs", 0));
	ut_assert_console_end();

	ut_asserteq(1, run_command("fatmkdir host 0 docs", 0));
	ut_assert_nextline("docs: already exists");
	ut_assertok(check_log(uts,
			      "** Unable to create a directory \"docs\" **"));
	ut_assert_console_end();

	/* the directory which is there is left alone */
	ut_assertok(run_command("fatls host 0", 0));
	ut_assert_nextline("            docs/");
	ut_assertok(check_summary(uts, 0, 1));

	ut_assertok(run_command("fatrm host 0 docs", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatmkdir_exists_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that only one level of a path is created at a time */
static int cmd_test_fatmkdir_path_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));

	/* the parent has to be there already, and is named in the message */
	ut_asserteq(1, run_command("fatmkdir host 0 a/b", 0));
	ut_assert_nextline("a: doesn't exist (-2)");
	ut_assertok(check_log(uts,
			      "** Unable to create a directory \"a/b\" **"));
	ut_assert_console_end();

	/* once it is there the child can be made */
	ut_assertok(run_command("fatmkdir host 0 a", 0));
	ut_assert_console_end();
	ut_assertok(run_command("fatmkdir host 0 a/b", 0));
	ut_assert_console_end();

	/* a path is relative to the root, so a leading slash changes nothing */
	ut_assertok(run_command("fatmkdir host 0 /c", 0));
	ut_assert_console_end();

	/* and a trailing slash is ignored */
	ut_assertok(run_command("fatmkdir host 0 a/d/", 0));
	ut_assert_console_end();

	ut_assertok(run_command("fatls host 0 a", 0));
	ut_assert_nextline("            ./");
	ut_assert_nextline("            ../");
	ut_assert_nextline("            b/");
	ut_assert_nextline("            d/");
	ut_assertok(check_summary(uts, 0, 4));

	ut_assertok(run_command("fatrm host 0 a/b", 0));
	ut_assert_console_end();
	ut_assertok(run_command("fatrm host 0 a/d", 0));
	ut_assert_console_end();
	ut_assertok(run_command("fatrm host 0 a", 0));
	ut_assert_console_end();
	ut_assertok(run_command("fatrm host 0 c", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatmkdir_path_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test how the FAT rules on filenames show through the command */
static int cmd_test_fatmkdir_name_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));

	/* a name holding a character FAT reserves is refused */
	ut_asserteq(1, run_command("fatmkdir host 0 a:b", 0));
	ut_assert_nextline("FAT: illegal filename (a:b)");
	ut_assertok(check_log(uts,
			      "** Unable to create a directory \"a:b\" **"));
	ut_assert_console_end();

	/* the root directory is not a name at all, so nothing names it */
	ut_asserteq(1, run_command("fatmkdir host 0 /", 0));
	ut_assertok(check_log(uts,
			      "** Unable to create a directory \"/\" **"));
	ut_assert_console_end();

	/* a trailing period is dropped, as the FAT specification requires */
	ut_assertok(run_command("fatmkdir host 0 docs.", 0));
	ut_assert_console_end();

	ut_assertok(run_command("fatls host 0", 0));
	ut_assert_nextline("            docs/");
	ut_assertok(check_summary(uts, 0, 1));

	ut_assertok(run_command("fatrm host 0 docs", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatmkdir_name_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that a device which is not there is reported */
static int cmd_test_fatmkdir_baddev_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));

	ut_asserteq(1, run_command("fatmkdir host 1 docs", 0));
	ut_assert_nextline("** Bad device specification host 1 **");
	ut_assert_nextline("Couldn't find partition host 1");
	ut_assert_console_end();

	/* nothing was created on the device which is there */
	ut_assertok(run_command("fatls host 0", 0));
	ut_assertok(check_summary(uts, 0, 0));

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatmkdir_baddev_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that fatmkdir shows its usage message when it cannot go on */
static int cmd_test_fatmkdir_usage_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));

	/* none of the three arguments has a default */
	ut_asserteq(1, run_command("fatmkdir host 0", 0));
	ut_assertok(check_usage(uts));

	/* and there is nothing to give beyond the directory */
	ut_asserteq(1, run_command("fatmkdir host 0 docs extra", 0));
	ut_assertok(check_usage(uts));

	/* neither command line reaches the filesystem */
	ut_assertok(run_command("fatls host 0", 0));
	ut_assertok(check_summary(uts, 0, 0));

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatmkdir_usage_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that fatmkdir refuses an option, since it has none */
static int cmd_test_fatmkdir_badopt_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_image(uts));

	/*
	 * an option is refused even where the three arguments it needs are
	 * not all there, since the check comes before the handler runs
	 */
	ut_asserteq(1, run_command("fatmkdir -x host 0", 0));
	ut_assertok(check_usage(uts));

	/* a directory which looks like an option is still a directory */
	ut_assertok(run_command("fatmkdir host 0 -x", 0));
	ut_assert_console_end();

	ut_assertok(run_command("fatls host 0", 0));
	ut_assert_nextline("            -x/");
	ut_assertok(check_summary(uts, 0, 1));

	ut_assertok(run_command("fatrm host 0 -x", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_fatmkdir_badopt_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });
