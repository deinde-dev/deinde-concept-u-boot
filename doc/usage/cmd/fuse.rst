.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fuse (command)

fuse command
============

Synopsis
--------

::

    fuse read <bank> <word> [<cnt>]
    fuse cmp <bank> <word> <hexval>
    fuse readm <bank> <word> <addr> [<cnt>]
    fuse sense <bank> <word> [<cnt>]
    fuse prog [-y] <bank> <word> <hexval> [<hexval>...]
    fuse override <bank> <word> <hexval> [<hexval>...]
    fuse writebuff [-y] <addr>

Description
-----------

The fuse API allows to control a fusebox and how it is used by the upper
hardware layers.

A fuse corresponds to a single non-volatile memory bit that can be programmed
(i.e., blown, set to 1) only once. The programming operation is irreversible.
A fuse that has not been programmed reads as 0.

Fuses can be used by SoCs to store various permanent configurations and data,
such as boot configurations, security settings, MAC addresses, etc.

A fuse 'word' is the smallest group of fuses that can be read at once from
the fusebox control IP registers. In the current API, this is limited to 32 bits.

A fuse 'bank' is the smallest group of fuse words having a common ID, as
defined by each SoC.

Upon startup, the fusebox control IP reads the fuse values and stores them in a
volatile shadow cache.

Commands
--------

- **fuse read <bank> <word> [<cnt>]**
  Reads 1 or 'cnt' fuse words, starting at 'word' from the shadow cache.

- **fuse cmp <bank> <word> <hexval>**
  Compares 'hexval' to fuse at 'word'.

- **fuse readm <bank> <word> <addr> [<cnt>]**
  Reads 1 or 'cnt' fuse words, starting at 'word' into memory at 'addr'.

- **fuse sense <bank> <word> [<cnt>]**
  Sense 1 or 'cnt' fuse words, starting at 'word'.
  Sense - i.e. read directly from the fusebox, skipping the shadow cache -
  fuse words. This operation does not update the shadow cache. This is
  useful to know the true value of fuses if an override has been
  performed (see below).

- **fuse prog [-y] <bank> <word> <hexval> [<hexval>...]**
  Permanently programs 1 or several fuse words, starting at 'word'.
  This operation directly affects the fusebox and is irreversible. The
  shadow cache is updated accordingly or not, depending on each IP.
  Only the bits to be programmed should be set in the input value (i.e.
  for fuse bits that have already been programmed and hence should be
  left unchanged by a further programming, it is preferable to clear
  the corresponding bits in the input value in order not to perform a
  new hardware programming operation on these fuse bits).

- **fuse override <bank> <word> <hexval> [<hexval>...]**
  Override 1 or several fuse words, starting at 'word' in the shadow cache.
  The fusebox is unaffected, so following this operation, the shadow cache
  may differ from the fusebox values. Read or sense operations can then be
  used to get the values from the shadow cache or from the fusebox.
  This is useful to change the behaviours linked to some cached fuse values,
  either because this is needed only temporarily, or because some of the
  fuses have already been programmed or are locked (if the SoC allows to
  override a locked fuse).

- **fuse writebuff [-y] <addr>**
  Programs fuse data using a structured buffer in memory starting at 'addr'.
  This operation directly affects the fusebox and is irreversible.

  The structure of the buffer should contain all necessary details for
  programming fuses, such as the values to be written to the fuse, optional
  metadata for validation or programming constraints and any configuration
  data required for the operation. Define CONFIG_CMD_FUSE_WRITEBUFF to
  enable the fuse writebuff command.

Examples
--------

These examples are from sandbox, whose emulated fusebox has four banks of
eight words each, all of them reading as zero at startup.

A word which has not been programmed reads as zero. Programming it sets the
bits given, so that a later read sees them::

    => fuse read 0 1
    Reading bank 0:

    Word 0x00000001: 00000000
    => fuse prog -y 0 1 2
    Programming bank 0 word 0x00000001 to 0x00000002...
    => fuse read 0 1
    Reading bank 0:

    Word 0x00000001: 00000002

An override changes the shadow cache alone, so a read shows the new value
while a sense still shows what the fusebox holds::

    => fuse override 0 1 3
    Overriding bank 0 word 0x00000001 with 0x00000003...
    => fuse read 0 1
    Reading bank 0:

    Word 0x00000001: 00000003
    => fuse sense 0 1
    Sensing bank 0:

    Word 0x00000001: 00000002

