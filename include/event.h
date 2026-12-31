/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Events provide a general-purpose way to react to / subscribe to changes
 * within U-Boot
 *
 * Copyright 2021 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#ifndef __event_h
#define __event_h

#include <dm/ofnode_decl.h>
#include <linker_lists.h>
#include <linux/build_bug.h>
#include <linux/compiler.h>
#include <linux/types.h>

struct abuf;

/**
 * enum event_t - Types of events supported by U-Boot
 *
 * @EVT_DM_PRE_PROBE: Device is about to be probed
 */
enum event_t {
	/**
	 * @EVT_NONE: This zero value is not used for events.
	 */
	EVT_NONE = 0,

	/**
	 * @EVT_TEST: This event is used in unit tests.
	 */
	EVT_TEST,

	/**
	 * @EVT_DM_POST_INIT_F:
	 * This event is triggered after pre-relocation initialization of the
	 * driver model. Its parameter is NULL.
	 * A non-zero return code from the event handler let's the boot process
	 * fail.
	 */
	EVT_DM_POST_INIT_F,

	/**
	 * @EVT_DM_POST_INIT_R:
	 * This event is triggered after post-relocation initialization of the
	 * driver model. Its parameter is NULL.
	 * A non-zero return code from the event handler let's the boot process
	 * fail.
	 */
	EVT_DM_POST_INIT_R,

	/**
	 * @EVT_DM_PRE_PROBE:
	 * This event is triggered before probing a device. Its parameter is the
	 * device to be probed.
	 * A non-zero return code from the event handler lets the device not
	 * being probed.
	 */
	EVT_DM_PRE_PROBE,

	/**
	 * @EVT_DM_POST_PROBE:
	 * This event is triggered after probing a device. Its parameter is the
	 * device that was probed.
	 * A non-zero return code from the event handler leaves the device in
	 * the unprobed state and therefore not usable.
	 */
	EVT_DM_POST_PROBE,

	/**
	 * @EVT_DM_PRE_REMOVE:
	 * This event is triggered after removing a device. Its parameter is
	 * the device to be removed.
	 * A non-zero return code from the event handler stops the removal of
	 * the device before any changes.
	 */
	EVT_DM_PRE_REMOVE,

	/**
	 * @EVT_DM_POST_REMOVE:
	 * This event is triggered before removing a device. Its parameter is
	 * the device that was removed.
	 * A non-zero return code stops from the event handler the removal of
	 * the device after all removal changes. The previous state is not
	 * restored. All children will be gone and the device may not be
	 * functional.
	 */
	EVT_DM_POST_REMOVE,

	/**
	 * @EVT_MISC_INIT_F:
	 * This event is triggered during the initialization sequence before
	 * relocation. Its parameter is NULL.
	 * A non-zero return code from the event handler let's the boot process
	 * fail.
	 */
	EVT_MISC_INIT_F,

	/**
	 * @EVT_FSP_INIT_F:
	 * This event is triggered before relocation to set up Firmware Support
	 * Package.
	 * Where U-Boot relies on binary blobs to handle part of the system
	 * init, this event can be used to set up the blobs. This is used on
	 * some Intel platforms
	 */
	EVT_FSP_INIT_F,

