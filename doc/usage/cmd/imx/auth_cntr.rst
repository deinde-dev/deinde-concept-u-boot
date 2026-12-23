.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: auth_cntr (command)

auth_cntr command
=================

Synopsis
--------

::

    auth_cntr <addr>

Description
-----------

The auth_cntr command authenticates an i.MX container at *addr* with the
Advanced High Assurance Boot (AHAB) engine of an i.MX8, i.MX8ULP or i.MX9 SoC,
and copies the images it holds to the addresses the container names. It is how
a signed OS container — typically a kernel, a device tree and an initramfs
packaged by mkimage — is checked before it is started, so that the chain of
trust the boot ROM began carries on past U-Boot.

addr
    the address the container has been loaded to, in hex. It must be 4-byte
    aligned and must fall inside one of the DRAM banks U-Boot knows about;
    neither the engine nor the command can reach an image which is still in a
    device's buffer.

The command works through the container in four steps:

* it checks the container header: the tag, version and length the header
  carries, and that the header declares at least one image
* it hands the header to the engine, which checks the signature against the
  SRK hash in the fuses. On i.MX8 the header is copied into the SECO secure
  RAM first; on i.MX8ULP and i.MX9 it is copied to the address
  IMG_CONTAINER_BASE names and the ELE is asked to authenticate an OEM
  container
* it copies each image out of the container to the destination that image's
  entry names, flushes it from the cache, and asks the engine to verify it.
  On i.MX8 an image whose header asks for SHA-256 is hashed by the A-core
  instead and the hash compared against the one in the entry, where
  CONFIG_ARMV8_CE_SHA256=y
* it releases the container, whatever happened, so that the engine is left
  ready for the next one

Each step reports its own failure, so the message says how far the command
got. The engine's own reason for refusing a container is not in that message:
it is recorded as an event, which the i.MX8ULP and i.MX9 form prints as an
IND line of its own and which :doc:`ahab_status<ahab_status>` shows on either
SoC.

An image is copied to its destination before it is verified, so a refused
container can leave part of itself in memory. Nothing should be started from
those addresses unless the command succeeded.

Example
-------

A container which passes says only where it is. The output is derived from the
code rather than captured, since no board here carries the engine::

    => auth_cntr 0x88000000
    Authenticate OS container at 0x88000000

One whose signature does not match the fused SRK hash, on i.MX9. The response
word is the event the ELE recorded, which the next line names::

    => auth_cntr 0x88000000
    Authenticate OS container at 0x88000000
    Authenticate container hdr failed, return -5, resp 0x287f029
    IND = ELE_BAD_SIGNATURE_FAILURE_IND (0xF0)

An address which is not where a container is, so the header does not read as
one::

    => auth_cntr 0x88000004
    Authenticate OS container at 0x88000004
    Error: Wrong container header

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y, which is offered on
i.MX8, i.MX8ULP and i.MX9. Which implementation is built follows from the SoC:
arch/arm/mach-imx/imx8/ahab.c for i.MX8, arch/arm/mach-imx/ele_ahab.c for
i.MX8ULP and i.MX9.

Return value
------------

The return value $? is set to 0 (true) if the container header and every image
in it were authenticated, and to 1 (false) if any step failed or if the
address does not hold a usable container. The usage message is shown if no
address is given.

See also
--------

* :doc:`ahab_status<ahab_status>` for the events the engine recorded while
  refusing a container, and for the lifecycle which decides whether it checks
  one at all
* :doc:`ahab_close<ahab_close>` for closing the part, after which the engine
  refuses a container this command would otherwise accept unsigned
* :doc:`ahab_commit<ahab_commit>` for making permanent the key revocation a
  container authenticated here carries
* :doc:`ahab_dump<ahab_dump>` for the enclave's own log of why a container was
  refused, on i.MX8ULP and i.MX9
* :doc:`booti<../booti>` for starting the kernel image this command has
  authenticated and copied into place
* :doc:`hab_auth_img<hab_auth_img>` for the equivalent on the i.MX5, i.MX6,
  i.MX7 and i.MX8M SoCs, whose boot ROM implements HABv4 rather than AHAB

doc/imx/ahab/ holds the guides for signing a container and closing a device.
