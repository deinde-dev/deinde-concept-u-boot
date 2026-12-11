// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2021 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY UCLASS_BOOTSTD

#include <alist.h>
#include <blk.h>
#include <bootflow.h>
#include <bootmeth.h>
#include <bootstd.h>
#include <dm.h>
#include <dm/device-internal.h>
#include <env_internal.h>
#include <file.h>
#include <fs_legacy.h>
#include <malloc.h>
#include <mapmem.h>
#include <vfs.h>
#include <dm/uclass-internal.h>

int bootmeth_get_state_desc(struct udevice *dev, char *buf, int maxsize)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->get_state_desc)
		return -ENOSYS;

	return ops->get_state_desc(dev, buf, maxsize);
}

int bootmeth_check(struct udevice *dev, struct bootflow_iter *iter)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->check)
		return 0;

	return ops->check(dev, iter);
}

int bootmeth_read_bootflow(struct udevice *dev, struct bootflow *bflow)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->read_bootflow)
		return -ENOSYS;

	return ops->read_bootflow(dev, bflow);
}

int bootmeth_set_bootflow(struct udevice *dev, struct bootflow *bflow,
			  char *buf, int size)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->set_bootflow)
		return -ENOSYS;

	return ops->set_bootflow(dev, bflow, buf, size);
}

#if IS_ENABLED(CONFIG_BOOTSTD_FULL)
int bootmeth_read_all(struct udevice *dev, struct bootflow *bflow)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->read_all)
		return -ENOSYS;

	return ops->read_all(dev, bflow);
}
#endif /* BOOTSTD_FULL */

int bootmeth_boot(struct udevice *dev, struct bootflow *bflow)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->boot)
		return -ENOSYS;

	return ops->boot(dev, bflow);
}

void bootmeth_free_bootflow(struct udevice *dev, struct bootflow *bflow)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (ops->free_bootflow)
		ops->free_bootflow(dev, bflow);
	free(bflow->bootmeth_priv);
	bflow->bootmeth_priv = NULL;
}

int bootmeth_read_file(struct udevice *dev, struct bootflow *bflow,
		       const char *file_path, ulong *addrp, ulong align,
		       enum bootflow_img_t type, ulong *sizep)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->read_file)
		return -ENOSYS;

	return ops->read_file(dev, bflow, file_path, addrp, align, type, sizep);
}

int bootmeth_get_bootflow(struct udevice *dev, struct bootflow *bflow)
{
	const struct bootmeth_ops *ops = bootmeth_get_ops(dev);

	if (!ops->read_bootflow)
		return -ENOSYS;
	bootflow_init(bflow, NULL, dev);

	return ops->read_bootflow(dev, bflow);
}

int bootmeth_setup_iter_order(struct bootflow_iter *iter, bool include_global)
{
	struct bootstd_priv *std;
	struct udevice **order;
	int count;
	int ret;

	ret = bootstd_get_priv(&std);
	if (ret)
		return ret;

	/* Create an array large enough */
	count = std->bootmeth_count ? std->bootmeth_count :
		uclass_id_count(UCLASS_BOOTMETH);
	if (!count)
		return log_msg_ret("count", -ENOENT);

	order = calloc(count, sizeof(struct udevice *));
	if (!order)
		return log_msg_ret("order", -ENOMEM);

	/* If we have an ordering, copy it */
	if (IS_ENABLED(CONFIG_BOOTSTD_FULL) && std->bootmeth_count) {
		int i;

		/*
		 * We don't support skipping global bootmeths. Instead, the user
		 * should omit them from the ordering
		 */
		if (!include_global) {
			ret = log_msg_ret("glob", -EPERM);
			goto err_order;
		}
		memcpy(order, std->bootmeth_order,
		       count * sizeof(struct udevice *));

		if (IS_ENABLED(CONFIG_BOOTMETH_GLOBAL)) {
			for (i = 0; i < count; i++) {
				struct udevice *dev = order[i];
				struct bootmeth_uc_plat *ucp;
				bool is_global;

				ret = device_probe(dev);
				if (ret) {
					ret = log_msg_ret("probe", ret);
					goto err_order;
				}

				ucp = dev_get_uclass_plat(dev);
				is_global = ucp->flags & BOOTMETHF_GLOBAL;
				if (is_global) {
					iter->first_glob_method = i;
					break;
				}
			}
		}
	} else {
		struct udevice *dev;
		int i, upto, pass;

		/*
		 * Do two passes, one to find the normal bootmeths and another
		 * to find the global ones, if required, The global ones go at
		 * the end.
		 */
		for (pass = 0, upto = 0; pass < 1 + include_global; pass++) {
			if (pass)
				iter->first_glob_method = upto;
			/*
			 * Get a list of bootmethods, in seq order (i.e. using
			 * aliases). There may be gaps so try to count up high
			 * enough to find them all.
			 */
			for (i = 0; upto < count && i < 20 + count * 2; i++) {
				struct bootmeth_uc_plat *ucp;
				bool is_global;

				ret = uclass_get_device_by_seq(UCLASS_BOOTMETH,
							       i, &dev);
				if (ret)
					continue;
				ucp = dev_get_uclass_plat(dev);
				is_global =
					IS_ENABLED(CONFIG_BOOTMETH_GLOBAL) &&
					(ucp->flags & BOOTMETHF_GLOBAL);
				if (pass ? is_global : !is_global)
					order[upto++] = dev;
			}
		}
		count = upto;
	}
	if (!count) {
		ret = log_msg_ret("count2", -ENOENT);
		goto err_order;
	}

	/* start with the global bootmeths */
	if (IS_ENABLED(CONFIG_BOOTMETH_GLOBAL) && include_global &&
	    iter->first_glob_method != -1 && iter->first_glob_method != count) {
		iter->cur_method = iter->first_glob_method;
		iter->doing_global = true;
		iter->have_global = true;
	}

	/*
	 * check we don't exceed the maximum bits in methods_done when tracking
	 * which global bootmeths have run
	 */
	if (IS_ENABLED(CONFIG_BOOTMETH_GLOBAL) && count > BOOTMETH_MAX_COUNT) {
		free(order);
		return log_msg_ret("tmb", -ENOSPC);
	}

	iter->method_order = order;
	iter->num_methods = count;

	return 0;

err_order:
	free(order);
	return ret;
}

