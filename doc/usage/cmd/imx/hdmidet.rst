.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hdmidet (command)

hdmidet command
===============

Synopsis
--------

::

    hdmidet

Description
-----------

The hdmidet command reports whether a monitor is connected to the HDMI output
of an i.MX6 part. It prints nothing: the answer is the return value, so that a
script can choose a display configuration from it.

The command reads the PHY_STAT0 register of the HDMI transmitter directly and
looks at five bits: hot-plug detect, and the four receiver-sense bits which
say that the TMDS lanes are terminated at the other end. A monitor is reported
as present when any of the five is set.

This is not the same question as 'can the display be driven' — it is the
electrical state of the connector, which is what the hardware can see without
talking to the monitor. Reading the monitor's EDID, which says what modes it
supports, is a separate step.

The command takes no arguments and does not check for any, so anything typed
after it is ignored.

Example
-------

The output is derived from the code rather than captured, since no i.MX6 board
is in reach of the test lab.

This is a boot script choosing between HDMI and an LVDS panel, which is what
the command is for::

    => if hdmidet; then setenv panel HDMI; else setenv panel LDB-WVGA; fi
    => printenv panel
    panel=HDMI

With nothing plugged in::

    => hdmidet
    => echo $?
    1

Configuration
-------------

The command is available if CONFIG_CMD_HDMIDETECT=y. The option has no
dependencies of its own, but the register addresses it needs come from
``asm/arch-mx6/imx-regs.h`` and ``asm/arch-mx6/mxc_hdmi.h``, so it builds on
i.MX6 alone. Sixteen defconfigs set it, all of them i.MX6 boards with an HDMI
connector.

Return value
------------

The return value $? is 0 (true) when the transmitter reports hot-plug detect
or any of the four receiver-sense bits, and 1 (false) when none of them is
set.

The command cannot fail in any other way: it reads one register and has no
error path, so there is no return value which means 'could not tell'.

See also
--------

* :doc:`read_edid<../read_edid>` for reading what the connected monitor says
  about itself, once this command has found one
* :doc:`video<../video>` for writing to the display
* :doc:`i2c<../i2c>` for reaching the monitor's EDID over the display's I2C bus
  directly
