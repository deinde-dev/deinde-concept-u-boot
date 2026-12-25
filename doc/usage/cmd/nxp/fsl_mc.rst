.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fsl_mc (command)

fsl_mc command
==============

Synopsis
--------

::

    fsl_mc start mc <fw_addr> <DPC_addr>
    fsl_mc start aiop <fw_addr>
    fsl_mc apply dpl <dpl_addr> [nowait]
    fsl_mc apply spb <spb_addr>
    fsl_mc lazyapply dpl <dpl_addr> [nowait]
    fsl_mc dump_log

Description
-----------

The fsl_mc command manages the Management Complex of an NXP DPAA2 SoC, such
as the LS2080A, LS1088A, LX2160A and LX2162A. The Management Complex is a
processor of its own which owns the SoC's network hardware: U-Boot gives it
its firmware and a description of the hardware, and it then presents the
Ethernet devices U-Boot uses.

fw_addr
    address in memory of the firmware image, in hex. For the Management
    Complex this is a FIT image.

DPC_addr
    address in memory of the Data Path Configuration blob, in hex

dpl_addr
    address in memory of the Data Path Layout blob, in hex

spb_addr
    address in memory of the Soft Parser Blob, in hex

The sub-commands are:

start mc
    load the firmware and the DPC and start the Management Complex. It reports
    that the complex is already booted where it is.

start aiop
    load and start the Advanced I/O Processor firmware. The SoC must have an
    AIOP and the board must set CFG_SYS_LS_MC_DRAM_AIOP_IMG_OFFSET, which says
    where in the complex's memory the image goes.

apply dpl
    give the Management Complex the data path layout, which creates the
    objects the layout describes. With *nowait* the command does not wait for
    the complex to finish.

apply spb
    give the Management Complex a Soft Parser Blob. This needs firmware
    version 10.12.0 or later.

lazyapply dpl
    remember the layout and apply it from bootm_final(), as U-Boot hands over
    to the operating system, rather than now. This leaves the network devices
    usable in U-Boot until the moment it boots.

dump_log
    show the Management Complex's own log buffer, which is how to see why its
    firmware has refused something

A layout can be applied once. Where one has been applied already, *apply dpl*
and *lazyapply dpl* say so and do nothing, since the objects the layout
describes exist.

Only the first letter of the sub-command and of its object is examined, so
'fsl_mc a d <addr>' does the same as 'fsl_mc apply dpl <addr>'.

Most boards start the complex from the environment while they boot, using the
addresses in 'mcinitcmd', so the command is mostly for a board which does not,
and for the log.

Example
-------

This tries to start a complex which the board has already started::

    => fsl_mc start mc 0x80000000 0x80300000
    fsl-mc: MC is already booted

This applies a layout before the complex has been started::

    => fsl_mc apply dpl 0x80500000
    fsl-mc: Deploying data path layout ..ERROR (MC is not booted)

A sub-command the command does not know shows the usage message::

    => fsl_mc bogus
    Invalid option: bogus
    fsl_mc - DPAA2 command to manage Management Complex (MC)

    Usage:
    fsl_mc start mc <fw_addr> <DPC_addr> - Start the Management Complex firmware
    fsl_mc apply dpl <dpl_addr> [nowait] - Apply the DPL (Data Path Layout) file
    fsl_mc lazyapply dpl <DPL_addr> [nowait] - Apply the DPL (Data Path Layout) file on exit
    fsl_mc apply spb <spb_addr> - Apply the SPB Soft Parser Blob
    fsl_mc start aiop <fw_addr> - Start AIOP
    fsl_mc dump_log - Dump the MC Log

Configuration
-------------

The command is only available if CONFIG_FSL_MC_ENET=y, which is the default on
the SoCs above.

Return value
------------

The return value $? is set to 0 (true) if the command succeeds, and also where
it reports that the complex is already booted or the layout already applied.
If the arguments are wrong the usage message is shown, and if the complex is
not booted or its firmware is too old the return value $? is set to 1 (false).

See also
--------

* :doc:`net<../net>` for the Ethernet devices the Management Complex provides
* :doc:`bootm<../bootm>` for the hand-over at which a layout applied with
  *lazyapply* is deployed
