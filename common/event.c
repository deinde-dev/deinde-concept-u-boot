// SPDX-License-Identifier: GPL-2.0+
/*
 * Events provide a general-purpose way to react to / subscribe to changes
 * within U-Boot
 *
 * Copyright 2021 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	LOGC_EVENT

/* Show all the log_debug() messages in this file */
#if IS_ENABLED(CONFIG_EVENT_TRACE)
#define LOG_DEBUG
#endif

#include <event.h>
#include <event_internal.h>
#include <hang.h>
#include <log.h>
#include <linker_lists.h>
#include <malloc.h>
#include <asm/global_data.h>
#include <linux/errno.h>
#include <linux/list.h>
#include <relocate.h>

DECLARE_GLOBAL_DATA_PTR;

#if IS_ENABLED(CONFIG_EVENT_DEBUG)
const char *const type_name[] = {
	"none",
	"test",

	/* Events related to driver model */
	"dm_post_init_f",
	"dm_post_init_r",
	"dm_pre_probe",
	"dm_post_probe",
	"dm_pre_remove",
	"dm_post_remove",

	/* init hooks */
	"misc_init_f",
	"fsp_init_f",
	"board_early_init_f",
	"board_postclk_init",
	"dtb_reselect",
	"mach_cpu_init",
	"console_ready",
	"show_cpu_info",
	"show_ram_info",
	"show_board_info",
	"dram_banks",
	"ram_top",
	"reserve_board",
	"board_early_init_r",
	"power_init",
	"settings_r",
	"misc_init_r",
	"board_late_init",
	"last_stage_init",

	/* Fpga load hook */
	"fpga_load",

	/* fdt hooks */
	"ft_fixup_f",
	"ft_fixup",

	/* main loop events */
	"main_loop",

	/* post preboot events */
	"post_preboot",

	"bootcmd",

	/* booting */
	"boot_os_addr",
	"boot_os_prep",
	"bootm_final",

	/* livetree has been built */
	"of_live_built",

	/* rng-seed for the OS devicetree */
	"rng_seed",
};

_Static_assert(ARRAY_SIZE(type_name) == EVT_COUNT, "event type_name size");

const char *event_type_name(enum event_t type)
{
	if (type < ARRAY_SIZE(type_name))
		return type_name[type];
	else
		return "(unknown)";
}
#endif

/**
 * spy_failed() - Report the spy which returned an error
 *
 * This shows nothing unless CONFIG_EVENT_DEBUG is enabled, since otherwise the
 * names are not available
 *
 * @ev: Event which was sent
 * @id: ID of the spy which failed
 * @err: Error returned by the spy
 */
static void spy_failed(struct event *ev, const char *id, int err)
{
	if (IS_ENABLED(CONFIG_EVENT_DEBUG))
		printf("event %x/%s: spy '%s' failed (err=%dE)\n", ev->type,
		       event_type_name(ev->type), id, err);
}

static int notify_static(struct event *ev)
{
	struct evspy_info *spy = ll_entry_start(struct evspy_info, evspy_info);
	struct evspy_info *end = ll_entry_end(struct evspy_info, evspy_info);

	for (; spy < end; spy++) {
		if (spy->type == ev->type) {
			int ret;

			log_debug("- spy '%s'\n", event_spy_id(spy));
			if (spy->flags & EVSPYF_SIMPLE) {
				const struct evspy_info_simple *simple;

				simple = (struct evspy_info_simple *)spy;
				ret = simple->func();
			} else {
				ret = spy->func(NULL, ev);
			}

			/*
			 * TODO: Handle various return codes to
			 *
			 * - claim an event (no others will see it)
			 * - return an error from the event
			 */
			if (ret) {
				spy_failed(ev, event_spy_id(spy), ret);
				return log_msg_ret("spy", ret);
			}
		}
	}

	return 0;
}

static int notify_dynamic(struct event *ev)
{
	struct event_state *state = gd_event_state();
	struct event_spy *spy, *next;

	list_for_each_entry_safe(spy, next, &state->spy_head, sibling_node) {
		if (spy->type == ev->type) {
			int ret;

			log_debug("- spy '%s'\n", spy->id);
			ret = spy->func(spy->ctx, ev);

			/*
			 * TODO: Handle various return codes to
			 *
			 * - claim an event (no others will see it)
			 * - return an error from the event
			 */
			if (ret) {
				spy_failed(ev, spy->id, ret);
				return log_msg_ret("spy", ret);
			}
		}
	}

	return 0;
}

int _event_notify(enum event_t type, void *data)
{
	struct event event = {
		.type	= type,
		.data	= data,
	};
	int ret;

	log_debug("event %x/%s\n", type, event_type_name(type));
	ret = notify_static(&event);
	if (ret)
		return log_msg_ret("sta", ret);

	if (IS_ENABLED(CONFIG_EVENT_DYNAMIC)) {
		ret = notify_dynamic(&event);
		if (ret)
			return log_msg_ret("dyn", ret);
	}

	return 0;
}

int _event_notify_null(enum event_t type)
{
	return _event_notify(type, NULL);
}

void _event_notify_init(enum event_t type)
{
	if (_event_notify_null(type)) {
		printf("event %x/%s failed\n", type, event_type_name(type));
		hang();
	}
}

void event_show_spy_list(void)
{
	struct evspy_info *start =
		ll_entry_start(struct evspy_info, evspy_info);
	const int n_ents = ll_entry_count(struct evspy_info, evspy_info);
	struct evspy_info *spy;
	const int size = sizeof(ulong) * 2;

	printf("Seq  %-24s  %*s  %s\n", "Type", size, "Function", "ID");
	for (spy = start; spy != start + n_ents; spy++) {
		printf("%3x  %-3x %-20s  %*p  %s\n", (uint)(spy - start),
		       spy->type, event_type_name(spy->type), size, spy->func,
		       event_spy_id(spy));
	}
}

#if IS_ENABLED(CONFIG_EVENT_DYNAMIC)
static void spy_free(struct event_spy *spy)
{
	list_del(&spy->sibling_node);
	free(spy);
}

int _event_register(const char *id, enum event_t type, event_handler_t func,
		    void *ctx)
{
	struct event_state *state = gd_event_state();
	struct event_spy *spy;

	spy = malloc(sizeof(*spy));
	if (!spy)
		return log_msg_ret("alloc", -ENOMEM);

	spy->id = id;
	spy->type = type;
	spy->func = func;
	spy->ctx = ctx;
	list_add_tail(&spy->sibling_node, &state->spy_head);

	return 0;
}

int event_uninit(void)
{
	struct event_state *state = gd_event_state();
	struct event_spy *spy, *next;

	list_for_each_entry_safe(spy, next, &state->spy_head, sibling_node)
		spy_free(spy);

	return 0;
}

int event_init(void)
{
	struct event_state *state = gd_event_state();

	INIT_LIST_HEAD(&state->spy_head);

	return 0;
}
#endif /* EVENT_DYNAMIC */
