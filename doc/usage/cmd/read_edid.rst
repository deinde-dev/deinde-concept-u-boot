.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: read_edid (command)

read_edid command
=================

Synopsis
--------

::

    read_edid

Description
-----------

The read_edid command reads the EDID (Extended Display Identification Data)
block from the display and prints it in a readable form. EDID describes the
monitor: who made it, how large it is and which video timings it accepts.

The command takes no arguments. It uses the first display device, which is
whatever the display uclass finds first, and reads up to 256 bytes from it, so
a block with one extension is read in full. Only the first 128 bytes are
decoded.

A block which does not start with the EDID header, or which has no version
number, is reported as 'Not a valid EDID' and nothing else is shown.

Example
-------

This is sandbox, where the display is emulated and always reports the same
monitor::

    => read_edid
    EDID version: 1.3
    Product ID code: 1234
    Manufacturer: SBX
    Serial number: 12345678
    Manufactured in week: 10 year: 2026
    Video input definition: digital signal, voltage level 0
    Monitor is RGB
    Maximum visible display size: 60 cm x 34 cm
    Power management features: active off, no suspend, no standby
    Estabilished timings:
            640x480         60 Hz (VGA)
            800x600         60 Hz (VESA)
            1024x768        60 Hz (VESA)
    Standard timings:
            1920x1080       60 Hz
            1280x1024       60 Hz
            1920x1080       60 Hz (detailed)
    Monitor name: Sandbox LCD
    Monitor range limits, horizontal sync: 30-85 kHz, vertical refresh: 50-75 Hz, max pixel clock: 150 MHz

The detailed timing is the one the monitor prefers; the established and
standard timings are the other modes it accepts.

Configuration
-------------

The command is only available if CONFIG_CMD_READ_EDID=y, which needs
CONFIG_DISPLAY=y and so a driver providing a display device.

Return value
------------

The return value $? is set to 0 (true) if the command succeeds. If there is no
display device, or the display cannot provide its EDID, the return value $? is
set to 1 (false). Any argument shows the usage message and gives 1.

Note that an EDID block which is read but makes no sense still gives 0, since
the command has done its job.

See also
--------

* :doc:`i2c<i2c>` for reading the EDID of a monitor over an I2C bus, where the
  display has no driver of its own
* :doc:`video<video>` for writing to the display once it is running
* :doc:`hdmidet<imx/hdmidet>` for finding out whether anything is plugged into
  the HDMI connector of an i.MX6 board, before asking it for its EDID
