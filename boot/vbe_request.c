// SPDX-License-Identifier: GPL-2.0
/*
 * Verified Boot for Embedded (VBE) OS request (device tree fixup) functions
 *
 * Copyright 2022 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY LOGC_BOOT

#include <dm.h>
#include <event.h>
#include <image.h>
#include <malloc.h>
#include <rng.h>
#include <dm/ofnode.h>
#include <linux/libfdt.h>

#define VBE_PREFIX		"vbe,"
#define VBE_PREFIX_LEN		(sizeof(VBE_PREFIX) - 1)
#define VBE_MSG_LEN		80
#define VBE_MAX_RAND_SIZE	256

/**
 * typedef vbe_req_func - Handle a request
 *
 * @node: Request node
 * @msg: Returns a message saying why the request cannot be handled
 * Return: 0 if OK, -ve if the request cannot be handled
 */
typedef int (*vbe_req_func)(ofnode node, char *msg);

/**
 * handle_random_req() - Provide random data for a request
 *
 * @node: Request node in /chosen
 * @default_size: Number of bytes to provide if the request has no vbe,size
 *	property, or 0 if it must have one
 * @prop: Property of /chosen to hold the data
 * @msg: Returns a message saying why the data cannot be provided
 * Return: 0 if OK, -ve on error
 */
static int handle_random_req(ofnode node, int default_size, const char *prop,
			     char *msg)
{
	char buf[VBE_MAX_RAND_SIZE];
	struct udevice *dev;
	u32 size;
	int ret;

	if (!IS_ENABLED(CONFIG_DM_RNG)) {
		snprintf(msg, VBE_MSG_LEN, "no random-number generator");
		return -ENOTSUPP;
	}

	if (ofnode_read_u32(node, "vbe,size", &size)) {
		if (!default_size) {
			snprintf(msg, VBE_MSG_LEN, "missing vbe,size");
			return log_msg_ret("byt", -EINVAL);
		}
		size = default_size;
	}
	if (size > VBE_MAX_RAND_SIZE) {
		snprintf(msg, VBE_MSG_LEN, "vbe,size %u exceeds maximum %u",
			 size, VBE_MAX_RAND_SIZE);
		return log_msg_ret("siz", -E2BIG);
	}
	ret = uclass_first_device_err(UCLASS_RNG, &dev);
	if (ret) {
		snprintf(msg, VBE_MSG_LEN,
			 "no random-number generator (err=%d)", ret);
		return log_msg_ret("wr", ret);
	}
	ret = dm_rng_read(dev, buf, size);
	if (ret) {
		snprintf(msg, VBE_MSG_LEN,
			 "cannot read random-number generator (err=%d)", ret);
		return log_msg_ret("rd", ret);
	}
	/*
	 * In a flat tree this moves the request node, but it is not used after
	 * a successful write
	 */
	ret = ofnode_write_prop(ofnode_get_parent(node), prop, buf, size,
				true);
	if (ret) {
		snprintf(msg, VBE_MSG_LEN, "cannot write %s (err=%d)", prop,
			 ret);
		return log_msg_ret("wr", -EINVAL);
	}

	return 0;
}

/* the OS already reads its seeds from these standard properties of /chosen */
static int vbe_req_random_seed(ofnode node, char *msg)
{
	return handle_random_req(node, 0, "rng-seed", msg);
}

static int vbe_req_aslr_rand(ofnode node, char *msg)
{
	u32 size;

	/* kaslr-seed is always 64 bits */
	if (!ofnode_read_u32(node, "vbe,size", &size) && size != sizeof(u64)) {
		snprintf(msg, VBE_MSG_LEN, "vbe,size must be %zu",
			 sizeof(u64));
		return log_msg_ret("asl", -EINVAL);
	}

	return handle_random_req(node, sizeof(u64), "kaslr-seed", msg);
}

static struct vbe_req {
	const char *compat;
	vbe_req_func func;
} vbe_reqs[] = {
	/* provide random data for address space layout randomization */
	{ "aslr-rand", vbe_req_aslr_rand },

	/* generate random data bytes to seed the OS's rand generator */
	{ "random-seed", vbe_req_random_seed },

	/* old name for random-seed */
	{ "random-rand", vbe_req_random_seed },

};

static int vbe_process_request(ofnode node, char *msg)
{
	const char *compat, *req_name;
	int i;

	compat = ofnode_read_string(node, "compatible");
	if (!compat)
		return 0;

	if (strlen(compat) <= VBE_PREFIX_LEN ||
	    strncmp(compat, VBE_PREFIX, VBE_PREFIX_LEN)) {
		snprintf(msg, VBE_MSG_LEN, "not a request");
		return -EINVAL;
	}

	req_name = compat + VBE_PREFIX_LEN; /* drop "vbe," prefix */
	for (i = 0; i < ARRAY_SIZE(vbe_reqs); i++) {
		if (!strcmp(vbe_reqs[i].compat, req_name)) {
			int ret;

			ret = vbe_reqs[i].func(node, msg);
			if (ret)
				return log_msg_ret("req", ret);
			return 0;
		}
	}
	snprintf(msg, VBE_MSG_LEN, "unsupported");

	return -ENOTSUPP;
}

/**
 * bootmeth_vbe_ft_fixup() - Process VBE OS requests and do device tree fixups
 *
 * If there are no images provided, this does nothing and returns 0.
 *
 * @ctx: Context for event
 * @event: Event to process
 * @return 0 if OK, -ve on error
 */
static int bootmeth_vbe_ft_fixup(void *ctx, struct event *event)
{
	const struct event_ft_fixup *fixup = &event->data.ft_fixup;
	const struct bootm_headers *images = fixup->images;
	const void *fit;
	ofnode dest_parent;
	int node;

	if (!images || !images->fit_hdr_os)
		return 0;

	/* Get the image node with requests in it */
	fit = images->fit_hdr_os;
	log_debug("fit=%p, noffset=%d\n", fit, images->fit_noffset_os);
	if (images->fit_noffset_os < 0)
		return log_msg_ret("img", -EINVAL);
	dest_parent = oftree_path(fixup->tree, "/chosen");
	if (!ofnode_valid(dest_parent))
		return log_msg_ret("dst", -EINVAL);

	/*
	 * ofnode can only read the FIT by unflattening all of it when the
	 * control devicetree is live, and the node is known only by its flat
	 * offset, so read it with libfdt
	 */
	fdt_for_each_subnode(node, fit, images->fit_noffset_os) {
		const char *name = fdt_get_name(fit, node, NULL);
		char msg[VBE_MSG_LEN];
		ofnode dest;
		int ret;

		log_debug("copy subnode: %s\n", name);
		ret = ofnode_add_subnode(dest_parent, name, &dest);
		if (ret && ret != -EEXIST)
			return log_msg_ret("add", ret);
		ret = ofnode_copy_props_from_fdt(dest, fit, node);
		if (ret)
			return log_msg_ret("cp", ret);

		ret = vbe_process_request(dest, msg);
		if (!ret)
			continue;
		log_warning("Failed to process VBE request %s: %s (err=%d)\n",
			    name, msg, ret);
		if (ret != -ENOTSUPP)
			return log_msg_ret("pro", ret);
		if (ofnode_read_bool(dest, "vbe,required")) {
			log_err("Cannot handle required request: %s\n", name);
			return log_msg_ret("req", ret);
		}
	}

	return 0;
}
EVENT_SPY_FULL(EVT_FT_FIXUP, bootmeth_vbe_ft_fixup);
