.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fdt (command)

fdt command
===========

Synopsis
--------

::

    fdt addr [-cq] [<addr> [<len>]]
    fdt move <fdt> <newaddr> [<len>]
    fdt resize [<extrasize>]
    fdt print [<path> [<prop>]]
    fdt list [<path> [<prop>]]
    fdt get value <var> <path> <prop> [<index>]
    fdt get name <var> <path> <index>
    fdt get addr <var> <path> <prop>
    fdt get size <var> <path> [<prop>]
    fdt set <path> <prop> [<val>]
    fdt mknode <path> <node>
    fdt rm <path> [<prop>]
    fdt header [get <var> <member>]
    fdt bootcpu <id>
    fdt memory <addr> <size>
    fdt rsvmem print
    fdt rsvmem add <addr> <size>
    fdt rsvmem delete <index>
    fdt reserved
    fdt chosen [<start> <size>]
    fdt apply <addr>
    fdt boardsetup
    fdt systemsetup
    fdt checksign [<addr>]
    fdt fit <addr>[#<conf>] <dest> [<len>]

Description
-----------

The fdt command provides access to flat device tree blobs in memory. A
sub-command name can be shortened, so long as enough characters are given to
tell it from the others: `fdt pri` and `fdt p` both mean `fdt print`.

Flags:

-c
    Select the control FDT (otherwise the working FDT is used).
-q
    Don't display errors

The control FDT is the one used by U-Boot itself to control various features,
including driver model. This should only be changed if you really know what you
are doing, since once U-Boot starts it maintains pointers into the FDT from the
various driver model data structures.

The working FDT is the one passed to the Operating System when booting. This
can be freely modified, so far as U-Boot is concerned, since it does not affect
U-Boot's operation.

Every sub-command apart from `fdt addr` and `fdt move` needs the working FDT to
be set, and reports an error if it is not.

A path argument names a node, as in `/chosen`. An alias is accepted in place of
a path if the leading `/` is omitted, so where `/aliases` has an `ethernet0`
property, `fdt print ethernet0` prints the node it names.

fdt addr
~~~~~~~~

With no arguments, this shows the address of the current working or control
FDT.

If the `addr` argument is provided, then this sets the address of the working or
control FDT to the provided address.

If the `len` argument is provided, then the device tree is expanded to that
size. This can be used to make space for more nodes and properties. It is
assumed that there is enough space in memory for this expansion. A `len` smaller
than the device tree's current size is reported and ignored.

fdt move
~~~~~~~~

This copies the device tree at `fdt` to `newaddr` and makes the copy the working
FDT. The `len` argument gives the size of the new copy, which must be at least
the size of the original; without it the original size is used.

fdt resize
~~~~~~~~~~

This shrinks the working FDT to the space it actually needs, adds `extrasize`
bytes of padding and room for a few memory reservations, then pads further so
that the device tree ends on a 4KB boundary. The padding leaves room for nodes
and properties to be added afterwards.

fdt print, fdt list
~~~~~~~~~~~~~~~~~~~

These show the node at `path`, in device-tree source form. The `print` form
descends into subnodes, while `list` shows only one level. With a `prop`
argument only that property is shown. With no arguments the root node is used.

fdt get
~~~~~~~

These read part of the tree into the environment variable `var`:

value
    the value of property `prop`. For a string list, `index` selects one string
    of the list, counting from 0; for an array of cells it selects one cell.
name
    the name of subnode number `index` of node `path`
addr
    the address in memory of the value of property `prop`
size
    the size in bytes of property `prop`, or the number of subnodes of `path`
    if no property is given

fdt set, fdt mknode, fdt rm
~~~~~~~~~~~~~~~~~~~~~~~~~~~

`fdt set` sets property `prop` of node `path` to `val`, creating the property if
it does not exist. With no `val` the property is created empty. A value in
angle brackets is a list of cells (`'<0x100 0x20>'`), one in square brackets is
a byte stream (`'[01 02 03]'`) and anything else is one or more strings. The
shell removes quotes before the command sees them, so a value containing spaces
needs quoting.

`fdt mknode` creates a new empty subnode `node` of node `path`.

`fdt rm` deletes property `prop` of node `path`, or the whole node if no
property is given.

fdt header
~~~~~~~~~~

With no arguments this shows the fields of the device-tree header. The `get`
form instead reads one header member into the environment variable `var`. The
member names are the field names of `struct fdt_header` without the `fdt_`
prefix: `magic`, `totalsize`, `off_dt_struct`, `off_dt_strings`,
`off_mem_rsvmap`, `version`, `last_comp_version`, `boot_cpuid_phys`,
`size_dt_strings` and `size_dt_struct`.

fdt bootcpu
~~~~~~~~~~~

This sets the `boot_cpuid_phys` field of the header to `id`.

fdt memory
~~~~~~~~~~

This adds or updates the `/memory` node, giving it a single region starting at
`addr` and `size` bytes long.

fdt rsvmem
~~~~~~~~~~

These work on the memory-reservation block of the device tree, which is
separate from the `/reserved-memory` node. The `print` form lists the entries
with their index, the `add` form adds a region and the `delete` form removes the
entry with index `index`.

fdt reserved
~~~~~~~~~~~~

This command prints all reserved memory regions defined in the device tree's
`/reserved-memory` node. The output shows a formatted table with the following
columns:

- **ID**: Sequential number for each region
- **Name**: Node name of the reserved memory region
- **Start**: Start address of the reserved memory region in hexadecimal
- **Size**: Size of the reserved memory region in hexadecimal

If no `/reserved-memory` node exists in the device tree, the command will
display an appropriate message. This command is useful for debugging memory
layout issues and verifying that reserved memory regions are properly defined.

This subcommand is only present if `CONFIG_CMD_FDT_RESERVED` is enabled.

fdt chosen
~~~~~~~~~~

This adds or updates the `/chosen` node, which tells the Operating System how it
was started: the console, the kernel command line, a random seed and the like.
The `start` and `size` arguments give the location of an initial ramdisk, which
is recorded there too.

fdt apply
~~~~~~~~~

This applies the device-tree overlay at `addr` to the working FDT. The working
FDT must have room for the result, so `fdt resize` is usually needed first.
This subcommand is only present if `CONFIG_OF_LIBFDT_OVERLAY` is enabled.

fdt boardsetup, fdt systemsetup
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

These run the board-specific and system-specific fix-ups which U-Boot normally
applies to the device tree just before booting, so that their result can be
inspected. They are only present if `CONFIG_OF_BOARD_SETUP` and
`CONFIG_OF_SYSTEM_SETUP` respectively are enabled.

fdt checksign
~~~~~~~~~~~~~

This checks the signature of the FIT at the working FDT address, using the
public keys in the device tree at `addr`, or in the control FDT if no address is
given. This subcommand is only present if `CONFIG_FIT_SIGNATURE` is enabled.

fdt fit
~~~~~~~

This loads the device tree of a FIT configuration and copies it to `dest`. The
FIT must already be in memory at `addr`.

The configuration `conf` is selected as for the bootm command. If it is
omitted, the configuration matching the control FDT is used when
CONFIG_FIT_BEST_MATCH is enabled, otherwise the default configuration of the
FIT. The `fdt` property of the configuration lists a base device tree followed
by any overlays: the base device tree is loaded and the overlays are applied to
it in order.

Each image is checked against its hashes, whatever the value of the `verify`
environment variable. With CONFIG_FIT_SIGNATURE, the configuration must also
satisfy the signature policy of the control FDT, so an unsigned configuration
is rejected when a key has `required = "conf"`. A configuration signature
covers the hashes of all the images listed by the configuration, so it
authenticates the base device tree, the overlays and their order as one unit.

Unlike bootm, the command does not accept further configurations appended to
`conf` with `#`. Each of them would be verified on its own, so a chain could
combine device trees in a way which no configuration lists and nobody signed.
List each valid combination of a base device tree and overlays in its own
configuration instead.

The command fails if any image cannot be loaded, verified or applied, and
nothing is written to `dest` in that case. Unlike bootm, the command ignores
FIT image `load` addresses: only the completed device tree is copied to
`dest`, after checking that the destination does not overlap reserved memory
when CONFIG_LMB is enabled. Alignment and decompression of the base device
tree are still handled as needed.

If the `len` argument is provided, then the device tree is expanded to that
size, leaving space for later changes. The command fails if `len` is smaller
than the device tree. Without `len`, the device tree is copied at its own size.
The working FDT is not changed; use `fdt addr` to select the result.

This subcommand requires CONFIG_CMD_FDT_FIT.

Example
-------

Get the control address and copy that FDT to free memory::

    => fdt addr -c
    Control fdt: 0659c250
    => cp.b 659c250 1000000 20000
    => md 1000000 4
    01000000: edfe0dd0 1ffb0000 78000000 78d00000  ...........x...x

The second word shows the size of the FDT, as a big-endian value. Now set the
working FDT to that address and expand it to 0x30000 in size::

    => fdt addr 1000000 30000
    Working FDT set to 1000000
    => md 1000000 4
    01000000: edfe0dd0 00000300 78000000 78d00000  ...........x...x

Show the header of the working FDT::

    => fdt header
    magic:			0xd00dfeed
    totalsize:		0x30000 (196608)
    off_dt_struct:		0x78
    off_dt_strings:		0xd078
    off_mem_rsvmap:		0x28
    version:		17
    last_comp_version:	16
    boot_cpuid_phys:	0x0
    size_dt_strings:	0x1aa7
    size_dt_struct:		0xd000
    number mem_rsv:		0x0

Print a node and one of its properties::

    => fdt print /reserved-memory
    reserved-memory {
    	#address-cells = <0x00000001>;
    	#size-cells = <0x00000001>;
    	ranges;
    	tcg_event_log {
    		no-map;
    		reg = <0x00100000 0x00002000>;
    		phandle = <0x0000004c>;
    	};
    };
    => fdt list /chosen stdout-path
    stdout-path = "serial0:115200n8"

Read parts of the tree into the environment::

    => fdt get value mod / model
    => echo $mod
    sandbox
    => fdt get name nm /reserved-memory 0
    => echo $nm
    tcg_event_log
    => fdt get size sz /reserved-memory/tcg_event_log reg
    => echo $sz
    8

Add a node, give it two properties and take them away again::

    => fdt mknode / mynode
    => fdt set /mynode compatible 'my,thing'
    => fdt set /mynode reg '<0x100 0x20>'
    => fdt list /mynode
    mynode {
    	reg = <0x00000100 0x00000020>;
    	compatible = "my,thing";
    };
    => fdt rm /mynode reg
    => fdt list /mynode
    mynode {
    	compatible = "my,thing";
    };
    => fdt rm /mynode
    => fdt list /mynode
    libfdt fdt_path_offset() returned FDT_ERR_NOTFOUND

Reserve a region of memory and release it again::

    => fdt rsvmem add 20000000 1000
    => fdt rsvmem print
    index		   start		    size
    ------------------------------------------------
        0	0000000020000000	0000000000001000
    => fdt rsvmem delete 0
    => fdt rsvmem print
    index		   start		    size
    ------------------------------------------------

Print all reserved memory regions::

    => fdt reserved
    ID   Name                 Start            Size
    ----------------------------------------------------------------
    0    tcg_event_log        100000           2000

Load a FIT holding a device tree and its overlays, then copy the device tree of
the `conf-a` configuration, a base device tree with one overlay, to 2000000 and
inspect it::

    => load mmc 0#firmware 1000000 fdt.itb
    1771 bytes read in 1 ms (1.7 MiB/s)
    => fdt fit 1000000#conf-a 2000000
    ## Loading fdt (any) from FIT Image at 01000000 ...
       Using 'conf-a' configuration
       Verifying Hash Integrity ... OK
       Trying 'base' fdt subimage
       ...
       Verifying Hash Integrity ... sha256+ OK
    ## Loading fdt (any) from FIT Image at 01000000 ...
       Trying 'ov-a' fdt subimage
       ...
       Verifying Hash Integrity ... sha256+ OK
    => fdt addr 2000000
    Working FDT set to 2000000
    => fdt print /test-node
    test-node {
            ov-a-prop = "ov-a-value";
            base-prop = "base-value";
            order = "ov-a";
    };

A boot script can prepare a device tree kept with the firmware in this way and
pass it to the boot command, stopping if any step fails::

    if load mmc 0#firmware ${loadaddr} fdt.itb &&
       fdt fit ${loadaddr}#conf-a ${fdt_addr_r}; then
            bootefi bootmgr ${fdt_addr_r}
    fi

Return value
------------

The return value $? is set to 0 (true) if the command succeeds. It is set to 1
(false) if the FDT is invalid, if no working FDT is set, if a path or property
cannot be found, or if the arguments are wrong, in which case the usage message
is shown as well. `fdt memory` and `fdt rsvmem print` pass on the negative error
number which libfdt returns, which the shell also treats as false.

See also
--------

* :doc:`bootm<bootm>` for booting an image, which passes the working FDT to the
  Operating System
* :doc:`booti<booti>` and :doc:`bootz<bootz>` for booting a Linux image, which
  pass it on in the same way
* :doc:`bdinfo<bdinfo>` for the address of the control FDT, among the rest of
  the board's data
* :doc:`cp<cp>` for copying a device tree to memory which can be written to
* :doc:`adtimg<adtimg>` for finding a device tree in an Android DTB/DTBO
  image, so that its address can be set here
* :doc:`kaslrseed<kaslrseed>` for replacing the random seed which
  *fdt chosen* adds to the working FDT
* :doc:`spl<spl>` for exporting a device tree with the boot-time fix-ups in
  it, which it leaves as the working FDT
* :doc:`test_fdtdec<test_fdtdec>` for self-checks on the library which reads
  values out of a device tree
* :doc:`select_dt_from_module_version<toradex/select_dt_from_module_version>`
  for naming the device tree an Apalis iMX8 module needs
