/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright 2022 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#ifndef __EXPO_H
#define __EXPO_H

#include <abuf.h>
#include <alist.h>
#include <video_defs.h>
#include <dm/ofnode_decl.h>
#include <linux/bitops.h>
#include <linux/list.h>
#include <video.h>

struct membuf;
struct udevice;

#include <cli.h>

/**
 * enum expo_id_t - standard expo IDs
 *
 * These are assumed to be in use at all times. Expos should use IDs starting
 * from EXPOID_BASE_ID,
 *
 * @EXPOID_NONE: Not used, invalid ID 0
 * @EXPOID_SAVE: User has requested that the expo data be saved
 * @EXPOID_DISCARD: User has requested that the expo data be discarded
 * @EXPOID_BASE_ID: First ID which can be used for expo objects
 */
enum expo_id_t {
	EXPOID_NONE,

	EXPOID_SAVE,
	EXPOID_DISCARD,

	EXPOID_BASE_ID = 5,
};

/**
 * enum expoact_type - types of actions reported by the expo
 *
 * @EXPOACT_NONE: no action
 * @EXPOACT_POINT_OBJ: object was highlighted (@id indicates which object)
 * @EXPOACT_POINT_ITEM: menu item was highlighted (@id indicates which item)
 * @EXPOACT_SELECT: menu item was selected (@id indicates which)
 * @EXPOACT_OPEN: menu was opened, so an item can be selected (@id indicates
 * which menu object)
 * @EXPOACT_CLOSE: menu was closed (@id indicates which menu object)
 * @EXPOACT_POINT_OPEN: menu item was pointed to and menu opened (@id indicates
 * which menu object)
 * @EXPOACT_POINT_CLOSE: menu item was pointed to and menu closed @id indicates
 * which menu item)
 * @EXPOACT_REPOINT_OPEN: menu closed, another menu opened (@prev_id indicates
 * the menu closed, @id indicates menu opened)
 * @EXPOACT_QUIT: request to exit the menu
 * @EXPOACT_CLICK: click on an object
 * @EXPOACT_SETTINGS: select menu settings
 */
enum expoact_type {
	EXPOACT_NONE,
	EXPOACT_POINT_OBJ,
	EXPOACT_POINT_ITEM,
	EXPOACT_SELECT,
	EXPOACT_OPEN,
	EXPOACT_CLOSE,
	EXPOACT_POINT_OPEN,
	EXPOACT_POINT_CLOSE,
	EXPOACT_REPOINT_OPEN,
	EXPOACT_QUIT,
	EXPOACT_CLICK,
	EXPOACT_SETTINGS,
};

/**
 * struct expo_action - an action report by the expo
 *
 * @type: Action type (EXPOACT_NONE if there is no action)
 * @select: Used for all actions except EXPOACT_NONE and EXPOACT_QUIT
 * @select.id: ID number of the object affected
 * @select.prev_id: ID number of the old object that was highlighted
 * @select.changed: true if the selection has changed since last time (only
 * valid for EXPOACT_POINT_ITEM)
 */
struct expo_action {
	enum expoact_type type;
	union {
		struct {
			int id;
			int prev_id;
			bool changed;
		} select;
	};
};

struct expo_test_mode;

/**
 * struct expo_theme - theme for the expo
 *
 * @font_size: Default font size for all text
 * @menu_inset: Inset width (on each side and top/bottom) for menu items
 * @menuitem_gap_y: Gap between menu items in pixels
 * @menu_title_margin_x: Gap between right side of menu title and left size of
 *	menu label
 * @textline_label_margin_x: Gap between right side of textline prompt and left
 *	side of editable text
 * @white_on_black: True to use white-on-black for the expo, false for
 *	black-on-white
 */
struct expo_theme {
	u32 font_size;
	u32 menu_inset;
	u32 menuitem_gap_y;
	u32 menu_title_margin_x;
	u32 textline_label_margin_x;
	bool white_on_black;
};

/**
 * struct expo - information about an expo
 *
 * A group of scenes which can be presented to the user, typically to obtain
 * input or to make a selection.
 *
 * @name: Name of the expo (allocated)
 * @display: Display to use (`UCLASS_VIDEO`), or NULL to use text mode
 * @cons: Console to use (`UCLASS_VIDEO_CONSOLE`), or NULL to use text mode
 * @mouse: Mouse to use (`UCLASS_MOUSE`), or NULL if no mouse
 * @scene_id: Current scene ID (0 if none)
 * @next_id: Next ID number to use, for automatic allocation
 * @action: Action selected by user. At present only one is supported, with the
 * @req_width: Requested width of the display
 * @req_height: Requested height of the display
 * type set to EXPOACT_NONE if there is no action
 * @text_mode: true to use text mode for the menu (no vidconsole)
 * @popup: true to use popup menus, instead of showing all items
 * @show_highlight: show a highlight bar on the selected menu item
 * @mouse_enabled: true if the mouse is enabled
 * @mouse_ptr: Mouse pointer image data, in any format which vidimg can draw
 * @mouse_size: Size of mouse pointer (width and height in pixels)
 * @mouse_pos: Current mouse position
 * @damage: Bounding box of the area that needs to be redrawn
 * @has_bg_rgb: true to use @bg_rgb as the background instead of black or white
 * @bg_rgb: Background colour as 0xRRGGBB used if @has_bg_rgb
 * @has_hl_rgb: true to use @hl_bg_rgb and @hl_fg_rgb for the highlight bar
 * @hl_bg_rgb: Colour of the highlight bar as 0xRRGGBB
 * @hl_fg_rgb: Colour of the text on the highlight bar as 0xRRGGBB
 * @priv: Private data for the controller
 * @done: Indicates that a cedit session is complete and the user has quit
 * @save: Indicates that cedit data should be saved, rather than discarded
 * @test: Pointer to test mode information, NULL if not allocated
 * @theme: Information about fonts styles, etc.
 * @scene_head: List of scenes
 * @str_head: list of strings
 * @cch: Keyboard context for input
 * @last_key_ms: timestamp of the last key received
 */
