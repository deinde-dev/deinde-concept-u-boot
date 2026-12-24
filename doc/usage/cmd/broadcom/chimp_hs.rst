.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: chimp_hs (command)

chimp_hs command
================

Synopsis
--------

::

    chimp_hs

Description
-----------

The chimp_hs command asks OP-TEE whether ChiMP, the processor inside the
Broadcom NetXtreme (bnxt) Ethernet controller of a Northstar 3 board, has
finished starting the firmware it was given. ChiMP signals that by
handshaking with the secure world, so the command reports the handshake
rather than the firmware itself.

Loading the firmware and starting it are separate steps: the load, through
:doc:`chimp_ld_secure<chimp_ld_secure>` or through the unsigned path
:doc:`spi_nitro_images_addr<spi_nitro_images_addr>` sets up, returns as soon
as the image has been handed over, and the processor needs time after that.
So the command is run once the images are in place, and its answer is what
tells the rest of the boot flow that the controller can be used.

The command takes no arguments. It is a single call to function 2 of the
ChiMP trusted application, whose UUID is
6272636d-2019-0716-4243-4d5f53434849, with a timeout of zero, which asks the
secure world for its own default rather than for no waiting at all. The call
blocks until the handshake completes or that timeout runs out, and hands
back one of three states:

0
    the handshake has completed, so the firmware is running

1
    waiting for the handshake failed

2
    the handshake did not complete within the timeout

Only the first is reported as success. The other two print the state as a
hex number, which is worth reading alongside the ChiMP health that
:doc:`chimp_ld_secure<chimp_ld_secure>` asks for: a firmware which never
starts and one which has crashed since look the same here.

The bcm_ns3 environment runs the command as $check_chimp_hs, as the first
term of $bootcmd_pxe, so a board whose controller has not come up does not
go on to enumerate PCI and probe the controller.

Example
-------

The command needs a Northstar 3 board, so the output below is derived from
the code rather than captured.

A controller which has started its firmware::

    => chimp_hs
    ChiMP Handshake successful

One which has not finished within the secure world's timeout::

    => chimp_hs
    ERROR: ChiMP Handshake status 0x2

Configuration
-------------

The command is only available if CONFIG_CMD_BCM_EXT_UTILS=y, which is the
default on CONFIG_TARGET_BCMNS3 and is offered on no other board.

CONFIG_CHIMP_OPTEE=y, the default where CONFIG_OPTEE is enabled, is what
makes the call real. Without it the function behind the command is a stub
which prints 'ChiMP handshake status fail (OPTEE not enabled)' and the
command can only fail.

Return value
------------

The return value $? is 0 (true) if the handshake has completed.

It is 1 (false) if the state cannot be read from the secure world, or if the
handshake has not completed. Both report what went wrong first.

See also
--------

* :doc:`chimp_ld_secure<chimp_ld_secure>` for loading the firmware whose
  start this command waits for, and for the health of the processor running
  it
* :doc:`spi_nitro_images_addr<spi_nitro_images_addr>` for the unsigned path,
  which the same boot flow checks with this command
* :doc:`pci<../pci>` for enumerating the bus the controller sits on, which the
  bcm_ns3 environment does once this command succeeds