int bootmeth_set_order(const char *order_str)
{
	struct bootstd_priv *std;
	struct udevice **order;
	int count, ret, i, len;
	const char *s, *p;

	ret = bootstd_get_priv(&std);
	if (ret)
		return ret;

	if (!order_str) {
		free(std->bootmeth_order);
		std->bootmeth_order = NULL;
		std->bootmeth_count = 0;
		return 0;
	}

	/* Create an array large enough */
	count = uclass_id_count(UCLASS_BOOTMETH);
	if (!count)
		return log_msg_ret("count", -ENOENT);

	order = calloc(count + 1, sizeof(struct udevice *));
	if (!order)
		return log_msg_ret("order", -ENOMEM);

	for (i = 0, s = order_str; *s && i < count; s = p + (*p == ' '), i++) {
		struct udevice *dev;

		p = strchrnul(s, ' ');
		len = p - s;
		ret = uclass_find_device_by_namelen(UCLASS_BOOTMETH, s, len,
						    &dev);
		if (ret) {
			printf("Unknown bootmeth '%.*s'\n", len, s);
			free(order);
			return ret;
		}
		order[i] = dev;
	}
	order[i] = NULL;
	free(std->bootmeth_order);
	std->bootmeth_order = order;
	std->bootmeth_count = i;

	return 0;
}

int bootmeth_set_property(const char *name, const char *property, const char *value)
{
	int ret;
	int len;
	struct udevice *dev;
	const struct bootmeth_ops *ops;

	len = strlen(name);

	ret = uclass_find_device_by_namelen(UCLASS_BOOTMETH, name, len,
					    &dev);
	if (ret) {
		printf("Unknown bootmeth '%s'\n", name);
		return ret;
	}

	ops = bootmeth_get_ops(dev);
	if (!ops->set_property) {
		printf("set_property not found\n");
		return -ENODEV;
	}

	return ops->set_property(dev, property, value);
}

/**
 * bootmeth_vfs_path() - Find the VFS path of a file in a bootflow's partition
 *
 * @bflow: Bootflow, giving the block device and partition
 * @fname: Path of the file within the partition
 * @buf: Returns the VFS path of the file
 * @size: Size of @buf
 * Return: true if the partition is mounted in the VFS, false to use the
 *	legacy filesystem layer
 */
static bool bootmeth_vfs_path(struct bootflow *bflow, const char *fname,
			      char *buf, int size)
{
	char dir[FILE_MAX_PATH_LEN];
	struct udevice *mnt;

	if (!IS_ENABLED(CONFIG_VFS) || !bflow->blk)
		return false;
	if (vfs_find_blk(dev_get_uclass_plat(bflow->blk), bflow->part, &mnt) ||
	    vfs_mount_path(mnt, dir, sizeof(dir)))
		return false;
	snprintf(buf, size, "%s%s%s", dir, *fname == '/' ? "" : "/", fname);

	return true;
}

