// SPDX-License-Identifier: GPL-2.0
/*
 * Verified Boot for Embedded (VBE) OS request (device tree fixup) functions
 *
 * Copyright 2022 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY LOGC_BOOT

#include <abuf.h>
#include <dm.h>
#include <event.h>
#include <fdt_support.h>
#include <image.h>
#include <malloc.h>
#include <rng.h>
#include <dm/ofnode.h>
#include <linux/libfdt.h>

#define VBE_MSG_LEN		80
#define VBE_MAX_RAND_SIZE	256

/**
 * typedef vbe_req_func - Handle a request
 *
 * @fit: FIT holding the request
 * @node: Offset of the request node
 * @chosen: /chosen node of the devicetree to pass to the OS
 * @msg: Returns a message saying why the request cannot be handled
 * Return: 0 if OK, -ve if the request cannot be handled
 */
typedef int (*vbe_req_func)(const void *fit, int node, ofnode chosen,
			    char *msg);

/**
 * write_random() - Write random data to a property of /chosen
 *
 * This replaces any existing value, which is not fresh
 *
 * @chosen: /chosen node
 * @prop: Property to write
 * @size: Number of bytes of random data to write
 * @msg: Returns a message saying why the data cannot be provided
 * Return: 0 if OK, -ve on error
 */
static int write_random(ofnode chosen, const char *prop, uint size, char *msg)
{
	struct udevice *dev;
	void *buf;
	int ret;

	if (!IS_ENABLED(CONFIG_DM_RNG)) {
		snprintf(msg, VBE_MSG_LEN, "no random-number generator");
		return -ENODEV;
	}
	ret = uclass_first_device_err(UCLASS_RNG, &dev);
	if (ret) {
		snprintf(msg, VBE_MSG_LEN,
			 "no random-number generator (err=%d)", ret);
		return log_msg_ret("dev", ret);
	}
	buf = malloc(size);
	if (!buf) {
		snprintf(msg, VBE_MSG_LEN, "out of memory");
		return -ENOMEM;
	}
	ret = dm_rng_read(dev, buf, size);
	if (ret) {
		snprintf(msg, VBE_MSG_LEN,
			 "cannot read random-number generator (err=%d)", ret);
	} else {
		ret = ofnode_write_prop(chosen, prop, buf, size, true);
		if (ret)
			snprintf(msg, VBE_MSG_LEN, "cannot write %s (err=%d)",
				 prop, ret);
	}
	free(buf);

	return ret;
}

/* the OS reads its seeds from the standard properties of /chosen */
static int vbe_req_aslr_rand(const void *fit, int node, ofnode chosen,
			     char *msg)
{
	const fdt32_t *val;
	int len;

	/* kaslr-seed is always 64 bits */
	val = fdt_getprop(fit, node, "vbe,size", &len);
	if (val && (len != sizeof(*val) || fdt32_to_cpu(*val) != sizeof(u64))) {
		snprintf(msg, VBE_MSG_LEN, "vbe,size must be %zu",
			 sizeof(u64));
		return -EINVAL;
	}

	return write_random(chosen, "kaslr-seed", sizeof(u64), msg);
}

static int vbe_req_random_seed(const void *fit, int node, ofnode chosen,
			       char *msg)
{
	const fdt32_t *val;
	u32 size;
	int len;

	val = fdt_getprop(fit, node, "vbe,size", &len);
	size = val && len == sizeof(*val) ? fdt32_to_cpu(*val) : 0;
	if (!size) {
		snprintf(msg, VBE_MSG_LEN, "vbe,size must be at least 1");
		return -EINVAL;
	}
	if (size > VBE_MAX_RAND_SIZE) {
		snprintf(msg, VBE_MSG_LEN, "vbe,size %u exceeds maximum %u",
			 size, VBE_MAX_RAND_SIZE);
		return -E2BIG;
	}

	/* vbe,size is a minimum, so keep a longer seed that U-Boot provides */
	size = max_t(ulong, size, fdt_rng_seed_size());

	return write_random(chosen, "rng-seed", size, msg);
}

static const struct {
	const char *compat;
	vbe_req_func func;
	const char *prop;
} vbe_reqs[] = {
	/* random data for the OS's address-space-layout randomisation */
	{ "vbe,aslr-rand", vbe_req_aslr_rand, "kaslr-seed" },

	/* random data to seed the OS's random-number generator */
	{ "vbe,random-seed", vbe_req_random_seed, "rng-seed" },

	/* older name for vbe,random-seed */
	{ "vbe,random-rand", vbe_req_random_seed, "rng-seed" },
};

