// SPDX-License-Identifier: GPL-2.0+
/*
 * Implementation of a menu in a scene
 *
 * Copyright 2022 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	LOGC_EXPO

#include <dm.h>
#include <expo.h>
#include <malloc.h>
#include <mapmem.h>
#include <menu.h>
#include <video.h>
#include <video_console.h>
#include <linux/input.h>
#include "scene_internal.h"

static void scene_menuitem_destroy(struct scene_menitem *item)
{
	free(item->name);
	free(item);
}

void scene_menu_destroy(struct scene_obj_menu *menu)
{
	struct scene_menitem *item, *next;

	list_for_each_entry_safe(item, next, &menu->item_head, sibling)
		scene_menuitem_destroy(item);
}

struct scene_menitem *scene_menuitem_find(const struct scene_obj_menu *menu,
					  int id)
{
	struct scene_menitem *item;

	list_for_each_entry(item, &menu->item_head, sibling) {
		if (item->id == id)
			return item;
	}

	return NULL;
}

struct scene_menitem *scene_menuitem_find_seq(const struct scene_obj_menu *menu,
					      uint seq)
{
	struct scene_menitem *item;
	uint i;

	i = 0;
	list_for_each_entry(item, &menu->item_head, sibling) {
		if (i == seq)
			return item;
		i++;
	}

	return NULL;
}

struct scene_menitem *scene_menuitem_find_val(const struct scene_obj_menu *menu,
					      int val)
{
	struct scene_menitem *item;
	uint i;

	i = 0;
	list_for_each_entry(item, &menu->item_head, sibling) {
		if (item->value == INT_MAX ? val == i : item->value == val)
			return item;
		i++;
	}

	return NULL;
}

/**
 * update_pointers() - Update the pointer object and handle highlights
 *
 * @menu: Menu to update
 * @id: ID of menu item to select/deselect
 * @point: true if @id is being selected, false if it is being deselected
 */
static int update_pointers(struct scene_obj_menu *menu, uint id, bool point)
{
	struct scene *scn = menu->obj.scene;
	const bool stack = scn->expo->show_highlight;
	const struct scene_menitem *item;
	int ret;

	item = scene_menuitem_find(menu, id);
	if (!item)
		return log_msg_ret("itm", -ENOENT);

	/* adjust the pointer object to point to the selected item */
	if (menu->pointer_id && item && point) {
		struct scene_obj *label;

		label = scene_obj_find(scn, item->label_id, SCENEOBJT_NONE);

		ret = scene_obj_set_pos(scn, menu->pointer_id,
					menu->obj.req_bbox.x0 +
					menu->pointer_xofs, label->req_bbox.y0);
		if (ret < 0)
			return log_msg_ret("ptr", ret);
	}

	if (stack) {
		uint id;
		int val;

		point &= scn->highlight_id == menu->obj.id;
		val = point ? SCENEOF_POINT : 0;
		id = item->desc_id;
		if (!id)
			id = item->label_id;
		if (!id)
			id = item->key_id;
		scene_obj_flag_clrset(scn, id, SCENEOF_POINT, val);
	}

	return 0;
}

/**
 * menu_point_to_item() - Point to a particular menu item
 *
 * Sets the currently pointed-to / highlighted menu item
 */
static int menu_point_to_item(struct scene_obj_menu *menu, uint item_id)
{
	int ret;

	if (menu->cur_item_id) {
		ret = update_pointers(menu, menu->cur_item_id, false);
		if (ret)
			return log_msg_ret("mpi", ret);
	}
	menu->cur_item_id = item_id;
	ret = update_pointers(menu, item_id, true);
	if (ret)
		return log_msg_ret("mpu", ret);

	return 0;
}

void scene_menu_calc_bbox(struct scene_obj_menu *menu,
			  struct vidconsole_bbox *bbox)
{
	const struct expo_theme *theme = &menu->obj.scene->expo->theme;
	const struct scene_menitem *item;
	int inset = theme->menu_inset;
	int i;

	for (i = 0; i < SCENEBB_count; i++)
		bbox[i].valid = false;

