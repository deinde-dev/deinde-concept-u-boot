Generic xPL framework
=====================

Overview
--------

To unify all existing implementations for secondary/tertiary program loaders
(generically called xPL)
and to allow simply adding of new implementations this generic xPL framework
has been created. With this framework almost all source files for a board
can be reused. No code duplication or symlinking is necessary anymore.


How it works
------------

The object files for xPL are built separately and placed in a subdirectory
("spl", "tpl" or "vpl").
The final binaries which are generated for SPL are u-boot-spl, u-boot-spl.bin
and u-boot-spl.map

A config option named CONFIG_XPL_BUILD is enabled by Kconfig for xPL builds.
Source files can therefore be compiled for xPL with different settings.
CONFIG_TPL_BUILD and CONFIG_VPL_BUILD are also set when building TPL and VPL
respectively. Where possible, use xpl_phase() instead of checking these.

For example::

   ifeq ($(CONFIG_XPL_BUILD),y)
   obj-y += board_spl.o
   else
   obj-y += board.o
   endif

   obj-$(CONFIG_XPL_BUILD) += foo.o

   if (IS_ENABLED(CONFIG_XPL_BUILD))
           foo();

   if (xpl_phase() == PHASE_TPL)
           bar();

The building of xPL images can be enabled by CONFIG_SPL (etc.) options in
Kconfig.

Because xPL images normally have a different text base, one has to be
configured by defining CONFIG_xPL_TEXT_BASE. The linker script has to be
defined with CONFIG_xPL_LDSCRIPT.

To support generic U-Boot libraries and drivers in the xPL binary one can
optionally define CONFIG_xPL_XXX_SUPPORT. Currently following options
are supported:

CONFIG_SPL_LIBCOMMON_SUPPORT (common/libcommon.o)
CONFIG_SPL_LIBDISK_SUPPORT (disk/libdisk.o)
CONFIG_SPL_I2C (drivers/i2c/libi2c.o)
CONFIG_SPL_GPIO (drivers/gpio/libgpio.o)
CONFIG_SPL_MMC (drivers/mmc/libmmc.o)
CONFIG_SPL_SERIAL (drivers/serial/libserial.o)
CONFIG_SPL_SPI_FLASH_SUPPORT (drivers/mtd/spi/libspi_flash.o)
CONFIG_SPL_SPI (drivers/spi/libspi.o)
CONFIG_SPL_FS_FAT (fs/fat/libfat.o)
CONFIG_SPL_FS_EXT4
CONFIG_SPL_LIBGENERIC_SUPPORT (lib/libgeneric.o)
CONFIG_SPL_POWER (drivers/power/libpower.o)
CONFIG_SPL_NAND_SUPPORT (drivers/mtd/nand/raw/libnand.o)
CONFIG_SPL_DRIVERS_MISC (drivers/misc)
CONFIG_SPL_DMA (drivers/dma/libdma.o)
CONFIG_SPL_POST_MEM_SUPPORT (post/drivers/memory.o)
CONFIG_SPL_NAND_LOAD (drivers/mtd/nand/raw/nand_spl_load.o)
CONFIG_SPL_SPI_LOAD (drivers/mtd/spi/spi_spl_load.o)
CONFIG_SPL_RAM_DEVICE (common/spl/spl.c)
CONFIG_SPL_WATCHDOG (drivers/watchdog/libwatchdog.o)
CONFIG_SPL_SYSCON (drivers/core/syscon-uclass.o)
CONFIG_SPL_GZIP (lib/gzip.o)
CONFIG_SPL_VIDEO (drivers/video/video-uclass.o drivers/video/vidconsole-uclass.o)
CONFIG_SPL_SPLASH_SCREEN (common/splash.o)
CONFIG_SPL_SPLASH_SOURCE (common/splash_source.o)
CONFIG_SPL_GPIO (drivers/gpio)
CONFIG_SPL_DM_GPIO (drivers/gpio/gpio-uclass.o)
CONFIG_SPL_BMP (drivers/video/bmp.o)
CONFIG_SPL_BLOBLIST (common/bloblist.o)

Adding xPL-specific code
------------------------