	/**
	 * @EVT_BOARD_EARLY_INIT_F:
	 * This event is triggered before relocation, as soon as driver model is
	 * ready, so that the board can do any early setup, such as setting up
	 * pin muxing for the serial console. The console is not yet available,
	 * but the debug UART can be used, if enabled.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_BOARD_EARLY_INIT_F,

	/**
	 * @EVT_BOARD_POSTCLK_INIT:
	 * This event is triggered before relocation, once the clocks and timer
	 * are ready but before the environment and serial console are set up.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_BOARD_POSTCLK_INIT,

	/**
	 * @EVT_DTB_RESELECT:
	 * This event is triggered before relocation, once the console is ready,
	 * so that the board can work out which model it is running on and call
	 * fdtdec_setup() to switch to the devicetree for that model.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_DTB_RESELECT,

	/**
	 * @EVT_MACH_CPU_INIT:
	 * This event is triggered before relocation, just before driver model
	 * is set up, so that the SoC or board can do any CPU setup which is
	 * needed to continue the init sequence, such as enabling the caches or
	 * setting up clocks. Early malloc is available. SPL does not send this
	 * event, but may call arch_cpu_init() for the same purpose.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_MACH_CPU_INIT,

	/**
	 * @EVT_CONSOLE_READY:
	 * This event is triggered before relocation, once the console is
	 * available and the U-Boot banner is shown, but before the CPU and
	 * board information. It can be used for setup which needs to report
	 * progress or errors.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_CONSOLE_READY,

	/**
	 * @EVT_SHOW_CPU_INFO:
	 * This event is triggered before relocation, so that the CPU driver or
	 * the SoC can show information about the CPU, such as its name and clock
	 * rate. A board can send it again if it changes the clock.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_SHOW_CPU_INFO,

	/**
	 * @EVT_SHOW_RAM_INFO:
	 * This event is triggered before relocation, just after showing the
	 * size of the memory, so that the SoC can add more information to the
	 * end of that line, such as the memory type and clock rate.
	 * Its parameter is NULL. The return code from the event spy is ignored.
	 */
	EVT_SHOW_RAM_INFO,

	/**
	 * @EVT_SHOW_BOARD_INFO:
	 * This event is triggered after showing the model, so that the board
	 * can show more information about itself, or check that U-Boot is
	 * running on the right board. This happens before relocation with
	 * CONFIG_DISPLAY_BOARDINFO and after it with
	 * CONFIG_DISPLAY_BOARDINFO_LATE
	 * Its parameter is NULL. If the event spy returns an error, U-Boot
	 * does not start.
	 */
	EVT_SHOW_BOARD_INFO,

	/**
	 * @EVT_DRAM_BANKS:
	 * This event is triggered before relocation, once gd->dram[] holds the
	 * memory banks. With CONFIG_OF_DRAM_BANKS these come from the /memory
	 * node in the devicetree, otherwise there is a single bank covering
	 * all of the memory. A spy can update gd->dram[] if this is not correct
	 * or do anything which needs to know the banks.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_DRAM_BANKS,

	/**
	 * @EVT_RAM_TOP:
	 * This event is triggered before relocation, once gd->ram_top holds the
	 * top of the memory, i.e. the address of the byte after it, or 0 for
	 * the top of a 32-bit address space. Some systems have reserved memory
	 * areas in high memory. A spy can change gd->ram_top so that U-Boot
	 * relocates below them. The size of U-Boot is in gd->mon_len
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_RAM_TOP,

	/**
	 * @EVT_RESERVE_BOARD:
	 * This event is triggered immediately after reserve_board() completes
	 * during pre-relocation init. It allows board or application code to
	 * reserve additional memory before other reservations.
	 * A non-zero return code from the event spy causes the boot process
	 * to fail.
	 */
	EVT_RESERVE_BOARD,

	/**
	 * @EVT_BOARD_EARLY_INIT_R:
	 * This event is triggered soon after relocation, once driver model and
	 * the serial console are ready, so that the board can do any setup
	 * needed before the power supplies, NOR flash, NAND and the environment
	 * are set up.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_BOARD_EARLY_INIT_R,

	/**
	 * @EVT_POWER_INIT:
	 * This event is triggered after relocation, once driver model and the
	 * serial console are ready, but before NOR flash, NAND and the
	 * environment are set up. It allows a board to set up its power
	 * supplies, typically using a power-management IC.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_POWER_INIT,

	/**
	 * @EVT_SETTINGS_R:
	 * This event is triggered post-relocation and before console init.
	 * This gives an option to perform any platform-dependent setup, which
	 * needs to take place before show_board_info() (e.g. readout of EEPROM
	 * stored settings).
	 */
	EVT_SETTINGS_R,

	/**
	 * @EVT_MISC_INIT_R:
	 * This event is triggered after relocation, once the console is fully
	 * set up and the environment is available, so that the board can do any
	 * setup which can wait until then, such as setting the MAC address and
	 * the serial number in the environment.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_MISC_INIT_R,

	/**
	 * @EVT_BOARD_LATE_INIT:
	 * This event is triggered near the end of the post-relocation init
	 * sequence, with interrupts available but before the network is set up,
	 * so that the board can do its final setup, such as recording the boot
	 * device in the environment.
	 * Its parameter is NULL. A non-zero return code from the event spy
	 * causes the boot process to fail.
	 */
	EVT_BOARD_LATE_INIT,