struct expo {
	char *name;
	struct udevice *display;
	struct udevice *cons;
	struct udevice *mouse;
	uint scene_id;
	uint next_id;
	struct expo_action action;
	int req_width;
	int req_height;
	bool text_mode;
	bool popup;
	bool show_highlight;
	bool mouse_enabled;
	struct abuf mouse_ptr;
	struct vid_size mouse_size;
	struct vid_pos mouse_pos;
	struct vid_bbox damage;
	bool has_bg_rgb;
	u32 bg_rgb;
	bool has_hl_rgb;
	u32 hl_bg_rgb;
	u32 hl_fg_rgb;
	void *priv;
	bool done;
	bool save;
	struct expo_test_mode *test;
	struct expo_theme theme;
	struct list_head scene_head;
	struct list_head str_head;
	struct cli_ch_state cch;
	ulong last_key_ms;
};

/**
 * struct expo_string - a string that can be used in an expo
 *
 * @id: ID number of the string
 * @buf: String (contains nul terminator)
 * @sibling: Node to link this object to its siblings
 */
struct expo_string {
	uint id;
	struct abuf buf;
	struct list_head sibling;
};

/**
 * struct scene - information about a scene in an expo
 *
 * A collection of text/image/menu items in an expo
 *
 * @expo: Expo this scene is part of
 * @name: Name of the scene (allocated)
 * @id: ID number of the scene
 * @title_id: String ID of title of the scene (allocated)
 * @prompt_id: String ID of prompt of the scene (allocated)
 * @highlight_id: ID of highlighted object, if any
 * @cls: cread state to use for input
 * @buf: Buffer for input
 * @sibling: Node to link this scene to its siblings
 * @obj_head: List of objects in the scene
 */
struct scene {
	struct expo *expo;
	char *name;
	uint id;
	uint title_id;
	uint prompt_id;
	uint highlight_id;
	struct cli_line_state cls;
	struct abuf buf;
	struct list_head sibling;
	struct list_head obj_head;
};

/**
 * enum scene_obj_t - type of a scene object
 *
 * @SCENEOBJT_NONE: Used to indicate that the type does not matter
 * @SCENEOBJT_IMAGE: Image data to render
 * @SCENEOBJT_BOX: Rectangular box
 * @SCENEOBJT_TEXT: Text line to render
 * @SCENEOBJT_MENU: Menu containing items the user can select
 * @SCENEOBJT_TEXTLINE: Line of text the user can edit
 * @SCENEOBJT_TEXTEDIT: Simple text editor
 */
enum scene_obj_t {
	SCENEOBJT_NONE		= 0,
	SCENEOBJT_IMAGE,
	SCENEOBJT_TEXT,
	SCENEOBJT_BOX,

	/* types from here on can be highlighted */
	SCENEOBJT_MENU,
	SCENEOBJT_TEXTLINE,
	SCENEOBJT_TEXTEDIT,
};

/**
 * struct scene_obj_offset - Offsets for drawing the object
 *
 * Stores the offset from x0, x1 at which objects are drawn
 *
 * @xofs: x offset
 * @yofs: y offset
 */
struct scene_obj_offset {
	int xofs;
	int yofs;
};

/**
 * struct scene_obj_dims - Dimensions of the object being drawn
 *
 * Image and text objects have a dimension which can change depending on what
 * they contain. For images this stores the size. For text it stores the size as
 * rendered on the display
 *
 * @x: x dimension
 * @y: y dimension
 */
struct scene_obj_dims {
	int x;
	int y;
};

/* special values for dimensions */
enum {
	/* width/height of the display */
	SCENEOB_DISPLAY_MAX	= 0x7f000000,
};

/**
 * enum scene_obj_halign - Horizontal alignment of objects
 *
 * Objects are normally drawn on the left size of their bounding box. This
 * properly allows aligning on the right or having the object centred.
 *
 * @SCENEOA_LEFT: Left of object is aligned with its x coordinate
 * @SCENEOA_RIGHT: Right of object is aligned with x + w
 * @SCENEOA_CENTRE: Centre of object is aligned with centre of bounding box
 * @SCENEOA_TOP: Left of object is aligned with its x coordinate
 * @SCENEOA_BOTTOM: Right of object is aligned with x + w
 *
 * Note: It would be nice to make this a char type but Sphinx riddles:
 * ./include/expo.h:258: error: Cannot parse enum!
 * enum scene_obj_align : char {
 */
enum scene_obj_align {
	SCENEOA_LEFT,
	SCENEOA_RIGHT,
	SCENEOA_CENTRE,
	SCENEOA_TOP = SCENEOA_LEFT,
	SCENEOA_BOTTOM = SCENEOA_RIGHT,
};

/**
 * enum scene_obj_flags_t - flags for objects
 *
 * @SCENEOF_HIDE: object should be hidden
 * @SCENEOF_POINT: object should be highlighted
 * @SCENEOF_OPEN: object should be opened (e.g. menu is opened so that an option
 * can be selected)
 * @SCENEOF_SIZE_VALID: object's size (width/height) is valid, so any adjustment
 * to x0/y0 should maintain the width/height of the object
 * @SCENEOF_SYNC_POS: object's position has changed
 * @SCENEOF_SYNC_SIZE: object's size (width/height) has changed
 * @SCENEOF_SYNC_WIDTH: object's widget has changed
 * @SCENEOF_SYNC_BBOX: object's bounding box has changed
 * @SCENEOF_MANUAL: manually arrange the items associated with this object
 * @SCENEOF_DIRTY: object has been modified and needs to be redrawn
 * @SCENEOF_PASSWORD: textline input should show stars instead of characters
 * @SCENEOF_MULTILINE: textedit allows multiline input (Enter adds newline)
 * @SCENEOF_LAST: used just as a check for the size of the flags mask
 */
