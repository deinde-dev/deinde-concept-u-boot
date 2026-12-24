.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: nandecc (command)

nandecc command
===============

Synopsis
--------

::

    nandecc hw [hamming|bch8|bch16]
    nandecc sw [hamming|bch8]

Description
-----------

The nandecc command selects the error-correction scheme which the OMAP3 GPMC
NAND driver uses for the current NAND device. The scheme decides where the
ECC bytes sit in the out-of-band area of each page and how they are worked
out, so a page written with one scheme cannot be read back with another.

The first argument says which engine calculates the ECC:

hw
    the GPMC hardware

sw
    software, using the BCH library for the bch8 scheme

The second argument gives the correction strength; leaving it out asks for
hamming, which corrects one bit per 512-byte sector. The combinations the
driver provides are:

hw hamming
    the GPMC calculates a 1-bit Hamming code and software corrects it. The
    OMAP3 boot ROM reads the second-stage loader (x-loader) with this
    scheme, so it is the one to select before writing that image.

sw hamming
    software both calculates and corrects a 1-bit Hamming code, in the
    layout the Linux OMAP2 NAND driver uses.

sw bch8
    the GPMC calculates an 8-bit BCH code and software detects and corrects
    the errors. This needs CONFIG_BCH=y and 13 ECC bytes per sector, which
    is 54 bytes of the out-of-band area of a 2KB page.

hw bch8, hw bch16
    the GPMC calculates the code and the ELM engine corrects it. OMAP3 has
    no ELM engine — CONFIG_NAND_OMAP_ELM depends on !OMAP34XX — so these
    two always report an error on the boards which have this command. They
    are accepted because the same driver serves the later parts which do
    have one.

The command acts on the device which :doc:`nand<../nand>` calls current. It
re-runs the NAND scan afterwards, so ``nand info`` reports the new ECC
strength and step size, and it also turns sub-page reads off, since none of
these schemes supports them.

The default scheme comes from the board's ``CONFIG_NAND_OMAP_ECCSCHEME_*``
option and is in use before this command is given; omap3_evm and igep00x0
start with BCH8 and software detection, devkit8000 with hardware Hamming.
doc/README.omap3 describes why a board needs to change it.

Example
-------

Select the scheme the boot ROM expects, write the second-stage loader, and
go back to the scheme the kernel uses::

    => nandecc hw
    => nand erase 0 80000
    ...
    => nand write 82000000 0 80000
    ...
    => nandecc sw bch8

The command prints nothing of its own when it succeeds. Asking for a scheme
which this SoC cannot provide reports the reason::

    => nandecc hw bch8
    nand: error: CONFIG_NAND_OMAP_ELM required for ECC
    => echo $?
    1

An argument the command does not recognise shows its usage message::

    => nandecc bch8
    nandecc - switch OMAP3 NAND ECC calculation algorithm

    Usage:
    nandecc hw [hamming|bch8|bch16] - Switch between NAND hardware 1-bit hamming and 8-bit/16-bit BCH
                               ecc calculation (second parameter may be omitted).
    nandecc sw               - Switch to NAND software ecc algorithm.

Configuration
-------------

The command is available on an OMAP3 board which builds the GPMC NAND
driver, CONFIG_NAND_OMAP_GPMC=y, in the main U-Boot build. It is not part of
SPL.

Return value
------------

The return value $? is 0 when the scheme is selected, and 1 when the driver
refuses it — because no NAND device is present, because the scheme needs an
engine or a library the board does not have, or because the out-of-band area
is too small for the ECC bytes. A missing or unrecognised argument shows the
usage message and also sets $? to 1.

See also
--------

* :doc:`nand<../nand>` for reading, writing and erasing these chips, which use
  the scheme this command selects
* :doc:`nboot<../nboot>` for booting an image held in raw NAND, which is read
  with the scheme in force
* :doc:`mtd<../mtd>` for the generic command, which reaches the same chip but
  has no way to change the scheme