	/**
	 * @EVT_LAST_STAGE_INIT:
	 * This event is triggered just before jumping to the main loop.
	 * Some boards need to perform initialisation immediately before control
	 * is passed to the command-line interpreter (e.g. for init that depend
	 * on later phases in the init sequence).
	 *
	 * Some parts can be only initialized if all others (like Interrupts)
	 * are up and running (e.g. the PC-style ISA keyboard).
	 */
	EVT_LAST_STAGE_INIT,

	/**
	 * @EVT_FPGA_LOAD:
	 * The FPGA load hook is called after loading an FPGA with a new binary.
	 * Its parameter is of type struct event_fpga_load and contains
	 * information about the loaded image.
	 */
	EVT_FPGA_LOAD,

	/**
	 * @EVT_FT_FIXUP_F:
	 * Triggered early in U-Boot after the devicetree has been moved to
	 * its new post-relocation location. This event can be used to update
	 * the devicetree before it is used (post-relocation) by driver model,
	 * etc.
	 *
	 * The amount of space available for new nodes and properties is
	 * defined by CONFIG_SYS_FDT_PAD
	 *
	 * If an error encountered while updating, -EINVAL should be returned,
	 * or -ENOSPC if the event spy runs out of space.
	 *
	 * The parameter is of type struct event_ft_fixup which contains the
	 * address of the device-tree to fix up.
	 */
	EVT_FT_FIXUP_F,

	/**
	 * @EVT_FT_FIXUP:
	 * This event is triggered during device-tree fix up after all
	 * other device-tree fixups have been executed.
	 * Its parameter is of type struct event_ft_fixup which contains
	 * the address of the device-tree to fix up and the list of images to be
	 * booted.
	 * A non-zero return code from the event handler let's booting the
	 * images fail.
	 */
	EVT_FT_FIXUP,

	/**
	 * @EVT_MAIN_LOOP:
	 * This event is triggered immediately before calling main_loop() which
	 * is the entry point of the command line. Its parameter is NULL.
	 * A non-zero return value causes the boot to fail.
	 */
	EVT_MAIN_LOOP,

	/**
	 * @EVT_POST_PREBOOT:
	 * This event is triggered in main_loop() after the preboot command
	 * has run, so that devices initialised by preboot (e.g. USB, UFS)
	 * are available to event handlers. Its parameter is NULL.
	 * A non-zero return value causes the boot to fail.
	 */
	EVT_POST_PREBOOT,

	/**
	 * @EVT_BOOTCMD:
	 * This event is triggered in main_loop() before autoboot_command().
	 * It allows platform code to provide a custom bootcmd string.
	 * Its parameter is of type struct event_bootcmd.
	 * The event handler can write the bootcmd to the provided buffer.
	 * A non-zero return value causes the boot to fail.
	 */
	EVT_BOOTCMD,

	/**
	 * @EVT_BOOT_OS_ADDR:
	 * Triggered immediately before the OS is loaded into its final address
	 * in memory. This even may be used to relocate the OS, e.g. by updating
	 * the provided load address
	 */
	EVT_BOOT_OS_ADDR,

	/**
	 * @EVT_BOOT_OS_PREP:
	 * Triggered before bootm prepares to start the OS, once it is known
	 * whether a devicetree is passed to it. A handler can return an error
	 * to stop the boot
	 */
	EVT_BOOT_OS_PREP,

	/**
	 * @EVT_BOOTM_FINAL:
	 * Triggered after any required device-removals are complete, bootstage
	 * report is shown, etc. and before any machine-specific poking, such as
	 * disabling interrupts, changing exception level
	 */
	EVT_BOOTM_FINAL,

	/**
	 * @EVT_OF_LIVE_BUILT:
	 * This event is triggered immediately after the live device tree has been
	 * built. This allows for machine specific fixups to be done to the live tree
	 * (like disabling known-unsupported devices) before it is used. This
	 * event is only available if OF_LIVE is enabled and is only used after relocation.
	 */
	EVT_OF_LIVE_BUILT,

