.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: snvs_clear_status (command)

snvs_clear_status command
=========================

Synopsis
--------

::

    snvs_clear_status <LPSR> <LPTDSR>

Description
-----------

The snvs_clear_status command clears the tamper and security-violation
status of the SNVS block of an i.MX8QXP part. Those registers are
write-one-to-clear, so the value given is not stored: each bit set in it
clears the matching status bit, and a bit left clear is left alone.

Both values are required and both are read as hexadecimal, whether or not
they carry a ``0x`` prefix:

LPSR
    the low-power status register, which records the security violations the
    block has latched.

LPTDSR
    the low-power tamper detectors status register, which records which
    detector fired.

The usual way to use this is to read the two values with
:doc:`snvs_sec_status<snvs_sec_status>` and pass them straight back, which
clears exactly what is set. A tamper which is still present latches again
immediately, so a status that will not clear is a tamper that has not been
dealt with rather than a failed write.

The high-power status registers are not touched: the command writes the two
low-power ones alone.

Example
-------

The output is derived from the code rather than captured, since no i.MX8
board is in reach of the test lab.

This reads the two registers and writes them back, clearing whatever was
latched. The two values come from the ``SNVS 4c`` and ``SNVS a4`` lines of
snvs_sec_status, which are LPSR and LPTDSR::

    => snvs_sec_status
    [...]
    	- SNVS 4c(1): 00010200
    	- SNVS a4(1): 00000002
    [...]
    => snvs_clear_status 10200 2
    => snvs_sec_status
    [...]
    	- SNVS 4c(1): 00000000
    	- SNVS a4(1): 00000000
    [...]

Nothing is printed when both writes are accepted. A write the system
controller refuses reports::

    => snvs_clear_status 10200 2
    Failed to set secvio configuration

which is the usual answer once the lock registers have been written, since
the block then refuses further changes until the part is power-cycled.

Configuration
-------------

The command is available if CONFIG_IMX_SNVS_SEC_SC=y, which i.MX8QXP boards
alone can set.

Return value
------------

The return value $? is 0 (true) when both registers have been written. On a
failure it is the system controller's own error number rather than 1, since
the command passes that number straight back.

Giving any number of arguments but two shows the usage message.

See also
--------

* :doc:`snvs_sec_status<snvs_sec_status>` for reading the two values this
  command writes back
* :doc:`snvs_cfg<snvs_cfg>` for the detectors which set them
* :doc:`snvs_dgo_cfg<snvs_dgo_cfg>` for the analogue side of the tamper pins
* :doc:`tamper_pin_cfg<tamper_pin_cfg>` for putting a pad into tamper mode
