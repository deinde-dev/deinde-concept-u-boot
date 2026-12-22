.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ahab_commit (command)

ahab_commit command
===================

Synopsis
--------

::

    ahab_commit <index>

Description
-----------

The ahab_commit command writes into the fuses of an i.MX8, i.MX8ULP or i.MX9
SoC the SRK revocation and firmware version information which the Advanced
High Assurance Boot (AHAB) engine found in the containers it has
authenticated. Until it is run, a container which revokes a key or raises the
minimum firmware version has been accepted but has changed nothing permanent;
once it is run, the fuses say so and the engine enforces it from then on. Like
every fuse write it cannot be undone.

index
    which information to commit, in hex — the leading 0x is optional, since the
    value is always read as hex. On i.MX8 use 0x10 to commit an SRK
    revocation, as the command's help text says. The value is passed to the
    engine as it is; on i.MX8ULP and i.MX9 only its low 16 bits are, since the
    ELE call takes a 16-bit fuse identifier.

The engine reports back as well as acting:

* on i.MX8 the system controller returns which information it committed in
  place of the value it was given, and the command simply says that the commit
  succeeded
* on i.MX8ULP and i.MX9 the ELE returns an information type, which the command
  prints. The ELE call also prints a line of its own naming the request, the
  value and the response word if the mailbox exchange fails

What a container revokes is decided when it is signed, not here: this command
only commits what an already authenticated container asked for. Running it
with an index for which nothing is pending is not an error.

Example
-------

Committing an SRK revocation on an i.MX8QXP. The output is derived from the
code rather than captured, since no board here carries the engine::

    => ahab_commit 0x10
    Commit index is 0x10
    AHAB commit succeeded.

The same on an i.MX93, where the engine also reports what it committed::

    => ahab_commit 0x10
    Commit index is 0x10
    Ahab commit succeeded. Information type is 0x1

Where the engine refuses, the request is reported and then the command's own
message::

    => ahab_commit 0x10
    Commit index is 0x10
    Error: ele_commit: ret -5, fuse_id 0x10, response 0x2a8f329
    Error in AHAB commit

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y, which is offered on
i.MX8, i.MX8ULP and i.MX9. Which implementation is built follows from the SoC:
arch/arm/mach-imx/imx8/ahab.c for i.MX8, arch/arm/mach-imx/ele_ahab.c for
i.MX8ULP and i.MX9.

Return value
------------

The return value $? is set to 0 (true) if the engine accepted the commit. The
usage message is shown if no index is given. On failure the command returns the
engine's error code rather than 1, which the command framework passes out as it
is, so $? does not read 1 there as it does for most commands.

See also
--------

* :doc:`ahab_status<ahab_status>` for the lifecycle and the events of the
  engine whose fuses this command writes
* :doc:`auth_cntr<auth_cntr>` for authenticating the container whose revocation
  this command makes permanent
* :doc:`ahab_close<ahab_close>` for the other fuse change the engine makes, the
  move to the OEM closed lifecycle
* :doc:`ahab_dump<ahab_dump>` for the enclave's own log, where a commit the
  engine refuses leaves a trace, on i.MX8ULP and i.MX9
* :doc:`ahab_sec_fuse_prog<ahab_sec_fuse_prog>` for writing a fuse from a
  signed message block rather than from a container's revocation information
* :doc:`fuse<../fuse>` for reading the fuses back, which this command does not
  do

doc/imx/ahab/ holds the guides for signing a container and closing a device.
