.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ddr_si (command)

ddr_si command
==============

Synopsis
--------

::

    ddr_si setptn <pattern> [<pattern> ...]
    ddr_si showptn
    ddr_si read <start> <end> <iterations>
    ddr_si write <start> <end> <iterations>

Description
-----------

The ddr_si command drives the DDR lines of a Siemens Capricorn board hard
enough for the signals on them to be measured. It is a signal-integrity test
rather than a memory test: it writes a pattern over a range of memory, or
reads it back, as fast as the core can, so that the bursts are long and the
traffic goes one way only. It does not check what it reads, so a fault shows
on an oscilloscope rather than in the command's output.

A long run would be stopped by a watchdog, so the test stops the watchdog
first and starts it again afterwards. That is written for the AM335x alone,
and the Capricorn boards, which are the only ones with the command, are
i.MX8QXP, so there the two calls do nothing and the watchdog is left as it
is.

setptn
    sets the pattern to write. One, two or four 32-bit values may be given,
    each read as C would read it, so a leading 0x makes it hexadecimal. The
    count must be a power of two because the test writes the pattern with
    32-bit or 64-bit accesses and steps through memory in units of it. A
    pattern must be set before a test is run, and setting one replaces
    whatever was set before.

showptn
    shows the pattern which is set.

read
    writes the pattern over the range once and then reads the range back
    *iterations* times, timing the reads.

write
    writes the pattern over the range *iterations* times, timing the writes.

Both tests take the same arguments:

start
    first address of the range, which must be a multiple of 16

end
    address just past the range, which must also be a multiple of 16 and
    must be above *start*

iterations
    how many times to read or write the range, in decimal. It must not be
    zero

The number of bytes moved is the size of the range multiplied by the number
of iterations, which the command reports along with the time it took. There
is no rate in the output; work it out from those two figures.

Example
-------

A board whose DRAM starts at 0x80000000, writing an alternating pattern over
a megabyte a hundred times. The time depends on the board and the pattern, so
it differs from one run to the next::

    => ddr_si setptn 0x5a5a5a5a 0xa5a5a5a5
    Test pattern set
    => ddr_si showptn
    Pattern: 0x5A5A5A5A 0xA5A5A5A5
    => ddr_si write 0x90000000 0x90100000 100

    DDR signal integrity write test: start
    start_address = 0x0000000090000000
    end_address   = 0x0000000090100000
    iterations = 100
    test pattern 0x5A5A5A5AA5A5A5A5
    Writing..
    DONE. Bytes=104857600  Time=63492 us
    DDR signal integrity write test: end

The read test writes the range once first, so that there is something to
read, and times only the reads::

    => ddr_si read 0x90000000 0x90100000 100

    DDR signal integrity read test: start
    start_address = 0x0000000090000000
    end_address   = 0x0000000090100000
    iterations = 100
    test pattern 0x5A5A5A5AA5A5A5A5
    Writing..
    Reading..
    DONE. Bytes=104857600  Time=81967 us
    DDR signal integrity read test: end

Each of the checks on the range reports what is wrong. Note the 'start' line
has already been printed by then, and that the command's whole usage message
follows what is shown here::

    => ddr_si read 0x90000008 0x90100000 100

    DDR signal integrity read test: start
    ERROR: start_address should be 16 bytes aligned

Before any pattern is set, showptn says so and a test refuses to run with
*ERROR: no test pattern specified*::

    => ddr_si showptn
    No pattern available

Configuration
-------------

The command is available if CONFIG_DDR_SI_TEST=y, which can only be set on a
Capricorn board and is default y there, so capricorn_cxg3_defconfig has it.
The watchdog handling is specific to the AM335x, so on any other SoC the test
runs with the watchdog left as it was.

Return value
------------

The return value $? is 0 (true) when a pattern is set or shown and when a
test completes. It is 1 (false) when the arguments are wrong, when the range
is not aligned or is empty, when the iteration count is zero and when no
pattern has been set; each of those shows the usage message as well as its
own line.

See also
--------

* :doc:`usrbutton<usrbutton>` for another command the Capricorn board code
  provides
* :doc:`switch_rst<switch_rst>` for the Ethernet reset on the same board
* :doc:`mtest<../mtest>` for a memory test which checks what it reads
* :doc:`md<../md>` for reading memory a word at a time
