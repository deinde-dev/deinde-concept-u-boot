.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: prepaux (command)

prepaux command
===============

Synopsis
--------

::

    prepaux <core>

Description
-----------

The prepaux command prepares one of the auxiliary Cortex-M cores of an i.MX9
part, so that :doc:`bootaux<bootaux>` can start it. Preparing a core means
powering its domain up and releasing the memory it boots from, which the
firmware below U-Boot does; U-Boot only asks for it, with an SMC call.

core
    which auxiliary core to prepare, in decimal. The numbering is the one the
    system manager uses:

    === ===========================
    0   CM33
    1   CM70
    7   CM71
    8   CM33 in synchronous mode
    === ===========================

The argument is required. A bare ``prepaux`` shows the usage message rather
than preparing core 0, which is unlike bootaux and stopaux, where the core
number may be left out.

Only the parts whose system manager is reached through SCMI — i.MX95, i.MX94
and i.MX952 — have anything to prepare. On i.MX91 and i.MX93 the command
succeeds without doing anything and prints nothing, since the single CM33
there needs no preparation.

The image is copied into the core's TCM after the core has been prepared,
since that memory sits in the core's own power domain and is only reachable
once the domain is on. The sequence is therefore prepaux, then the copy, then
:doc:`bootaux<bootaux>`.

Example
-------

The output is derived from the code rather than captured. The lab does hold an
i.MX93, but preparing a core there would outlive a reset, so the test which
runs there goes no further than the usage message.

This prepares the CM70 of an i.MX95 and starts it from its TCM, which is the
whole sequence the command belongs to::

    => prepaux 1
    ## Preparing auxiliary core: 1
    => fatload mmc 1:1 0x90000000 rpmsg.bin
    65536 bytes read in 9 ms (6.9 MiB/s)
    => cp.b 0x90000000 0x203c0000 ${filesize}
    => bootaux 0 1
    ## Starting auxiliary core addr = 0x00000000...

Leaving the core number out shows the usage message::

    => prepaux
    prepaux - prepare auxiliary core

    Usage:
    prepaux <core>
       - prepare auxiliary core <core>
         <core>:
             0 - CM33
             1 - CM70
             7 - CM71
             8 - CM33 Sync

Configuration
-------------

The command is built on every i.MX9 board: arch/arm/mach-imx/imx9/Makefile
adds imx_bootaux.o to U-Boot proper without a CONFIG of its own. What it does
depends on CONFIG_SCMI_FIRMWARE, as described above.

Return value
------------

The return value $? is 0 (true) when the firmware has accepted the request,
and on a part without SCMI firmware, where the command does nothing. It is 1
(false) when the firmware refuses, and when no core number is given, which
shows the usage message as well.

Note the core number is not checked: a number which names no core is passed
to the firmware, which is what refuses it.

See also
--------

* :doc:`bootaux<bootaux>` for starting the core once it has been prepared
* :doc:`stopaux<stopaux>` for stopping it again
* :doc:`bootaux_cntr<bootaux_cntr>` for starting it from a signed container on
  a board built for AHAB
