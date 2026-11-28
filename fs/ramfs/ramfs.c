// SPDX-License-Identifier: GPL-2.0+
/*
 * Filesystem held in memory
 *
 * This holds files, directories and symbolic links in memory, so that they
 * can be created and changed with the usual commands, but are lost on reset.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_FS

#include <dir.h>
#include <dm.h>
#include <file.h>
#include <fs.h>
#include <fs_legacy.h>
#include <malloc.h>
#include <ramfs.h>
#include <linux/string.h>

enum {
	/* Maximum number of symbolic links followed when looking up a path */
	RAMFS_MAX_LINKS		= 8,

	/* Smallest allocation for the contents of a file */
	RAMFS_MIN_ALLOC		= 64,

	/* Block size reported by statfs() */
	RAMFS_BLOCK_SIZE	= 1024,
};

/**
 * struct ramfs_dir_priv - Information about a directory device
 *
 * @rfs: ramfs which holds the directory
 * @node: Directory node
 */
struct ramfs_dir_priv {
	struct ramfs *rfs;
	struct ramfs_node *node;
};

/**
 * struct ramfs_file_priv - Information about an open file
 *
 * @rfs: ramfs which holds the file
 * @node: File node
 */
struct ramfs_file_priv {
	struct ramfs *rfs;
	struct ramfs_node *node;
};

static void node_init(struct ramfs_node *node, uint type)
{
	node->type = type;
	INIT_LIST_HEAD(&node->sibling);
	INIT_LIST_HEAD(&node->children);
	abuf_init(&node->buf);
}

void ramfs_init(struct ramfs *rfs)
{
	memset(rfs, '\0', sizeof(*rfs));
	node_init(&rfs->root, FS_DT_DIR);
	rfs->root.name = "";
	rfs->root.parent = &rfs->root;
}

/**
 * node_remove() - Remove a node from its directory and free it
 *
 * @rfs: ramfs which holds the node
 * @node: Node to remove, which must not be the root
 */
static void node_remove(struct ramfs *rfs, struct ramfs_node *node)
{
	struct ramfs_node *child, *next;

	list_for_each_entry_safe(child, next, &node->children, sibling)
		node_remove(rfs, child);
	list_del(&node->sibling);
	rfs->used -= node->size;
	abuf_uninit(&node->buf);
	free(node->name);
	free(node);
}

void ramfs_free(struct ramfs *rfs)
{
	struct ramfs_node *child, *next;

	list_for_each_entry_safe(child, next, &rfs->root.children, sibling)
		node_remove(rfs, child);
}

/**
 * find_child() - Find a node within a directory
 *
 * @dir: Directory to search
 * @name: Name to look for, which need not be nul-terminated
 * @len: Length of @name
 * Return: node, or NULL if not found
 */
static struct ramfs_node *find_child(struct ramfs_node *dir, const char *name,
				     int len)
{
	struct ramfs_node *node;

	list_for_each_entry(node, &dir->children, sibling) {
		if (!strncmp(node->name, name, len) && !node->name[len])
			return node;
	}

	return NULL;
}

/**
 * walk() - Look up a path, starting from a directory
 *
 * @rfs: ramfs to search
 * @dir: Directory to start from, if @path is relative
 * @path: Path to look up
 * @follow: true to follow a symbolic link in the last component
 * @depth: Number of symbolic links followed so far
 * @nodep: Returns the node
 * Return: 0 if OK, -ve on error
 */
static int walk(struct ramfs *rfs, struct ramfs_node *dir, const char *path,
		bool follow, int depth, struct ramfs_node **nodep)
{
	struct ramfs_node *node = *path == '/' ? &rfs->root : dir;
	const char *p = path;

	while (*p) {
		struct ramfs_node *child;
		const char *end;
		bool last;
		int len, ret;

		p += strspn(p, "/");
		if (!*p)
			break;
		end = strchrnul(p, '/');
		len = end - p;
		last = !end[strspn(end, "/")];

		if (node->type != FS_DT_DIR)
			return -ENOTDIR;
		if (len == 1 && *p == '.') {
			child = node;
		} else if (len == 2 && !strncmp(p, "..", 2)) {
			child = node->parent;
		} else {
			child = find_child(node, p, len);
			if (!child)
				return -ENOENT;
		}

		if (child->type == FS_DT_LNK && (!last || follow)) {
			if (depth >= RAMFS_MAX_LINKS)
				return -ELOOP;
			ret = walk(rfs, node, abuf_data(&child->buf), true,
				   depth + 1, &child);
			if (ret)
				return ret;
		}
		node = child;
		p = end;
	}
	*nodep = node;

	return 0;
}