/**
 * find_handler() - Find the handler for a request
 *
 * @fit: FIT holding the request
 * @node: Offset of the request node
 * Return: handler, or NULL if the request is not supported
 */
static vbe_req_func find_handler(const void *fit, int node)
{
	const char *compat = fdt_getprop(fit, node, "compatible", NULL);
	int i;

	for (i = 0; i < ARRAY_SIZE(vbe_reqs); i++) {
		if (!strcmp(vbe_reqs[i].compat, compat))
			return vbe_reqs[i].func;
	}

	return NULL;
}

/**
 * drop_stale() - Deal with the value which a skipped request would replace
 *
 * A value which came with the devicetree is not fresh, so it must not reach
 * the OS when the request which would have replaced it is skipped. It cannot
 * be told apart from one which U-Boot wrote, so provide what U-Boot does
 * without the request: a fresh seed if it has one, else nothing.
 *
 * @chosen: /chosen node of the devicetree to pass to the OS
 * @func: Handler for the request
 */
static void drop_stale(ofnode chosen, vbe_req_func func)
{
	char msg[VBE_MSG_LEN];
	const char *prop = NULL;
	struct abuf buf;
	int ret = -ENOENT;
	int i;

	for (i = 0; i < ARRAY_SIZE(vbe_reqs) && !prop; i++) {
		if (vbe_reqs[i].func == func)
			prop = vbe_reqs[i].prop;
	}
	if (func == vbe_req_aslr_rand) {
		ret = write_random(chosen, prop, sizeof(u64), msg);
	} else if (IS_ENABLED(CONFIG_FDT_RNG_SEED) &&
		   !fdt_get_rng_seed(&buf) && abuf_size(&buf)) {
		/* use the same source as fdt_chosen(), e.g. the board's own */
		ret = ofnode_write_prop(chosen, prop, abuf_data(&buf),
					abuf_size(&buf), true);
		abuf_uninit(&buf);
	}

	/* the delete fails if there is no such property */
	if (ret)
		ofnode_delete_prop(chosen, prop);
}

/**
 * count_nodes() - Count the nodes which make a request
 *
 * The specification allows at most one node for each request, treating
 * vbe,random-rand as vbe,random-seed, so nodes with the same handler make the
 * same request
 *
 * @fit: FIT holding the OS image
 * @image: Offset of the OS image node
 * @node: Offset of a node which makes the request
 * @func: Handler for the request
 * @requiredp: Set to true if any of the nodes has vbe,required, else left
 *	unchanged
 * @firstp: Returns true if @node is the first node to make the request
 * Return: number of nodes which make the request
 */
static int count_nodes(const void *fit, int image, int node, vbe_req_func func,
		       bool *requiredp, bool *firstp)
{
	int other, count = 0;

	*firstp = true;
	fdt_for_each_subnode(other, fit, image) {
		if (!fit_image_is_os_request(fit, other) ||
		    find_handler(fit, other) != func)
			continue;
		count++;
		if (other < node)
			*firstp = false;
		if (fdt_getprop(fit, other, "vbe,required", NULL))
			*requiredp = true;
	}

	return count;
}

/**
 * cannot_handle() - Deal with a request which cannot be handled
 *
 * A required request stops the boot. Otherwise the request is skipped.
 *
 * @name: Name of the request node
 * @required: true if the request is required
 * @msg: Message saying why the request cannot be handled
 * @err: Error number, -ve
 * Return: @err if the request is required, else 0
 */
static int cannot_handle(const char *name, bool required, const char *msg,
			 int err)
{
	if (required) {
		log_err("Cannot handle required OS request '%s': %s\n", name,
			msg);
		return err;
	}
	log_warning("Skipping OS request '%s': %s\n", name, msg);

	return 0;
}

/**
 * get_os_image() - Get the OS image which can hold requests
 *
 * @images: Images being booted
 * @fitp: Returns the FIT holding the OS image
 * Return: offset of the OS image node, -ENOENT if there is no OS image which
 *	can hold requests, -EINVAL if the OS image offset is not valid
 */
