.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: rng (command)

rng command
===========

Synopsis
--------

::

    rng list
    rng [dev [n]]

Description
-----------

The *rng* command reads a hardware random number generator (RNG) device and
shows the bytes it returns as a hex dump. More than one device may be present:
a dedicated generator, and one which the TPM uclass binds on each TPM it
probes.

rng list
--------

List all the probed rng devices.

rng [dev [n]]
-------------

Read random bytes from one device and show them. A maximum of 64 bytes can be
read in one invocation of the command.

dev
    The RNG device from which the random bytes are to be read,
    hexadecimal. Defaults to 0.

n
    Number of random bytes to be read and displayed on the console,
    hexadecimal. Default value is 0x40. Max value is 0x40; a larger count is
    read as 0x40 rather than refused. A count of 0 reads nothing and shows
    nothing.

Example
-------

List the devices which sandbox has. The second one is the generator which the
TPM provides::

    => rng list
    RNG #0 - rng
    RNG #1 - tpm-rng

Read the default 0x40 bytes from the default device::

    => rng
    00000000: 3c 37 ec 8d 99 e5 7d 6a 3e 71 1b 0f a0 b5 ac 46  <7....}j>q.....F
    00000010: 2c 68 03 d3 cf 52 d0 7e eb 99 b8 e5 89 d7 35 26  ,h...R.~......5&
    00000020: 8b 84 53 04 aa 03 99 ec 5c 9e 68 51 ad de c4 16  ..S.....\.hQ....
    00000030: 85 3c 36 2f 16 f2 7b fc 4a 12 17 c5 45 7d 96 cc  .<6/..{.J...E}..

Read 0x10 bytes from device 0. The command gives different bytes each time, so
a second run of the same command shows something else::

    => rng 0 10
    00000000: a1 f8 23 ae 7a b7 c1 f7 4d 6a fc e4 77 2c 0a 5f  ..#.z...Mj..w,._

Return value
------------

The return value $? is 0 (true) if the bytes are read, or if the count is 0.
It is 1 (false) when no device has the given number::

    => rng 20
    No RNG device

and when the device is there but the read fails. Sandbox's TPM does not
recognise the command which produces random bytes, so the generator bound on
it reports the code it does not know and the read fails::

    => rng 1 8
    Command code not recognized: 0x17b
    Reading RNG failed

A read which the user interrupts with Ctrl-C shows 'Abort' instead and fails in
the same way. *rng list* fails too when the board has no generator at all.

More than two arguments show the usage message.

Configuration
-------------

The *rng* command is only available if CONFIG_CMD_RNG=y, which needs
CONFIG_DM_RNG=y. CONFIG_TPM_RNG=y adds the generator which each TPM provides.

See also
--------

* :doc:`random<random>` for filling memory with pseudo-random data, which is
  repeatable and not meant for keys
* :doc:`tpm2<tpm2>` for the TPM which provides one of the generators
* :doc:`kaslrseed<kaslrseed>` for passing entropy from such a device to Linux