/**
 * bootmeth_vfs_size() - Find the size of a file through the VFS
 *
 * @path: VFS path of the file
 * @sizep: Returns the size of the file
 * Return: 0 if OK, -EISDIR if it is a directory, other -ve on error
 */
static int bootmeth_vfs_size(const char *path, loff_t *sizep)
{
	struct fs_dirent dent;
	int ret;

	ret = vfs_stat(path, &dent);
	if (ret)
		return log_msg_ret("vst", ret);
	if (dent.type == FS_DT_DIR)
		return log_msg_ret("vsd", -EISDIR);
	*sizep = dent.size;

	return 0;
}

/**
 * bootmeth_vfs_read_alloc() - Read a file through the VFS into a new buffer
 *
 * This is like fs_read_alloc(), so the buffer has a nul terminator after
 * the contents of the file
 *
 * @path: VFS path of the file
 * @size: Size of the file
 * @buf: Returns the buffer holding the file
 * Return: 0 if OK, -ENOMEM if out of memory, -EIO if the file is shorter
 *	than @size, other -ve on error
 */
static int bootmeth_vfs_read_alloc(const char *path, ulong size,
				   struct abuf *buf)
{
	long actual;
	int ret;

	if (!abuf_init_size(buf, size + 1))
		return log_msg_ret("vab", -ENOMEM);
	buf->size--;

	ret = vfs_read_file(path, buf->data, 0, size, &actual);
	if (!ret && actual != size)
		ret = -EIO;
	if (ret) {
		abuf_uninit(buf);
		return log_msg_ret("var", ret);
	}
	((char *)buf->data)[size] = '\0';

	return 0;
}

int bootmeth_setup_fs(struct bootflow *bflow, struct blk_desc *desc)
{
	int ret;

	if (desc) {
		ret = fs_set_blk_dev_with_part(desc, bflow->part);
		if (ret)
			return log_msg_ret("set", ret);
	} else if (IS_ENABLED(CONFIG_BOOTSTD_FULL) && bflow->fs_type) {
		fs_set_type(bflow->fs_type);
	}

	return 0;
}

int bootmeth_try_file(struct bootflow *bflow, struct blk_desc *desc,
		      const char *prefix, const char *fname)
{
	char path[200], vpath[FILE_MAX_PATH_LEN];
	loff_t size;
	int ret, ret2;

	snprintf(path, sizeof(path), "%s%s", prefix ? prefix : "", fname);
	log_debug("trying: %s\n", path);

	free(bflow->fname);
	bflow->fname = strdup(path);
	if (!bflow->fname)
		return log_msg_ret("name", -ENOMEM);

	if (bootmeth_vfs_path(bflow, path, vpath, sizeof(vpath))) {
		ret = bootmeth_vfs_size(vpath, &size);
		log_debug("   %s - err=%d\n", vpath, ret);
		if (ret)
			return log_msg_ret("vsz", ret);
		goto found;
	}

	if (IS_ENABLED(CONFIG_BOOTSTD_FULL) && bflow->fs_type)
		fs_set_type(bflow->fs_type);

	ret = fs_size(path, &size);
	log_debug("   %s - err=%d\n", path, ret);

	/* Sadly FS closes the file after fs_size() so we must redo this */
	ret2 = bootmeth_setup_fs(bflow, desc);
	if (ret2)
		return log_msg_ret("fs", ret2);

	if (ret)
		return log_msg_ret("size", ret);

found:
	bflow->size = size;
	bflow->state = BOOTFLOWST_FILE;

	return 0;
}

int bootmeth_alloc_file(struct bootflow *bflow, uint size_limit, uint align,
			enum bootflow_img_t type)
{
	char vpath[FILE_MAX_PATH_LEN];
	struct blk_desc *desc = NULL;
	struct abuf buf;
	ulong addr;
	uint size;
	int ret;

	size = bflow->size;
	log_debug("   - script file size %x\n", size);
	if (size > size_limit)
		return log_msg_ret("chk", -E2BIG);

	if (bootmeth_vfs_path(bflow, bflow->fname, vpath, sizeof(vpath)))
		ret = bootmeth_vfs_read_alloc(vpath, bflow->size, &buf);
	else
		ret = fs_read_alloc(bflow->fname, bflow->size, align, &buf);
	if (ret)
		return log_msg_ret("all", ret);

	bflow->state = BOOTFLOWST_READY;
	addr = abuf_addr(&buf);
	bflow->buf = abuf_uninit_move(&buf, NULL);

	if (bflow->blk)
		desc = dev_get_uclass_plat(bflow->blk);

	if (!bootflow_img_add(bflow, bflow->fname, type, addr, size))
		return log_msg_ret("bai", -ENOMEM);