	scene_bbox_union(menu->obj.scene, menu->title_id, 0,
			 &bbox[SCENEBB_all]);

	list_for_each_entry(item, &menu->item_head, sibling) {
		struct vidconsole_bbox local;

		local.valid = false;
		scene_bbox_union(menu->obj.scene, item->label_id, inset,
				 &local);
		scene_bbox_union(menu->obj.scene, item->key_id, 0, &local);
		scene_bbox_union(menu->obj.scene, item->desc_id, 0, &local);
		scene_bbox_union(menu->obj.scene, item->preview_id, 0, &local);

		scene_bbox_join(&local, 0, &bbox[SCENEBB_all]);

		/* Get the bounding box of all individual fields */
		scene_bbox_union(menu->obj.scene, item->label_id, inset,
				 &bbox[SCENEBB_label]);
		scene_bbox_union(menu->obj.scene, item->key_id, inset,
				 &bbox[SCENEBB_key]);
		scene_bbox_union(menu->obj.scene, item->desc_id, inset,
				 &bbox[SCENEBB_desc]);

		if (menu->cur_item_id == item->id)
			scene_bbox_join(&local, 0, &bbox[SCENEBB_curitem]);
	}

	/*
	 * subtract the final menuitem's gap to keep the inset the same top and
	 * bottom
	 */
	bbox[SCENEBB_label].y1 -= theme->menuitem_gap_y;
}

static void scene_menu_calc_dims(struct scene *scn, struct scene_obj_menu *menu,
				 struct scene_obj_dims *dims)
{
	const struct scene_menitem *item;

	list_for_each_entry(item, &menu->item_head, sibling) {
		struct scene_obj_dims local;

		local.x = 0;
		local.y = 0;
		scene_dims_union(menu->obj.scene, item->label_id, &local);
		scene_dims_union(menu->obj.scene, item->key_id, &local);
		scene_dims_union(menu->obj.scene, item->desc_id, &local);
		scene_dims_union(menu->obj.scene, item->preview_id, &local);
		scene_dims_join(&local, &dims[SCENEBB_all]);

		/* Get the dimensions all individual fields */
		scene_dims_union(menu->obj.scene, item->label_id,
				 &dims[SCENEBB_label]);
		scene_dims_union(menu->obj.scene, item->key_id,
				 &dims[SCENEBB_key]);
		scene_dims_union(menu->obj.scene, item->desc_id,
				 &dims[SCENEBB_desc]);
	}
}

int scene_menu_arrange(struct scene *scn, struct expo_arrange_info *arr,
		       struct scene_obj_menu *menu)
{
	const bool open = menu->obj.flags & SCENEOF_OPEN;
	struct scene_obj_dims dims[SCENEBB_count], pointer_dims;
	struct expo *exp = scn->expo;
	const bool stack = exp->popup;
	const struct expo_theme *theme = &exp->theme;
	struct scene_menitem *item;
	int xsize = 0, ysize = 0;
	struct udevice *dev;
	uint sel_id;
	int startx, x, y;
	int ret;

	memset(&pointer_dims, '\0', sizeof(pointer_dims));
	menu->obj.dims.x = 0;
	menu->obj.dims.y = 0;

	memset(dims, '\0', sizeof(dims));
	scene_menu_calc_dims(scn, menu, dims);

	dev = scn->expo->display;
	if (dev) {
		struct video_priv *priv = dev_get_uclass_priv(dev);

		xsize = priv->xsize;
		ysize = priv->ysize;
	}

	startx = menu->obj.req_bbox.x0;
	y = menu->obj.req_bbox.y0;
	if (menu->title_id) {
		int width;

		ret = scene_obj_set_pos(scn, menu->title_id, startx, y);
		if (ret < 0)
			return log_msg_ret("tit", ret);

		ret = scene_obj_get_hw(scn, menu->title_id, &width);
		if (ret < 0)
			return log_msg_ret("hei", ret);

		if (stack)
			startx += arr->label_width + theme->menu_title_margin_x;
		else
			y += ret * 2;
	}