	/**
	 * @EVT_RNG_SEED:
	 * Sent while preparing the devicetree for the OS, to obtain the seed
	 * for its /chosen/rng-seed property. Its parameter is of type struct
	 * event_rng_seed, which points to the buffer to fill. A handler which
	 * has a better source of entropy than the RNG uclass fills it; if no
	 * handler does, the seed is read from the first RNG device.
	 */
	EVT_RNG_SEED,

	/**
	 * @EVT_COUNT:
	 * This constants holds the maximum event number + 1 and is used when
	 * looping over all event classes.
	 */
	EVT_COUNT
};

union event_data {
	/**
	 * struct event_data_test  - test data
	 *
	 * @signal: A value to update the state with
	 */
	struct event_data_test {
		int signal;
	} test;

	/**
	 * struct event_rng_seed - seed for /chosen/rng-seed
	 *
	 * @buf: Buffer to fill with the seed (empty on entry)
	 */
	struct event_rng_seed {
		struct abuf *buf;
	} rng_seed;

	/**
	 * struct event_dm - driver model event
	 *
	 * @dev: Device this event relates to
	 */
	struct event_dm {
		struct udevice *dev;
	} dm;

	/**
	 * struct event_fpga_load - fpga load event
	 *
	 * @buf: The buffer that was loaded into the fpga
	 * @bsize: The size of the buffer that was loaded into the fpga
	 * @result: Result of the load operation
	 */
	struct event_fpga_load {
		const void *buf;
		size_t bsize;
		int result;
	} fpga_load;

	/**
	 * struct event_ft_fixup - FDT fixup before booting
	 *
	 * @tree: tree to update
	 * @images: images which are being booted
	 */
	struct event_ft_fixup {
		oftree tree;
		struct bootm_headers *images;
	} ft_fixup;

	/**
	 * struct event_os_reloc - select the final OS address
	 *
	 * This is used for EVT_BOOT_OS_ADDR
	 *
	 * @addr: On entry, indicates the address to which the OS will be
	 * loaded; on exit, the new load address
	 * @size: The OS size, in bytes
	 */
	struct event_os_load {
		ulong addr;
		ulong size;
	} os_load;

	/**
	 * struct event_boot_os_prep - OS about to be prepared
	 *
	 * This is used for EVT_BOOT_OS_PREP
	 *
	 * @images: Images being booted, with ft_len giving the size of the
	 *	devicetree passed to the OS, or 0 if there is none
	 */
	struct event_boot_os_prep {
		const struct bootm_headers *images;
	} boot_os_prep;

	/**
	 * struct event_ft_fixup_f - FDT fixup before relocation
	 *
	 * @tree: tree to update
	 */
	struct event_ft_fixup_f {
		oftree tree;
	} ft_fixup_f;

	/**
	 * struct event_bootm_final - State information
	 *
	 * @flag: Flag passed to bootm_final() (BOOTM_STATE_OS_*)
	 */
	struct event_bootm_final {
		int flag;
	} bootm_final;

	/**
	 * struct event_bootcmd - bootcmd override
	 *
	 * @bootcmd: Buffer for bootcmd string (provided by caller, must be an
	 * empty string on entry)
	 * @size: Size of bootcmd buffer
	 */
	struct event_bootcmd {
		char *bootcmd;
		int size;
	} bootcmd;

	/**
	 * struct event_reserve_board - memory reservation event
	 *
	 * This is used for EVT_RESERVE_BOARD
	 *
	 * @start_addr_sp: On entry, current stack pointer for reservations;
	 * on exit, updated stack pointer after any additional reservations
	 */
	struct event_reserve_board {
		ulong start_addr_sp;
	} reserve_board;

	/**
	 * struct event_of_live_built - livetree has been built
	 *
	 * @root: The root node of the live device tree
	 */
	struct event_of_live_built {
		struct device_node *root;
	} of_live_built;
};