enum scene_obj_flags_t {
	SCENEOF_HIDE	= 1 << 0,
	SCENEOF_POINT	= 1 << 1,
	SCENEOF_OPEN	= 1 << 2,
	SCENEOF_SIZE_VALID	= BIT(3),
	SCENEOF_SYNC_POS		= BIT(4),
	SCENEOF_SYNC_SIZE	= BIT(5),
	SCENEOF_SYNC_WIDTH	= BIT(6),
	SCENEOF_SYNC_BBOX	= BIT(7),
	SCENEOF_MANUAL		= BIT(8),
	SCENEOF_DIRTY		= BIT(9),
	SCENEOF_PASSWORD	= BIT(10),
	SCENEOF_MULTILINE	= BIT(11),

	SCENEOF_LAST,	/* check for size of flags below */
};

enum {
	/* Maximum number of characters allowed in an line editor */
	EXPO_MAX_CHARS		= 250,
};

/**
 * struct scene_obj - information about an object in a scene
 *
 * @scene: Scene that this object relates to
 * @name: Name of the object (allocated)
 * @id: ID number of the object
 * @type: Type of this object
 * @req_bbox: Requested bounding box for this object, synced to @bbox when scene is
 * arranged
 * @bbox: Bounding box for this object (internal use only)
 * @ofs: Offset from x0, y0 where the object is drawn (internal use only)
 * @dims: Dimensions of the text/image; may be smaller than bbox
 * (internal use only)
 * @horiz: Horizonal alignment
 * @vert: Vertical alignment
 * @flags: Flags for this object
 * @bit_length: Number of bits used for this object in CMOS RAM
 * @start_bit: Start bit to use for this object in CMOS RAM
 * @sibling: Node to link this object to its siblings
 */
struct scene_obj {
	struct scene *scene;
	char *name;
	uint id;
	enum scene_obj_t type;
	struct vid_bbox req_bbox;
	struct vid_bbox bbox;
	struct scene_obj_offset ofs;
	struct scene_obj_dims dims;
	enum scene_obj_align horiz;
	enum scene_obj_align vert;
	u16 flags;
	u16 start_bit;
	u8 bit_length;
	struct list_head sibling;
};

/* Ensure the largest flag value fits in the flags field */
_Static_assert(SCENEOF_LAST < BIT(sizeof(((struct scene_obj *)0)->flags) * 8),
	       "scene_obj flags exceed flags field capacity");

/* object can be highlighted when moving around expo */
static inline bool scene_obj_can_highlight(const struct scene_obj *obj)
{
	return obj->type >= SCENEOBJT_MENU;
}

/**
 * struct scene_obj_img - information about an image object in a scene
 *
 * This is a rectangular image which is blitted onto the display
 *
 * @obj: Basic object information
 * @buf: Image data, in any format which vidimg can draw. The size is
 *	VIDIMG_SIZE_UNKNOWN if it is not known
 */
struct scene_obj_img {
	struct scene_obj obj;
	struct abuf buf;
};

/**
 * enum scene_colour_t - how an object's colour is specified
 *
 * @SCENECOL_NONE: Use the default colour
 * @SCENECOL_INDEX: Use a console colour, enum colour_idx
 * @SCENECOL_RGB: Use an RGB value as 0xRRGGBB
 */
enum scene_colour_t {
	SCENECOL_NONE,
	SCENECOL_INDEX,
	SCENECOL_RGB,
};

/**
 * struct scene_txt_generic - Generic information common to text objects
 *
 * @str_id: ID of the text string to display
 * @font_name: Name of font (allocated by caller)
 * @font_size: Nominal size of font in pixels
 * @colour_type: How @colour is to be interpreted, SCENECOL_NONE for default
 * @colour: Foreground colour to use, depending on @colour_type
 * @lines: alist of struct vidconsole_mline with a separate record for each
 *	line of text
 */
struct scene_txt_generic {
	uint str_id;
	const char *font_name;
	uint font_size;
	enum scene_colour_t colour_type;
	uint colour;
	struct alist lines;
};

/**
 * struct scene_obj_txt - information about a text object in a scene
 *
 * This is a single-line text object
 *
 * @obj: Basic object information
 * @gen: Generic information common to all objects which show text
 */
struct scene_obj_txt {
	struct scene_obj obj;
	struct scene_txt_generic gen;
};

/**
 * struct scene_obj_menu - information about a menu object in a scene
 *
 * A menu has a number of items which can be selected by the user
 *
 * It also has:
 *
 * - a text/image object (@pointer_id) which points to the current item
 *   (@cur_item_id)
 *
 * - a preview object which shows an image related to the current item
 *
 * @obj: Basic object information
 * @title_id: ID of the title text object (not string ID), or 0 if none
 * @cur_item_id: ID of the current menu item, or 0 if none
 * @pointer_id: ID of the object pointing to the current selection
 * @pointer_xofs: x position of pointer relative to the left side of the menu
 * @wrap: true to move from the last item to the first, and back, on up/down
 * @item_head: List of items in the menu
 */
struct scene_obj_menu {
	struct scene_obj obj;
	uint title_id;
	uint cur_item_id;
	uint pointer_id;
	int pointer_xofs;
	bool wrap;
	struct list_head item_head;
};

/**
 * enum scene_menuitem_flags_t - flags for menu items
 *
 * @SCENEMIF_GAP_BEFORE: Add a gap before this item
 * @SCENEMIF_HEADER: Item is a section header (shown but never selectable)
 */