int ramfs_lookup(struct ramfs *rfs, const char *path, bool follow,
		 struct ramfs_node **nodep)
{
	return walk(rfs, &rfs->root, path, follow, 0, nodep);
}

/**
 * lookup_parent() - Find the directory which holds a path
 *
 * @rfs: ramfs to search
 * @path: Path to look up
 * @dirp: Returns the directory node
 * @leafp: Returns an allocated copy of the last component of @path
 * Return: 0 if OK, -EINVAL if @path has no last component, other -ve on error
 */
static int lookup_parent(struct ramfs *rfs, const char *path,
			 struct ramfs_node **dirp, char **leafp)
{
	const char *parent = "";
	char *dup, *leaf, *slash;
	int len, ret;

	dup = strdup(path);
	if (!dup)
		return -ENOMEM;
	len = strlen(dup);
	while (len && dup[len - 1] == '/')
		dup[--len] = '\0';

	slash = strrchr(dup, '/');
	leaf = dup;
	if (slash) {
		*slash = '\0';
		leaf = slash + 1;
		parent = *dup ? dup : "/";
	}

	ret = -EINVAL;
	if (!*leaf || !strcmp(leaf, ".") || !strcmp(leaf, ".."))
		goto out;
	ret = ramfs_lookup(rfs, parent, true, dirp);
	if (!ret && (*dirp)->type != FS_DT_DIR)
		ret = -ENOTDIR;
	if (ret)
		goto out;

	*leafp = strdup(leaf);
	if (!*leafp)
		ret = -ENOMEM;
out:
	free(dup);

	return ret;
}

/**
 * node_add() - Add a new, empty node to a directory
 *
 * @dir: Directory to hold the node
 * @name: Name of the node, which the node takes over
 * @type: Type of node (FS_DT_...)
 * Return: new node, or NULL if out of memory, in which case @name is freed
 */
static struct ramfs_node *node_add(struct ramfs_node *dir, char *name,
				   uint type)
{
	struct ramfs_node *node;

	node = calloc(1, sizeof(*node));
	if (!node) {
		free(name);
		return NULL;
	}
	node_init(node, type);
	node->name = name;
	node->parent = dir;
	list_add_tail(&node->sibling, &dir->children);

	return node;
}

/**
 * add_path() - Add a new, empty node at a path
 *
 * @rfs: ramfs to update
 * @path: Path of the new node
 * @type: Type of node (FS_DT_...)
 * @nodep: Returns the new node
 * Return: 0 if OK, -EEXIST if something is already there, other -ve on error
 */
static int add_path(struct ramfs *rfs, const char *path, uint type,
		    struct ramfs_node **nodep)
{
	struct ramfs_node *dir, *node;
	char *leaf;
	int ret;

	ret = lookup_parent(rfs, path, &dir, &leaf);
	if (ret)
		return ret;
	if (find_child(dir, leaf, strlen(leaf))) {
		free(leaf);
		return -EEXIST;
	}
	node = node_add(dir, leaf, type);
	if (!node)
		return -ENOMEM;
	*nodep = node;

	return 0;
}

int ramfs_mkdir(struct ramfs *rfs, const char *path)
{
	struct ramfs_node *node;

	return add_path(rfs, path, FS_DT_DIR, &node);
}

int ramfs_rmdir(struct ramfs *rfs, const char *path)
{
	struct ramfs_node *node;
	int ret;

	ret = ramfs_lookup(rfs, path, false, &node);
	if (ret)
		return ret;
	if (node->type != FS_DT_DIR)
		return -ENOTDIR;
	if (node == &rfs->root)
		return -EBUSY;
	if (!list_empty(&node->children))
		return -ENOTEMPTY;
	node_remove(rfs, node);

	return 0;
}

