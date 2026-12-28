.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: autodetect_devtype (command)

autodetect_devtype command
==========================

Synopsis
--------

::

    autodetect_devtype

Description
-----------

The autodetect_devtype command works out which of the GE B1x5v2 boards it is
running on and describes it in the environment. The boards differ in their
display and in their touchscreen controller, so the command identifies the
touchscreen and reads the board type from that:

* a controller answering at I2C address 0x41 is an Ilitek one, which means a
  B105v2 or a B105Pv2
* a controller answering at 0x2a is an EETI one, which is asked for its
  model: an EXC80H60, reported as *Orion_1320*, means a B125v2 or a B125Pv2,
  and an EXC80H84, reported as *Orion_1343*, means a B155v2

The P models have no port expander at address 0x21, so the command tells the
two variants of a board apart by probing for one.

Having identified the board it sets three environment variables: *devicetype*
to the board's name, *resolution* to the panel's size in pixels, and
*fdtfile* to the devicetree for that board. They are not saved, so the
command runs again on the next boot.

The board code runs the same autodetection at boot, from b1x5v2_process_vpd(),
but only when the product id in the board's VPD is not one it knows. This
command repeats it by hand, which is useful on a board whose VPD names the
wrong product or whose touchscreen was not ready in time.

Example
-------

The output is derived from the code rather than captured, since these boards
cannot be run in a test lab. This is a B155v2, whose EETI touchscreen
reports an EXC80H84::

    => autodetect_devtype
    Identified B155v2
    => printenv devicetype resolution fdtfile
    devicetype=B155v2
    resolution=1366x768
    fdtfile=imx6dl-b155v2.dtb

With no touchscreen on either address the board cannot be identified, and
the command reports the error the I2C controller gave::

    => autodetect_devtype
    Could not find touchscreen: -121

Configuration
-------------

The command is built for the GE B1x5v2 boards, whose board code builds it
unconditionally in the main U-Boot build. There is no option for it.

Return value
------------

The return value $? is 0 (true) when the board is identified. It is 1
(false) when it is not, which the command says as whichever step failed:
*Could not get I2C bus: <err>*, *Could not find touchscreen: <err>*,
*Could not read EETI touchscreen model: <err>* or *Unknown EETI touchscreen
model: <model>*.

See also
--------

* :doc:`printenv<../printenv>` for showing the variables the command sets
* :doc:`i2c<../i2c>` for probing the touchscreen controllers by hand
* :doc:`fdt<../fdt>` for examining the devicetree *fdtfile* names