	return 0;
}

int bootmeth_alloc_other(struct bootflow *bflow, const char *fname,
			 enum bootflow_img_t type, struct abuf *buf)
{
	char path[200], vpath[FILE_MAX_PATH_LEN];
	struct blk_desc *desc = NULL;
	loff_t size;
	int ret;

	snprintf(path, sizeof(path), "%s%s", bflow->subdir, fname);
	log_debug("trying: %s\n", path);

	if (bootmeth_vfs_path(bflow, path, vpath, sizeof(vpath))) {
		ret = bootmeth_vfs_size(vpath, &size);
		if (!ret)
			ret = bootmeth_vfs_read_alloc(vpath, size, buf);
		if (ret)
			return log_msg_ret("vao", ret);
		goto added;
	}

	if (bflow->blk)
		desc = dev_get_uclass_plat(bflow->blk);

	ret = bootmeth_setup_fs(bflow, desc);
	if (ret)
		return log_msg_ret("fs", ret);

	ret = fs_size(path, &size);
	log_debug("   %s - err=%d\n", path, ret);

	ret = bootmeth_setup_fs(bflow, desc);
	if (ret)
		return log_msg_ret("fs", ret);

	ret = fs_read_alloc(path, size, 0, buf);
	if (ret)
		return log_msg_ret("all", ret);

added:
	if (!bootflow_img_add(bflow, fname, type, abuf_addr(buf), size))
		return log_msg_ret("boi", -ENOMEM);

	return 0;
}

int bootmeth_common_read_file(struct udevice *dev, struct bootflow *bflow,
			      const char *file_path, ulong *addrp, ulong align,
			      enum bootflow_img_t type, ulong *sizep)
{
	char vpath[FILE_MAX_PATH_LEN];
	struct blk_desc *desc = NULL;
	loff_t len_read;
	bool use_vfs;
	loff_t size;
	int ret;

	if (bflow->blk)
		desc = dev_get_uclass_plat(bflow->blk);

	use_vfs = bootmeth_vfs_path(bflow, file_path, vpath, sizeof(vpath));
	if (use_vfs)
		ret = bootmeth_vfs_size(vpath, &size);
	else
		ret = bootmeth_setup_fs(bflow, desc);
	if (ret)
		return log_msg_ret("fs", ret);

	if (!use_vfs) {
		ret = fs_size(file_path, &size);
		if (ret)
			return log_msg_ret("size", ret);
	}
	if (size > *sizep)
		return log_msg_ret("spc", -E2BIG);

	if (!use_vfs) {
		ret = bootmeth_setup_fs(bflow, desc);
		if (ret)
			return log_msg_ret("fs", ret);
	}

	if (!*addrp) {
		phys_addr_t addr;

		if (!IS_ENABLED(CONFIG_LMB))
			return log_msg_ret("brf", -ENOTSUPP);
		if (lmb_alloc_mem(LMB_MEM_ALLOC_ANY, align, &addr, size,
				  LMB_NONE))
			return -ENOSPC;
		*addrp = addr;
	}

	if (use_vfs) {
		void *buf = map_sysmem(*addrp, size);
		long actual = 0;

		ret = vfs_read_file(vpath, buf, 0, size, &actual);
		unmap_sysmem(buf);
		len_read = actual;
	} else {
		ret = fs_legacy_read(file_path, *addrp, 0, 0, &len_read);
	}
	if (ret)
		return ret;
	*sizep = len_read;

	if (!bootflow_img_add(bflow, file_path, type, *addrp, size))
		return log_msg_ret("bci", -ENOMEM);

	return 0;
}

#ifdef CONFIG_BOOTSTD_FULL
/**
 * on_bootmeths() - Update the bootmeth order
 *
 * This will check for a valid list of bootmeths and only apply it if valid.
 */
static int on_bootmeths(const char *name, const char *value, enum env_op op,
			int flags)
{
	int ret;

	switch (op) {
	case env_op_create:
	case env_op_overwrite:
		ret = bootmeth_set_order(value);
		if (ret)
			return 1;
		return 0;
	case env_op_delete:
		bootmeth_set_order(NULL);
		fallthrough;
	default:
		return 0;
	}
}
U_BOOT_ENV_CALLBACK(bootmeths, on_bootmeths);
#endif /* CONFIG_BOOTSTD_FULL */

UCLASS_DRIVER(bootmeth) = {
	.id		= UCLASS_BOOTMETH,
	.name		= "bootmeth",
	.flags		= DM_UC_FLAG_SEQ_ALIAS,
	.per_device_plat_auto	= sizeof(struct bootmeth_uc_plat),
};
