.. SPDX-License-Identifier: GPL-2.0-or-later
.. Copyright Nabla Software Engineering GmbH
   Written by Heiko Schocher <hs@nabladev.com>

.. index::
   single: sm3sum (command)

sm3sum command
==============

Synopsis
--------

::

    sm3sum address count [[*]sum]
    sm3sum -v address count [*]sum

Description
-----------

The sm3sum command calculates the SM3 hash of data of ``count`` bytes
at address ``address``, and prints it as a line of the form::

    sm3_256 for <first> ... <last> ==> <digest>

where ``first`` and ``last`` are the first and last addresses covered. The
algorithm is named 'sm3_256' rather than 'sm3sum' on that line, since it is
the name of the algorithm and not of the command. A count of zero gives the
digest of the empty string, and ``last`` is then one below ``first``.

If the ``-v`` option is passed to the command, it compares the calculated
hash with the one named by the last argument and prints nothing when the two
match. On a mismatch it shows both::

    sm3_256 for <first> ... <last> ==> <computed> != <expected> ** ERROR **

The SM3 secure hash is calculated as specified by OSCCA GM/T
0004-2012 SM3 and described at

https://datatracker.ietf.org/doc/html/draft-sca-cfrg-sm3-02

Parameters
----------

address
    address from where the sm3 hash is calculated.
    Hexadecimal string, 0x prefix optional.

count
    length in bytes of memory area for which the sm3 hash is calculated
    Hexadecimal string, 0x prefix optional.

sum
    if it starts with ``*`` the string is interpreted as an address
    in hexadecimal format to which the calculated hash gets stored.

    else the string is interpreted as a name for an environment variable
    in which the calculated hash is stored as string.

    or if ``-v`` option is passed:

    the hash which the calculated hash gets compared with: an address in
    hexadecimal format if it starts with ``*``, an immediate hash if it is
    exactly 64 hex digits long, and otherwise the name of an environment
    variable holding one.

Example
-------

create some data

::

    u-boot=> mw 0x100000000 0x426f6f46 1
    u-boot=> md.b 0x100000000 4
    100000000: 46 6f 6f 42                                      FooB

and calculate the sm3sum of 4 bytes starting from address ``0x100000000``
and store it in environment variable ``hashval``

::

    u-boot=> sm3sum 0x100000000 4 hashval
    sm3_256 for 100000000 ... 100000003 ==> cdf49da4e33017bf2d9fe87b885d80c9a7c920be7e10ffb8c89036a1eb1503b7
    u-boot=> print hashval
    hashval=cdf49da4e33017bf2d9fe87b885d80c9a7c920be7e10ffb8c89036a1eb1503b7
    u-boot=>

or calculate sm3sum of 4 bytes starting from address ``0x100000000`` and
store it at address ``0x110000000``

::

    u-boot=> sm3sum 0x100000000 4 *0x110000000
    sm3_256 for 100000000 ... 100000003 ==> cdf49da4e33017bf2d9fe87b885d80c9a7c920be7e10ffb8c89036a1eb1503b7

and now check if this hash is the expected sm3sum hash value with ``-v``
option

::

    u-boot=> sm3sum -v 0x100000000 4 *0x110000000
    u-boot=> echo $?
    0

example with wrong hash

::

    u-boot=> sm3sum -v 0x100000000 4 *0x110000004
    sm3_256 for 100000000 ... 100000003 ==> cdf49da4e33017bf2d9fe87b885d80c9a7c920be7e10ffb8c89036a1eb1503b7 != e33017bf2d9fe87b885d80c9a7c920be7e10ffb8c89036a1eb1503b7ffffffff ** ERROR **
    u-boot=>


Configuration
-------------

Enable the sm3sum command via Kconfig option ``CONFIG_CMD_SM3SUM``.
The ``-v`` option is separate enabled through Kconfig option
``CONFIG_SM3SUM_VERIFY``; without it the option is refused and the usage
message is shown.

Return value
------------

The return value $? is 0 (true) if the digest is computed, and if ``-v`` is
given, if it matches. It is 1 (false) if fewer than two arguments are given,
if an option other than ``-v`` is used, or if the digests differ.

See also
--------

* :doc:`hash<hash>` for the same digest and others, with the algorithm named
  on the command line
* :doc:`crc32<crc32>` for a checksum, where a digest is not needed
* :doc:`md5sum<md5sum>` for MD5, which takes the same three forms of argument
* :doc:`sha1sum<sha1sum>` for SHA1
* :doc:`md<md>` for looking at the memory being hashed

