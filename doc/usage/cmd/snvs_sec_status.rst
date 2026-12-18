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

The output is derived from the code rather than captured from a board.

This shows a part which has just been given the default configuration built
into U-Boot, so the lock registers read 1f0703ff and 1f0003ff, the low-power
security-violation control 00000036 and the tamper detectors 00000076. The
pin, fuse and sensor values depend on the board and on what has happened to
the part, so those shown here are only of the right shape::

    => snvs_sec_status
    Pins:
    	- Pin 136: 00000060
    	- Pin 137: 00000060
    	- Pin 138: 00000060
    	- Pin 139: 00000060
    	- Pin 140: 00000060
    	- Pin 141: 00000060
    	- Pin 142: 00000060
    	- Pin 143: 00000060
    	- Pin 144: 00000060
    	- Pin 145: 00000060
    Fuses:
    	- Fuse 14: 00000000
    	- Fuse 30: 00000000
    	- Fuse 31: 00000000
    	- Fuse 260: 00000000
    	- Fuse 261: 00000000
    	- Fuse 262: 00000000
    	- Fuse 263: 00000000
    	- Fuse 768: 00000000
    SNVS:
    	- SNVS 00(1): 1f0703ff
    	- SNVS 34(1): 1f0003ff
    	- SNVS 0c(1): 00000000
    	- SNVS 10(1): 3000007f
    	- SNVS 18(1): 00000000
    	- SNVS 40(1): 00000036
    	- SNVS 48(2): 00000076 00000000
    	- SNVS 4c(1): 00000000
    	- SNVS a4(1): 00000000
    	- SNVS 44(3): 00000000 00000076 00000000
    	- SNVS e0(1): 00000000
    	- SNVS e4(1): 00000000
    	- SNVS e8(2): 00000000 00000000
    	- SNVS 3c(1): 00000000
    	- SNVS 5c(2): 00000000 00000000
    	- SNVS 64(1): 00000000
    	- SNVS f8(2): 00000000 00000000
    DGO:
    	- DGO 00: 00000000
    	- DGO 10: 00000000
    	- DGO 20: 00000000
    	- DGO 30: 00000000
    	- DGO 40: 80000000
    	- DGO 50: 00000000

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
* :doc:`fuse<fuse>` for reading and writing the fuses by bank and word, which
  is how the eight shown here are changed
* :doc:`snvs_clear_status<snvs_clear_status>` for clearing the status
  registers this command reads
