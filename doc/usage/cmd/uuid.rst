.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: uuid (command)

uuid command
============

Synopsis
--------

::

    uuid [<varname>]

Description
-----------

The uuid command generates a random Universally Unique Identifier and either
shows it or stores it in an environment variable. It is a version 4 UUID, so
every bit is random apart from the six which record the version and the
variant.

The identifier is written in the form RFC 4122 describes: 32 lower-case hex
digits in five groups of 8, 4, 4, 4 and 12, separated by hyphens. The third
group therefore starts with a 4, which is the version, and the fourth starts
with 8, 9, a or b.

varname
    environment variable to store the identifier in. Without it the identifier
    is shown instead, and nothing is stored.

The random bits come from U-Boot's pseudo-random number generator. Where the
board has a random-number device, with CONFIG_DM_RNG=y, that device provides
the seed; otherwise the timer does, which makes the identifier predictable on a
board whose boot takes the same time every run.

Example
-------

With no variable named, the identifier is shown::

    => uuid
    9599acda-1ab6-4d7a-b59a-4c5f7cc3594e

Given a name, it is stored there and nothing is shown::

    => uuid myid
    => printenv myid
    myid=172b919c-2e6a-4187-8c16-5bf22d0fd980

Each run gives a different identifier, so a script which wants to use one twice
must store it rather than generating it again.

Return value
------------

The return value $? is 0 (true) if the identifier was shown or stored. It is 1
(false) if more than one variable is named, or if the variable cannot be
written, which the environment reports itself.

Configuration
-------------

The command is only available if CONFIG_CMD_UUID=y, which provides the
:doc:`guid<guid>` command as well.

See also
--------

* :doc:`guid<guid>` for the same identifier with its first three fields
  byte-swapped, which is the form EFI and GPT use
* :doc:`gpt<gpt>` for writing a partition table, whose entries carry such
  identifiers
* :doc:`part<part>` for reading the identifier of a partition which already
  exists
* :doc:`fsuuid<fsuuid>` for the identifier a filesystem holds, which is a
  different thing from a partition's
