// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the ini command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <env.h>
#include <errno.h>
#include <malloc.h>
#include <mapmem.h>
#include <linux/string.h>
#include <asm/global_data.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/*
 * Address the file is written to. A board with no default load address
 * leaves CONFIG_SYS_LOAD_ADDR at 0 and qemu-arm-sbsa has no memory below
 * 4GB, so each test checks this against the start of memory.
 */
#define INI_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0x11000)

/* Size of the line buffer in cmd/ini.c, which holds one line of the file */
#define INI_MAX_LINE	200

/* First line of the usage message, too long to write out in one line */
#define USAGE_FIRST	"ini - parse an ini file in memory and merge the " \
			"specified section into the env"

/* A file with two sections, each holding a pair the tests look for */
static const char ini_file[] =
	"; two sections\n"
	"\n"
	"[board]\n"
	"initest_a = rev-c\n"
	"\n"
	"[net]\n"
	"initest_b = 192.0.2.60\n";

/*
 * Write @text into memory and parse @section out of it. Uses cmd_process()
 * so that the command's own return value comes back: hush turns anything
 * non-zero into 1 and the command returns a line number.
 */
static int run_ini(const char *section, const char *text)
{
	char addr_str[20], size_str[20];
	char *const argv[] = {"ini", (char *)section, addr_str, size_str};
	int repeatable = 1;
	int len = strlen(text);
	void *buf;

	buf = map_sysmem(INI_ADDR, len);
	memcpy(buf, text, len);
	unmap_sysmem(buf);

	snprintf(addr_str, sizeof(addr_str), "%lx", INI_ADDR);
	snprintf(size_str, sizeof(size_str), "%x", len);

	return cmd_process(0, ARRAY_SIZE(argv), argv, &repeatable, NULL);
}

/* Forget the variables the tests import */
static void clear_vars(void)
{
	env_set("initest_a", NULL);
	env_set("initest_b", NULL);
	env_set("initest_c", NULL);
}

/* Copy what a variable holds, or NULL where it is not set */
static char *save_var(const char *name)
{
	const char *val = env_get(name);

	return val ? strdup(val) : NULL;
}

/* Put a variable back to what save_var() recorded and free the copy */
static void restore_var(const char *name, char *copy)
{
	env_set(name, copy);
	free(copy);
}

/* Test importing one section of a file, leaving the other alone */
static int cmd_test_ini_base(struct unit_test_state *uts)
{
	if (gd->ram_base > INI_ADDR)
		return -EAGAIN;
	clear_vars();

	ut_assertok(run_ini("board", ini_file));
	ut_assert_nextline("ini: Imported initest_a as rev-c");
	ut_assert_console_end();
	ut_asserteq_str("rev-c", env_get("initest_a"));
	ut_assertnull(env_get("initest_b"));

	/* the other section is imported only when it is asked for */
	ut_assertok(run_ini("net", ini_file));
	ut_assert_nextline("ini: Imported initest_b as 192.0.2.60");
	ut_assert_console_end();
	ut_asserteq_str("192.0.2.60", env_get("initest_b"));

	/* the section name is matched exactly, so nothing is imported */
	clear_vars();
	ut_assertok(run_ini("Board", ini_file));
	ut_assert_console_end();
	ut_assertnull(env_get("initest_a"));

	clear_vars();

	return 0;
}
CMD_TEST(cmd_test_ini_base, UTF_CONSOLE);

/* Test the forms a line of the file can take */
static int cmd_test_ini_format(struct unit_test_state *uts)
{
	static const char text[] =
		"; a comment\n"
		"# another comment\n"
		"[board]\n"
		"initest_a: 0123456789\n"
		"initest_b = \"a value\"\n"
		"initest_c =   keep me   ; trailing comment\n";

	if (gd->ram_base > INI_ADDR)
		return -EAGAIN;
	clear_vars();

	ut_assertok(run_ini("board", text));

	/* a ':' separates a name from its value, as '=' does */
	ut_assert_nextline("ini: Imported initest_a as 0123456789");

	/* double quotes around a value are dropped */
	ut_assert_nextline("ini: Imported initest_b as a value");

	/* space around the value goes, as does a comment after it */
	ut_assert_nextline("ini: Imported initest_c as keep me");
	ut_assert_console_end();

	ut_asserteq_str("0123456789", env_get("initest_a"));
	ut_asserteq_str("a value", env_get("initest_b"));
	ut_asserteq_str("keep me", env_get("initest_c"));

	clear_vars();

	return 0;
}
CMD_TEST(cmd_test_ini_format, UTF_CONSOLE);

/* Test that a value which is empty deletes the variable */
static int cmd_test_ini_empty(struct unit_test_state *uts)
{
	static const char text[] = "[board]\ninitest_a =\n";

	if (gd->ram_base > INI_ADDR)
		return -EAGAIN;
	clear_vars();

	ut_assertok(env_set("initest_a", "rev-c"));
	ut_assertok(run_ini("board", text));
	ut_assert_nextline("ini: Imported initest_a as ");
	ut_assert_console_end();
	ut_assertnull(env_get("initest_a"));

	return 0;
}
CMD_TEST(cmd_test_ini_empty, UTF_CONSOLE);

