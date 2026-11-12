// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for VBE device tree fix-ups
 *
 * Copyright 2022 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <dm/ofnode.h>
#include <linux/libfdt.h>
#include <test/test.h>
#include <test/ut.h>
#include "bootstd_common.h"

/*
 * Basic test of reading nvdata and updating a fwupd node in the device tree
 * This test works when called from test_vbe.py and it must use the flat tree,
 * since it reads the working FDT, which is flat.
 */
static int vbe_test_fixup_norun(struct unit_test_state *uts)
{
	ofnode chosen;
	oftree tree;
	int size;

	tree = oftree_from_fdt(working_fdt);
	ut_assert(oftree_valid(tree));

	chosen = oftree_path(tree, "/chosen");
	ut_assert(ofnode_valid(chosen));

	/* ignore if this test is run on its own */
	if (!ofnode_read_prop(chosen, "rng-seed", &size))
		return 0;

	/*
	 * check the things set up for the FIT in test_vbe.py: the 'seed'
	 * request comes after 'random', so its size is used
	 */
	ut_asserteq(0x20, size);
	ut_assertnonnull(ofnode_read_prop(chosen, "kaslr-seed", &size));
	ut_asserteq(8, size);

	/* the request nodes are not copied */
	ut_assert(!ofnode_valid(ofnode_find_subnode(chosen, "random")));
	ut_assert(!ofnode_valid(ofnode_find_subnode(chosen, "seed")));
	ut_assert(!ofnode_valid(ofnode_find_subnode(chosen, "notes")));

	return 0;
}
BOOTSTD_TEST(vbe_test_fixup_norun, UTF_DM | UTF_SCAN_FDT | UTF_FLAT_TREE |
	     UTF_MANUAL);
