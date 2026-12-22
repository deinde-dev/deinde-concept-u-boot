.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: snvs_sec_status (command)

snvs_sec_status command
=======================

Synopsis
--------

::

    snvs_sec_status

Description
-----------

The snvs_sec_status command displays everything the tamper and
security-violation handling of an i.MX8QXP part is made of: the ten pads
which carry the tamper signals, the fuses which decide how the part treats a
violation, the SNVS registers themselves and the DGO registers behind the
pins. It takes no arguments and changes nothing, so it is the way to see what
the configuration commands have done, and the way to read the status
registers before clearing them. Anything after the command name shows the
usage message, an option such as ``snvs_sec_status -x`` included, since the
command accepts no argument at all.

Four sections are printed, each as a list of raw values. Nothing is decoded:
the numbers are what the system controller returned.

Pins
    the pads SC_P_CSI_D00 to SC_P_CSI_VSYNC, numbered 136 to 145, which carry
    Tamp_Out0 to Tamp_Out4 and Tamp_In0 to Tamp_In4. The value is the pad's
    configuration word, whose fields are described on the
    :doc:`tamper_pin_cfg<tamper_pin_cfg>` page.

Fuses
    eight fuses which bear on the part's security: 14, 30, 31, 260 to 263
    and 768.

SNVS
    the SNVS registers, by their offset in the block, with the number of
    consecutive registers read in brackets. This covers the two lock
    registers (00 and 34), the security-violation configuration (0c, 10, 18
    and 40), the tamper detectors and their status (44, 48, 4c and a4), the
    active tampers (e0, e4 and e8), the master key control (3c), the secure
    monotonic counter (5c), the power glitch detector (64) and a pair at f8,
    beyond the end of the register structure U-Boot declares for the block.

DGO
    the six DGO registers, by their offset: the tamper offset, pull, analogue
    test, sensor trim, miscellaneous and core voltage monitor controls.

A read the system controller refuses is reported in place of its value, as
``Failed to read Pin <n>``, ``Failed to read Fuse <n>``,
``Failed to read SNVS <n>`` or ``Failed to read DGO <n>``, and the command
carries on with the next one, so the listing shows everything the part is
willing to report. The last two name the register in decimal, where the
value lines name it in hex. Where CONFIG_CMD_ERR_MSG is disabled those four
messages are left out, so a refused read shows as nothing at all: the item's
line is simply missing from the listing and the command reports
``snvs_sec_status: failed, err <n>`` at the end instead, naming the error
from the last read it was refused.

Example
-------

This is a Colibri iMX8X, captured from the colibrimx8 board in the lab, where
test/py/tests/test_imx8.py runs the command. Nothing has configured the SNVS
on this part, so the lock registers and the tamper detectors read as their
reset values; the pin, fuse and sensor values are this module's own and
depend on what has happened to the part::

    => snvs_sec_status
    Pins:
    	- Pin 136: 00000061
    	- Pin 137: 00000061
    	- Pin 138: 00000061
    	- Pin 139: 00000061
    	- Pin 140: 00000040
    	- Pin 141: 00000040
    	- Pin 142: 00000061
    	- Pin 143: 00000061
    	- Pin 144: 00000040
    	- Pin 145: 00000040
    Fuses:
    	- Fuse 14: 0000421f
    	- Fuse 30: f050f3a2
    	- Fuse 31: 0163c021
    	- Fuse 260: 00000000
    	- Fuse 261: 00000000
    	- Fuse 262: 00000000
    	- Fuse 263: 00000000
    	- Fuse 768: 00000000
    SNVS:
    	- SNVS 00(1): 00000000
    	- SNVS 34(1): 00000000
    	- SNVS 0c(1): 00000000
    	- SNVS 10(1): 00000000
    	- SNVS 18(1): 00000000
    	- SNVS 40(1): 00000008
    	- SNVS 48(2): 00000000 00000000
    	- SNVS 4c(1): 80000000
    	- SNVS a4(1): 00000000
    	- SNVS 44(3): 00000000 00000000 00000000
    	- SNVS e0(1): 00000000
    	- SNVS e4(1): 00000000
    	- SNVS e8(2): 00000000 00000000
    	- SNVS 3c(1): 00000000
    	- SNVS 5c(2): 00000000 00000000
    	- SNVS 64(1): 41736166
    	- SNVS f8(2): 003e0103 06000400
    DGO:
    	- DGO 00: 00000000
    	- DGO 10: 00000000
    	- DGO 20: 00000000
    	- DGO 30: 00000000
    	- DGO 40: 00000000
    	- DGO 50: 00000000

The system controller answered every read on this module, so no 'Failed to
read' line appears and $? is 0. The pair at f8, which is past the end of the
register structure U-Boot declares for the block, reads as 003e0103 06000400
here: the command passes on whatever the system controller returns for an
offset, which is why nothing in the listing is decoded.

Configuration
-------------

The command is available if CONFIG_IMX_SNVS_SEC_SC=y, which i.MX8QXP boards
alone can set.

Return value
------------

The return value $? is 0 (true) if the system controller answered every read
and 1 (false) if it refused any of them. The listing is printed either way,
as far as it could be read, so a script can show it and still see that it is
incomplete.

See also
--------

* :doc:`snvs_cfg<snvs_cfg>` for setting the SNVS registers shown here
* :doc:`snvs_dgo_cfg<snvs_dgo_cfg>` for setting the DGO registers
* :doc:`tamper_pin_cfg<tamper_pin_cfg>` for setting the pins
* :doc:`fuse<../fuse>` for reading and writing the fuses by bank and word,
  which is how the eight shown here are changed
* :doc:`snvs_clear_status<snvs_clear_status>` for clearing the status
  registers this command reads