/* Test the address and the size coming from the environment */
static int cmd_test_ini_default(struct unit_test_state *uts)
{
	char *old_load, *old_size;
	void *buf;
	int len;

	if (gd->ram_base > INI_ADDR)
		return -EAGAIN;
	clear_vars();

	/* other tests read both of these, so put them back at the end */
	old_load = save_var("loadaddr");
	old_size = save_var("filesize");

	len = strlen(ini_file);
	buf = map_sysmem(INI_ADDR, len);
	memcpy(buf, ini_file, len);
	unmap_sysmem(buf);

	ut_assertok(env_set_hex("loadaddr", INI_ADDR));
	ut_assertok(env_set_hex("filesize", len));

	/* with neither argument both come from the environment */
	ut_assertok(run_command("ini board", 0));
	ut_assert_nextline("ini: Imported initest_a as rev-c");
	ut_assert_console_end();

	/* with an address only, the size still comes from there */
	ut_assertok(env_set("initest_a", NULL));
	ut_assertok(run_commandf("ini board %lx", INI_ADDR));
	ut_assert_nextline("ini: Imported initest_a as rev-c");
	ut_assert_console_end();

	restore_var("loadaddr", old_load);
	restore_var("filesize", old_size);
	clear_vars();

	return 0;
}
CMD_TEST(cmd_test_ini_default, UTF_CONSOLE);

/* Test that a malformed line is reported by number but imports the rest */
static int cmd_test_ini_error(struct unit_test_state *uts)
{
	static const char text[] =
		"[board]\n"
		"initest_a = rev-c\n"
		"this line has no equals sign\n"
		"initest_b = 192.0.2.60\n";
	static const char unclosed[] =
		"[board\n"
		"initest_a = rev-c\n";

	if (gd->ram_base > INI_ADDR)
		return -EAGAIN;
	clear_vars();

	/* the third line is the bad one, and the fourth is imported anyway */
	ut_asserteq(3, run_ini("board", text));
	ut_assert_nextline("ini: Imported initest_a as rev-c");
	ut_assert_nextline("ini: Imported initest_b as 192.0.2.60");
	ut_assert_console_end();
	ut_asserteq_str("192.0.2.60", env_get("initest_b"));

	/*
	 * a section heading with no ']' is reported in the same way, and the
	 * pair below it belongs to no section
	 */
	clear_vars();
	ut_asserteq(1, run_ini("board", unclosed));
	ut_assert_console_end();
	ut_assertnull(env_get("initest_a"));

	clear_vars();

	return 0;
}
CMD_TEST(cmd_test_ini_error, UTF_CONSOLE);

/* Test that a line longer than the buffer is cut rather than overrunning it */
static int cmd_test_ini_long(struct unit_test_state *uts)
{
	const char *name = "initest_a = ";
	const char *val;
	char text[INI_MAX_LINE * 2];
	int len, vlen, i;

	if (gd->ram_base > INI_ADDR)
		return -EAGAIN;
	clear_vars();

	/* one line far longer than the buffer, holding nothing but 'a' */
	len = snprintf(text, sizeof(text), "[board]\n%s", name);
	memset(text + len, 'a', sizeof(text) - len - 2);
	text[sizeof(text) - 2] = '\n';
	text[sizeof(text) - 1] = '\0';

	ut_assertok(run_ini("board", text));
	console_record_reset();

	/* the line is cut to fit the buffer, with room for the terminator */
	val = env_get("initest_a");
	ut_assertnonnull(val);
	vlen = strlen(val);
	ut_asserteq(INI_MAX_LINE - 1 - strlen(name), vlen);
	for (i = 0; i < vlen; i++)
		ut_asserteq('a', val[i]);

	clear_vars();

	return 0;
}
CMD_TEST(cmd_test_ini_long, UTF_CONSOLE);

/* Test the usage message and the two ways of reaching it */
static int cmd_test_ini_usage(struct unit_test_state *uts)
{
	char *old_load;

	/* the section name is required */
	ut_asserteq(1, run_command("ini", 0));
	ut_assert_nextline(USAGE_FIRST);
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("ini section [[file-address] file-size]");
	ut_assert_console_end();

	/* with no address in the environment the command says so */
	old_load = save_var("loadaddr");
	ut_assertok(env_set("loadaddr", NULL));
	ut_asserteq(1, run_command("ini board", 0));
	ut_assert_nextline("ini: loadaddr/filesize not set");
	restore_var("loadaddr", old_load);
	console_record_reset();

	/* an option the command does not have is refused before it runs */
	ut_asserteq(1, run_commandf("ini -x board %lx 10", INI_ADDR));
	ut_assert_nextline(USAGE_FIRST);

	/* the rest is the usage message, which is checked above */
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_ini_usage, UTF_CONSOLE);
