.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: chimp_ld_secure (command)

chimp_ld_secure command
=======================

Synopsis
--------

::

    chimp_ld_secure

Description
-----------

The chimp_ld_secure command asks OP-TEE to load the firmware for ChiMP, the
processor inside the Broadcom NetXtreme (bnxt) Ethernet controller of a
Northstar 3 board. The 'secure' in the name is the point of the command:
U-Boot never sees the firmware image. It asks the secure world to fetch it
from flash, check its signature and start the processor, so the image is
authenticated by code U-Boot cannot reach.

The command takes no arguments. Which image is loaded, and from where, is
settled in the secure world rather than by U-Boot.

It first asks for the firmware's health, because a ChiMP which is already
running must not be restarted underneath the driver. A health of
BCM_CHIMP_RUNNING_GOOD (0x8000) means the firmware is up and the command
prints 'skip fastboot...' and stops there. Any other value is taken as a
processor which is not running, and the command asks for the firmware to be
loaded.

Both steps are calls into the same OP-TEE trusted application, whose UUID is
6272636d-2019-0716-4243-4d5f53434849: health is function 1 and the load,
which the firmware calls a fastboot, is function 0. A session is opened and
closed around each call, so the command leaves nothing behind in the secure
world. Where the build has no TEE device, or the trusted application is
missing from the secure world, the session cannot be opened and the command
fails without reaching either function.

Nothing is printed when the firmware is loaded. The firmware takes a while to
start after that, which is what :doc:`chimp_hs<chimp_hs>` is for.

The bcm_ns3 environment reaches the command through $fastboot_nitro, which
$nitro_fastboot_secure selects between this and the unsigned path built by
:doc:`spi_nitro_images_addr<spi_nitro_images_addr>`.

Example
-------

The command needs a Northstar 3 board, so the output below is derived from
the code rather than captured.

Loading the firmware on a board whose ChiMP is not yet running prints
nothing::

    => chimp_ld_secure
    =>

Running it a second time finds the firmware already up::

    => chimp_ld_secure
    skip fastboot...

On a board where the secure world has no ChiMP trusted application, the
health call cannot be made::

    => chimp_ld_secure
    Chimp health command fail

Configuration
-------------

The command is only available if CONFIG_CMD_BCM_EXT_UTILS=y, which is the
default on CONFIG_TARGET_BCMNS3 and is offered on no other board.

CONFIG_CHIMP_OPTEE=y, the default where CONFIG_OPTEE is enabled, is what
makes the calls real. Without it the three functions behind the command are
stubs which print 'ChiMP secure boot fail (OPTEE not enabled)' and the like,
and the command can only fail.

Return value
------------

The return value $? is 0 (true) if the firmware is loaded, or if it is
already running.

It is 1 (false) if the health of the processor cannot be read, or if the load
fails. Each of those reports what went wrong first.

See also
--------

* :doc:`chimp_hs<chimp_hs>` for checking that the firmware this command
  loads has finished starting
* :doc:`spi_nitro_images_addr<spi_nitro_images_addr>` for the unsigned path,
  where U-Boot points the loader at images it has found in SPI flash itself
* :doc:`sf<../sf>` for reading the flash those images live in
