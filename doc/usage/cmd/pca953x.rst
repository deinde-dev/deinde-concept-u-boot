.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: pca953x (command)

pca953x command
===============

Synopsis
--------

::

    pca953x device [dev]
    pca953x info
    pca953x input <pin>
    pca953x output <pin> 0|1
    pca953x invert <pin> 0|1

Description
-----------

The pca953x command reaches an NXP PCA953x-family I2C GPIO expander
(pca9537, pca9557, pca9539 and the like) through the legacy, non
driver-model driver. It mirrors part of the :doc:`gpio<gpio>` command, and
the Kconfig help says as much: a board which can use the GPIO uclass should
use that command instead.

All the sub-commands act on a current chip, named by its I2C address,
which *device* selects. The address starts as CFG_SYS_I2C_PCA953X_ADDR,
which the board header sets, so a board with one expander never has to
select it. The bus is whichever one the i2c command last selected.

The number of pins is not read from the chip. It comes from
CFG_SYS_I2C_PCA953X_WIDTH, a list of address and pin-count pairs in the
board header, and an address which is not in that list is taken to have
eight pins.

Each sub-command takes a fixed number of arguments, with no default for any
of them; the only one which may be left out is the address of *device*.

pca953x device
~~~~~~~~~~~~~~

With an address this makes that chip current; without one it reports which
chip is current. Nothing checks that a chip answers at the address.

dev
    I2C address of the expander, in hex

pca953x info
~~~~~~~~~~~~

This prints the address and pin count of the current chip, then a column
per pin showing the direction, the polarity inversion, the level being
read and the level being driven. The pins are shown most significant
first, each column headed with the low hex digit of the pin number.

pca953x input
~~~~~~~~~~~~~

This makes one pin an input and prints the level it reads.

pca953x output
~~~~~~~~~~~~~~

This makes one pin an output and drives it low or high. Nothing is printed
on success.

pca953x invert
~~~~~~~~~~~~~~

This sets or clears the polarity inversion of one pin, which makes a read
of that pin report the opposite of the level at the chip's pin. It does
not affect what an output drives.

pin
    pin number, in hex

Example
-------

This is a CL-SOM-iMX7, which has a 16-pin expander at address 0x20, with
the registers still as the chip leaves them after reset. The input row
shows the levels at the pins themselves, so it depends on what is wired to
them::

    => pca953x device
    Current device address: 0x20
    => pca953x info
    pca953x@ 0x20 (16 pins):

    gpio pins: fedcba9876543210
    ---------------------------
    conf:      iiiiiiiiiiiiiiii
    invert:    0000000000000000
    input:     1111111111111111
    output:    1111111111111111

Driving a pin low shows in the output row, and reading a pin back makes it
an input again::

    => pca953x output 3 0
    => pca953x input 3
    chip 0x20, pin 0x3 = 0

Configuration
-------------

The command is only available if CONFIG_CMD_PCA953X=y, which needs
CONFIG_PCA953X=y, the legacy driver. That driver is itself only offered
where CONFIG_DM_PCA953X is off, so a board has one expander command or the
other, never both.

Return value
------------

The return value $? is 0 (true) if the sub-command did its work and 1
(false) if the chip did not answer, in which case the address it was asked
for is reported on the error output.

A sub-command which is not recognised, or one given the wrong number of
arguments, shows the usage message.

See also
--------

* :doc:`gpio<gpio>` for the same job through the GPIO uclass, which is
  where a board with a driver-model expander goes
* :doc:`i2c<i2c>` for reaching the expander's registers directly, and for
  selecting the bus this command uses
