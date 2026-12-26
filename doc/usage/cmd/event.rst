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
      0  14  boot_os_prep              619d995a8c61  vbe_req_os_prep
      1  5   dm_post_probe             619d9975e5be  efi_disk_probe
      2  6   dm_pre_remove             619d998175b1  dm_mdio_mux_parent_pre_remove
      3  6   dm_pre_remove             619d9975e812  efi_disk_remove
      4  f   ft_fixup                  619d995ac47f  abrec_ft_fixup
      5  f   ft_fixup                  619d995a8cf5  bootmeth_vbe_ft_fixup
      6  f   ft_fixup                  619d995a9cd8  bootmeth_vbe_simple_ft_fixup
      7  c   last_stage_init           619d99799c7a  alloc_write_acpi_tables
      8  c   last_stage_init           619d996bbd8c  debug_announce
      9  c   last_stage_init           619d99743085  efi_block_device_create
      a  c   last_stage_init           619d997420a5  efi_sandbox_init
      b  c   last_stage_init           619d99761d48  install_smbios_table
      c  c   last_stage_init           619d99575d5f  last_stage_init
      d  c   last_stage_init           619d9979284f  tpm_evt_autostart
      e  c   last_stage_init           619d996d29d2  vfs_init
      f  8   misc_init_f               619d995759e2  sandbox_early_getopt_check
     10  17  rng_seed                  619d9988c268  h_rng_seed
     11  b   settings_r                619d9957b499  sandbox_settings
     12  1   test                      619d99b3f68b  h_adder_simple

Both the sequence number and the type are shown in hex, so the last two spies
above are numbers 17 and 18 in the list, and the rng_seed type is 23.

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