enum scene_menuitem_flags_t {
	SCENEMIF_GAP_BEFORE	= 1 << 0,
	SCENEMIF_HEADER		= 1 << 1,
};

/**
 * struct scene_menitem - a menu item in a menu
 *
 * A menu item has:
 *
 * - text object holding the name (short) and description (can be longer)
 * - a text object holding the keypress
 *
 * @name: Name of the item (this is allocated by this call)
 * @id: ID number of the object
 * @key_id: ID of text object to use as the keypress to show
 * @label_id: ID of text object to use as the label text
 * @desc_id: ID of text object to use as the description text
 * @preview_id: ID of the preview object, or 0 if none
 * @flags: Flags for this item
 * @value: Value for this item, or INT_MAX to use sequence
 * @sibling: Node to link this item to its siblings
 */
struct scene_menitem {
	char *name;
	uint id;
	uint key_id;
	uint label_id;
	uint desc_id;
	uint preview_id;
	uint flags;
	int value;
	struct list_head sibling;
};

/**
 * struct scene_txtin - generic info for text-input objects
 *
 * @label_id: ID of the label text object (not string ID), or 0 if none
 * @edit_id: ID of the editable text object (not string ID)
 * @line_chars: Nominal number of characters in a line
 * @buf: Text buffer containing current text
 * @ctx: Vidconsole context for this text-input object
 * @cls: CLI line state for text editing
 */
struct scene_txtin {
	uint label_id;
	uint edit_id;
	uint line_chars;
	struct abuf buf;
	void *ctx;
	struct cli_line_state cls;
};

/**
 * struct scene_obj_textline - information about a textline in a scene
 *
 * A textline has a prompt and a line of editable text
 *
 * @obj: Basic object information
 * @tin: Text-input info
 * @pos: Cursor position
 */
struct scene_obj_textline {
	struct scene_obj obj;
	struct scene_txtin tin;
	uint pos;
};

/**
 * struct scene_obj_box - information about a box in a scene
 *
 * A box surrounds a part of the screen with a border
 *
 * @obj: Basic object information
 * @width: Line-width in pixels
 * @fill: true to fill the box, false to draw outline only
 * @has_rgb: true to draw in @rgb instead of the default foreground colour
 * @rgb: Colour to draw in as 0xRRGGBB used if @has_rgb
 */
struct scene_obj_box {
	struct scene_obj obj;
	uint width;
	bool fill;
	bool has_rgb;
	u32 rgb;
};

/**
 * struct scene_obj_txtedit - information about a textedit in a scene
 *
 * A text editor which allows users to edit a small text file
 *
 * @obj: Basic object information
 * @tin: Text-input info
 */
struct scene_obj_txtedit {
	struct scene_obj obj;
	struct scene_txtin tin;
};

/**
 * struct expo_arrange_info - Information used when arranging a scene
 *
 * @label_width: Maximum width of labels in scene
 */
struct expo_arrange_info {
	int label_width;
};

/**
 * expo_new() - create a new expo
 *
 * Allocates a new expo
 *
 * @name: Name of expo (this is allocated by this call)
 * @priv: Private data for the controller
 * @expp: Returns a pointer to the new expo on success
 * Returns: 0 if OK, -ENOMEM if out of memory
 */
int expo_new(const char *name, void *priv, struct expo **expp);

/**
 * expo_destroy() - Destroy an expo and free all its memory
 *
 * @exp: Expo to destroy
 */
void expo_destroy(struct expo *exp);

/**
 * expo_set_dynamic_start() - Set the start of the 'dynamic' IDs
 *
 * It is common for a set of 'static' IDs to be used to refer to objects in the
 * expo. These typically use an enum so that they are defined in sequential
 * order.
 *
 * Dynamic IDs (for objects not in the enum) are intended to be used for
 * objects to which the code does not need to refer. These are ideally located
 * above the static IDs.
 *
 * Use this function to set the start of the dynamic range, making sure that the
 * value is higher than all the statically allocated IDs.
 *
 * @exp: Expo to update
 * @dyn_start: Start ID that expo should use for dynamic allocation
 */
void expo_set_dynamic_start(struct expo *exp, uint dyn_start);

/**
 * expo_str() - add a new string to an expo
 *
 * @exp: Expo to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @str: Pointer to text to display (allocated by caller)
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int expo_str(struct expo *exp, const char *name, uint id, const char *str);

/**
 * expo_get_str() - Get a string by ID
 *
 * @exp: Expo to use
 * @id: String ID to look up
 * @returns string, or NULL if not found
 */
const char *expo_get_str(struct expo *exp, uint id);

/**
 * expo_edit_str() - Make a string writeable
 *
 * This allows a string to be updated under the control of the caller. The
 * buffer must remain valid while the expo is active.
 *
 * @exp: Expo to use
 * @id: String ID to look up
 * @orig: If non-NULL, returns the original buffer, which can be used by the
 *	caller. It is no-longer used by expo so must be uninited by the caller.
 *	It contains a snapshot of the string contents
 * @copyp: Returns a pointer to the new, writeable buffer
 * Return: 0 if OK, -ENOENT if the id was not found, -ENOMEM if out of memory
 */
int expo_edit_str(struct expo *exp, uint id, struct abuf *orig,
		  struct abuf **copyp);

/**
 * expo_set_display() - set the display to use for a expo
 *
 * @exp: Expo to update
 * @dev: Display to use (`UCLASS_VIDEO`), NULL to use text mode
 * Returns: 0 (always)
 */
int expo_set_display(struct expo *exp, struct udevice *dev);

/**
 * expo_calc_dims() - Calculate the dimensions of the objects
 *
 * Updates the width and height of all objects based on their contents
 *
 * @exp: Expo to update
 * Returns 0 if OK, -ENOTSUPP if there is no graphical console
 */