To check whether a feature is enabled, use IS_ENABLED()::

  if (IS_ENABLED(CONFIG_CLK))
      ...

This checks CONFIG_CLK for the main build, CONFIG_SPL_CLK for the SPL build,
CONFIG_TPL_CLK for the TPL build, etc.

U-Boot Boot Phases
------------------

U-Boot goes through the following boot phases where TPL, VPL, SPL and MON are
optional. While many boards use SPL, fewer use TPL.

TPL
   Very early init, as tiny as possible. This loads SPL (or VPL if enabled).

VPL
   Optional verification step, which can select one of several SPL binaries,
   if A/B verified boot is enabled. Implementation of the VPL logic is
   work-in-progress. For now it just boots into SPL.

SPL
   Secondary program loader. Sets up SDRAM and loads U-Boot proper. It may also
   load other firmware components.

MON
   Secure monitor, which SPL loads alongside U-Boot proper and which stays in
   memory while U-Boot and the OS run. On ARMv8 it runs at EL3, taking the
   place of TF-A's BL31: SPL starts it as it would BL31, then it starts U-Boot
   proper at EL2 and handles PSCI calls. It is marked ``resident`` in
   ``scripts/xpl_phases`` and has no devicetree of its own: SPL passes it the
   one for U-Boot proper, which it uses to find the interrupt controller.
   With ``CONFIG_MON_BARE`` it takes the addresses from Kconfig instead and
   does not use a devicetree, which makes it smaller. See :doc:`mon`.

U-Boot
   U-Boot proper, containing the command line and boot logic.

Further usages of U-Boot SPL comprise:

* Launching BL31 of ARM Trusted Firmware which invokes main U-Boot as BL33
* launching EDK II
* launching Linux kernel
* launching RISC-V OpenSBI which invokes main U-Boot

Describing the phases
---------------------

The xPL phases are listed in ``scripts/xpl_phases``, in the order in which
they run. Each line gives the name of a phase, such as ``tpl``, and the
devicetree tag which marks the nodes it needs, such as ``bootph-pre-sram``, or
``-`` for a phase which has no devicetree. The upper-case name is the prefix of
the phase's Kconfig options, so TPL has options such as ``CONFIG_TPL_SERIAL``,
and ``CONFIG_TPL`` enables the phase. When it finishes, a phase moves on to the
next enabled phase in the list, with U-Boot proper coming after the last one.

A line may end with flags. ``primary`` marks U-Boot proper, on the last line,
which has ``-`` for its tag. It is not an xPL phase, so does not appear in the
files below. Its options have no prefix, but its name is used where one is
needed, e.g. ``CONFIG_PPL_TEXT_BASE`` gives the text base of U-Boot proper in
the configuration of every phase.

``resident`` marks a phase which is loaded alongside the phase after it and
stays in memory to provide services to it, such as a secure monitor, rather
than handing over and being discarded. A resident phase is not part of the
chain of phases: the phases either side of it move on to each other, while the
resident phase itself moves on to the next phase which is not resident.

Kconfig reads the list and writes two files from it during the build. Both
depend only on the list, so they are the same for every board.

``include/config/xpl.conf``
    The list of phases for make, with the upper-case name and devicetree tag
    of each. The top-level Makefile creates the rules to build each enabled
    phase from this, and ``scripts/Makefile.xpl`` builds a phase in the
    directory named after it, e.g. ``tpl/``. For the list above it is:

    .. code-block:: make

        # Automatically generated from scripts/xpl_phases: do not edit

        XPL_PHASES := tpl vpl spl

        XPL_UPPER_tpl := TPL
        XPL_TAG_tpl := bootph-pre-sram

        XPL_UPPER_vpl := VPL
        XPL_TAG_vpl := bootph-verify

        XPL_UPPER_spl := SPL
        XPL_TAG_spl := bootph-pre-ram

