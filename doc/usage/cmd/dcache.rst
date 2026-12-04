.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: dcache (command)

dcache command
==============

Synopsis
--------

::

    dcache
    dcache on
    dcache off
    dcache flush

Description
-----------

The dcache command shows whether the data cache is enabled, turns it on or
off, or writes it back to memory.

With no argument the command reports the state of the cache and nothing else.
The word 'writethrough' in that line is part of the message and says nothing
about how the cache is really configured.

on
    enable the data cache. Where CONFIG_SYS_NONCACHED_MEMORY is set, the
    region kept out of the cache is set up again at the same time

off
    write the cache back to memory and disable it

flush
    write the cache back to memory, leaving it enabled or disabled as it is

Data written by a device while the cache holds the same memory is not seen by
the processor, and data the processor has written may still be in the cache
rather than in memory where a device can read it. Turning the cache off, or
flushing it, is one way to work around a driver which does not handle this
itself.

The command is repeatable, so pressing enter on an empty command line runs it
again.

Example
-------

This shows the state being reported, changed and reported again::

    => dcache
    Data (writethrough) Cache is ON
    => dcache off
    => dcache
    Data (writethrough) Cache is OFF
    => dcache on
    => dcache flush
    =>

Configuration
-------------

The command is only available if CONFIG_CMD_CACHE=y, which provides the
*icache* command as well.

Return value
------------

The return value $? is 0 (true) if the command succeeds. It is 1 (false) if
the argument is none of *on*, *off* and *flush*, or if more than one argument
is given; the usage message is shown in that case.

Note that an architecture which cannot change the cache reports success all
the same, since the functions behind the command return nothing.

See also
--------

* :doc:`icache<icache>` for the instruction cache, which this command's
  argument list matches
* :doc:`bootm<bootm>` for booting an operating system, which on most
  architectures disables the caches before handing over