A compare reports whether the word holds the value given. A readm writes the
words to memory rather than showing them, so md is needed to see them::

    => fuse cmp 0 1 3
    Comparing bank 0:

    Word 0x00000001:
    Value 0x00000003:0x00000003
    passed
    => fuse readm 0 0 1000000 2
    Reading bank 0 len 2 to 0x1000000
    => md 1000000 2
    01000000: 00000000 00000003                    ........

Each implementation defines its own layout for the writebuff buffer.
Sandbox's is the magic number 0x46555345, a count, and that many bank, word
and value triples, so this buffer programs word 0 of bank 1 to 0x11 and word
1 to 0x22::

    => mw 1000000 46555345
    => mw 1000004 2
    => mw 1000008 1
    => mw 100000c 0
    => mw 1000010 11
    => mw 1000014 1
    => mw 1000018 1
    => mw 100001c 22
    => fuse writebuff -y 1000000
    Programming fuses using a structured buffer in memory starting at addr 0x1000000
    => fuse read 1 0 2
    Reading bank 1:

    Word 0x00000000: 00000011 00000022

Without -y, prog and writebuff ask for confirmation first::

    => fuse prog 0 2 4
    Programming bank 0 word 0x00000002 to 0x00000004...
    Warning: Programming fuses is an irreversible operation!
             This may brick your system.
             Use this command only if you are sure of what you are doing!

    Really perform this fuse programming? <y/N>

Typing ``y`` or ``yes``, then Enter, goes ahead with the programming.
Anything else prints ``Fuse programming aborted`` and the command fails,
leaving the fuses as they were. prog asks once for each word it is given.

Return value
------------

The return value $? is 0 (true) if the sub-command did its work. It is 1
(false) if the fuse API reported an error, in which case the command prints
``ERROR``, if a compare found a different value, if the confirmation was
refused, or if the arguments were wrong, in which case the usage message is
shown.

Configuration
-------------

The fuse commands are available if CONFIG_CMD_FUSE=y.
The fuse writebuff command is available if CONFIG_CMD_FUSE_WRITEBUFF=y.

See also
--------

* :doc:`misc<misc>` for reading and writing a device of the misc uclass, which
  is how some boards reach their one-time-programmable memory
* :doc:`md<md>` for showing the memory which readm has filled
* :doc:`mw<mw>` for building the buffer which writebuff reads
* :doc:`dump_efuse<rockchip/dump_efuse>` for showing the whole e-fuse block of
  a Rockchip SoC, which this command does not reach
* :doc:`dump_otp<rockchip/dump_otp>` for the same on the Rockchip SoCs which
  have an OTP controller
* :doc:`hab_status<imx/hab_status>` for the i.MX secure-boot state which the
  SEC_CONFIG and field-return fuses control
* :doc:`mfgr_fuse<toradex/mfgr_fuse>` for programming the boot configuration
  of a Toradex iMX6 module, which writes some of these same words, and
  :doc:`updt_fuse<toradex/updt_fuse>` for the fast-boot bit within it
* :doc:`ahab_status<imx/ahab_status>` for the i.MX secure-boot state which the
  SRK hash fuses programmed here decide
* :doc:`ahab_close<imx/ahab_close>` for committing an i.MX8, i.MX8ULP or i.MX9
  part to the SRK hash programmed here
* :doc:`ahab_sec_fuse_prog<imx/ahab_sec_fuse_prog>` for the i.MX8ULP and i.MX9
  fuses which only a signed message block can program
* :doc:`dek_blob<imx/dek_blob>` for wrapping a key under the i.MX fuses this
  command programs, which is what ties an encrypted boot image to one part
* :doc:`mfgprot<imx/mfgprot>` for the manufacturing-protection key an i.MX part
  derives from those same fuses
* :doc:`set_priblob_bitfield<imx/set_priblob_bitfield>` for the part of locking
  an i.MX part down which lives in a register rather than in fuses
* :doc:`boottype<imx/boottype>` for which container an i.MX8 part booted, the
  choice these fuses direct
* :doc:`snvs_sec_status<imx/snvs_sec_status>` for the eight i.MX8 security
  fuses shown beside the SNVS registers they apply to
