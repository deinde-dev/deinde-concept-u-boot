.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: event (command)

event command
=============

Synopsis
--------

::

    event list

Description
-----------

The event command provides information about the event spies, the functions
U-Boot calls when something of interest happens to it.

The event list command shows every spy built into U-Boot, in the order they
appear in the linker list, which is also the order they are called in for a
given event type.

This shows the following information:

Seq
    Sequence number of the spy, numbered from 0

Type
    Type of the spy, both as a number and a label. If `CONFIG_EVENT_DEBUG` is
    not enabled, the label just shows `(unknown)`.

Function
    Address of the function to call

ID
    ID string for this event, if `CONFIG_EVENT_DEBUG` is enabled. Otherwise this
    just shows `?`.

Only the static spies are shown. Those registered at run time with
event_register(), which `CONFIG_EVENT_DYNAMIC` enables, are not in the list.

See :doc:`../../develop/event` for more information on events.

Example
-------

This is the list on sandbox, where several spies share the last_stage_init
type and so run one after another::

    => event list
    Seq  Type                              Function  ID
      0  17  board_late_init           5fa966e55499  sandbox_check_ec_setup_acpi
      1  20  boot_os_prep              5fa966e82c61  vbe_req_os_prep
      2  5   dm_post_probe             5fa96703856e  efi_disk_probe
      3  6   dm_pre_remove             5fa9670f1531  dm_mdio_mux_parent_pre_remove
      4  6   dm_pre_remove             5fa9670387c2  efi_disk_remove
      5  1b  ft_fixup                  5fa966e8647f  abrec_ft_fixup
      6  1b  ft_fixup                  5fa966e82cf5  bootmeth_vbe_ft_fixup
      7  1b  ft_fixup                  5fa966e83cd8  bootmeth_vbe_simple_ft_fixup
      8  18  last_stage_init           5fa967073c2a  alloc_write_acpi_tables
      9  18  last_stage_init           5fa966f95d3e  debug_announce
      a  18  last_stage_init           5fa96701d035  efi_block_device_create
      b  18  last_stage_init           5fa96701c055  efi_sandbox_init
      c  18  last_stage_init           5fa96703bcf8  install_smbios_table
      d  18  last_stage_init           5fa966e4fd5f  last_stage_init
      e  18  last_stage_init           5fa96706c7ff  tpm_evt_autostart
      f  18  last_stage_init           5fa966fac971  vfs_init
     10  8   misc_init_f               5fa966e4f9e2  sandbox_early_getopt_check
     11  23  rng_seed                  5fa9671661fa  h_rng_seed
     12  15  settings_r                5fa966e55556  sandbox_settings
     13  1   test                      5fa96741961d  h_adder_simple

Both the sequence number and the type are shown in hex, so the last two spies
above are numbers 18 and 19 in the list, and the rng_seed type is 35.

Return value
------------

The return value $? is 0 (true) if the command succeeds. It is 1 (false) if
no sub-command is given, if the sub-command is not list, or if list is given
an argument; in each of those cases the command shows its usage message.

Configuration
-------------

The event command is only available if CONFIG_CMD_EVENT=y.

See also
--------

* :doc:`cyclic<cyclic>` for the other list of functions U-Boot calls for
  itself, those run on a timer rather than an event
* :doc:`dm<dm>` for the devices which many of these spies are called for
* :doc:`bootstage<bootstage>` for the timings of the boot steps the events
  mark