	if (menu->pointer_id) {
		const struct scene_obj *obj;

		obj = scene_obj_find(scn, menu->pointer_id, SCENEOBJT_NONE);
		if (!obj)
			return log_msg_ret("obj", -ENOENT);

		pointer_dims = obj->dims;
	}

	/*
	 * Currently everything is hard-coded to particular columns so this
	 * won't work on small displays and looks strange if the font size is
	 * small. This can be updated once text measuring is supported in
	 * vidconsole
	 */
	sel_id = menu->cur_item_id;
	list_for_each_entry(item, &menu->item_head, sibling) {
		bool selected;
		int height;

		x = startx;
		ret = scene_obj_get_hw(scn, item->label_id, NULL);
		if (ret < 0)
			return log_msg_ret("get", ret);
		height = ret;

		if (item->flags & SCENEMIF_GAP_BEFORE)
			y += height;

		/* select an item if not done already */
		if (!sel_id && !(item->flags & SCENEMIF_HEADER))
			sel_id = item->id;

		selected = sel_id == item->id;

		/*
		 * Put the label on the left, then leave a space for the
		 * pointer, then the key and the description
		 */
		ret = scene_obj_set_pos(scn, item->label_id, x, y);
		if (ret < 0)
			return log_msg_ret("nam", ret);
		scene_obj_set_hide(scn, item->label_id,
				   stack && !open && !selected);
		x += dims[SCENEBB_label].x + 50 + 18;

		/* space for the pointer */
		if (pointer_dims.x) {
			menu->pointer_xofs = x - startx;
			x += 12 + pointer_dims.x + 9;
		}

		if (item->key_id) {
			ret = scene_obj_set_pos(scn, item->key_id, x, y);
			if (ret < 0)
				return log_msg_ret("key", ret);
			x += 50;
		}

		if (item->desc_id) {
			ret = scene_obj_set_pos(scn, item->desc_id, x, y);
			if (ret < 0)
				return log_msg_ret("des", ret);
		}

		if (item->preview_id) {
			const struct scene_obj *obj;
			bool hide;

			/*
			 * put all previews on top of each other, on the right
			 * size of the display
			 */
			obj = scene_obj_find(scn, item->preview_id,
					     SCENEOBJT_NONE);
			ret = scene_obj_set_pos(scn, item->preview_id,
						xsize - obj->dims.x - 4, y);
			if (ret < 0)
				return log_msg_ret("prev", ret);

			hide = menu->cur_item_id != item->id;
			ret = scene_obj_set_hide(scn, item->preview_id, hide);
			if (ret < 0)
				return log_msg_ret("hid", ret);
		}

		menu->obj.dims.x = 160;
		if (!stack || open)
			y += height + theme->menuitem_gap_y;
	}

	/* line up the right size of each set of items */
	list_for_each_entry(item, &menu->item_head, sibling) {
		scene_obj_set_width_flags(menu->obj.scene, item->label_id,
					  dims[SCENEBB_label].x, 0);
		scene_obj_set_width_flags(menu->obj.scene, item->key_id,
					  dims[SCENEBB_key].x, 0);
		scene_obj_set_width_flags(menu->obj.scene, item->desc_id,
					  dims[SCENEBB_desc].x, 0);
	}

	if (sel_id)
		menu_point_to_item(menu, sel_id);
	menu->obj.dims.y = dims[SCENEBB_all].y;
	scene_obj_set_size(scn, menu->obj.id, menu->obj.dims.x,
			   menu->obj.dims.y);

	return 0;
}

int scene_menu(struct scene *scn, const char *name, uint id,
	       struct scene_obj_menu **menup)
{
	struct scene_obj_menu *menu;
	int ret;

	ret = scene_obj_add(scn, name, id, SCENEOBJT_MENU,
			    sizeof(struct scene_obj_menu),
			    (struct scene_obj **)&menu);
	if (ret < 0)
		return log_msg_ret("obj", -ENOMEM);

	if (menup)
		*menup = menu;
	INIT_LIST_HEAD(&menu->item_head);

	return menu->obj.id;
}