int expo_calc_dims(struct expo *exp);

/**
 * expo_set_scene_id() - Set the current scene ID
 *
 * @exp: Expo to update
 * @scene_id: New scene ID to use (0 to select no scene)
 * Returns: 0 if OK, -ENOENT if there is no scene with that ID
 */
int expo_set_scene_id(struct expo *exp, uint scene_id);

/**
 * expo_first_scene_id() - Get the ID of the first scene
 *
 * @exp: Expo to check
 * Returns: Scene ID of first scene, or -ENOENT if there are no scenes
 */
int expo_first_scene_id(struct expo *exp);

/**
 * expo_render() - render the expo on the display / console
 *
 * @exp: Expo to render
 *
 * Returns: 0 if OK, -ECHILD if there is no current scene, -ENOENT if the
 * current scene is not found, other error if something else goes wrong
 */
int expo_render(struct expo *exp);

/**
 * expo_render_dirty() - render the dirty portion of expo on the display
 *
 * Only the objects within the damage bbox are rendered. The others are
 * assumed to be up-to-date.
 *
 * @exp: Expo to render
 * Return: 0 if OK, -ECHILD if there is no current scene, -ENOENT if the
 * current scene is not found, other error if something else goes wrong
 */
int expo_render_dirty(struct expo *exp);

/**
 * expo_arrange() - Arrange the current scene to deal with object sizes
 *
 * Updates any menus in the current scene so that their objects are in the right
 * place. Does nothing if there is no scene
 *
 * @exp: Expo to arrange
 * Returns: 0 if OK, -ve on error
 */
int expo_arrange(struct expo *exp);

/**
 * expo_set_text_mode() - Controls whether the expo renders in text mode
 *
 * @exp: Expo to update
 * @text_mode: true to use text mode, false to use the console
 */
void expo_set_text_mode(struct expo *exp, bool text_mode);

/**
 * expo_set_mouse_enable() - Controls whether the expo enables mouse input
 *
 * @exp: Expo to update
 * @enable: true to enable mouse input, false to disable
 * Returns: 0 if OK, or -ve error if no mouse found
 */
int expo_set_mouse_enable(struct expo *exp, bool enable);

/**
 * expo_set_bg_rgb() - Set the background colour of the expo
 *
 * By default the display is cleared to black or white depending on the video
 * device's white_on_black setting. This selects another colour instead, which
 * is also used as the background of text while the expo is rendered. The
 * colour stays in effect for the life of the expo, there is no way to go back
 * to the default.
 *
 * @exp: Expo to update
 * @rgb: Background colour as 0xRRGGBB
 */
void expo_set_bg_rgb(struct expo *exp, u32 rgb);

/**
 * expo_set_highlight_rgb() - Set the colours of the highlight bar
 *
 * By default the selected menu item is shown in reverse video. This selects
 * the colours to use instead, while a menu item is selected.
 *
 * @exp: Expo to update
 * @bg_rgb: Colour of the bar as 0xRRGGBB
 * @fg_rgb: Colour of the text on the bar as 0xRRGGBB
 */
void expo_set_highlight_rgb(struct expo *exp, u32 bg_rgb, u32 fg_rgb);

/**
 * scene_new() - create a new scene in a expo
 *
 * The scene is given the ID @id which must be unique across all scenes, objects
 * and items. The expo's @next_id is updated to at least @id + 1
 *
 * @exp: Expo to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new scene (0 to allocate one)
 * @scnp: Returns a pointer to the new scene on success
 * Returns: ID number for the scene (typically @id), or -ve on error
 */
int scene_new(struct expo *exp, const char *name, uint id, struct scene **scnp);

/**
 * expo_lookup_scene_id() - Look up a scene by ID
 *
 * @exp: Expo to check
 * @scene_id: Scene ID to look up
 * @returns pointer to scene if found, else NULL
 */
struct scene *expo_lookup_scene_id(struct expo *exp, uint scene_id);

/**
 * scene_highlight_first() - Highlight the first item in a scene
 *
 * This highlights the first item, so that the user can see that it is pointed
 * to
 *
 * @scn: Scene to update
 */
void scene_highlight_first(struct scene *scn);

/**
 * scene_set_highlight_id() - Set the object which is highlighted
 *
 * Sets a new object to highlight in the scene
 *
 * @scn: Scene to update
 * @id: ID of object to highlight
 */
void scene_set_highlight_id(struct scene *scn, uint id);

/**
 * scene_img_set_data() - Set the image data for an image object
 *
 * @scn: Scene to update
 * @id: ID of existing image obejct
 * @data: Image data to use, which is not copied
 * @size: Size of image data, or VIDIMG_SIZE_UNKNOWN
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_img_set_data(struct scene *scn, uint id, const void *data,
		       size_t size);

/**
 * scene_set_open() - Set whether an item is open or not
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @open: true to open the object, false to close it
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_set_open(struct scene *scn, uint id, bool open);

/**
 * scene_obj_count() - Count the number of objects in a scene
 *
 * @scn: Scene to check
 * Returns: number of objects in the scene, 0 if none
 */
int scene_obj_count(struct scene *scn);

