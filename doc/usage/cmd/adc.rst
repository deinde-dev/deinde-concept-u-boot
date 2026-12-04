.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: adc (command)

adc command
===========

Synopsis
--------

::

    adc list
    adc info <name>
    adc single <name> <channel> [<varname>]
    adc scan <name> [<channel mask>]

Description
-----------

The adc command reads analogue values from an Analog to Digital Converter.
Each converter has a number of channels, each of which produces a raw value
whose width is given by the device's data mask. Where the device knows its
reference voltage the raw value is also shown in microvolts.

adc list
~~~~~~~~

This shows the name of each ADC device along with the result of probing it, so
a device whose driver fails to start appears in the list with its error.

adc info
~~~~~~~~

This shows the capabilities of one device: the mask of the channels it offers,
the mask of the bits a conversion produces, and the voltage at the top and the
bottom of that range. A value which the driver cannot provide is left out of
the listing rather than shown as zero.

adc single
~~~~~~~~~~

This converts a single channel and shows the raw value, followed by the
voltage where the device can work it out. With *varname* the value is also
written to that environment variable: the voltage in microvolts, or the raw
value where no voltage is available.

adc scan
~~~~~~~~

This converts several channels in one go, showing a line for each. With no
channel mask, or a mask of zero, every channel the device offers is
converted.

name
    name of the ADC device, as shown by *adc list*

channel
    channel number to convert

varname
    environment variable to hold the result of *adc single*

channel mask
    bit mask of the channels *adc scan* is to convert, so 0x5 means channels
    0 and 2

Example
-------

This uses the ADC emulator of the sandbox devicetree, which offers four
channels and takes its reference voltage from a regulator set to 3V::

    => adc list
    - adc@0 status: 0
    => adc info adc@0
    ADC Device 'adc@0' :
    channel mask: f
    data mask: ffff
    vdd: 3000000uV
    vss: 0uV
    => adc single adc@0 3
    12288, 562508 uV
    => adc single adc@0 3 chan3
    12288, 562508 uV
    => print chan3
    chan3=562508
    => adc scan adc@0
    [00]: 0, 0 uV
    [01]: 4096, 187502 uV
    [02]: 8192, 375005 uV
    [03]: 12288, 562508 uV
    => adc scan adc@0 0x5
    [00]: 0, 0 uV
    [02]: 8192, 375005 uV

Configuration
-------------

The command is only available if CONFIG_CMD_ADC=y.

Return value
------------

The return value $? is 0 (true) if the sub-command did its work, and 1 (false)
if a device could not be probed or found, if a conversion failed, or if the
command line was not understood.

See also
--------

* :doc:`regulator<regulator>` for the supply which gives an ADC its reference
  voltage
* :doc:`temperature<temperature>` for reading a sensor which reports degrees
  rather than a raw value
* :doc:`button<button>` for buttons which a board may wire to an ADC channel
  instead of a GPIO