static struct scene_menitem *scene_menu_find_key(struct scene *scn,
						  struct scene_obj_menu *menu,
						  int key)
{
	struct scene_menitem *item;

	list_for_each_entry(item, &menu->item_head, sibling) {
		if (item->key_id) {
			struct scene_obj_txt *txt;
			const char *str;

			txt = scene_obj_find(scn, item->key_id, SCENEOBJT_TEXT);
			if (txt) {
				str = expo_get_str(scn->expo, txt->gen.str_id);
				if (str && *str == key)
					return item;
			}
		}
	}

	return NULL;
}

/**
 * menu_step() - find the next selectable item above or below the current one
 *
 * Section headers are skipped. If the menu wraps, the search continues from the
 * other end, stopping at @cur so that a menu with nothing else selectable
 * does not loop forever.
 *
 * @menu: Menu to search
 * @cur: Current item
 * @down: true to search downwards, false to search upwards
 * Return: next selectable item, or NULL if there is none in that direction
 */
static struct scene_menitem *menu_step(const struct scene_obj_menu *menu,
				       const struct scene_menitem *cur, bool down)
{
	const struct list_head *head = &menu->item_head;
	const struct list_head *pos = &cur->sibling;

	for (;;) {
		struct scene_menitem *item;

		pos = down ? pos->next : pos->prev;
		if (pos == head) {
			if (!menu->wrap)
				return NULL;
			pos = down ? head->next : head->prev;
		}
		item = list_entry(pos, struct scene_menitem, sibling);
		if (item == cur)
			return NULL;
		if (!(item->flags & SCENEMIF_HEADER))
			return item;
	}
}

int scene_menu_send_key(struct scene *scn, struct scene_obj_menu *menu, int key,
			struct expo_action *event)
{
	const bool open = menu->obj.flags & SCENEOF_OPEN;
	struct scene_menitem *item, *cur, *key_item;
	bool changed = false;

	cur = NULL;
	key_item = NULL;

	if (!list_empty(&menu->item_head)) {
		list_for_each_entry(item, &menu->item_head, sibling) {
			/* select an item if not done already */
			if (menu->cur_item_id == item->id) {
				cur = item;
				break;
			}
		}
	}

	if (!cur)
		return -ENOTTY;

	switch (key) {
	case BKEY_UP:
		item = menu_step(menu, cur, false);
		if (item)
			changed = true;
		else
			item = cur;

		/*
		 * issue an event even if the pointer did not move, so the
		 * caller knows that an attempt was made, e.g. to cancel an
		 * autoboot timeout
		 */
		event->type = EXPOACT_POINT_ITEM;
		event->select.id = item->id;
		event->select.changed = changed;
		log_debug("up to item %d\n", event->select.id);
		break;
	case BKEY_DOWN:
		item = menu_step(menu, cur, true);
		if (item)
			changed = true;
		else
			item = cur;

		event->type = EXPOACT_POINT_ITEM;
		event->select.id = item->id;
		event->select.changed = changed;
		log_debug("down to item %d\n", event->select.id);
		break;
	case BKEY_SELECT:
		/* a section header is never selected */
		if (cur->flags & SCENEMIF_HEADER)
			break;
		event->type = EXPOACT_SELECT;
		event->select.id = cur->id;
		log_debug("select item %d\n", event->select.id);
		break;
	case BKEY_QUIT:
		if (scn->expo->popup && open) {
			event->type = EXPOACT_CLOSE;
			event->select.id = menu->obj.id;
		} else {
			event->type = EXPOACT_QUIT;
			log_debug("menu quit\n");
		}
		break;
	case ' ':
		event->type = EXPOACT_SETTINGS;
		break;
	case '0'...'9':
		key_item = scene_menu_find_key(scn, menu, key);
		if (key_item) {
			event->type = EXPOACT_SELECT;
			event->select.id = key_item->id;
		}
		break;
	}

	return 0;
}

