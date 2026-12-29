// SPDX-License-Identifier: GPL-2.0+
/*
 * Unit tests for event handling
 *
 * Copyright 2021 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <event.h>
#include <log.h>
#include <test/common.h>
#include <test/test.h>
#include <test/ut.h>

struct test_state {
	struct udevice *dev;
	int val;
};

static bool called;

static int h_adder(void *ctx, struct event *event)
{
	struct event_data_test *data = &event->data->test;
	struct test_state *test_state = ctx;

	test_state->val += data->signal;

	return 0;
}

static int h_adder_simple(void)
{
	called = true;

	return 0;
}
EVENT_SPY_SIMPLE(EVT_TEST, h_adder_simple);

static int test_event_base(struct unit_test_state *uts)
{
	struct test_state state;
	int signal;

	state.val = 12;
	ut_assertok(event_register("wibble", EVT_TEST, h_adder, &state));

	signal = 17;

	/* Check that the handler is called */
	ut_assertok(event_notify(EVT_TEST, &signal));
	ut_asserteq(12 + 17, state.val);

	return 0;
}
COMMON_TEST(test_event_base, 0);

static int test_event_simple(struct unit_test_state *uts)
{
	called = false;

	/* Check that the handler is called */
	ut_assertok(event_notify_null(EVT_TEST));
	ut_assert(called);

	return 0;
}
COMMON_TEST(test_event_simple, 0);

static int h_count(void *ctx, struct event *event)
{
	struct test_state *test_state = ctx;

	test_state->val++;

	return 0;
}

static int h_fail(void *ctx, struct event *event)
{
	return -EINVAL;
}

/* Test that an error from a spy is reported, along with the spy's name */
static int test_event_fail(struct unit_test_state *uts)
{
	struct test_state state = {};

	/* the second spy fails, so the third is not called */
	ut_assertok(event_register("first", EVT_TEST, h_count, &state));
	ut_assertok(event_register("second", EVT_TEST, h_fail, NULL));
	ut_assertok(event_register("third", EVT_TEST, h_count, &state));

	ut_asserteq(-EINVAL, event_notify_null(EVT_TEST));
	ut_asserteq(1, state.val);
	if (IS_ENABLED(CONFIG_EVENT_DEBUG)) {
		ut_assert_skip_to_linen("event 1/test: spy 'second' failed (err=-22");
		ut_assert_console_end();
	}

	return 0;
}
COMMON_TEST(test_event_fail, UTF_CONSOLE);

/* Test the messages shown when an event is sent */
static int test_event_trace(struct unit_test_state *uts)
{
	struct test_state state = {};
	int ret;

	/* the messages are shown by CONFIG_EVENT_TRACE or a high log level */
	if (!IS_ENABLED(CONFIG_CMD_LOG) || _LOG_MAX_LEVEL < LOGL_DEBUG)
		return -EAGAIN;

	ut_assertok(event_register("wibble", EVT_TEST, h_count, &state));

	ut_assertok(run_command("log format m", 0));
	ut_assertok(run_command("log filter-add -c event -l debug", 0));
	ret = event_notify_null(EVT_TEST);
	ut_assertok(run_command("log filter-remove -a", 0));
	ut_assertok(run_command("log format default", 0));
	ut_assertok(ret);

	ut_assert_nextline("event 1/%s", event_type_name(EVT_TEST));
	ut_assert_nextline("- spy '%s'",
			   IS_ENABLED(CONFIG_EVENT_DEBUG) ? "h_adder_simple" : "?");
	ut_assert_nextline("- spy 'wibble'");
	ut_assert_console_end();

	return 0;
}
COMMON_TEST(test_event_trace, UTF_CONSOLE);

#ifdef CONFIG_SANDBOX
static int h_probe(void *ctx, struct event *event)
{
	struct test_state *test_state = ctx;

	test_state->dev = event->data->dm.dev;
	switch (event->type) {
	case EVT_DM_PRE_PROBE:
		test_state->val |= 1;
		break;
	case EVT_DM_POST_PROBE:
		test_state->val |= 2;
		break;
	default:
		break;
	}

	return 0;
}

static int test_event_probe(struct unit_test_state *uts)
{
	struct test_state state;
	struct udevice *dev;

	if (!IS_ENABLED(CONFIG_SANDBOX))
		return -EAGAIN;

	state.val = 0;
	ut_assertok(event_register("pre", EVT_DM_PRE_PROBE, h_probe, &state));
	ut_assertok(event_register("post", EVT_DM_POST_PROBE, h_probe, &state));

	/* Probe a device */
	ut_assertok(uclass_first_device_err(UCLASS_TEST_FDT, &dev));

	/* Check that the handler is called */
	ut_asserteq(3, state.val);

	return 0;
}
COMMON_TEST(test_event_probe, UTF_DM | UTF_SCAN_FDT);
#endif /* SANDBOX */
