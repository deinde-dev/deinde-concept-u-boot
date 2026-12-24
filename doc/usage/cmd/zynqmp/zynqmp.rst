.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: zynqmp (command)

zynqmp command
==============

Synopsis
--------

::

    zynqmp secure <src> <len> [<key_addr>]
    zynqmp aes <srcaddr> <ivaddr> <len> <aesop> <keysrc> <dstaddr> [<keyaddr>]
    zynqmp rsa <srcaddr> <srclen> <mod> <exp> <rsaop>
    zynqmp sha3 <srcaddr> <srclen> [<hash_addr>]
    zynqmp mmio_read <address>
    zynqmp mmio_write <address> <mask> <value>
    zynqmp pmufw <address> <size>
    zynqmp pmufw node <id>
    zynqmp pmufw node close
    zynqmp reboot <multiboot>
    zynqmp verify_auth
    zynqmp tcminit <mode>

Description
-----------

The zynqmp command reaches the parts of a Zynq UltraScale+ MPSoC which only
its platform-management unit can touch. Most of its sub-commands are a thin
wrapper around one firmware call, so what they can do depends on the PMU
firmware the board runs: the *aes*, *rsa* and *sha3* sub-commands refuse to
run at all on PMU firmware v1.0 or older, reporting that it must be
upgraded.

Data is always passed in memory; none of the sub-commands reads a file.

zynqmp secure
~~~~~~~~~~~~~

Verifies a secure boot image — an authenticated or encrypted BOOT.BIN from
the Xilinx bootgen tool — which is in memory at src. On success the image's
own load address is printed and left in the zynqmp_verified_img_addr
environment variable.

src
    address of the image, which must be aligned to the cache line size

len
    length of the image in bytes

key_addr
    address of a 32-byte user key, where the image was encrypted with one
    rather than with the device key

zynqmp aes
~~~~~~~~~~

Encrypts or decrypts a blob of data in memory.

srcaddr, len, dstaddr
    address and length of the input and the address of the output

ivaddr
    address of the initialisation vector

aesop
    0 to decrypt, 1 to encrypt

keysrc
    0 for a user key (KUP), 1 for the device key, 2 for the PUF key

keyaddr
    address of the user key, needed only when keysrc is 0

zynqmp rsa
~~~~~~~~~~

Performs an RSA operation on a blob at srcaddr, in place.

srcaddr, srclen
    address and length of the data, the length having to be 200 (hex), the
    512 bytes of a 4096-bit key

mod
    address of the 512-byte modulus

exp
    address of the exponent: 4 bytes of public exponent for encryption, 512
    bytes of private exponent for decryption

rsaop
    0 to decrypt, 1 to encrypt

The modulus and the exponent are copied in after the data, so there must be
room for them above srcaddr.

zynqmp sha3
~~~~~~~~~~~

Produces a 48-byte SHA3-384 hash of the data at srcaddr.

srcaddr, srclen
    address and length of the data, neither of which may be zero

hash_addr
    where to put the hash; with no address it is written over the start of
    the data

zynqmp mmio_read, zynqmp mmio_write
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Reads a 32-bit register, or writes the bits of one which mask selects. The
firmware allows this for a fixed set of registers only, and reports a
failure for any other address.

zynqmp pmufw
~~~~~~~~~~~~

Loads a PMU firmware configuration object of size bytes from address, which
is how the permissions of the power, clock and reset nodes are set up.

The *node* form is narrower: ``pmufw node <id>`` enables permission for one
node, whose decimal ID the PMU firmware's node list gives, and
``pmufw node close`` stops any further configuration object being loaded,
so that a later stage cannot widen what this one set.

zynqmp reboot
~~~~~~~~~~~~~

Writes multiboot as the image offset the boot ROM should use and issues a
soft reset, so the board comes up on a different image in the boot device.
The command does not return.

zynqmp verify_auth
~~~~~~~~~~~~~~~~~~

Reads the CSU status register and records whether the boot image was
authenticated in the boot_auth environment variable, as 1 or 0. It prints
nothing; the variable is the result.

zynqmp tcminit
~~~~~~~~~~~~~~

Writes zeros over the real-time unit's tightly-coupled memory, which has to
be done before anything reads it, since its ECC bits are otherwise
uninitialised. The mode is *lockstep* or 0 for the two cores running in
lockstep, and *split* or 1 for them running independently; anything else is
refused with 'Mode should be either lockstep/split'. The command warns that
it overwrites whatever the memory held, and does nothing if the unit is
already in the mode asked for.

Going from split back to lockstep needs the real-time cores reset or
disabled first. Where they are running, the command leaves the memory and
the mode alone and reports::

    ERROR: Split to lockstep mode required reset/disable cpu

Example
-------

This reads the CSU multi-boot register, which holds the image offset the
boot ROM used::

    ZynqMP> zynqmp mmio_read ffca0010
    mmio read value at 0xffca0010 = 0x0

This records the boot authentication state and shows it::

    ZynqMP> zynqmp verify_auth
    ZynqMP> print boot_auth
    boot_auth=0

This verifies a secure image which has been read into memory::

    ZynqMP> zynqmp secure 1000000 1dcd00
    Verified image at 0x1100000
    ZynqMP> print zynqmp_verified_img_addr
    zynqmp_verified_img_addr=1100000

An unaligned source address is refused before the firmware is called, and
the dispatcher reports the errno as well::

    ZynqMP> zynqmp secure 1000001 1dcd00
    Failed: source address not aligned:1000001
    Command 'secure' failed: Error -22

Configuration
-------------

The command is only available if CONFIG_CMD_ZYNQMP=y, which is the default
on a Zynq UltraScale+ board with CONFIG_ZYNQMP_FIRMWARE=y. The *tcminit*
sub-command also needs CONFIG_DEFINE_TCM_OCM_MMAP=y.

Return value
------------

The return value $? is 0 (true) if the operation succeeds and 1 (false) on a
malformed command line, or when the firmware refuses the operation or
reports an error doing it. A sub-command given more arguments than it takes
is a malformed command line as well, where CONFIG_CMD_ARG_CHECK=y. Where a
sub-command returns an errno, the failure is reported as
``Command '<sub-command>' failed: Error <errno>``.

The *tcminit* sub-command is the exception: it reports success even where
the cores have to be reset first and nothing is done.

See also
--------

* :doc:`zynq<../xilinx/zynq>` for the same sort of facilities on the
  Zynq-7000
* :doc:`aes<../aes>` for encrypting and decrypting memory with a key held in a
  slot of an AES device, rather than in the SoC's security block
* :doc:`sha1sum<../sha1sum>` for a digest computed by the CPU
* :doc:`reset<../reset>` for a reset which leaves the image offset alone
* :doc:`../../../board/xilinx/zynqmp` for the boards which carry this command