struct scene_menitem *scene_menu_within(const struct scene *scn,
					struct scene_obj_menu *menu,
					int x, int y)
{
	struct scene_menitem *item;

	list_for_each_entry(item, &menu->item_head, sibling) {
		log_debug("  item %d: label %d\n", item->id, item->label_id);
		bool within;

		within = scene_within(scn, item->label_id, x, y);
		log_debug("- item %d within %d\n", item->id, within);
		if (!within && !scn->expo->popup) {
			log_debug("- non-popup within key %d desc %d preview %d\n",
				  scene_within(scn, item->key_id, x, y),
				  scene_within(scn, item->desc_id, x, y),
				  scene_within(scn, item->preview_id, x, y));
			within |= scene_within(scn, item->key_id, x, y) ||
				scene_within(scn, item->desc_id, x, y) ||
				scene_within(scn, item->preview_id, x, y);
			log_debug("- popup within %d\n", within);
		}

		log_debug("- final within %d\n", within);
		if (within)
			return item;
	}

	return NULL;
}

int scene_menu_send_click(struct scene *scn, struct scene_obj_menu *menu, int x,
			  int y, struct expo_action *event)
{
	struct scene_menitem *item;

	if (scn->expo->popup)
		assert(menu->obj.flags & SCENEOF_OPEN);

	log_debug("menu %d '%s': x %d y %d\n", menu->obj.id, menu->obj.name,
		  x, y);

	item = scene_menu_within(scn, menu, x, y);
	if (!item) {
		log_debug("not found\n");
		return -ENOTTY;
	}

	if (scn->expo->popup) {
		assert(menu->obj.flags & SCENEOF_OPEN);
		/* Menu is open - point to item and close menu */
		event->type = EXPOACT_POINT_CLOSE;
		log_debug("point-close item %d\n", item->id);
	} else {
		event->type = EXPOACT_SELECT;
		log_debug("select item %d\n", item->id);
	}
	event->select.id = item->id;
		return 0;
}

int scene_menuitem(struct scene *scn, uint menu_id, const char *name, uint id,
		   uint key_id, uint label_id, uint desc_id, uint preview_id,
		   uint flags, struct scene_menitem **itemp)
{
	struct scene_obj_menu *menu;
	struct scene_menitem *item;

	menu = scene_obj_find(scn, menu_id, SCENEOBJT_MENU);
	if (!menu)
		return log_msg_ret("find", -ENOENT);

	/* a header is never selected, so a key would never fire */
	if ((flags & SCENEMIF_HEADER) && key_id)
		return log_msg_ret("hky", -EINVAL);

	/* Check that the text ID is valid */
	if (!scene_obj_find(scn, label_id, SCENEOBJT_TEXT))
		return log_msg_ret("txt", -EINVAL);

	item = calloc(1, sizeof(struct scene_menitem));
	if (!item)
		return log_msg_ret("item", -ENOMEM);
	item->name = strdup(name);
	if (!item->name) {
		free(item);
		return log_msg_ret("name", -ENOMEM);
	}

	item->id = resolve_id(scn->expo, id);
	item->key_id = key_id;
	item->label_id = label_id;
	item->desc_id = desc_id;
	item->preview_id = preview_id;
	item->flags = flags;
	item->value = INT_MAX;
	list_add_tail(&item->sibling, &menu->item_head);

	if (itemp)
		*itemp = item;

	return item->id;
}

int scene_menu_set_title(struct scene *scn, uint id, uint title_id)
{
	struct scene_obj_menu *menu;
	struct scene_obj_txt *txt;

	menu = scene_obj_find(scn, id, SCENEOBJT_MENU);
	if (!menu)
		return log_msg_ret("menu", -ENOENT);

	/* Check that the ID is valid */
	if (title_id) {
		txt = scene_obj_find(scn, title_id, SCENEOBJT_TEXT);
		if (!txt)
			return log_msg_ret("txt", -EINVAL);
	}

	menu->title_id = title_id;

	return 0;
}

