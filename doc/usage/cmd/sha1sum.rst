.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: sha1sum (command)

sha1sum command
===============

Synopsis
--------

::

    sha1sum address count [[*]sum]
    sha1sum -v address count [*]sum

Description
-----------

The sha1sum command computes the SHA1 message digest of ``count`` bytes of
memory starting at ``address``, and prints it as a line of the form::

    sha1 for <first> ... <last> ==> <digest>

where ``first`` and ``last`` are the first and last addresses covered, printed
as eight hex digits. The algorithm is named 'sha1' rather than 'sha1sum' on
that line, since it is the name of the algorithm and not of the command. A
count of zero gives the digest of the empty string, and ``last`` is then one
below ``first``.

SHA1 is specified by RFC 3174. A collision can be produced deliberately, so
it is useful for spotting a corrupt transfer rather than for telling whether
an image can be trusted. :doc:`hash<hash>` gives access to SHA-256 and the
other algorithms a board is built with.

With ``sum`` the digest is saved as well as printed. The destination is an
environment variable, unless it starts with ``*``, in which case the rest is a
hex address and the twenty digest bytes are written there.

The ``-v`` option verifies rather than saves: the digest just computed is
compared with the one named by the last argument, and nothing is printed if
the two match. The argument is a hex address if it starts with ``*``, an
immediate hex digest if it is exactly 40 digits long, and otherwise the name
of an environment variable holding one. On a mismatch the command shows both
digests::

    sha1 for <first> ... <last> ==> <computed> != <expected> ** ERROR **

address
    Address of the first byte to hash. Hexadecimal, '0x' prefix optional.

count
    Number of bytes to hash. Hexadecimal, '0x' prefix optional.

sum
    Where to save the digest, or what to compare it against with ``-v``: the
    name of an environment variable, or an address if written as
    ``*address``.

Example
-------

Hash four bytes of memory::

    => mw.b 7000 61 4
    => sha1sum 7000 4
    sha1 for 00007000 ... 00007003 ==> 70c881d4a26984ddce795f6f71817c9cf4480e79

Save the digest in an environment variable, and in memory::

    => sha1sum 7000 4 myvar
    sha1 for 00007000 ... 00007003 ==> 70c881d4a26984ddce795f6f71817c9cf4480e79
    => printenv myvar
    myvar=70c881d4a26984ddce795f6f71817c9cf4480e79
    => sha1sum 7000 4 *8000
    sha1 for 00007000 ... 00007003 ==> 70c881d4a26984ddce795f6f71817c9cf4480e79
    => md.b 8000 14
    00008000: 70 c8 81 d4 a2 69 84 dd ce 79 5f 6f 71 81 7c 9c  p....i...y_oq.|.
    00008010: f4 48 0e 79                                      .H.y

Verify against that address and against a digest given on the command line::

    => sha1sum -v 7000 4 *8000
    => sha1sum -v 7000 4 70c881d4a26984ddce795f6f71817c9cf4480e79
    => echo $?
    0

A digest which does not match is reported::

    => sha1sum -v 7000 4 da39a3ee5e6b4b0d3255bfef95601890afd80709
    sha1 for 00007000 ... 00007003 ==> 70c881d4a26984ddce795f6f71817c9cf4480e79 != da39a3ee5e6b4b0d3255bfef95601890afd80709 ** ERROR **

Configuration
-------------

The command is only available if CONFIG_CMD_SHA1SUM=y. The ``-v`` option needs
CONFIG_SHA1SUM_VERIFY=y as well; without it the option is refused and the
usage message is shown.

Return value
------------

The return value $? is 0 (true) if the digest is computed, and if ``-v`` is
given, if it matches. It is 1 (false) if fewer than two arguments are given,
if an option other than ``-v`` is used, or if the digests differ.

See also
--------

* :doc:`hash<hash>` for SHA1 and the other algorithms, with the algorithm
  named on the command line
* :doc:`crc32<crc32>` for a checksum, which is quicker and shorter
* :doc:`md5sum<md5sum>` for MD5, which takes the same three forms of argument
* :doc:`sm3sum<sm3sum>` for SM3
* :doc:`md<md>` for looking at the memory being hashed