/**
 * scene_img() - add a new image to a scene
 *
 * @scn: Scene to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @data: Pointer to image data, which is not copied
 * @size: Size of the image data, or VIDIMG_SIZE_UNKNOWN
 * @imgp: If non-NULL, returns the new object
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int scene_img(struct scene *scn, const char *name, uint id, const void *data,
	      size_t size, struct scene_obj_img **imgp);

/**
 * scene_txt() - add a new text object to a scene
 *
 * @scn: Scene to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @str_id: ID of the string to use
 * @txtp: If non-NULL, returns the new object
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int scene_txt(struct scene *scn, const char *name, uint id, uint str_id,
	      struct scene_obj_txt **txtp);

/**
 * scene_txt_str() - add a new string to expo and text object to a scene
 *
 * @scn: Scene to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @str_id: ID of the string to use
 * @str: Pointer to text to display (allocated by caller)
 * @txtp: If non-NULL, returns the new object
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int scene_txt_str(struct scene *scn, const char *name, uint id, uint str_id,
		  const char *str, struct scene_obj_txt **txtp);

/**
 *  scene_menu() - create a menu
 *
 * @scn: Scene to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @menup: If non-NULL, returns the new object
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int scene_menu(struct scene *scn, const char *name, uint id,
	       struct scene_obj_menu **menup);

/**
 *  scene_textline() - create a textline
 *
 * @scn: Scene to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @line_chars: Number of characters in a line (also a hard limit)
 * @tlinep: If non-NULL, returns the new object
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int scene_textline(struct scene *scn, const char *name, uint id,
		   uint line_chars, struct scene_obj_textline **tlinep);

/**
 *  scene_box() - create a box
 *
 * @scn: Scene to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @width: Line-width in pixels
 * @fill: true to fill the box, false to draw outline only
 * @boxp: If non-NULL, returns the new object
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int scene_box(struct scene *scn, const char *name, uint id, uint width,
	      bool fill, struct scene_obj_box **boxp);

/**
 * scene_box_set_fill() - Set the fill property of a box object
 *
 * @scn: Scene containing the box
 * @id: ID of the box object to update
 * @fill: true to fill the box, false to draw outline only
 * Returns: 0 if OK, -ENOENT if the object is not found or is not a box
 */
int scene_box_set_fill(struct scene *scn, uint id, bool fill);

/**
 * scene_box_set_rgb() - Set the colour of a box
 *
 * A box with a bounding box no taller than its line-width is a solid line, so
 * this can be used to draw a horizontal rule.
 *
 * @scn: Scene to update
 * @id: ID of box object to update
 * @rgb: Colour to draw the box in as 0xRRGGBB
 * Return: 0 if OK, -ENOENT if @id is not a box
 */
int scene_box_set_rgb(struct scene *scn, uint id, u32 rgb);

/**
 *  scene_texted() - create a text editor
 *
 * @scn: Scene to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @line_chars: Nominal number of characters in a line
 * @teditp: If non-NULL, returns the new object
 * Returns: ID number for the object (typically @id), or -ve on error
 */
int scene_texted(struct scene *scn, const char *name, uint id,
		 uint line_chars, struct scene_obj_txtedit **teditp);

/**
 * scene_txt_set_font() - Set the font for an object
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @font_name: Font name to use (allocated by caller)
 * @font_size: Font size to use (nominal height in pixels)
 */
int scene_txt_set_font(struct scene *scn, uint id, const char *font_name,
		       uint font_size);

/**
 * scene_txted_set_font() - Set the font for an object
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @font_name: Font name to use (allocated by caller)
 * @font_size: Font size to use (nominal height in pixels)
 */
int scene_txted_set_font(struct scene *scn, uint id, const char *font_name,
			 uint font_size);

/**
 * scene_txt_set_colour() - Set the foreground colour of a text object
 *
 * The colour is ignored while the object is highlighted.
 *
 * @scn: Scene to update
 * @id: ID of text object to update
 * @colour: Foreground colour to use
 * Return: 0 if OK, -ENOENT if @id is not a text object
 */
int scene_txt_set_colour(struct scene *scn, uint id, enum colour_idx colour);

/**
 * scene_txt_set_rgb() - Set the foreground colour of a text object to an RGB
 *
 * Similar to scene_txt_set_colour() but allows any colour rather than one
 * of the console colours. It replaces any colour set with
 * scene_txt_set_colour(). The colour is ignored while the object is
 * highlighted.
 *
 * @scn: Scene to update
 * @id: ID of text object to update
 * @rgb: Foreground colour to use as 0xRRGGBB
 * Return: 0 if OK, -ENOENT if @id is not a text object
 */
int scene_txt_set_rgb(struct scene *scn, uint id, u32 rgb);

/**
 * scene_obj_set_pos() - Set the postion of an object
 *
 * The given position is marked as 'requested' and will be applied when the
 * scene is next arranged
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @x: x position, in pixels from left side
 * @y: y position, in pixels from top
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_pos(struct scene *scn, uint id, int x, int y);

/**
 * scene_obj_set_size() - Set the size of an object
 *
 * The given size is marked as 'requested' and will be applied when the scene
 * is next arranged
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @w: width in pixels
 * @h: height in pixels
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_size(struct scene *scn, uint id, int w, int h);

/**
 * scene_obj_set_width_flags() - Set the width of an object, with flags
 *
 * The given width is marked as 'requested' and will be applied when the scene
 * is next arranged. The object flags are ORed with @flags
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @w: width in pixels
 * @flags: Flags to OR with the current flags
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_width_flags(struct scene *scn, uint id, int w, uint flags);

/**
 * scene_obj_set_width() - Set the width of an object
 *
 * The given width is marked as 'requested' and will be applied when the scene
 * is next arranged
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @w: width in pixels
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_width(struct scene *scn, uint id, int w);

/**
 * scene_obj_set_bbox() - Set the bounding box of an object
 *
 * The given bounding box is marked as 'requested' and will be applied when the
 * scene is next arranged
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @x0: x position, in pixels from left side
 * @y0: y position, in pixels from top
 * @x1: ending x position (right side)
 * @y1: ending y position (botton side)
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_bbox(struct scene *scn, uint id, int x0, int y0, int x1,
		       int y1);

/**
 * scene_obj_set_halign() - Set the horizontal alignment of an object
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @aln: Horizontal alignment to use
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_halign(struct scene *scn, uint id, enum scene_obj_align aln);

/**
 * scene_obj_set_valign() - Set the vertical alignment of an object
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @aln: Vertical alignment to use
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_valign(struct scene *scn, uint id, enum scene_obj_align aln);

/**
 * scene_obj_set_hide() - Set whether an object is hidden
 *
 * The update happens when the expo is next rendered.
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @hide: true to hide the object, false to show it
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_hide(struct scene *scn, uint id, bool hide);

/**
 * scene_obj_set_manual() - Set whether an object arranges its dependents
 *
 * When this is enabled, scene_arrange() will refrain from moving objects
 * attached to this one. E.g. for a menu, normally it moves text objects
 * associated with the menu.
 *
 * @scn: Scene to update
 * @id: ID of object to update
 * @manual: true to disable arrange dependents when this object is updated
 * Returns: 0 if OK, -ENOENT if @id is invalid
 */
