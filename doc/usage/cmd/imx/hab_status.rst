.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hab_status (command)

hab_status command
==================

Synopsis
--------

::

    hab_status
    hab_status m4

Description
-----------

The hab_status command reports the state of the High Assurance Boot (HABv4)
engine in the boot ROM of an i.MX5, i.MX6, i.MX7, i.MX7ULP or i.MX8M SoC. It
is the command to run after signing an image and before closing the device:
the boot ROM records a HAB event for everything it refuses, and those events
are the only account of why a signed image did not pass.

The command shows three things:

* whether secure boot is enabled, which it reads from the SEC_CONFIG fuse. A
  device whose field-return fuse is blown reads as disabled again
* the HAB configuration and state words, as the boot ROM's report_status()
  call gives them
* each HAB event the ROM recorded while it booted, as a hex dump of the event
  record followed by the status, reason, context and engine the record names

An event which reads HAB_WARNING on HAB_ENG_FAIL in context HAB_CTX_ENTRY for
the CAAM comes from the RNG self test of the boot ROM on a few i.MX6
revisions, which runs the test incorrectly and leaves the event behind on
every boot. The command says so, so that the reader does not go looking for a
fault which is not there.

m4
    show the events of the Cortex-M4 HAB rather than those of the Cortex-A7.
    This form exists on i.MX7ULP only, where the M4 binary is authenticated by
    an independent HAB in the M4 ROM against a different key set. The M4 HAB
    API cannot be called from the A7, so the command parses the M4 HAB
    persistent memory region itself; M4 software must leave that region alone.
    Anything other than *m4* shows the A7 status.

Example
-------

This shows a device which is still open and has no events, from
doc/imx/habv4/guides/mx6_mx7_secure_boot.txt::

    => hab_status

    Secure boot disabled

    HAB Configuration: 0xf0, HAB State: 0x66
    No HAB Events Found!

The same for the M4 HAB of an i.MX7ULP::

    => hab_status m4

    Secure boot disabled

    HAB Configuration: 0xf0, HAB State: 0x66
    No HAB Events Found!

Where the ROM has recorded an event, the record is dumped eight bytes to the
line and then decoded. This is the RNG self-test event described above, whose
eight bytes are the HABv4 event tag and length, then the status, reason,
context and engine::

    => hab_status

    Secure boot enabled

    HAB Configuration: 0xcc, HAB State: 0x99

    --------- HAB Event 1 -----------------
    event data:
    	0xdb 0x00 0x08 0x43 0x69 0x30 0xe1 0x1d

    STS = HAB_WARNING (0x69)
    RSN = HAB_ENG_FAIL (0x30)
    CTX = HAB_CTX_ENTRY (0xE1)
    ENG = HAB_ENG_CAAM (0x1D)

    known to come from the RNG self test of the boot ROM, harmless

Configuration
-------------

The command is only available if CONFIG_IMX_HAB=y. The *m4* form is only built
if CONFIG_MX7ULP=y as well.

Return value
------------

The return value $? is set to 0 (true) whatever the status is and however many
events are reported: the command reports the state rather than judging it. On
i.MX7ULP it is set to 1 (false) where the M4 HAB persistent memory does not
hold a valid event record, and the usage message is shown if more than one
argument is given.

See also
--------

* :doc:`hab_auth_img<hab_auth_img>` for authenticating an image, which records
  its events here
* :doc:`hab_auth_img_or_fail<hab_auth_img_or_fail>` for doing the same and
  handing a closed device back to the boot ROM if the image is refused
* :doc:`hab_failsafe<hab_failsafe>` for entering the boot ROM's failsafe mode
  deliberately
* :doc:`hab_version<hab_version>` for the version of the engine whose state
  this command reports
* :doc:`fuse<../fuse>` for reading the SEC_CONFIG fuse this command reports,
  and for blowing it to close the device

doc/imx/habv4/ holds the guides for signing an image and closing a device.
