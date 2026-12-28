.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: stopaux (command)

stopaux command
===============

Synopsis
--------

::

    stopaux <address> [<core>]

Description
-----------

The stopaux command stops one of the auxiliary Cortex-M cores of an i.MX9
part, undoing what :doc:`bootaux<bootaux>` does. U-Boot asks the firmware
below it to stop the core, with an SMC call.

address
    ignored, but one must be given. The command takes the same arguments as
    bootaux, from which its argument handling is copied, and reads the core
    number from the second of them; a bare ``stopaux`` shows the usage message
    rather than stopping core 0. Any value will do, and ``0`` is the usual
    choice.

core
    which auxiliary core to stop, in decimal, with the same numbering as
    :doc:`prepaux<prepaux>`: 0 for CM33, 1 for CM70, 7 for CM71 and 8 for CM33
    in synchronous mode. The default is 0.

The command asks the firmware whether the core is running before stopping it,
and says so rather than issuing a request for a core which is already down.

Example
-------

The output is derived from the code rather than captured. The lab does hold an
i.MX93, but stopping its auxiliary core would outlive a reset, so the test
which runs there goes no further than the usage message.

This stops the CM33 of an i.MX93, which is core 0 and so needs no core
number::

    => stopaux 0
    ## Stopping auxiliary core

Stopping it again says that there is nothing to do, and succeeds::

    => stopaux 0
    ## Auxiliary core is already down

This stops the CM70 of an i.MX95, where the address is a placeholder::

    => stopaux 0 1
    ## Stopping auxiliary core

Giving no arguments at all shows the usage message::

    => stopaux
    stopaux - Stop auxiliary core

    Usage:
    stopaux <address> [<core>]
       - stop auxiliary core [<core>] (default 0)
         <address> is ignored, but one must be given
         <core>:
             0 - CM33
             1 - CM70
             7 - CM71
             8 - CM33 Sync

Configuration
-------------

The command is built on every i.MX9 board: arch/arm/mach-imx/imx9/Makefile
adds imx_bootaux.o to U-Boot proper without a CONFIG of its own.

Return value
------------

The return value $? is 0 (true) when the core has been stopped, and also when
it is already down, which the command reports and treats as success. The
firmware is not asked whether it managed to stop the core, so nothing but a
missing argument makes the command fail.

Giving no arguments shows the usage message, which gives 1 (false).

See also
--------

* :doc:`bootaux<bootaux>` for starting the core this command stops
* :doc:`prepaux<prepaux>` for powering the core up before it is started
* :doc:`bootaux_cntr<bootaux_cntr>` for the form bootaux takes on a board
  built for AHAB
