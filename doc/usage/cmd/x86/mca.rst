.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mca (command)

mca command
===========

Synopsis
--------

::

    mca [all | clear]

Description
-----------

The mca command shows the processor's machine-check banks, as used by AMD
EPYC Turin's Scalable MCA. It first shows the number of banks, then each bank
which holds a valid error, with its IPID (which block the bank belongs to),
status, address, miscellaneous, syndrome and configuration registers. This is
useful when a machine check has reset the board, since the banks keep their
contents across a warm reset.

all
    Show every bank, whether or not it holds an error.

clear
    Show the banks with an error, then clear their status.

Configuration
-------------

The mca command is available on AMD EPYC Turin, where CONFIG_ARCH_AMD_TURIN
builds it along with the rest of the SoC's code.

Example
-------

On the Gigabyte MZ33-AR1, where no bank holds an error::

    => mca
    32 banks
    => mca all
    32 banks
    bank  0: ipid 000000b0200ea200 status 0000000000000000 addr 0000000000000000
             misc d010000000000000 synd 0000000000000000 config 00000002000001ef
    bank  1: ipid 000100b0200eaa00 status 0000000000000000 addr 0000000000000000
             misc d010000000000000 synd 0000000000000000 config 00000002000001eb
    ...

The bank count comes from MSR_MCG_CAP, so 'mca all' always shows that many
banks, two lines each.

Return value
------------

The return value $? is 0 (true) once the banks are shown, whether or not any
of them holds an error. The command reports what the registers say rather
than judging it, so there is no failure to report.

It is 1 (false), with the usage message, if more than one argument is given,
if the argument starts with a '-', since the command takes no options, or if
it is neither all nor clear. The last check is built only with
CONFIG_CMD_ARG_CHECK, which a board short of space can turn off; the argument
is then ignored and the command behaves as if none were given.

See also
--------

* :doc:`fch<fch>` for the southbridge of the same processor
* :doc:`smn<smn>` for the registers of the processor's internal blocks, which
  is where the blocks named by a bank's IPID report the rest of their state
* :doc:`msr<msr>` for reading the machine-check registers, and any other MSR,
  by address
