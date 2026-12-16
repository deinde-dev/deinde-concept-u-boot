// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the uuid and guid commands
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <env.h>
#include <linux/ctype.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* Number of characters in a UUID string, not counting the terminator */
#define UUID_LEN	36

/* Environment variable the tests ask the commands to write */
#define UUID_VAR	"cmd_test_uuid"

/**
 * check_uuid() - check that a string is a random UUID of the given flavour
 *
 * Both commands produce the same 16 random bytes. The GUID form writes the
 * first three fields little-endian, which moves the version nibble from the
 * start of the third group to the third character of it.
 *
 * @uts: test state
 * @str: string to check
 * @guid: true for the GUID form, false for the UUID form
 * Return: 0 if OK, 1 on failure
 */
static int check_uuid(struct unit_test_state *uts, const char *str, bool guid)
{
	int i;

	ut_asserteq(UUID_LEN, strlen(str));
	for (i = 0; i < UUID_LEN; i++) {
		if (i == 8 || i == 13 || i == 18 || i == 23)
			ut_asserteq('-', str[i]);
		else
			ut_assert(isxdigit(str[i]) && !isupper(str[i]));
	}

	/* Version 4, which says that the rest of the bits are random */
	ut_asserteq('4', str[guid ? 16 : 14]);

	/* The variant, which RFC 4122 holds in the top bits of byte 8 */
	ut_assertnonnull(strchr("89ab", str[19]));

	return 0;
}

/* Generate a UUID and show it */
static int cmd_test_uuid_base(struct unit_test_state *uts)
{
	char first[UUID_LEN + 1];

	ut_assertok(run_command("uuid", 0));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_assertok(check_uuid(uts, uts->actual_str, false));
	ut_assert_console_end();

	/* Each one is different, since every bit but the version is random */
	strcpy(first, uts->actual_str);
	ut_assertok(run_command("uuid", 0));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_assertok(check_uuid(uts, uts->actual_str, false));
	ut_assert(strcmp(first, uts->actual_str));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_uuid_base, UTF_CONSOLE);

/* Generate a GUID, whose first three fields are the other way round */
static int cmd_test_uuid_guid(struct unit_test_state *uts)
{
	ut_assertok(run_command("guid", 0));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_assertok(check_uuid(uts, uts->actual_str, true));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_uuid_guid, UTF_CONSOLE);

/* With a variable named, the value goes there and nothing is shown */
static int cmd_test_uuid_var(struct unit_test_state *uts)
{
	const char *val;

	ut_assertok(run_commandf("uuid %s", UUID_VAR));
	ut_assert_console_end();
	val = env_get(UUID_VAR);
	ut_assertnonnull(val);
	ut_assertok(check_uuid(uts, val, false));

	ut_assertok(run_commandf("guid %s", UUID_VAR));
	ut_assert_console_end();
	val = env_get(UUID_VAR);
	ut_assertnonnull(val);
	ut_assertok(check_uuid(uts, val, true));

	ut_assertok(env_set(UUID_VAR, NULL));

	return 0;
}
CMD_TEST(cmd_test_uuid_var, UTF_CONSOLE);

/* A name the environment refuses makes the command fail */
static int cmd_test_uuid_badname(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("uuid a=b", 0));
	ut_assert_nextlinen("## Error: illegal character '='");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_uuid_badname, UTF_CONSOLE);

/* Each command accepts at most one variable name */
static int cmd_test_uuid_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("uuid a b", 0));
	ut_assert_nextline(
		"uuid - UUID - generate random Universally Unique Identifier");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("uuid [<varname>]");
	ut_assert_nextline("Argument:");
	ut_assert_nextline("varname: for set result in a environment variable");
	ut_assert_nextline("e.g. uuid uuid_env");
	ut_assert_console_end();

	ut_asserteq(1, run_command("guid a b", 0));
	ut_assert_nextlinen("guid - GUID - generate Globally Unique");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("guid [<varname>]");
	ut_assert_skip_to_line("e.g. guid guid_env");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_uuid_usage, UTF_CONSOLE);
