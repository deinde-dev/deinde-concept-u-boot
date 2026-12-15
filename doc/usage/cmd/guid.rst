.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: guid (command)

guid command
============

Synopsis
--------

::

    guid [<varname>]

Description
-----------

The guid command generates a random Globally Unique Identifier and either shows
it or stores it in an environment variable. It generates the same 16 random
bytes as the :doc:`uuid<uuid>` command and writes them in the other order: the
first three fields are shown little-endian, which is how EFI and the GUID
Partition Table hold them.

varname
    environment variable to store the identifier in. Without it the identifier
    is shown instead, and nothing is stored.

Since only the first three fields are reversed, the version digit moves from
the start of the third group to the third character of it, and the variant
digit stays at the start of the fourth group. A reader can tell the two forms
apart that way::

    uuid: 172b919c-2e6a-4187-8c16-5bf22d0fd980
                        ^ version 4
    guid: e85760cd-9faa-8d46-bbe3-1d928a0d30e2
                          ^ version 4

Example
-------

With no variable named, the identifier is shown::

    => guid
    e85760cd-9faa-8d46-bbe3-1d928a0d30e2

Given a name, it is stored there and nothing is shown::

    => guid myguid
    => printenv myguid
    myguid=234cd0cd-a087-9340-976d-e07b7e6104bc

Return value
------------

The return value $? is 0 (true) if the identifier was shown or stored. It is 1
(false) if more than one variable is named, or if the variable cannot be
written, which the environment reports itself.

Configuration
-------------

The command is only available if CONFIG_CMD_UUID=y, which provides the
:doc:`uuid<uuid>` command as well.

See also
--------

* :doc:`uuid<uuid>` for the same identifier in the order RFC 4122 describes
* :doc:`gpt<gpt>` for writing a partition table, whose entries carry such
  identifiers
* :doc:`efidebug<efidebug>` for the EFI objects which such identifiers name
