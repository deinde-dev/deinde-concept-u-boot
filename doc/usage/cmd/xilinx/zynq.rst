.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: zynq (command)

zynq command
============

Synopsis
--------

::

    zynq rsa <baseaddr>
    zynq aes <srcaddr> <srclen> <dstaddr> <dstlen>
    zynq aes load <srcaddr> <srclen>
    zynq aes loadp <srcaddr> <srclen>

Description
-----------

The zynq command handles the secure boot images of the Zynq-7000 SoC: the
BOOT.BIN files which the Xilinx bootgen tool produces with authentication,
encryption or both. Each sub-command has a Kconfig option of its own, so a
board may carry one, both or neither of them.

The image has to be in memory already; the command reads nothing from a
device. Use :doc:`load<../load>` or :doc:`fatload<../fatload>` for that.

zynq rsa
~~~~~~~~

Verifies the partitions of an authenticated boot image at baseaddr and
copies each one to the load address recorded in its partition header,
decrypting it on the way if it is encrypted and checking its checksum if it
has one.

The primary public key is taken from the end of the first-stage boot loader
in OCM, so this works only where the boot ROM authenticated that loader: the
RSA-enable eFUSE must be blown, and the part must be silicon version 3.0 or
later, since 1.0 and 2.0 have no RSA support. Partitions whose owner field
does not name U-Boot are reported and skipped, as are those which are
neither signed nor checksummed.

baseaddr
    address of the boot image in memory

zynq aes
~~~~~~~~

Decrypts an image which was encrypted with the device key, using the AES
engine in the programmable logic. The engine has to be enabled in the device
configuration register, which the boot ROM does when it boots an encrypted
image; the command reports 'AES engine is not enabled' otherwise.

With four addresses the decrypted image is written to memory at dstaddr.
With *load* or *loadp* it is fed to the programmable logic instead, as a
full or a partial bitstream, and no destination is given.

Both lengths are in bytes and are rounded up to a multiple of four. Both
addresses must be above 1MB.

srcaddr
    address of the encrypted image

srclen
    length of the encrypted image in bytes

dstaddr
    address to write the decrypted image to

dstlen
    length of the decrypted image in bytes

Example
-------

This decrypts an image which has been read into memory, and shows that the
command prints nothing when it succeeds::

    Zynq> zynq aes 1000000 2b0000 2000000 2b0000
    Zynq> echo $?
    0

This loads an encrypted partial bitstream into the programmable logic::

    Zynq> zynq aes loadp 1000000 2b0000

This verifies an authenticated boot image, which also prints nothing unless
a partition is skipped::

    Zynq> zynq rsa 1000000
    Zynq> echo $?
    0

An address below 1MB is refused by the AES engine, and the dispatcher
reports the failure as well::

    Zynq> zynq aes 1000 1000 2000 1000
    zynq_decrypt_load: src and dst addr should be > 1M
    Command 'aes' failed: Error 1

Configuration
-------------

The command is only available if CONFIG_CMD_ZYNQ=y, which is the default on
ARCH_ZYNQ. The *aes* sub-command needs CONFIG_CMD_ZYNQ_AES=y, which needs
the Zynq FPGA driver, CONFIG_FPGA_ZYNQPL=y; the *rsa* sub-command needs
CONFIG_CMD_ZYNQ_RSA=y, which depends on the *aes* one, since it decrypts
partitions through the same engine. With neither sub-command enabled the
command reports 'No zynq specific command enabled' and shows its usage.

Return value
------------

The return value $? is 0 (true) if the operation succeeds. It is 1 (false)
on a malformed command line, when the image cannot be verified or decrypted,
and when the board cannot do the operation at all — a part without RSA
support, an unblown eFUSE or a disabled AES engine. A failure also prints
``Command '<sub-command>' failed: Error 1``.

See also
--------

* :doc:`fpga<../fpga>` for loading a bitstream which is not encrypted
* :doc:`aes<../aes>` for encrypting and decrypting memory with a key held in a
  slot of an AES device
* :doc:`zynqmp<../zynqmp/zynqmp>` for the same facilities on the Zynq
  UltraScale+
* :doc:`../../../board/xilinx/zynq` for the boards which carry this command