/**
 * struct event - an event that can be sent and received
 *
 * @type: Event type
 * @data: Data for this particular event, or NULL if it has none. This is the
 *	sender's own data, so the sender sees any change which a spy makes
 */
struct event {
	enum event_t type;
	union event_data *data;
};

/* Flags for event spy */
enum evspy_flags {
	EVSPYF_SIMPLE	= 1 << 0,
};

/** Function type for event handlers */
typedef int (*event_handler_t)(void *ctx, struct event *event);

/** Function type for simple event handlers */
typedef int (*event_handler_simple_t)(void);

/**
 * struct evspy_info - information about an event spy
 *
 * The alignment matches that of linker-list entries, so that the size of this
 * struct is the same as the distance between entries
 *
 * @func: Function to call when the event is activated (must be first)
 * @type: Event type
 * @flags: Flags for this spy
 * @id: Event id string
 */
struct evspy_info {
	event_handler_t func;
	u8 type;
	u8 flags;
#if IS_ENABLED(CONFIG_EVENT_DEBUG)
	const char *id;
#endif
} __aligned(4);

/**
 * struct evspy_info_simple - information about an event spy
 *
 * THis is the 'simple' record, the only difference being the handler function
 *
 * @func: Function to call when the event is activated (must be first)
 * @type: Event type
 * @flags: Flags for this spy
 * @id: Event id string
 */
struct evspy_info_simple {
	event_handler_simple_t func;
	u8 type;
	u8 flags;
#if IS_ENABLED(CONFIG_EVENT_DEBUG)
	const char *id;
#endif
} __aligned(4);

/* true unless @_type is @_evt and @_opt is disabled */
#define _evt_if(_type, _evt, _opt)	((_type) != (_evt) || IS_ENABLED(_opt))

/**
 * event_enabled() - Check whether an event is sent in this build
 *
 * Few boards handle these events, so each depends on an option, to avoid adding
 * the code to send it to every board. All other events are always sent.
 *
 * This is a constant expression if @_type is constant
 *
 * @_type: Event type to check (enum event_t)
 * Return: true if the event is sent, false if not
 */
#define event_enabled(_type) \
	(_evt_if(_type, EVT_BOARD_EARLY_INIT_F, CONFIG_BOARD_EARLY_INIT_F) && \
	 _evt_if(_type, EVT_BOARD_EARLY_INIT_R, CONFIG_BOARD_EARLY_INIT_R) && \
	 _evt_if(_type, EVT_BOARD_LATE_INIT, CONFIG_BOARD_LATE_INIT) && \
	 _evt_if(_type, EVT_BOARD_POSTCLK_INIT, CONFIG_BOARD_POSTCLK_INIT) && \
	 _evt_if(_type, EVT_BOOTCMD, CONFIG_EVENT_BOOTCMD) && \
	 _evt_if(_type, EVT_BOOTM_FINAL, CONFIG_EVENT_BOOTM_FINAL) && \
	 _evt_if(_type, EVT_BOOT_OS_ADDR, CONFIG_EVENT_BOOT_OS_ADDR) && \
	 _evt_if(_type, EVT_BOOT_OS_PREP, CONFIG_EVENT_BOOT_OS_PREP) && \
	 _evt_if(_type, EVT_CONSOLE_READY, CONFIG_EVENT_CONSOLE_READY) && \
	 _evt_if(_type, EVT_DRAM_BANKS, CONFIG_EVENT_DRAM_BANKS) && \
	 _evt_if(_type, EVT_DTB_RESELECT, CONFIG_DTB_RESELECT) && \
	 _evt_if(_type, EVT_FPGA_LOAD, CONFIG_EVENT_FPGA_LOAD) && \
	 _evt_if(_type, EVT_FSP_INIT_F, CONFIG_HAVE_FSP) && \
	 _evt_if(_type, EVT_FT_FIXUP, CONFIG_EVENT_FT_FIXUP) && \
	 _evt_if(_type, EVT_MACH_CPU_INIT, CONFIG_EVENT_MACH_CPU_INIT) && \
	 _evt_if(_type, EVT_MAIN_LOOP, CONFIG_EVENT_MAIN_LOOP) && \
	 _evt_if(_type, EVT_MISC_INIT_R, CONFIG_MISC_INIT_R) && \
	 _evt_if(_type, EVT_OF_LIVE_BUILT, CONFIG_EVENT_OF_LIVE_BUILT) && \
	 _evt_if(_type, EVT_POST_PREBOOT, CONFIG_EVENT_POST_PREBOOT) && \
	 _evt_if(_type, EVT_POWER_INIT, CONFIG_EVENT_POWER_INIT) && \
	 _evt_if(_type, EVT_RAM_TOP, CONFIG_EVENT_RAM_TOP) && \
	 _evt_if(_type, EVT_RESERVE_BOARD, CONFIG_EVENT_RESERVE_BOARD) && \
	 _evt_if(_type, EVT_RNG_SEED, CONFIG_EVENT_RNG_SEED) && \
	 _evt_if(_type, EVT_SHOW_BOARD_INFO, CONFIG_EVENT_SHOW_BOARD_INFO) && \
	 _evt_if(_type, EVT_SHOW_CPU_INFO, CONFIG_EVENT_SHOW_CPU_INFO) && \
	 _evt_if(_type, EVT_SHOW_RAM_INFO, CONFIG_EVENT_SHOW_RAM_INFO))