int ramfs_unlink(struct ramfs *rfs, const char *path)
{
	struct ramfs_node *node;
	int ret;

	ret = ramfs_lookup(rfs, path, false, &node);
	if (ret)
		return ret;
	if (node->type == FS_DT_DIR)
		return -EISDIR;
	if (node->open_count)
		return -EBUSY;
	node_remove(rfs, node);

	return 0;
}

int ramfs_rename(struct ramfs *rfs, const char *old_path,
		 const char *new_path)
{
	struct ramfs_node *node, *dir, *old, *p;
	char *leaf;
	int ret;

	ret = ramfs_lookup(rfs, old_path, false, &node);
	if (ret)
		return ret;
	if (node == &rfs->root)
		return -EBUSY;
	ret = lookup_parent(rfs, new_path, &dir, &leaf);
	if (ret)
		return ret;

	/* A directory cannot move into itself */
	for (p = dir; ; p = p->parent) {
		if (p == node) {
			ret = -EINVAL;
			goto out;
		}
		if (p == &rfs->root)
			break;
	}

	old = find_child(dir, leaf, strlen(leaf));
	if (old == node)
		goto out;
	if (old) {
		if (old->type == FS_DT_DIR) {
			if (node->type != FS_DT_DIR)
				ret = -EISDIR;
			else if (!list_empty(&old->children))
				ret = -ENOTEMPTY;
		} else if (node->type == FS_DT_DIR) {
			ret = -ENOTDIR;
		} else if (old->open_count) {
			ret = -EBUSY;
		}
		if (ret)
			goto out;
		node_remove(rfs, old);
	}

	list_del(&node->sibling);
	free(node->name);
	node->name = leaf;
	leaf = NULL;
	node->parent = dir;
	list_add_tail(&node->sibling, &dir->children);
out:
	free(leaf);

	return ret;
}

int ramfs_ln(struct ramfs *rfs, const char *path, const char *target)
{
	struct ramfs_node *node;
	size_t len;
	int ret;

	ret = add_path(rfs, path, FS_DT_LNK, &node);
	if (ret)
		return ret;
	len = strlen(target);
	if (!abuf_init_size(&node->buf, len + 1)) {
		node_remove(rfs, node);
		return -ENOMEM;
	}
	memcpy(abuf_data(&node->buf), target, len + 1);
	node->size = len;
	rfs->used += len;

	return 0;
}

int ramfs_readlink(struct ramfs *rfs, const char *path, char *buf, int size)
{
	struct ramfs_node *node;
	int ret, len;

	ret = ramfs_lookup(rfs, path, false, &node);
	if (ret)
		return ret;
	if (node->type != FS_DT_LNK)
		return -EINVAL;
	if (size < 1)
		return -ENOSPC;
	len = min_t(size_t, node->size, size - 1);
	memcpy(buf, abuf_data(&node->buf), len);
	buf[len] = '\0';

	return len;
}

int ramfs_statfs(struct ramfs *rfs, struct fs_statfs *stats)
{
	struct malloc_info info;
	ulong spare = 0;

	if (!malloc_get_info(&info) && info.total_bytes > info.in_use_bytes)
		spare = info.total_bytes - info.in_use_bytes;
	stats->bsize = RAMFS_BLOCK_SIZE;
	stats->bfree = spare / RAMFS_BLOCK_SIZE;
	stats->blocks = stats->bfree + DIV_ROUND_UP(rfs->used,
						    RAMFS_BLOCK_SIZE);

	return 0;
}

static ssize_t ramfs_read_iter(struct udevice *dev, struct iov_iter *iter,
			       loff_t pos)
{
	struct ramfs_file_priv *priv = dev_get_priv(dev);
	struct ramfs_node *node = priv->node;
	size_t len;

	if (pos >= node->size)
		return 0;
	len = min_t(size_t, iter_iov_avail(iter), node->size - pos);
	memcpy(iter_iov_ptr(iter), (char *)abuf_data(&node->buf) + pos, len);
	iter_advance(iter, len);

	return len;
}

