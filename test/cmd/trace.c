// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the trace command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <env.h>
#include <errno.h>
#include <malloc.h>
#include <trace.h>
#include <asm/global_data.h>
#include <linux/string.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/*
 * Where the function and call lists are written. A board with no default load
 * address leaves CONFIG_SYS_LOAD_ADDR at 0 and qemu-arm-sbsa has no memory
 * below 4GB, so each test checks this against the start of memory
 */
#define TRACE_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0xb000)

/* Room for a list, which is a header followed by one record per entry */
#define TRACE_SIZE	0x1000

/* Size of the header on its own, which is all a list holds with no records */
#define HDR_SIZE	0x20

/*
 * Whether the build records function calls. That needs instrumentation, which
 * comes from the FTRACE=1 make option rather than from a CONFIG, so the tests
 * which assert on the amount of data collected cannot check it with
 * IS_ENABLED()
 */
#ifdef FTRACE
#define HAVE_FTRACE	1
#else
#define HAVE_FTRACE	0
#endif

/**
 * save_env() - Take a copy of an environment variable
 *
 * @uts: Test state
 * @name: Name of the variable to save
 * @savedp: Returns a copy of the value, or NULL if it is unset
 * Return: 0 if OK, 1 on failure
 */
static int save_env(struct unit_test_state *uts, const char *name,
		    char **savedp)
{
	const char *val = env_get(name);

	*savedp = NULL;
	if (val) {
		*savedp = strdup(val);
		ut_assertnonnull(*savedp);
	}

	return 0;
}

/* Test that the statistics are shown */
static int cmd_test_trace_base(struct unit_test_state *uts)
{
	/* the counts are zero only where no calls are recorded */
	if (HAVE_FTRACE)
		return -EAGAIN;

	ut_assertok(run_command("trace stats", 0));
	ut_assert_nextline(
		"Warning: make U-Boot with FTRACE to enable function instrumenting.");
	ut_assert_nextline("You will likely get zeroed data here");

	/* the number of function sites depends on the size of the build */
	ut_assert_skip_to_line("              0 function calls");
	ut_assert_nextline("              0 untracked function calls");
	ut_assert_nextline("              0 traced function calls");
	ut_assert_nextline("              0 maximum observed call depth");
	ut_assert_nextline("%15d call depth limit",
			   CONFIG_TRACE_CALL_DEPTH_LIMIT);
	ut_assert_nextline("              0 calls not traced due to depth");

	/* the buffer address and the number of records it holds vary */
	ut_assert_skip_to_linen("trace buffer ");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_trace_base, UTF_CONSOLE);