/* Declare a new event spy */
#if IS_ENABLED(CONFIG_EVENT_DEBUG)
#define _ESPY_REC(_type, _func)   { _func, _type, 0, #_func, }
#define _ESPY_REC_SIMPLE(_type, _func)  { _func, _type, EVSPYF_SIMPLE, #_func, }
#else
#define _ESPY_REC(_type, _func)   { _func, _type, }
#define _ESPY_REC_SIMPLE(_type, _func)  { _func, _type, EVSPYF_SIMPLE }
#endif

static inline const char *event_spy_id(struct evspy_info *spy)
{
#if IS_ENABLED(CONFIG_EVENT_DEBUG)
	return spy->id;
#else
	return "?";
#endif
}

/*
 * Declare a simple spy which is never called. This avoids adding a record, since
 * that keeps the function (and all that it calls) in the image. Refer to the
 * function so that the compiler does not warn if it is static and unused.
 */
#define _ESPY_SIMPLE_NONE(_type, _func) \
	static const event_handler_simple_t __maybe_unused \
		_type ## _3_ ## _func = _func

#if IS_ENABLED(CONFIG_EVENT)
/* Report an error for a spy which would never be called */
#define _ESPY_CHECK(_type) \
	static_assert(event_enabled(_type), \
		      #_type " has a spy but its option is not enabled")

#define EVENT_SPY_FULL(_type, _func) \
	_ESPY_CHECK(_type); \
	ll_entry_declare(struct evspy_info, _type ## _3_ ## _func, \
		evspy_info) = _ESPY_REC(_type, _func)

/* Simple spy with no function arguments */
#define EVENT_SPY_SIMPLE(_type, _func) \
	_ESPY_CHECK(_type); \
	ll_entry_declare(struct evspy_info_simple, \
		_type ## _3_ ## _func, \
		evspy_info) = _ESPY_REC_SIMPLE(_type, _func)
#else
/* Nothing sends events in this phase, so avoid adding a record, as above */
#define EVENT_SPY_FULL(_type, _func) \
	static const event_handler_t __maybe_unused \
		_type ## _3_ ## _func = _func
#define EVENT_SPY_SIMPLE(_type, _func)	_ESPY_SIMPLE_NONE(_type, _func)
#endif

/* Select the macro to use, once the option has expanded to 0 or 1 */
#define _ESPY_SIMPLE_0(_type, _func)	_ESPY_SIMPLE_NONE(_type, _func)
#define _ESPY_SIMPLE_1(_type, _func)	EVENT_SPY_SIMPLE(_type, _func)
#define __ESPY_SIMPLE_IF(_en, _type, _func) \
	_ESPY_SIMPLE_ ## _en(_type, _func)
#define _ESPY_SIMPLE_IF(_en, _type, _func) \
	__ESPY_SIMPLE_IF(_en, _type, _func)

/**
 * EVENT_SPY_SIMPLE_IF() - Declare a simple spy if an option is enabled
 *
 * Use this in code shared by several boards, where only some of them enable the
 * option for the event. If the option is disabled then there is no spy, so the
 * function is dropped from the image unless something else calls it.
 *
 * @_opt: Option to check, e.g. CONFIG_BOARD_EARLY_INIT_F
 * @_type: Event type to spy on (enum event_t)
 * @_func: Function to call when the event is sent
 */
#define EVENT_SPY_SIMPLE_IF(_opt, _type, _func) \
	_ESPY_SIMPLE_IF(IS_ENABLED(_opt), _type, _func)

/* Implementation of event_register(), which callers should use instead */
int _event_register(const char *id, enum event_t type, event_handler_t func,
		    void *ctx);

/**
 * event_register - register a new spy
 *
 * @id: Spy ID
 * @type: Event type to subscribe to
 * @func: Function to call when the event is sent
 * @ctx: Context to pass to the function
 * @return 0 if OK, -ve on error
 */
static __always_inline int event_register(const char *id, enum event_t type,
					  event_handler_t func, void *ctx)
{
	BUILD_BUG_ON(__builtin_constant_p(type) && !event_enabled(type));

	return _event_register(id, type, func, ctx);
}

/** event_show_spy_list( - Show a list of event spies */
void event_show_spy_list(void);

/**
 * event_type_name() - Get the name of an event type
 *
 * @type: Type to check
 * Return: Name of event, or "(unknown)" if not known
 */
#if IS_ENABLED(CONFIG_EVENT_DEBUG)
const char *event_type_name(enum event_t type);
#else
static inline const char *event_type_name(enum event_t type)
{
	return "(unknown)";
}
#endif

#if IS_ENABLED(CONFIG_EVENT)
/*
 * Implementation of the functions below, which callers should use instead since
 * they drop the call if the event is not enabled
 */
int _event_notify(enum event_t type, void *data);
int _event_notify_null(enum event_t type);
void _event_notify_init(enum event_t type);

/*
 * Check for an event which is known to be disabled. This does not add any code
 * if the event type is only known at runtime
 */
#define _event_dropped(_type) \
	(__builtin_constant_p(_type) && !event_enabled(_type))

/**
 * event_notify() - notify spies about an event
 *
 * Each spy receives a pointer to @data, which nothing copies, so a spy can use
 * it to send a response back to the caller.
 *
 * It is possible to pass in union event_data here but that may not be
 * convenient if the data is elsewhere, or is one of the members of the union.
 * So this uses a void * for @data.
 *
 * @type: Event type
 * @data: Event data to be sent (e.g. a member of union event_data)
 * @return 0 if OK, -ve on error
 */
static __always_inline int event_notify(enum event_t type, void *data)
{
	if (_event_dropped(type))
		return 0;

	return _event_notify(type, data);
}

/**
 * event_notify_null() - notify spies about an event
 *
 * Data is NULL
 *
 * @type: Event type
 * @return 0 if OK, -ve on error
 */
static __always_inline int event_notify_null(enum event_t type)
{
	if (_event_dropped(type))
		return 0;

	return _event_notify_null(type);
}

/**
 * event_notify_init() - notify spies about an event during init
 *
 * This is for INITCALL_EVT(). The event has no data and init cannot continue
 * if a spy fails, so in that case this shows a message and hangs.
 *
 * @type: Event type
 */
static __always_inline void event_notify_init(enum event_t type)
{
	if (!_event_dropped(type))
		_event_notify_init(type);
}
#else
static inline void event_notify_init(enum event_t type)
{
}

static inline int event_notify_null(enum event_t type)
{
	return 0;
}

static inline int event_notify(enum event_t type, void *data)
{
	return 0;
}

#endif

#if IS_ENABLED(CONFIG_EVENT_DYNAMIC)
/**
 * event_uninit() - Clean up dynamic events
 *
 * This removes all dynamic event handlers
 */
int event_uninit(void);

/**
 * event_init() - Set up dynamic events
 *
 * Init a list of dynamic event handlers, so that these can be added as
 * needed
 */
int event_init(void);
#else
static inline int event_uninit(void)
{
	return 0;
}

static inline int event_init(void)
{
	return 0;
}
#endif

#endif