static ssize_t ramfs_write_iter(struct udevice *dev, struct iov_iter *iter,
				loff_t pos)
{
	struct ramfs_file_priv *priv = dev_get_priv(dev);
	struct ramfs_node *node = priv->node;
	size_t len = iter_iov_avail(iter);
	size_t end = pos + len;
	char *data;

	/* Grow the buffer by doubling, so that a file written in parts is fast */
	if (end > abuf_size(&node->buf)) {
		size_t want = max3(end, abuf_size(&node->buf) * 2,
				   (size_t)RAMFS_MIN_ALLOC);

		if (!abuf_realloc(&node->buf, want))
			return log_msg_ret("rwa", -ENOMEM);
	}
	data = abuf_data(&node->buf);

	/* A gap after the end of the file reads as zeroes */
	if (pos > node->size)
		memset(data + node->size, '\0', pos - node->size);
	memcpy(data + pos, iter_iov_ptr(iter), len);
	iter_advance(iter, len);
	if (end > node->size) {
		priv->rfs->used += end - node->size;
		node->size = end;
	}

	return len;
}

static int ramfs_file_remove(struct udevice *dev)
{
	struct ramfs_file_priv *priv = dev_get_priv(dev);

	priv->node->open_count--;

	return 0;
}

static struct file_ops ramfs_file_ops = {
	.read_iter	= ramfs_read_iter,
	.write_iter	= ramfs_write_iter,
};

U_BOOT_DRIVER(ramfs_file) = {
	.name		= "ramfs_file",
	.id		= UCLASS_FILE,
	.ops		= &ramfs_file_ops,
	.remove		= ramfs_file_remove,
	.priv_auto	= sizeof(struct ramfs_file_priv),
};

static int ramfs_dir_open(struct udevice *dev, struct fs_dir_stream *strm)
{
	strm->offset = 0;

	return 0;
}

static int ramfs_dir_read(struct udevice *dev, struct fs_dir_stream *strm,
			  struct fs_dirent *dent)
{
	struct ramfs_dir_priv *priv = dev_get_priv(dev);
	struct ramfs_node *node;
	u64 idx = 0;

	list_for_each_entry(node, &priv->node->children, sibling) {
		if (idx++ < strm->offset)
			continue;
		strlcpy(dent->name, node->name, sizeof(dent->name));
		dent->type = node->type;
		dent->size = node->type == FS_DT_DIR ? 0 : node->size;
		strm->offset++;

		return 0;
	}

	return -ENOENT;
}

static int ramfs_dir_close(struct udevice *dev, struct fs_dir_stream *strm)
{
	return 0;
}

static int ramfs_dir_open_file(struct udevice *dir, const char *leaf,
			       enum dir_open_flags_t oflags,
			       struct udevice **filp)
{
	struct ramfs_dir_priv *dpriv = dev_get_priv(dir);
	struct ramfs *rfs = dpriv->rfs;
	struct ramfs_file_priv *priv;
	struct ramfs_node *node;
	bool created = false;
	struct udevice *dev;
	int ret;

	if (!*leaf || strchr(leaf, '/'))
		return log_msg_ret("rol", -EINVAL);
	node = find_child(dpriv->node, leaf, strlen(leaf));
	if (node && node->type == FS_DT_LNK) {
		ret = walk(rfs, dpriv->node, abuf_data(&node->buf), true, 1,
			   &node);
		if (ret)
			return log_msg_ret("roL", ret);
	}
	if (!node) {
		char *name;

		if (oflags == DIR_O_RDONLY)
			return log_msg_ret("roe", -ENOENT);
		name = strdup(leaf);
		if (!name)
			return log_msg_ret("ron", -ENOMEM);
		node = node_add(dpriv->node, name, FS_DT_REG);
		if (!node)
			return log_msg_ret("roa", -ENOMEM);
		created = true;
	}
	if (node->type == FS_DT_DIR)
		return log_msg_ret("rod", -EISDIR);

	/* Writing replaces the contents */
	if (oflags == DIR_O_WRONLY) {
		rfs->used -= node->size;
		node->size = 0;
	}

	ret = file_add_probe(dir, DM_DRIVER_GET(ramfs_file), leaf, node->size,
			     oflags, &dev);
	if (ret) {
		if (created)
			node_remove(rfs, node);
		return log_msg_ret("rof", ret);
	}
	priv = dev_get_priv(dev);
	priv->rfs = rfs;
	priv->node = node;
	node->open_count++;
	*filp = dev;

	return 0;
}

