.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: stm32key (command)

stm32key command
================

Synopsis
--------

::

    stm32key list
    stm32key select [<key>]
    stm32key read [<addr> | -a]
    stm32key fuse [-y] <addr>
    stm32key close [-y]

Description
-----------

The stm32key command programs the keys an STM32MP SoC authenticates its
firmware with, and closes the device so that the boot ROM insists on that
authentication. The keys live in the one-time-programmable area, reached
through the BSEC driver, so each of them can be written once and never
changed.

One key of the SoC's list is selected at a time; *read* and *fuse* work on
that one. The list itself depends on the SoC: an STM32MP13x has the hash of
the public key table (PKHTH) and a master encryption key (EDMK), an
STM32MP15x has the single public key hash (PKH), and the STM32MP21x,
STM32MP23x and STM32MP25x have a longer list covering two OEM key hashes,
the FIP encryption key and the keys for the remote processor's firmware.
*stm32key list* shows the list the board really has.

The command is for evaluating secure boot on a development board. The
defconfigs of real products leave it out.

list
    show every key of the SoC, with its description and the OTP words it
    occupies

select
    make <key> the selected key, naming it exactly as *list* does. Without
    an argument, show which key is selected.

read
    show the selected key as it stands in the OTP, with the lock word of
    each of its OTP words. With *-a*, show every key of the list and the
    closed state as well. With an address instead, show what would be fused
    from the memory at that address, which is a way of checking a key file
    before writing it.

fuse
    write the selected key from the memory at <addr> and lock each of its
    OTP words. The command refuses to write a key whose OTP is not still
    free, and refuses one whose words are already locked.

close
    close the device. The public key hash must be programmed first, and the
    command refuses a device which is already closed.

The two sub-commands which program fuses show what they are about to do and
ask for confirmation. *-y* skips the question and the listings which go with
it, leaving only the result. Programming a fuse cannot be undone, so the
confirmation is worth reading rather than habitually passing *-y*.

Keys longer than one word are read from memory four bytes at a time, in the
byte order of the reference manual for that key; *read <addr>* shows the
words as they would be fused, so the two can be compared word by word.

Example
-------

This shows the key of an STM32MP157C-DK2 before anything is programmed. The
output is derived from the code, not captured from a board::

    STM32MP> stm32key list
    PKH : Hash of the ECC Public Key (ECDSA is the authentication algorithm)
            OTP24..31
    STM32MP> stm32key read
    PKH OTP 24: 00000000 lock : 00000000
    PKH OTP 25: 00000000 lock : 00000000
    PKH OTP 26: 00000000 lock : 00000000
    PKH OTP 27: 00000000 lock : 00000000
    PKH OTP 28: 00000000 lock : 00000000
    PKH OTP 29: 00000000 lock : 00000000
    PKH OTP 30: 00000000 lock : 00000000
    PKH OTP 31: 00000000 lock : 00000000
    PKH is not locked!
    PKH is free!

Fusing it from a key file loaded at 0xc0000000 shows the OTP as it stands,
then the value each word is about to take, then asks. The eight lines of
each listing are cut short here::

    STM32MP> stm32key fuse 0xc0000000
    PKH OTP 24: 00000000 lock : 00000000
    ...
    PKH is not locked!
    PKH is free!
    Writing PKH with
    PKH OTP 24: [c0000000] a0b1c2d3
    ...
    Warning: Programming fuses is an irreversible operation!
             This may brick your system.
             Use this command only if you are sure of what you are doing!

    Really perform this fuse programming? <y/N>
    y
    Fuse PKH OTP 24 : a0b1c2d3
    ...
    PKH updated !

With *-y* none of that detail is shown: the command writes the key and
reports the one line::

    STM32MP> stm32key fuse -y 0xc0000000
    PKH updated !

An unknown key name is reported and nothing is selected::

    STM32MP> stm32key select EDMK
    Unknown key EDMK

Configuration
-------------

The command is only available if CONFIG_CMD_STM32KEY=y, which the STM32MP
defconfigs set. It needs the stm32mp_bsec driver to reach the OTP, and
reports *Can't find stm32mp_bsec driver* where that is missing.

Return value
------------

The return value $? is 0 (true) when the sub-command does what was asked of
it, and 1 (false) on a bad argument, an unknown key name, a missing BSEC
driver or a refused operation.

Note *read* reports success only where the key is still free, so a
programmed key gives a return value of 1 along with the listing. The same
holds for *read -a*, which needs every key of the list to be free as well as
the read of the closed state to succeed.

See also
--------

* :doc:`fuse<../fuse>` for reading and writing the same OTP words by number,
  without the names and the locking this command applies
* :doc:`stboard<../st/stboard>` for the board reference in the same OTP area,
  which is programmed and locked the same way
* :doc:`stm32prog<stm32prog>` for the update session, whose virtual OTP
  partition lets the host program the same fuses
* :doc:`../../../board/st/stm32mp1` for the boards these keys authenticate the
  firmware of
