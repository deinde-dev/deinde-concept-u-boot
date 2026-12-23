.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ahab_close (command)

ahab_close command
==================

Synopsis
--------

::

    ahab_close
    ahab_close -y        (i.MX8 only)

Description
-----------

The ahab_close command moves an i.MX8, i.MX8ULP or i.MX9 SoC into the OEM
closed lifecycle, after which the Advanced High Assurance Boot (AHAB) engine
refuses to boot anything which is not signed by the OEM SRK whose hash is in
the fuses. It is the last step of bringing up secure boot, and it cannot be
undone: a part which is closed with the wrong hash fused, or with an image
which the engine refuses, does not boot again.

The command asks before it does anything::

    Warning: Please ensure your sample is in NXP closed state, OEM SRK hash has been fused,
             and you are able to boot a signed image successfully without any SECO events reported.
             If not, your sample will be unrecoverable.

    Really perform this operation? <y/N>

Answering anything but y leaves the lifecycle alone and the command reports
that it has been aborted. Both implementations ask with that same text, which
describes i.MX8: on i.MX8ULP and i.MX9 the state to be in first is OEM Open
rather than NXP closed, and the events to be sure of are the ELE's rather than
SECO's.

-y
    take the question as answered. This form exists on i.MX8 only, where it is
    how a factory script closes a part without a terminal to answer at. The
    i.MX8ULP and i.MX9 form always asks, whatever arguments it is given.

The lifecycle the part has to be in first differs between the two generations,
since they count the states differently:

* on i.MX8 it must be NXP closed (0x20). The command then asks the system
  controller to forward the lifecycle to OEM closed (0x80)
* on i.MX8ULP and i.MX9 it must be OEM Open — 0x8, or 0x10 on i.MX94, i.MX95
  and i.MX952. The command then asks the EdgeLock Secure Enclave to forward
  the lifecycle, which reports back as OEM closed (0x20, or 0x40 on those three
  parts)

Where the part is in some other state the command says so and shows the
lifecycle it found, in the same form as
:doc:`ahab_status<ahab_status>`, rather than trying the move. The
lifecycle is fused, so forwarding it takes effect at once and survives a
reset; :doc:`ahab_status<ahab_status>` after a reboot is the way to confirm it.

The command takes no address and nothing else to point it at: what it closes
is the part it is running on.

Example
-------

Closing an i.MX93 which is in OEM Open, answering the question with y. The
output is derived from the code rather than captured, since no board here
carries the engine::

    => ahab_close
    Warning: Please ensure your sample is in NXP closed state, OEM SRK hash has been fused,
             and you are able to boot a signed image successfully without any SECO events reported.
             If not, your sample will be unrecoverable.

    Really perform this operation? <y/N>
    y
    Change to OEM closed successfully

The same command on a part which has not been provisioned yet. The lifecycle
is shown so that the reader can see which state it is actually in::

    => ahab_close
    Warning: Please ensure your sample is in NXP closed state, OEM SRK hash has been fused,
             and you are able to boot a signed image successfully without any SECO events reported.
             If not, your sample will be unrecoverable.

    Really perform this operation? <y/N>
    y
    Current lifecycle is NOT OEM open, can't move to OEM closed
    Lifecycle: 0x00000004, NXP Provisioned

Answering the question with anything else::

    => ahab_close
    Warning: Please ensure your sample is in NXP closed state, OEM SRK hash has been fused,
             and you are able to boot a signed image successfully without any SECO events reported.
             If not, your sample will be unrecoverable.

    Really perform this operation? <y/N>
    n
    Ahab close aborted

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y, which is offered on
i.MX8, i.MX8ULP and i.MX9. Which implementation is built follows from the SoC:
arch/arm/mach-imx/imx8/ahab.c for i.MX8, arch/arm/mach-imx/ele_ahab.c for
i.MX8ULP and i.MX9.

Return value
------------

The return value $? is set to 0 (true) if the lifecycle was forwarded.
Everything else — the question being refused, the lifecycle not being the one
the move starts from, and the engine refusing the move — returns a negative
error code rather than 1, which the command framework passes out as it is, so
$? does not read 1 on those paths as it does for most commands.

See also
--------

* :doc:`ahab_status<ahab_status>` for the lifecycle this command changes, and
  for confirming the change after a reset
* :doc:`auth_cntr<auth_cntr>` for checking that a signed container is accepted,
  which is the thing to be sure of before closing a part
* :doc:`ahab_commit<ahab_commit>` for the other fuse change the engine makes,
  committing a key revocation
* :doc:`ahab_return_lifecycle<ahab_return_lifecycle>` for the move in the other
  direction, out of OEM closed, on i.MX8ULP and i.MX9
* :doc:`fuse<../fuse>` for programming the OEM SRK hash this command commits
  the part to
* :doc:`hab_status<hab_status>` for the equivalent state on the i.MX5, i.MX6,
  i.MX7 and i.MX8M SoCs, which are closed by blowing the SEC_CONFIG fuse rather
  than with a command of their own

doc/imx/ahab/ holds the guides for signing an image and closing a device.
