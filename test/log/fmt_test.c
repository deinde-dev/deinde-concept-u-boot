// SPDX-License-Identifier: GPL-2.0+
/*
 * Test of log messages with different types of format string
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <console.h>
#include <log.h>
#include <asm/global_data.h>
#include <test/log.h>
#include <test/test.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/* 64 characters */
#define STR64	"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-+"

/* Check formats which are compressed with CONFIG_PRINTF_PACK, or are not */
static int log_test_fmt(struct unit_test_state *uts)
{
	const char *ptr = "ptr %d\n";
	int log_level = gd->default_log_level;
	int log_fmt = gd->log_fmt;

	gd->log_fmt = 1 << LOGF_MSG;
	gd->default_log_level = LOGL_INFO;

	/* literals, which are compressed */
	log_info("no args\n");
	log_err("%s: %d %lx\n", "literal", 123, 0xabcUL);

	/* these do not fit in the space for a compressed string */
	log_info(STR64 STR64 STR64 STR64 "%d\n", 45);

	/* formats which are not literals */
	log_info(ptr, 67);
	log_info(log_level == -1 ? "yes %d\n" : "no %d\n", 89);

	/* continue a message, switching between the two */
	log_info("start %d", 1);
	log_cont(ptr, 2);
	log_info(log_level == -1 ? "yes" : "no");
	log_cont(" cont %d", 3);
	log_cont(" end\n");

	/* this one is dropped */
	log(LOGC_TEST, LOGL_DEBUG, "dropped %d\n", 4);

	/* check messages from before logging is ready, except for the last one */
	gd->flags &= ~GD_FLG_LOG_READY;
	log_err("early %d\n", 5);
	log_err(ptr, 6);
	log(LOGC_TEST, LOGL_DEBUG_IO, "early dropped %d\n", 7);
	gd->flags |= GD_FLG_LOG_READY;

	gd->default_log_level = log_level;
	gd->log_fmt = log_fmt;

	ut_assert_nextline("no args");
	ut_assert_nextline("literal: 123 abc");
	ut_assert_nextline(STR64 STR64 STR64 STR64 "45");
	ut_assert_nextline("ptr 67");
	ut_assert_nextline("no 89");
	ut_assert_nextline("start 1ptr 2");
	ut_assert_nextline("no cont 3 end");
	ut_assert_nextline("early 5");
	ut_assert_nextline("ptr 6");
	ut_assert_console_end();

	return 0;
}
LOG_TEST_FLAGS(log_test_fmt, UTF_CONSOLE);