static struct dir_ops ramfs_dir_ops = {
	.open		= ramfs_dir_open,
	.read		= ramfs_dir_read,
	.close		= ramfs_dir_close,
	.open_file	= ramfs_dir_open_file,
};

U_BOOT_DRIVER(ramfs_dir) = {
	.name		= "ramfs_dir",
	.id		= UCLASS_DIR,
	.ops		= &ramfs_dir_ops,
	.priv_auto	= sizeof(struct ramfs_dir_priv),
};

int ramfs_lookup_dir(struct udevice *dev, struct ramfs *rfs, const char *path,
		     struct udevice **dirp)
{
	struct ramfs_dir_priv *priv;
	struct ramfs_node *node;
	struct udevice *dir;
	int ret;

	ret = ramfs_lookup(rfs, path, true, &node);
	if (ret)
		return ret;
	if (node->type != FS_DT_DIR)
		return log_msg_ret("rld", -ENOTDIR);

	ret = dir_add_probe(dev, DM_DRIVER_GET(ramfs_dir), path, &dir);
	if (ret)
		return log_msg_ret("rlD", ret);
	priv = dev_get_priv(dir);
	priv->rfs = rfs;
	priv->node = node;
	*dirp = dir;

	return 0;
}

static int ramfs_fs_probe(struct udevice *dev)
{
	ramfs_init(dev_get_priv(dev));

	return 0;
}

static int ramfs_fs_remove(struct udevice *dev)
{
	ramfs_free(dev_get_priv(dev));

	return 0;
}

static int ramfs_fs_mount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);
	struct fs_plat *plat = dev_get_uclass_plat(dev);

	if (uc_priv->mounted)
		return log_msg_ret("rfm", -EISCONN);

	/* There is no storage: the contents are only in memory */
	if (plat->desc)
		return log_msg_ret("rfb", -ENODEV);
	uc_priv->mounted = true;

	return 0;
}

static int ramfs_fs_unmount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);

	if (!uc_priv->mounted)
		return log_msg_ret("rfu", -ENOTCONN);
	uc_priv->mounted = false;

	return 0;
}

static int ramfs_fs_lookup_dir(struct udevice *dev, const char *path,
			       struct udevice **dirp)
{
	return ramfs_lookup_dir(dev, dev_get_priv(dev), path, dirp);
}

static int ramfs_fs_mkdir(struct udevice *dev, const char *path)
{
	return ramfs_mkdir(dev_get_priv(dev), path);
}

static int ramfs_fs_rmdir(struct udevice *dev, const char *path)
{
	return ramfs_rmdir(dev_get_priv(dev), path);
}

static int ramfs_fs_unlink(struct udevice *dev, const char *path)
{
	return ramfs_unlink(dev_get_priv(dev), path);
}

static int ramfs_fs_rename(struct udevice *dev, const char *old_path,
			   const char *new_path)
{
	return ramfs_rename(dev_get_priv(dev), old_path, new_path);
}

static int ramfs_fs_ln(struct udevice *dev, const char *path,
		       const char *target)
{
	return ramfs_ln(dev_get_priv(dev), path, target);
}

static int ramfs_fs_readlink(struct udevice *dev, const char *path, char *buf,
			     int size)
{
	return ramfs_readlink(dev_get_priv(dev), path, buf, size);
}

static int ramfs_fs_statfs(struct udevice *dev, struct fs_statfs *stats)
{
	return ramfs_statfs(dev_get_priv(dev), stats);
}

static const struct fs_ops ramfs_fs_ops = {
	.mount		= ramfs_fs_mount,
	.unmount	= ramfs_fs_unmount,
	.lookup_dir	= ramfs_fs_lookup_dir,
	.mkdir		= ramfs_fs_mkdir,
	.rmdir		= ramfs_fs_rmdir,
	.unlink		= ramfs_fs_unlink,
	.rename		= ramfs_fs_rename,
	.ln		= ramfs_fs_ln,
	.readlink	= ramfs_fs_readlink,
	.statfs		= ramfs_fs_statfs,
};

U_BOOT_DRIVER(ramfs) = {
	.name		= "ramfs",
	.id		= UCLASS_FS,
	.ops		= &ramfs_fs_ops,
	.probe		= ramfs_fs_probe,
	.remove		= ramfs_fs_remove,
	.priv_auto	= sizeof(struct ramfs),
};