int scene_menu_set_pointer(struct scene *scn, uint id, uint pointer_id)
{
	struct scene_obj_menu *menu;
	struct scene_obj *obj;

	menu = scene_obj_find(scn, id, SCENEOBJT_MENU);
	if (!menu)
		return log_msg_ret("menu", -ENOENT);

	/* Check that the ID is valid */
	if (pointer_id) {
		obj = scene_obj_find(scn, pointer_id, SCENEOBJT_NONE);
		if (!obj)
			return log_msg_ret("obj", -EINVAL);
	}

	menu->pointer_id = pointer_id;

	return 0;
}

int scene_menu_select_item(struct scene *scn, uint id, uint cur_item_id)
{
	struct scene_obj_menu *menu;
	const struct scene_menitem *item;
	int ret;

	menu = scene_obj_find(scn, id, SCENEOBJT_MENU);
	if (!menu)
		return log_msg_ret("menu", -ENOENT);

	item = scene_menuitem_find(menu, cur_item_id);
	if (item && (item->flags & SCENEMIF_HEADER))
		return log_msg_ret("hdr", -EINVAL);

	ret = menu_point_to_item(menu, cur_item_id);
	if (ret)
		return log_msg_ret("msi", ret);

	return 0;
}

int scene_menu_get_cur_item(struct scene *scn, uint id)
{
	struct scene_obj_menu *menu;

	menu = scene_obj_find(scn, id, SCENEOBJT_MENU);
	if (!menu)
		return log_msg_ret("menu", -ENOENT);

	return menu->cur_item_id;
}

int scene_menu_display(struct scene_obj_menu *menu)
{
	struct scene *scn = menu->obj.scene;
	struct scene_obj_txt *pointer;
	struct expo *exp = scn->expo;
	struct scene_menitem *item;
	const char *pstr;

	printf("U-Boot    :    Boot Menu\n\n");
	if (menu->title_id) {
		struct scene_obj_txt *txt;
		const char *str;

		txt = scene_obj_find(scn, menu->title_id, SCENEOBJT_TEXT);
		if (!txt)
			return log_msg_ret("txt", -EINVAL);

		str = expo_get_str(exp, txt->gen.str_id);
		printf("%s\n\n", str ? str : "");
	}

	if (list_empty(&menu->item_head))
		return 0;

	pointer = scene_obj_find(scn, menu->pointer_id, SCENEOBJT_TEXT);
	if (pointer)
		pstr = expo_get_str(scn->expo, pointer->gen.str_id);

	list_for_each_entry(item, &menu->item_head, sibling) {
		struct scene_obj_txt *key = NULL, *label = NULL;
		struct scene_obj_txt *desc = NULL;
		const char *kstr = NULL, *lstr = NULL, *dstr = NULL;

		key = scene_obj_find(scn, item->key_id, SCENEOBJT_TEXT);
		if (key)
			kstr = expo_get_str(exp, key->gen.str_id);

		label = scene_obj_find(scn, item->label_id, SCENEOBJT_TEXT);
		if (label)
			lstr = expo_get_str(exp, label->gen.str_id);

		desc = scene_obj_find(scn, item->desc_id, SCENEOBJT_TEXT);
		if (desc)
			dstr = expo_get_str(exp, desc->gen.str_id);

		printf("%3s  %3s  %-10s  %s\n",
		       pointer && menu->cur_item_id == item->id ? pstr : "",
		       kstr, lstr, dstr);
	}

	return -ENOTSUPP;
}

int scene_menu_render_deps(struct scene *scn, struct scene_obj_menu *menu)
{
	struct scene_menitem *item;

	scene_render_deps(scn, menu->title_id);
	scene_render_deps(scn, menu->cur_item_id);
	scene_render_deps(scn, menu->pointer_id);

	list_for_each_entry(item, &menu->item_head, sibling) {
		scene_render_deps(scn, item->key_id);
		scene_render_deps(scn, item->label_id);
		scene_render_deps(scn, item->desc_id);
	}

	return 0;
}

int scene_menu_set_wrap(struct scene *scn, uint id, bool wrap)
{
	struct scene_obj_menu *menu;

	menu = scene_obj_find(scn, id, SCENEOBJT_MENU);
	if (!menu)
		return log_msg_ret("menu", -ENOENT);

	menu->wrap = wrap;

	return 0;
}
