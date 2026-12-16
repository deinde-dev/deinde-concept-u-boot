.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hab_version (command)

hab_version command
===================

Synopsis
--------

::

    hab_version

Description
-----------

The hab_version command shows the version of the High Assurance Boot (HABv4)
engine in the boot ROM of an i.MX SoC. It reads the ROM Vector Table, which
the ROM leaves at a fixed address, and prints the major and minor version from
the table's header.

The version matters because NXP's Code Signing Tool writes a Command Sequence
File for a particular HAB version, and the guides in doc/imx/habv4/ apply to
HABv4. The command is the quickest way to confirm which engine a board really
has, since the address of the vector table differs from one SoC and silicon
revision to the next and U-Boot picks it from the SoC it was built for.

Where the header does not carry the ROM Vector Table tag, the address is not
the vector table of this SoC and the command says so rather than printing a
version worked out from whatever is there. Unlike the other HAB commands this
one reads the table itself rather than calling the ROM through a secure
monitor call, so on an i.MX8M running below EL3 it reports an unexpected tag:
the ROM is not reachable from there.

Example
-------

This is the version an i.MX6 reports. The two digits are the major and minor
version from the vector table header::

    => hab_version
    HAB version: 4.1

And this is an SoC whose vector table cannot be read at the address U-Boot
looks at::

    => hab_version
    Unexpected header tag: 0

Configuration
-------------

The command is only available if CONFIG_IMX_HAB=y.

Return value
------------

The return value $? is set to 0 (true) if the version is shown and to 1
(false) if the header does not carry the ROM Vector Table tag. The usage
message is shown if any argument is given.

See also
--------

* :doc:`hab_status<hab_status>` for the state of the same engine and the
  events it has recorded

doc/imx/habv4/ holds the guides for signing an image with HABv4.
