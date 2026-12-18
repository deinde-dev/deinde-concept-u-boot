.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: emsdp (command)

emsdp command
=============

Synopsis
--------

::

    emsdp rom unlock
    emsdp rom lock

Description
-----------

The emsdp command controls the write-protection of the non-volatile memory
on the ARC EM Software Development Platform (EM SDP), the board documented
in board/synopsys/emsdp.

That memory is mapped at address 0 and holds the board's firmware, U-Boot
included, so the platform keeps it write-protected while U-Boot runs. The
protection is a single bit in the CREG_BOOT register of the board's control
registers, which this command clears and sets again:

rom unlock
    clear the write-protect bit, so that the memory can be written

rom lock
    set the write-protect bit again, so that it cannot

No other command changes that bit, so an unlocked memory stays unlocked
until this command locks it again. Lock it as soon as the write is done.

One other piece of code writes to the same address: board/synopsys/emsdp
gives the board's reset register and CREG_BOOT the same offset, so
reset_cpu(), which :doc:`reset<../reset>` calls, writes 1 there. Only one
of the two can be right, and which of them the board's own documentation
would have to say, so treat an unlocked memory as unlocked until this
command locks it and do not rely on a reset to do it.

The command says nothing on success. Writing the memory is an ordinary
memory copy, since the device is mapped into the address space: the board's
*upgrade* environment variable, which updates U-Boot itself, reads

.. code-block:: none

    emsdp rom unlock &&
    fatload mmc 0 ${loadaddr} ${upgrade_image} &&
    cp.b ${loadaddr} 0 ${filesize} &&
    dcache flush &&
    emsdp rom lock

Example
-------

This unlocks the memory, writes 4 bytes of it and locks it again::

    emsdp# emsdp rom unlock
    emsdp# mw.b 0 0x5a 4
    emsdp# emsdp rom lock

A missing or unrecognised sub-command shows the usage message::

    emsdp# emsdp rom
    emsdp - Synopsys EMSDP specific commands

    Usage:
    emsdp rom unlock - Unlock non-volatile memory for writing
    emsdp rom lock - Lock non-volatile memory to prevent writing

The output above is derived from the code rather than captured, since no
EM SDP board is available to run it on.

Configuration
-------------

The command has no CONFIG of its own. It is built with the rest of
board/synopsys/emsdp/emsdp.c, which is part of every build of
emsdp_defconfig, the only board using it.

Return value
------------

The return value $? is 0 (true) when the write-protect bit is changed and 1
(false) when the sub-command is missing or is neither *lock* nor *unlock*,
in which case the command shows its usage message.

See also
--------

* :doc:`cp<../cp>` for copying an image into the unlocked memory
* :doc:`mw<../mw>` for writing a value to it
* :doc:`dcache<../dcache>` for flushing the data cache, which the board's
  *upgrade* script does before locking the memory again
* :doc:`reset<../reset>` which writes to the same address as the register
  holding the write-protect bit
