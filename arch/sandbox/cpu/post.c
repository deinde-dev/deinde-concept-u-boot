// SPDX-License-Identifier: GPL-2.0+
/*
 * Power-on Self Test support for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <os.h>
#include <post.h>

/*
 * Sandbox has no register which survives a reset, so the POST word is held in
 * normal memory. A test which asks for a reboot therefore starts again from
 * the beginning of the list rather than where it left off.
 */
static ulong post_word;

ulong post_word_load(void)
{
	return post_word;
}

void post_word_store(ulong value)
{
	post_word = value;
}

unsigned long post_time_ms(unsigned long base)
{
	return os_get_nsec() / 1000000 - base;
}