``include/generated/xpl_phases.h``
    The list of phases for C, as the ``XPL_FOR_EACH_PHASE()`` and
    ``XPL_PHASE_CASES()`` macros, along with the phase being built, the header
    holding its configuration and the enabled phases before and after it. This
    provides the ``PHASE_TPL`` etc. values of ``enum xpl_phase_t`` and the
    information behind ``xpl_phase()``, ``xpl_prev_phase()``,
    ``xpl_next_phase()``, ``xpl_name()`` and ``xpl_prefix()``. For the list
    above it starts:

    .. code-block:: c

        #define XPL_FOR_EACH_PHASE(x) \
                x(TPL, tpl), \
                x(VPL, vpl), \
                x(SPL, spl)

        #define XPL_PHASE_CASES(x) \
                case PHASE_TPL: x(TPL, tpl); break; \
                case PHASE_VPL: x(VPL, vpl); break; \
                case PHASE_SPL: x(SPL, spl); break

        #if defined(CONFIG_TPL_BUILD)
        #define XPL_PHASE               PHASE_TPL
        #define XPL_PHASE_NAME          "TPL"
        #define XPL_AUTOCONF            <generated/autoconf_tpl.h>
        #define XPL_PREV_PHASE \
                (PHASE_NONE)
        #define XPL_NEXT_PHASE \
                (IS_ENABLED(CONFIG_VPL) ? PHASE_VPL : \
                 IS_ENABLED(CONFIG_SPL) ? PHASE_SPL : \
                 PHASE_BOARD_F)

    followed by the same for VPL and SPL. In U-Boot proper, only the previous
    phase is defined:

    .. code-block:: c

        #else
        #define XPL_PREV_PHASE \
                (IS_ENABLED(CONFIG_SPL) ? PHASE_SPL : \
                 IS_ENABLED(CONFIG_VPL) ? PHASE_VPL : \
                 IS_ENABLED(CONFIG_TPL) ? PHASE_TPL : \
                 PHASE_NONE)
        #endif

Using the phases
----------------

Code which needs to do something for each phase can use
``XPL_FOR_EACH_PHASE()`` with a macro which takes the upper- and lower-case
name of a phase. The macro puts a comma between the phases, so follow the use
with a comma. For example, to list the names of the phases::

    #define NAME_ENTRY(upper, lower)	#upper

    static const char *const names[] = {
        XPL_FOR_EACH_PHASE(NAME_ENTRY),
    };

For a switch statement, ``XPL_PHASE_CASES()`` gives a case label for each
phase, with the macro's expansion followed by a ``break`` as its statements.
The cases are separated by semicolons, so follow the use with a semicolon. For
example::

    #define NAME_SET(upper, lower)	name = #upper

    switch (phase) {
    XPL_PHASE_CASES(NAME_SET);
    default:
        name = "other";
        break;
    }
    #undef NAME_SET

In a Makefile, ``$(XPL_PHASES)`` gives the lower-case names of the phases, in
order. For each phase, ``$(XPL_UPPER_<phase>)`` gives its upper-case name and
``$(XPL_TAG_<phase>)`` its devicetree tag, e.g. ``$(XPL_TAG_tpl)`` is
``bootph-pre-sram``. The tag is empty for a phase which has no devicetree.
While building a phase, ``$(XPL_NAME)`` is its lower-case name.

Python tools can call ``read_phases()`` in ``u_boot_pylib.xpl`` to get the
phases of a source tree. A tree without ``scripts/xpl_phases``, such as
mainline U-Boot, gives the original three phases.

To add a phase:

#. Choose a name which no Kconfig option already uses as a prefix, since an
   option such as ``CONFIG_MON_FOO`` is taken to be the MON phase's version of
   ``CONFIG_FOO``. Check with ``git grep -E 'config MON_' -- '*Kconfig*'``
#. Add a line to ``scripts/xpl_phases``, at the point where the phase runs
#. Add a Kconfig option named after the phase which enables it, such as
   ``CONFIG_TPL``, and one which a board or SoC selects to say that it
   supports the phase, such as ``CONFIG_SUPPORT_TPL``
#. Add the phase's versions of the options it uses, such as its text base and
   linker script. If it has a ``SIZE_LIMIT`` option, such as
   ``CONFIG_TPL_SIZE_LIMIT``, the build checks the size of its image
#. Check ``xpl_phase()`` in code which needs to behave differently in the new
   phase (see below)

Options for each phase
----------------------