/* Test that tracing can be paused and resumed */
static int cmd_test_trace_pause(struct unit_test_state *uts)
{
	ut_assertok(run_command("trace pause", 0));
	ut_assert_console_end();

	ut_assertok(run_command("trace resume", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_trace_pause, UTF_CONSOLE);

/* Test dumping the function list into a buffer */
static int cmd_test_trace_funclist(struct unit_test_state *uts)
{
	char *old_base, *old_size, *old_offset;

	/* a recorded trace has more function data than the buffer holds */
	if (gd->ram_base > TRACE_ADDR || HAVE_FTRACE)
		return -EAGAIN;

	ut_assertok(save_env(uts, "profbase", &old_base));
	ut_assertok(save_env(uts, "profsize", &old_size));
	ut_assertok(save_env(uts, "profoffset", &old_offset));

	ut_assertok(run_commandf("trace funclist %lx %x", TRACE_ADDR,
				 TRACE_SIZE));
	ut_assert_nextlinen("Function trace dumped to ");
	ut_assert_console_end();

	/* the command records where it put the list, for the next dump */
	ut_asserteq(TRACE_ADDR, env_get_hex("profbase", 0));
	ut_asserteq(TRACE_SIZE, env_get_hex("profsize", 0));
	ut_asserteq(HDR_SIZE, env_get_hex("profoffset", 0));

	/* with no arguments the buffer comes from those variables */
	ut_assertok(run_command("trace funclist", 0));
	ut_assert_nextline("Function trace dumped to %08lx, size %#x",
			   TRACE_ADDR + HDR_SIZE, HDR_SIZE);
	ut_assert_console_end();
	ut_asserteq(HDR_SIZE * 2, env_get_hex("profoffset", 0));

	ut_assertok(env_set("profbase", old_base));
	ut_assertok(env_set("profsize", old_size));
	ut_assertok(env_set("profoffset", old_offset));
	free(old_base);
	free(old_size);
	free(old_offset);

	return 0;
}
CMD_TEST(cmd_test_trace_funclist, UTF_CONSOLE);

/* Test dumping the call list into a buffer */
static int cmd_test_trace_calls(struct unit_test_state *uts)
{
	char *old_base, *old_size, *old_offset;

	/* a recorded trace has more call data than the buffer holds */
	if (gd->ram_base > TRACE_ADDR || HAVE_FTRACE)
		return -EAGAIN;

	ut_assertok(save_env(uts, "profbase", &old_base));
	ut_assertok(save_env(uts, "profsize", &old_size));
	ut_assertok(save_env(uts, "profoffset", &old_offset));

	ut_assertok(run_commandf("trace calls %lx %x", TRACE_ADDR,
				 TRACE_SIZE));
	ut_assert_nextlinen("Call list dumped to ");
	ut_assert_console_end();

	ut_asserteq(TRACE_ADDR, env_get_hex("profbase", 0));
	ut_asserteq(TRACE_SIZE, env_get_hex("profsize", 0));
	ut_asserteq(HDR_SIZE, env_get_hex("profoffset", 0));

	ut_assertok(env_set("profbase", old_base));
	ut_assertok(env_set("profsize", old_size));
	ut_assertok(env_set("profoffset", old_offset));
	free(old_base);
	free(old_size);
	free(old_offset);

	return 0;
}
CMD_TEST(cmd_test_trace_calls, UTF_CONSOLE);

/* Test that a buffer too small for the list is reported */
static int cmd_test_trace_truncated(struct unit_test_state *uts)
{
	char *old_base, *old_size, *old_offset;

	ut_assertok(save_env(uts, "profbase", &old_base));
	ut_assertok(save_env(uts, "profsize", &old_size));
	ut_assertok(save_env(uts, "profoffset", &old_offset));

	/*
	 * With the variables unset the buffer is empty, so not even the
	 * header fits. Nothing is written, since the amount used is the
	 * smaller of what is needed and what is available
	 */
	ut_assertok(env_set("profbase", NULL));
	ut_assertok(env_set("profsize", NULL));
	ut_assertok(env_set("profoffset", NULL));

	ut_assertok(run_command("trace calls", 0));

	/* the number of bytes needed depends on what the build has recorded */
	if (IS_ENABLED(CONFIG_CMD_ERR_MSG))
		ut_assert_nextlinen("Error: truncated (");
	ut_assert_nextline("Call list dumped to 00000000, size 0x0");
	ut_assert_console_end();

	ut_assertok(env_set("profbase", old_base));
	ut_assertok(env_set("profsize", old_size));
	ut_assertok(env_set("profoffset", old_offset));
	free(old_base);
	free(old_size);
	free(old_offset);

	return 0;
}
CMD_TEST(cmd_test_trace_truncated, UTF_CONSOLE);

/* Test that the trace can be wiped */
static int cmd_test_trace_wipe(struct unit_test_state *uts)
{
	/* make sure tracing is enabled, whatever an earlier test left behind */
	ut_assertok(run_command("trace resume", 0));

	ut_assertok(run_command("trace wipe", 0));
	ut_assert_nextline("trace: initialized, enabled");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_trace_wipe, UTF_CONSOLE);

/* Test that a missing or unknown sub-command shows the usage message */
static int cmd_test_trace_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("trace", 0));
	ut_assert_nextline("trace - trace utility commands");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline(
		"trace stats                        - display tracing statistics");
	ut_assert_skip_to_linen("trace calls ");
	ut_assert_console_end();

	ut_asserteq(1, run_command("trace zz", 0));
	ut_assert_nextline("trace - trace utility commands");
	ut_assert_skip_to_linen("trace calls ");
	ut_assert_console_end();

	/*
	 * An option is refused by the command framework, which shows the same
	 * message, so this holds whether CMD_ARG_CHECK is enabled or not
	 */
	ut_asserteq(1, run_command("trace -x", 0));
	ut_assert_nextline("trace - trace utility commands");
	ut_assert_skip_to_linen("trace calls ");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_trace_usage, UTF_CONSOLE);
