.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ahab_status (command)

ahab_status command
===================

Synopsis
--------

::

    ahab_status

Description
-----------

The ahab_status command reports the state of the Advanced High Assurance Boot
(AHAB) engine of an i.MX8, i.MX8ULP or i.MX9 SoC: the chip lifecycle, and the
security events the engine recorded while it booted. It is the command to run
after signing an image and before closing the device, since the engine records
an event for everything it refuses and those events are the only account of why
a signed image did not pass.

Two generations of security processor implement AHAB and the command has an
implementation for each:

* on i.MX8 and i.MX8X (i.MX8QM, i.MX8QXP) it asks the SECO firmware through
  the system controller, with sc_seco_chip_info() for the lifecycle and
  sc_seco_get_event() for each event in turn
* on i.MX8ULP and i.MX9 it reads the lifecycle out of the fuse shadow block
  and asks the EdgeLock Secure Enclave (ELE) for its events with
  ele_get_events(), which returns at most eight

The lifecycle is the state the SoC has been fused into, and it decides which
keys the engine trusts and which operations it allows. The two generations
number it differently, and i.MX94, i.MX95 and i.MX952 differ again from the
rest of i.MX9, so the same number means different things on different parts:

=====  ====================  ======================  =======================
Value  i.MX8 (SECO)          i.MX8ULP, i.MX93 (ELE)  i.MX94/95/952 (ELE)
=====  ====================  ======================  =======================
0x001  Pristine              BLANK                   BLANK
0x002  Fab                   FAB                     FAB Default
0x004  \-                    NXP Provisioned         FAB
0x008  Open                  OEM Open                NXP Provisioned
0x010  \-                    \-                      OEM Open
0x020  NXP closed            OEM closed              OEM secure world closed
0x040  \-                    Field Return OEM        OEM closed
0x080  OEM closed            Field Return NXP        OEM Locked
0x100  Partial field return  OEM Locked              Field Return OEM
0x200  Full field return     BRICKED                 Field Return NXP
0x400  No return             \-                      BRICKED
=====  ====================  ======================  =======================

Anything else reports as Unknown. The SECO form prints the value as four hex
digits and the ELE form as eight, since the ELE form masks ten bits out of a
32-bit register.

Each ELE event is a 32-bit word which the command splits into four fields and
names: the mailbox it came from (IPC), the request which failed (CMD), the
reason the engine gives (IND) and the overall status (STA). The SECO form
prints the whole word and then names the request and the reason, and only for
the two requests it knows about — container authentication and image
verification; it says nothing further about any other event.

The command takes no options and no arguments. Reading the events does not
clear them, so it can be run as often as needed.

Example
-------

An i.MX93 which is still open and has nothing to report. The output is derived
from the code rather than captured, since no board here carries the engine::

    => ahab_status
    Lifecycle: 0x00000008, OEM Open


    	No Events Found!

The same board after it has refused a container whose signature does not match
the fused SRK hash. The event word is reported first and then decoded, the
request being the OEM container authentication the boot ROM made::

    => ahab_status
    Lifecycle: 0x00000020, OEM closed


    	0x0287f029
    	IPC = MU APD (0x2)
    	CMD = ELE_OEM_CNTN_AUTH_REQ (0x87)
    	IND = ELE_BAD_SIGNATURE_FAILURE_IND (0xF0)
    	STA = ELE_FAILURE_IND (0x29)

An i.MX8QXP reports the same refusal through SECO, with the shorter lifecycle
and a record per event::

    => ahab_status
    Lifecycle: 0x0080, OEM closed

    SECO Event[0] = 0x0287F029
    	CMD = AHAB_AUTH_CONTAINER_REQ (0x87)
    	IND = AHAB_BAD_SIGNATURE_IND (0xF0)

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y, which is offered on
i.MX8, i.MX8ULP and i.MX9. Which implementation is built follows from the SoC:
arch/arm/mach-imx/imx8/ahab.c for i.MX8, arch/arm/mach-imx/ele_ahab.c for
i.MX8ULP and i.MX9.

Return value
------------

The return value $? is set to 0 (true) whatever the lifecycle is and however
many events are reported: the command reports the state rather than judging
it. It is set to 1 (false) where the engine cannot be asked at all — the ELE
form reports that as an error from ele_get_events() and the SECO form as a
failure to read the lifecycle, after which neither prints any event.

See also
--------

* :doc:`auth_cntr<auth_cntr>` for authenticating a container, which records
  its events here
* :doc:`ahab_close<ahab_close>` for moving the lifecycle this command reports
  on to OEM closed
* :doc:`ahab_commit<ahab_commit>` for committing to the fuses the key
  revocations an authenticated container asked for
* :doc:`ahab_dump<ahab_dump>` for the raw log behind the events this command
  names, on i.MX8ULP and i.MX9
* :doc:`ahab_sec_fuse_prog<ahab_sec_fuse_prog>` for programming the fuses only
  the enclave can write, on i.MX8ULP and i.MX9
* :doc:`ahab_return_lifecycle<ahab_return_lifecycle>` for moving the lifecycle
  this command reports on to OEM field return, on i.MX8ULP and i.MX9
* :doc:`ahab_derive<ahab_derive>` for deriving a key from the hardware unique
  key of the same enclave, on i.MX8ULP and i.MX9
* :doc:`fuse<../fuse>` for programming the SRK hash fuses whose state decides
  whether the engine trusts an image, and for reading them back
* :doc:`hab_status<hab_status>` for the equivalent on the i.MX5, i.MX6, i.MX7
  and i.MX8M SoCs, whose boot ROM implements HABv4 rather than AHAB
* :doc:`esbc_validate<../nxp/esbc_validate>` for validating an image on an NXP
  QorIQ or Layerscape board, which has no enclave to report a state like this

doc/imx/ahab/ holds the guides for signing an image and closing a device.
