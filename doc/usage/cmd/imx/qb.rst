.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: qb (command)

qb command
==========

Synopsis
--------

::

    qb check
    qb save [<interface> [<dev>]]
    qb erase [<interface> [<dev>]]

Description
-----------

The qb command manages the DDR Quick Boot data of an i.MX94, i.MX95 or
i.MX952 part, the i.MX families which carry the Synopsys DDR PHY. Training
the LPDDR PHY at every boot costs time, so the boot loader can train the
memory once, keep the result and feed it back to the PHY on later boots.
This command writes that result to the boot device, and erases it again when
the memory should be trained afresh.

The sequence is in three parts and only the middle one is this command's.
SPL trains the memory and leaves the result in DRAM at
CONFIG_QB_SAVED_STATE_BASE, with a CRC over it. ``qb save`` copies 64KB from
there into the boot device, at the offset the dummy DDR training data image
of the boot container reserves for it. On the next boot SPL finds valid data
at that offset and uses it in place of a training run.

Saving invalidates the copy in DRAM, so a second ``qb save`` in the same
session fails: there is one save per training run, which is what stops a
stale result being written twice.

interface
    the block interface to write to, *mmc* or *spi*. Where it is left out the
    command uses the device the board booted from, which is *mmc 0* for an SD
    or eMMC boot from the first controller, *mmc 1* for the second, and *spi*
    for a QSPI boot. A board which booted over USB has no such device and the
    command fails.

dev
    the device number within that interface, in decimal. It is ignored for
    *spi*, which always takes the first SPI flash device driver model finds.

The boot device is only found automatically where ``get_boot_device()`` can
say what it was, so the explicit form is needed when U-Boot is started by a
host tool rather than by the ROM — NXP's documentation asks for it in uuu
scripts for exactly that reason.

qb check
~~~~~~~~

This reports whether DRAM holds valid Quick Boot data, as the return value
rather than as a message: 0 (true) when the CRC over the saved state matches,
and 1 (false) when it does not, which is the case before training has run and
after a ``qb save`` has consumed the data. A script can test it with
``if qb check; then qb save; fi``.

qb save
~~~~~~~

This writes the saved state to the boot device. On an eMMC it writes to the
boot hardware partition the container was read from, switching to it and back
again; on SPI flash it erases the 64KB region first. The next boot then uses
the data and skips training.

qb erase
~~~~~~~~

This erases the same region, so that the next boot trains the memory again.
It does not need valid data in DRAM, so it works whether or not a save has
already happened.

Example
-------

The output is derived from the code rather than captured, since none of these
boards is in reach of the test lab.

This saves the training result on the device the board booted from::

    => qb check
    => qb save

This writes it to the first eMMC instead, which is what a uuu script does
when U-Boot has been loaded over USB and the boot device cannot be worked
out::

    => qb save mmc 0

This throws the saved data away, so that the next boot trains the memory::

    => qb erase mmc 0

A save with nothing valid in DRAM, which is what a second save in one session
gives, prints nothing and fails::

    => qb save
    => echo $?
    1

Configuration
-------------

The command is available if CONFIG_CMD_IMX_QB=y, which is the default where
CONFIG_IMX_QB is set, itself available on i.MX94, i.MX95 and i.MX952.
CONFIG_QB_SAVED_STATE_BASE says where in DRAM SPL leaves the training result,
and defaults to 0x8fe00000.

Without CONFIG_SPI the *spi* interface reports that SPI is not enabled rather
than writing anything.

Return value
------------

The return value $? is 0 (true) when the sub-command does its work, and when
``qb check`` finds valid data. It is 1 (false) when the device cannot be
found, when the container holds no reserved region for the data, when the
write or erase fails, and for ``qb check`` when the data is absent or its CRC
is wrong.

A sub-command name which is not *check*, *save* or *erase* gives the usage
message, as does a save or erase with more than two arguments after it. Note
a bare ``qb`` reports a command which is not found with an empty name, since
the dispatch looks the sub-command up before noticing that none was given.

See also
--------

* :doc:`bmode<bmode>` for choosing where the boot ROM of an i.MX part looks
  for its image, which decides which device this command writes to
* :doc:`mmc<../mmc>` for reaching the same device by hand, including its boot
  hardware partitions
* :doc:`sf<../sf>` for reaching the SPI flash by hand