int scene_obj_set_manual(struct scene *scn, uint id, bool manual);

/**
 * scene_menu_set_title() - Set the title of a menu
 *
 * @scn: Scene to update
 * @id: ID of menu object to update
 * @title_id: ID of text object to use as the title
 * Returns: 0 if OK, -ENOENT if @id is invalid, -EINVAL if @title_id is invalid
 */
int scene_menu_set_title(struct scene *scn, uint id, uint title_id);

/**
 * scene_menu_set_pointer() - Set the item pointer for a menu
 *
 * This is a visual indicator of the current item, typically a ">" character
 * which sits next to the current item and moves when the user presses the
 * up/down arrow keys
 *
 * @scn: Scene to update
 * @id: ID of menu object to update
 * @cur_item_id: ID of text or image object to use as a pointer to the current
 * item
 * Returns: 0 if OK, -ENOENT if @id is invalid, -EINVAL if @cur_item_id is invalid
 */
int scene_menu_set_pointer(struct scene *scn, uint id, uint cur_item_id);

/**
 * scene_menu_select_item() - move the pointer/highlight to an item
 *
 * @scn: Scene to update
 * @id: ID of menu object to update
 * @sel_id: ID of the menuitem to select
 * Return 0 on success, -ENOENT if there was no such item
 */
int scene_menu_select_item(struct scene *scn, uint id, uint sel_id);

/**
 * scene_menu_get_cur_item() - get the currently pointed-to item
 *
 * @scn: Scene to update
 * @id: ID of menu object to update
 * Return ID of the current item the menu is pointing to, -ENOENT if @id is not
 * valid, 0 if no item is pointed to
 */
int scene_menu_get_cur_item(struct scene *scn, uint id);

/**
 * scene_menu_set_wrap() - set whether up/down wrap around the ends of a menu
 *
 * By default the highlight stops at the first and last selectable item.
 *
 * @scn: Scene to update
 * @id: ID of menu object to update
 * @wrap: true to wrap around
 * Return: 0 if OK, -ENOENT if @id is not a menu
 */
int scene_menu_set_wrap(struct scene *scn, uint id, bool wrap);

/**
 * scene_obj_get_hw() - Get width and height of an object in a scene
 *
 * @scn: Scene to check
 * @id: ID of menu object to check
 * @widthp: If non-NULL, returns width of object in pixels
 * Returns: Height of object in pixels
 */
int scene_obj_get_hw(struct scene *scn, uint id, int *widthp);

/**
 * scene_menuitem() - Add an item to a menu
 *
 * @scn: Scene to update
 * @menu_id: ID of menu object to update
 * @name: Name to use (this is allocated by this call)
 * @id: ID to use for the new object (0 to allocate one)
 * @key_id: ID of text object to use as the keypress to show
 * @label_id: ID of text object to use as the label text
 * @desc_id: ID of text object to use as the description text
 * @preview_id: ID of object to use as the preview (text or image)
 * @flags: Flags for this item (enum scene_menuitem_flags_t)
 * @itemp: If non-NULL, returns the new object
 * Returns: ID number for the item (typically @id), or -ve on error
 */
int scene_menuitem(struct scene *scn, uint menu_id, const char *name, uint id,
		   uint key_id, uint label_id, uint desc_id, uint preview_id,
		   uint flags, struct scene_menitem **itemp);

/**
 * scene_arrange() - Arrange the scene to deal with object sizes
 *
 * Updates any menus in the scene so that their objects are in the right place.
 *
 * @scn: Scene to arrange
 * Returns: 0 if OK, -ve on error
 */
int scene_arrange(struct scene *scn);

/**
 * expo_send_key() - set a keypress to the expo
 *
 * This processes the key, taking any action that is needed, such as moving
 * between menu items or editing the text in a textline
 *
 * @exp: Expo to receive the key
 * @key: Key to send (ASCII or enum bootmenu_key)
 * Returns: 0 if OK, -ECHILD if there is no current scene
 */
int expo_send_key(struct expo *exp, int key);

/**
 * expo_send_click() - send a mouse click to the expo
 *
 * @exp: Expo to receive the click
 * @x: X coordinate of click
 * @y: Y coordinate of click
 * Returns: 0 if OK, -ECHILD if there is no current scene
 */
int expo_send_click(struct expo *exp, int x, int y);

/**
 * expo_action_get() - read user input from the expo
 *
 * @exp: Expo to check
 * @act: Returns action
 * Returns: 0 if OK, -EAGAIN if there was no action to return
 */
int expo_action_get(struct expo *exp, struct expo_action *act);

/**
 * expo_setup_theme() - Read a theme from a node and apply it to an expo
 *
 * @exp: Expo to update
 * @node: Node containing the theme
 * Returns: 0 if OK, -ve on error
 */
