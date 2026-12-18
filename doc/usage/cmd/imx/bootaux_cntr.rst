.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: bootaux_cntr (command)

bootaux_cntr command
====================

Synopsis
--------

::

    bootaux_cntr <container_address> [<core>]

Description
-----------

The bootaux_cntr command starts one of the auxiliary Cortex-M cores of an
i.MX9 part from a *signed container*, rather than from a bare image as
:doc:`bootaux<../bootaux>` does. It takes the place of that command where the
board is built for AHAB secure boot, so a part which boots with AHAB has
bootaux_cntr and no bootaux at all.

container_address
    the address of the container, in hex, as the A core sees it. It must be
    4-byte aligned and lie in DRAM, in the TCM of the core being started or in
    the FlexSPI window.

core
    which auxiliary core to start, in decimal, with the same numbering as
    :doc:`prepaux<prepaux>`: 0 for CM33, 1 for CM70, 7 for CM71 and 8 for CM33
    in synchronous mode. The default is 0.

What the command does
---------------------

The core must already be running or prepared: the command asks the firmware
whether it is up, and succeeds without doing anything if it is, and otherwise
asks whether it has been prepared and refuses if it has not. The container is
then checked and authenticated:

* the header is read as a ``struct container_hdr``. Its tag must be 0x87 and
  its version 0, or, where the part supports post-quantum signatures, 0x82 and
  2 as well. It must describe at least one image
* the ELE authenticates the container header and its signature block
* each image named by the container is copied to the address the container
  gives for it, which must itself lie in DRAM or in the core's TCM, again as
  the A core sees them. An image destined for FlexSPI is not copied: it has to
  be where the container says it already is. The copied region is flushed from
  the cache
* each image is verified by the ELE in turn
* the image marked executable gives the entry point

The entry point is then checked as *the M core* sees memory, which is not the
view the container address is checked against, and the core is started there.

An image whose ``meta`` field does not name the core being started is refused,
which is what stops an image built for the CM33 being started on a CM7.

Example
-------

The output is derived from the code rather than captured, since this session
cannot run U-Boot on an i.MX9 board.

This loads a signed container into DRAM and starts the CM33 from it::

    => fatload mmc 1:1 0x90000000 m33_image.cntr
    132096 bytes read in 15 ms (8.4 MiB/s)
    => bootaux_cntr 0x90000000
    Authenticate auxcore container at 0x90000000
    ## Starting auxiliary core addr = 0x1FFE0000...

A core which has not been prepared is reported, and nothing is
authenticated::

    => bootaux_cntr 0x90000000 1
    ## Not prepared, run 'prepaux [coreid]' first

Pointing the command at something which is not a container is refused once
the header has been read::

    => bootaux_cntr 0x90000000
    Authenticate auxcore container at 0x90000000
    Error: Wrong container header
    Authenticate container failed -14

Note the address itself is reported before it is checked, so the first line
appears whether or not the address is any good.

Configuration
-------------

The command is built on an i.MX9 board with CONFIG_AHAB_BOOT=y; without that
option the same file registers :doc:`bootaux<../bootaux>` instead. Neither is
gated by a CONFIG of its own, since arch/arm/mach-imx/imx9/Makefile adds
imx_bootaux.o to U-Boot proper unconditionally.

Return value
------------

The return value $? is 0 (true) when the core has been started, and also when
it is already running, which the command reports and treats as success.

It is 1 (false) when the core has not been prepared, when the address is
zero, when the container cannot be authenticated, and when the entry point
the container gives is not memory the core can run from.

A zero address is the one case which prints nothing at all: the command
returns before it reports the address it is about to use.

Giving no address shows the usage message, which gives 1 as well.

See also
--------

* :doc:`bootaux<../bootaux>` for starting a core from an unsigned image,
  which is what this command replaces under AHAB
* :doc:`prepaux<prepaux>` for powering the core up beforehand
* :doc:`stopaux<stopaux>` for stopping it again
* :doc:`auth_cntr<../auth_cntr>` for authenticating a container without
  starting anything with it
* :doc:`ahab_status<../ahab_status>` for the state of the AHAB subsystem
  which does the authentication