Each phase has its own configuration. An option with a single symbol, such as
``CONFIG_ARM``, has the same value in every phase. An option which needs a
different value in each phase has a symbol for each one, with the name of the
phase as a prefix, such as ``CONFIG_SPL_SERIAL``. When SPL is built, that
symbol appears as ``CONFIG_SERIAL``, so the code does not need to know which
phase it is in.

These symbols can be written out in Kconfig one at a time, but an option can
instead be defined once, with a ``phases`` line which lists the phases where it
exists::

    config DM_SERIAL
	bool "Enable Driver Model for serial drivers"
	phases all
	depends on DM
	help
	  Enable driver model for serial.

    config DM_SERIAL
	phases ppl
	select SYS_MALLOC_F

    config DM_SERIAL
	phases !ppl
	depends on PPL_DM_SERIAL
	default y

The words allowed are the names in ``scripts/xpl_phases``, including ``ppl``
for U-Boot proper, and ``all`` for every phase. A ``!`` before a name leaves
that phase out, so ``!ppl`` means every phase except U-Boot proper. The
example creates ``DM_SERIAL`` for U-Boot proper along with
``SPL_DM_SERIAL``, ``TPL_DM_SERIAL`` and so on, each with its own value.

The host tools, such as mkimage, are not a phase, but they have options of
their own in the same way, with ``TOOLS`` as the prefix. When they are built,
``CONFIG_TOOLS_FIT`` appears as ``CONFIG_FIT``. List ``tools`` to create such
an option; ``all`` does not include it. The host tools normally support a
feature whatever the board does, so the option usually has an entry of its own
for them::

    config FIT
	def_bool y
	phases tools

Some rules apply to such an entry:

- An option which it mentions means the symbol for the same phase, where there
  is one, so ``SPL_DM_SERIAL`` depends on ``SPL_DM``. An option with a single
  symbol means that symbol, unless it has a twin which is written out for some
  other phase but not this one, in which case it is off in this phase. A name
  which is written with its prefix, such as ``TPL_DM``, always means that
  symbol, and ``PPL_`` gives the symbol for U-Boot proper
- An option which is not in a phase is off there, but its value cannot be
  used: in a comparison, in a ``range`` or as the default of an option which is
  not a bool, this is an error
- A ``select`` or ``imply`` of an option with a single symbol gives a warning
  if the entry has xPL phases, since enabling the option in one of those
  phases then enables the other one in every phase. Write it with the ``PPL_``
  prefix, e.g. ``select PPL_FOO``, to show that this is intended
- An option can have several entries, as above, to give some phases something
  extra. Each needs a ``phases`` line. For each phase, the entries are combined
  into one, so a ``depends on`` in any of them applies to the whole option. It
  appears where the first entry with a prompt is. A menu or ``if`` block
  around one of the other entries applies only to what that entry adds, such
  as a default
- If the list leaves out ``ppl``, there is no symbol for U-Boot proper, so
  ``phases spl tpl`` on ``MAX_SIZE`` creates only ``SPL_MAX_SIZE`` and
  ``TPL_MAX_SIZE``
- ``phases ppl`` creates an option which is never enabled in xPL
- The symbols for each phase appear in a menu of their own, such as 'SPL phase
  options', which depends on the phase being enabled. It mirrors the main
  menu, so a menu or ``if`` block around the entry applies to each phase in
  the same way, e.g. ``if SERIAL`` becomes ``if SPL_SERIAL``. A copy of a
  menu has no prompt if none of the options in it has one, so that it is not
  shown as an empty menu
- A ``choice`` can have a ``phases`` line, which gives each phase listed a
  choice of its own, holding that phase's version of each option in it. The
  ``default`` and ``depends on`` of the choice use the symbols for the phase.
  The options in the choice take its phases, so they do not need a
  ``phases`` line. An option which is only in some of those phases lists
  them, e.g. here SPL only offers RNDIS. An option in a choice without a
  ``phases`` line can only have ``phases ppl``, which keeps it out of xPL::

    choice
	prompt "USB Ethernet Gadget Model"
	phases ppl spl
	default USB_ETH_RNDIS

    config USB_ETH_CDC
	bool "CDC-ECM Protocol"
	phases ppl

    config USB_ETH_RNDIS
	bool "RNDIS Protocol"

    endchoice