int expo_setup_theme(struct expo *exp, ofnode node);

/**
 * expo_apply_theme() - Apply an expo's theme
 *
 * The theme to be applied must be set up exp->theme
 *
 * @exp: Expo to update
 * @do_objs: Apply theme to objects as well (normally this should be true)
 * Returns: 0 if OK, -ve on error
 */
int expo_apply_theme(struct expo *exp, bool do_objs);

/**
 * struct editenv_info - Context for environment-variable editing
 *
 * @exp: Expo being used
 * @scn: Scene in the expo
 * @ted: Textedit object for editing
 */
struct editenv_info {
	struct expo *exp;
	struct scene *scn;
	struct scene_obj_txtedit *ted;
};

/**
 * expo_editenv_init() - Set up a new editenv expo
 *
 * @varname: Name of the variable to edit
 * @value: Initial value (may be NULL)
 * @info: Returns info about the editenv state
 * Return: 0 if OK, -ve on error
 */
int expo_editenv_init(const char *varname, const char *value,
		      struct editenv_info *info);

/**
 * expo_editenv_poll() - Poll for user input
 *
 * @info: Editenv info
 * Return: 0 if editing is complete, -EAGAIN if more polling is needed,
 *	-ECANCELED if user quit, other -ve on error
 */
int expo_editenv_poll(struct editenv_info *info);

/**
 * expo_editenv_uninit() - Free resources used by editenv
 *
 * @info: Editenv info
 */
void expo_editenv_uninit(struct editenv_info *info);

/**
 * expo_editenv_result() - Get the result string from editenv
 *
 * @info: Editenv info
 * Return: Pointer to the edited string
 */
const char *expo_editenv_result(struct editenv_info *info);

/**
 * expo_editenv() - Edit an environment variable using expo
 *
 * Creates a simple expo with a textedit object to edit the variable.
 * This is a convenience function that calls expo_editenv_init(),
 * expo_editenv_poll() in a loop, and expo_editenv_uninit().
 *
 * @varname: Name of the variable to edit
 * @value: Initial value (may be NULL)
 * @buf: Buffer to receive the edited text
 * @size: Size of buf
 * Return: 0 if OK and text was edited, -ECANCELED if cancelled, other -ve on
 *	error
 */
int expo_editenv(const char *varname, const char *value, char *buf, int size);

/**
 * expo_build() - Build an expo from an FDT description
 *
 * Build a complete expo from a description in the provided devicetree.
 *
 * See doc/develop/expo.rst for a description of the format
 *
 * @root: Root node for expo description
 * @expp: Returns the new expo
 * Returns: 0 if OK, -ENOMEM if out of memory, -EINVAL if there is a format
 * error, -ENOENT if there is a references to a non-existent string
 */
int expo_build(ofnode root, struct expo **expp);

/**
 * cb_expo_build() - Build an expo for coreboot CMOS RAM
 *
 * @expp: Returns the expo created
 * Return: 0 if OK, -ve on error
 */
int cb_expo_build(struct expo **expp);

/**
 * expo_poll() - see if the user takes an action
 *
 * This checks for a keypress. If there is one, it is processed and the
 * resulting action returned, if any.
 *
 * Note that expo_render() should normally be called immediately before this
 * function so that the user can see the latest state.
 *
 * @exp: Expo to poll
 * @act: Returns action on success
 * Return: 0 if an action was obtained, -EAGAIN if not, other error if something
 *	went wrong
 */
int expo_poll(struct expo *exp, struct expo_action *act);

/**
 * expo_req_size() - Request a size for the expo display
 *
 * Set the width and height of the display, so far as requested positions and
 * size are concerned. The actual display may be larger or smaller, in which
 * case expo scales the objects to fit
 *
 * @exp: Expo to update
 * @width: Requested display width
 * @height: Requested display height
 */
void expo_req_size(struct expo *exp, int width, int height);

/**
 * expo_enter_mode() - Enter expo mode for the video subsystem
 *
 * @exp: Expo to update
 *
 * This suppresses automatic video sync operations to allow expo to control
 * rendering timing. Should be called before starting the expo loop.
 */
void expo_enter_mode(struct expo *exp);

/**
 * expo_exit_mode() - Exit expo mode for the video subsystem
 *
 * @exp: Expo to update
 *
 * This restores normal video sync operations. Should be called after
 * finishing the expo loop.
 */
void expo_exit_mode(struct expo *exp);

/**
 * expo_damage_reset() - Reset the damage tracking area
 *
 * @exp: Expo to reset damage tracking for
 *
 * Clears the damage area, indicating that no part of the display needs
 * to be redrawn.
 */
void expo_damage_reset(struct expo *exp);

/**
 * expo_damage_add() - Add a damaged area to the expo damage tracking
 *
 * @exp: Expo to add damage to
 * @bbox: Bounding box of the damaged area to add
 *
 * Expands the current damage area to include the new damaged region.
 * If there is no existing damage, the damage area is set to the new region.
 */
void expo_damage_add(struct expo *exp, const struct vid_bbox *bbox);

/**
 * expo_dump() - Dump expo structure to a membuf
 *
 * @mb: membuf to write to
 * @exp: Expo to dump
 */
void expo_dump(struct expo *exp, struct membuf *mb);

/**
 * expo_dump_file() - Dump expo structure to a file (sandbox only)
 *
 * @exp: Expo to dump
 * @fname: Filename to write to
 * Return: 0 if OK, -ve on error
 */
int expo_dump_file(struct expo *exp, const char *fname);

/**
 * scene_dump() - Dump scene structure to a membuf
 *
 * @mb: membuf to write to
 * @scn: Scene to dump
 * @indent: Indentation level
 */
void scene_dump(struct membuf *mb, struct scene *scn, int indent);

#endif /*__EXPO_H */
