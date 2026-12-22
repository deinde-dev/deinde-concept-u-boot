.. SPDX-License-Identifier: GPL-2.0+

cbcmos
======

Synopsis
--------

::

    cbcmos check [<dev>]
    cbcmos update [<dev>]


Description
-----------

This checks or updates the CMOS-RAM checksum value against the CMOS-RAM
contents. It is used with coreboot, which provides information about where to
find the checksum and what part of the CMOS RAM it covers.

If `<dev>` is provided then the named real-time clock (RTC) device is used.
Otherwise the default RTC is used.

Coreboot does not always provide a CMOS checksum range, in which case neither
sub-command can do anything and both report that the range is missing. Use
:doc:`cbsysinfo<cbsysinfo>` to see whether the range is present.

Example
-------

This shows checking and updating a checksum across bytes 38 and 39 of the
CMOS RAM::

    => rtc read 38 2
    00000038: 71 00                                            q.
    => cbcmos check
    => rtc write 38 66
    => rtc read 38 2
    00000038: 66 00                                            f.
    => cbcmos check
    Checksum 7100 error: calculated 6600
    => cbcmos update
    Checksum 6600 written
    => cbcmos check
    =>

Return value
------------

The return value $? is 0 (true) if the checksum matches, or is written, and 1
(false) if it does not match, if the RTC device cannot be found or read, if
coreboot provides no CMOS checksum range, or if U-Boot was not booted from
coreboot, in which case the command reports that no sysinfo table is found.

See also
--------

* :doc:`cbsysinfo<cbsysinfo>` which shows the CMOS-RAM range and the checksum
  location this command uses
* :ref:`cedit_cb_load` for an example which includes the configuration editor
* :doc:`rtc<../rtc>` for reading and writing CMOS RAM directly