- A symbol which comes from a ``phases`` line, e.g. ``SPL_SERIAL``, cannot
  also have an entry of its own. When adding ``phases`` to an option, remove
  the entries which are written out for each phase

Checking the boot phase
-----------------------

Use `xpl_phase()` to find the current U-Boot phase, e.g. `PHASE_SPL`. You can
also find the previous and next phase and get the phase name.

Use `is_xpl()` and `not_xpl()` to tell xPL apart from U-Boot proper, rather
than comparing with `PHASE_SPL`, since SPL need not be the last xPL phase. To
check for a particular phase, compare with it directly, e.g.
`xpl_phase() != PHASE_TPL`.

The values of `enum xpl_phase_t` follow the order in which the phases run, so
`xpl_phase() < PHASE_BOARD_R` means 'before U-Boot relocates'. Only use such a
comparison when the order is what matters, since it also covers any phase added
later.


.. _fdtgrep_filter:

Device tree
-----------
The U-Boot device tree is filtered by the fdtgrep tools during the build
process to generate a much smaller device tree used in SPL (spl/u-boot-spl.dtb)
with:

- the mandatory nodes (/alias, /chosen, /config)
- the nodes with one pre-relocation property:
  'bootph-all' or 'bootph-pre-ram'

fdtgrep is also used to remove:

- the properties defined in CONFIG_OF_SPL_REMOVE_PROPS
- all the pre-relocation properties
  ('bootph-all', 'bootph-pre-ram' (SPL), 'bootph-pre-sram' (TPL) and
  'bootph-verify' (VPL))

All the nodes remaining in the SPL devicetree are bound
(see :doc:`/develop/driver-model/design`).

NOTE: U-Boot migrated to a new schema for the u-boot,dm-* tags in 2023. Please
update to use the new bootph-* tags as described in the
doc/device-tree-bindings/bootph.yaml binding file.

Debugging
---------

When building SPL with DEBUG set you may also need to set CONFIG_PANIC_HANG
as in most cases do_reset is not defined within SPL.


Estimating stack usage
----------------------

With gcc 4.6 (and later) and the use of GNU cflow it is possible to estimate
stack usage at various points in run sequence of SPL.  The -fstack-usage option
to gcc will produce '.su' files (such as arch/arm/cpu/armv7/syslib.su) that
will give stack usage information and cflow can construct program flow.

Must have gcc 4.6 or later, which supports -fstack-usage:

#. Build normally
#. Perform the following shell command to generate a list of C files used in
   SPL:
#. `find spl -name '*.su' | sed -e 's:^spl/::' -e 's:[.]su$:.c:' > used-spl.list`
#. Execute cflow:
   `$ cflow --main=board_init_r $(cat used-spl.list) 2>&1 | $PAGER`

cflow will spit out a number of warnings as it does not parse
the config files and picks functions based on #ifdef.  Parsing the '.i'
files instead introduces another set of headaches.  These warnings are
not usually important to understanding the flow, however.


Reserving memory in xPL
-----------------------

If memory needs to be reserved in RAM during an xPL phase with the requirement
that the xPL reserved memory remains preserved across further boot phases too
then it needs to be reserved mandatorily starting from end of RAM. This is to
ensure that further phases can simply skip this region before carrying out
further reservations or updating the relocation address.

Also out of these regions which are to be preserved across further phases of
boot, video framebuffer memory region must be reserved first starting from
end of RAM for which the helper function spl_reserve_video_from_ram_top() is
provided
which makes sure that video memory is placed at the top of reservation area with
further reservations below it.

The reservation information for these regions can be passed to the
further boot phases using a bloblist. For e.g. the information for the
framebuffer area reserved by xPL can be passed onto U-Boot using
BLOBLISTT_U_BOOT_VIDEO

The further boot phases need to parse each of the blobs passed from xPL phase
starting from video bloblist and skip this whole xPL reserved-memory area from
end of RAM as per the blobs received, before carrying out further
reservations or updating the relocation address. For e.g, U-Boot proper uses
function setup_relocaddr_from_bloblist() to parse the bloblist passed from
previous phase and skip the memory reserved from previous phase accordingly.
