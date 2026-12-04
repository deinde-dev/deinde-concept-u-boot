.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: icache (command)

icache command
==============

Synopsis
--------

::

    icache
    icache on
    icache off
    icache flush

Description
-----------

The icache command shows whether the instruction cache is enabled, turns it on
or off, or invalidates it.

With no argument the command reports the state of the cache and nothing else.

on
    enable the instruction cache

off
    disable the instruction cache

flush
    invalidate the instruction cache, leaving it enabled or disabled as it is

Code written to memory after the cache has read that memory is not seen by the
processor until the cache is invalidated, so *flush* is the way to do that by
hand. The commands which load and start a program flush the cache over the
image themselves, so it is rarely needed.

The command is repeatable, so pressing enter on an empty command line runs it
again.

Example
-------

This shows the state being reported, changed and reported again::

    => icache
    Instruction Cache is ON
    => icache off
    => icache
    Instruction Cache is OFF
    => icache on
    => icache flush
    =>

Configuration
-------------

The command is only available if CONFIG_CMD_CACHE=y, which provides the
*dcache* command as well.

Return value
------------

The return value $? is 0 (true) if the command succeeds. It is 1 (false) if
the argument is none of *on*, *off* and *flush*, or if more than one argument
is given; the usage message is shown in that case.

Note that an architecture which cannot change the cache reports success all
the same, since the functions behind the command return nothing.

See also
--------

* :doc:`dcache<dcache>` for the data cache, which this command's argument list
  matches
* :doc:`bootelf<bootelf>` for starting a program in memory, which flushes the
  cache over the image first
* :doc:`bootm<bootm>` for booting an operating system, which on most
  architectures disables the caches before handing over
