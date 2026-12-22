.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mon_install (command)

mon_install command
===================

Synopsis
--------

::

    mon_install <addr> [<bm_addr>]

Description
-----------

The mon_install command installs the boot monitor of a TI Keystone 2 SoC. The
monitor is a small piece of secure-mode code which runs in MSMC SRAM for as
long as the board is up: Linux calls it to bring the other ARM cores out of
reset, so it has to be in place before the kernel is started.

*addr* is where a legacy U-Boot image (a uImage) holding the monitor has been
loaded, which is a normal load address in DDR. The command reads the image
header there, copies the payload to the load address the header records, and
then calls into it. Everything else the monitor needs is worked out rather
than given: the device power and sleep controller is at the fixed address
0x1e80000, and the frequency it is told is CFG_SYS_HZ_CLOCK, which is the
SoC's sys_clk0_6 on K2HK, K2E and K2L and the external sys_clk on K2G.

*bm_addr* is for a high-security part, where it is the address of the
encrypted boot-monitor key blob the monitor is to authenticate itself with.
It is zero when the argument is left out, which is what a part that is not
high-security expects.

The default environment wraps both forms, so a board usually runs the command
through one of::

    run_mon=mon_install ${addr_mon}
    run_mon_hs=mon_install ${addr_non_sec_mon} ${addr_load_sec_bm}

Only the image's magic number is checked. The header's CRCs are not, nor is
the load address it asks for, nor the size against the memory at that
address, so an image which is not the board's own monitor is copied into MSMC
SRAM and called regardless.

Example
-------

Installing the monitor on a k2hk_evm, having loaded skern-k2hk.bin over the
network to the address the environment keeps for it. The address in the
message is the load address recorded in the image's own header, which is the
monitor's build rather than this command's doing; the frequency is
CFG_SYS_HZ_CLOCK on a part running at 1.2GHz, and the status is what the
monitor returned. The output is derived from the code rather than captured,
since no Keystone 2 board is available here::

    => dhcp ${addr_mon} ${tftp_root}/skern-k2hk.bin
    => mon_install ${addr_mon}
    ## installed monitor @ 0x0c5f0000, freq [200000000], status 0

Pointing the command at something which is not a legacy image, here the
address of the kernel rather than of the monitor::

    => mon_install ${loadaddr}
    ## Please update monitor image

Configuration
-------------

The command is built for every Keystone 2 board and has no Kconfig symbol of
its own: arch/arm/mach-keystone/Makefile adds cmd_mon.o to every build which
is not an xPL one.

Return value
------------

The return value $? is set to 0 (true) once the monitor has been called,
whatever status it returns: the status is reported in the message and is not
judged. It is set to 1 (false) when the command is given no address, in which
case it shows its usage message, and when the image has no legacy-image magic
number, in which case nothing is copied.

See also
--------

* :doc:`mon_power<mon_power>` for the other half of the interface, which asks
  the installed monitor to power a core on or off
* :doc:`bootz<../bootz>` for starting the kernel which then calls the monitor
* :doc:`../../../board/ti/ks2_evm` for the boards this command is built for