static int get_os_image(const struct bootm_headers *images, const void **fitp)
{
	const void *fit;
	u8 type;

	if (!images || !images->fit_hdr_os)
		return -ENOENT;
	fit = images->fit_hdr_os;
	log_debug("fit=%p, noffset=%d\n", fit, images->fit_noffset_os);
	if (images->fit_noffset_os < 0)
		return log_msg_ret("img", -EINVAL);

	/* only a kernel can make requests */
	if (fit_image_get_type(fit, images->fit_noffset_os, &type) ||
	    (type != IH_TYPE_KERNEL && type != IH_TYPE_KERNEL_NOLOAD))
		return -ENOENT;
	*fitp = fit;

	return images->fit_noffset_os;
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
	const struct event_ft_fixup *fixup = &event->data->ft_fixup;
	const void *fit;
	ofnode chosen;
	int image, node;

	/* Get the image node with requests in it */
	image = get_os_image(fixup->images, &fit);
	if (image == -ENOENT)
		return 0;
	if (image < 0)
		return log_msg_ret("img", image);
	chosen = oftree_path(fixup->tree, "/chosen");
	if (!ofnode_valid(chosen))
		return log_msg_ret("dst", -EINVAL);

	/*
	 * ofnode can only read the FIT by unflattening all of it when the
	 * control devicetree is live, and the node is known only by its flat
	 * offset, so read it with libfdt
	 */
	fdt_for_each_subnode(node, fit, image) {
		const char *name = fdt_get_name(fit, node, NULL);
		bool required = !!fdt_getprop(fit, node, "vbe,required", NULL);
		char msg[VBE_MSG_LEN];
		bool skipped = false;
		vbe_req_func func;
		bool first;
		int ret;

		if (!fit_image_is_os_request(fit, node))
			continue;
		func = find_handler(fit, node);
		if (!func) {
			ret = cannot_handle(name, required, "unsupported",
					    -EOPNOTSUPP);
		} else if (count_nodes(fit, image, node, func,
				       &required, &first) > 1) {
			/* report a duplicate request once, at its first node */
			ret = first ? cannot_handle(name, required,
						    "duplicate request",
						    -EINVAL) : 0;
			skipped = true;
		} else {
			ret = func(fit, node, chosen, msg);
			if (ret) {
				ret = cannot_handle(name, required, msg, ret);
				skipped = true;
			}
		}
		if (ret)
			return log_msg_ret("req", ret);
		if (skipped)
			drop_stale(chosen, func);
	}

	return 0;
}
EVENT_SPY_FULL(EVT_FT_FIXUP, bootmeth_vbe_ft_fixup);

/**
 * check_unhandled() - Deal with requests which a boot path cannot handle
 *
 * @images: Images being booted
 * @msg: Message saying why the requests cannot be handled
 * @skip_random: true to ignore the optional requests for random data, since
 *	the OS obtains it another way
 * Return: 0 if OK, -ENOENT if a required request cannot be handled
 */
static int check_unhandled(const struct bootm_headers *images, const char *msg,
			   bool skip_random)
{
	const void *fit;
	int image, node;

	image = get_os_image(images, &fit);
	if (image == -ENOENT)
		return 0;
	if (image < 0)
		return log_msg_ret("img", image);

	fdt_for_each_subnode(node, fit, image) {
		const char *name = fdt_get_name(fit, node, NULL);
		bool required = !!fdt_getprop(fit, node, "vbe,required", NULL);
		vbe_req_func func;
		int ret;

		if (!fit_image_is_os_request(fit, node))
			continue;
		func = find_handler(fit, node);

		/* every request which U-Boot supports is for random data */
		if (func && skip_random && !required) {
			log_debug("Ignoring OS request '%s'\n", name);
			continue;
		}
		ret = cannot_handle(name, required, func ? msg : "unsupported",
				    -ENOENT);
		if (ret)
			return log_msg_ret("req", ret);
	}

	return 0;
}

/**
 * vbe_req_os_prep() - Check the OS requests before the OS is prepared
 *
 * The requests are answered in the devicetree fixup, so when no devicetree is
 * passed to the OS, none of them can be handled. The fixup does not handle
 * them for an EFI application either, but when U-Boot provides
 * EFI_RNG_PROTOCOL the OS obtains random data through that, so the optional
 * requests for random data are ignored. This stops the boot if any request
 * which cannot be handled is required and warns about the others.
 *
 * @ctx: Context for event
 * @event: Event to process
 * Return: 0 if OK, -ENOENT if a required request cannot be handled
 */
static int vbe_req_os_prep(void *ctx, struct event *event)
{
	const struct bootm_headers *images = event->data->boot_os_prep.images;
	struct udevice *dev;
	bool have_rng;

	if (images->os.os == IH_OS_EFI) {
		have_rng = IS_ENABLED(CONFIG_EFI_RNG_PROTOCOL) &&
			!uclass_first_device_err(UCLASS_RNG, &dev);

		return check_unhandled(images,
				       "not handled for an EFI application",
				       have_rng);
	}
	if (images->ft_len)
		return 0;

	return check_unhandled(images, "no devicetree is passed to the OS",
			       false);
}
EVENT_SPY_FULL(EVT_BOOT_OS_PREP, vbe_req_os_prep);
