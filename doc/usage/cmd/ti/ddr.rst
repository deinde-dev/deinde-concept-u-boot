.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ddr (command)

ddr command
===========

Synopsis
--------

::

    ddr test <start_addr> <end_addr>
    ddr compare <addr1> <addr2> <size>
    ddr ecc_err <addr> <bit_err>            # Keystone 2 and DRA7xx
    ddr ecc_err <addr> <bit_err> <range>    # K3

Description
-----------

The ddr command exercises the DRAM controller of a Texas Instruments SoC. It
is a debugging aid for board bring-up: every sub-command writes to the DRAM it
is pointed at, so none of them is safe to run over memory U-Boot or a loaded
image is using.

The TI SoC code provides two commands of this name, each built from its own
file for its own family of SoCs. A board has one or the other, never both:

CONFIG_CMD_DDR3
    cmd/ti/ddr3.c, for the EMIF controller of the Keystone 2 and DRA7xx
    families. It provides *test*, *compare* and *ecc_err*.

CONFIG_CMD_DDR4
    cmd/ti/ddr4.c, for the DDRSS controller of the K3 family. It provides
    *ecc_err* alone, with an extra argument naming the ECC region to work in.

Every address and size is read as hex, with or without a leading 0x.

ddr test
~~~~~~~~

Write a pattern over the DRAM between <start_addr> and <end_addr> and read it
back, reporting the first word which does not match. Four patterns are used in
turn, a 1024-byte burst at a time: each 32-bit word set to its own address,
then the complement of its address, then each 16-bit halfword set to the low
half of its address, then each byte set to the low byte of its address.

The range is covered in whole bursts, so up to 1023 bytes past <end_addr> are
written as well. The patterns are left behind; the previous contents of the
range are not saved.

Both addresses must lie within the DRAM, which the command takes to run from
CFG_SYS_SDRAM_BASE for the number of bytes get_effective_memsize() reports,
and <start_addr> must be below <end_addr>.

ddr compare
~~~~~~~~~~~

Compare <size> bytes at <addr1> against the same number at <addr2>, 32 bits at
a time, and report the first pair of words which differ. This is for checking
one copy of a known pattern against another; the test sub-command above is not
a way to produce such a pair, since it writes each word's own address and so
leaves the two regions holding different data.

Both addresses are checked against the DRAM in the same way as for *test*,
which means <addr1> must be below <addr2> even though the two are compared
symmetrically. <size> is not checked, so a size which runs past the end of the
DRAM reads beyond it.

ddr ecc_err
~~~~~~~~~~~

Inject a single-bit error into DRAM and report what the ECC logic makes of it.
This needs ECC to have been enabled already, which is the DRAM driver's job in
SPL; the command refuses to run otherwise.

The command turns the data cache off, takes <addr> out of the ECC checks,
reads the word there, writes back that word exclusive-ORed with <bit_err>,
puts the ECC checks back and reads the word again. That read is the point of
the exercise: the controller finds a single-bit error, corrects it, and
returns the original value while raising its error interrupt. The command then
shows the ECC status and turns the cache back on.

On Keystone 2 and DRA7xx the word is 32 bits, <addr> must be inside one of the
two EMIF ECC address ranges, and the status comes from the EMIF interrupt and
1-bit error-count registers. A 2-bit error is fatal: ddr_check_ecc_status()
calls panic() unless the environment variable *ecc_test* is set to a non-zero
value, so set it before asking for an error pattern with more than one bit in
it.

On K3 the command takes a third argument, the DDRSS ECC region 0, 1 or 2
whose checks are lifted while the word is changed; where the DRAM driver has
enabled ECC over the whole of DRAM, that region is 0. <addr> must be inside
one of the two DRAM banks U-Boot knows about. The status comes from the DDRSS
interrupt-raw register, the 1-bit error count and the fault-address FIFO, from
which the command works out the 8-byte ECC quantum the error fell in: the
fault address is 16-byte granular on AM62x and AM64x and 32-byte granular on
AM62A and AM62P, and the mask beside it says which quantum of that block
failed. The help text describes the access as 64-bit; the code reads and
writes 32 bits, which is enough to put a single-bit error into the quantum.
Injecting more than one bit, or bits in more than one word, gives an
uncorrectable error and a synchronous abort, which is what it is meant to do.

Example
-------

These examples are worked out from the code rather than captured, since the
commands need the DRAM controller of a real TI SoC.

Testing a megabyte of DRAM on a Keystone 2 board, where the DRAM starts at
0x80000000::

    => ddr test 80000000 80200000
    Please wait ...
    ddr memory test PASSED!

The test has written each word's own address, so comparing the start of the
range against a point further in reports a difference at once. Note that the
message names the test function in both cases::

    => ddr compare 80000000 80100000 400
    Please wait ...
    ddr_memory_test: Compare failed at address = 0x80000000 value = 0x80000000, address2 = 0x80100000 value2 = 0x80100000

Copying the one region over the other first gives the comparison something to
agree about::

    => cp 80000000 80100000 100
    => ddr compare 80000000 80100000 400
    Please wait ...
    ddr memory compare PASSED!

Injecting a single-bit error at 0x90000000 on the same board, into a word
which holds zero::

    => ddr ecc_err 90000000 1
    Testing DDR ECC:
    	ECC test: Disabling DDR ECC ...
    	ECC test: addr 0x90000000, read data 0x0, written data 0x1, err pattern: 0x1, read after write data 0x1
    	ECC test: Enabled DDR ECC ...
    	ECC test: addr 0x90000000, read data 0x0
    ECC test Status:
    	ECC test: DDR ECC 1-bit error interrupted
    	ECC test: 1-bit ECC err count: 0x1

The second read returns 0x0, the value before the error was injected, which is
the correction the ECC logic has made.

Where ECC is off, nothing is written::

    => ddr ecc_err 90000000 1
    ECC not enabled. Please Enable ECC and try again

The same injection on a K3 board, into region 0, where the DRAM also starts at
0x80000000::

    => ddr ecc_err 90000000 1 0
    Testing DDR ECC:
    	ECC test: Disabling DDR ECC ...
    	ECC test: addr 0x90000000, read data 0x0, written data 0x1, err pattern: 0x1, read after write data 0x1
    	ECC test: Enabled DDR ECC ...
    	ECC test: addr 0x90000000, read data 0x0
    	ECC test: DDR ECC 1-bit error
    	ECC test: 1-bit ECC err count: 1
    	ECC test: 1-bit error in [0x10000000:0x10000008]

The DDRSS reports the fault address relative to the start of the DRAM, so the
range shown is 0x10000000 for the 0x90000000 which was asked for.

Configuration
-------------

CONFIG_CMD_DDR3 depends on CONFIG_ARCH_KEYSTONE or CONFIG_DRA7XX and
CONFIG_CMD_DDR4 on CONFIG_ARCH_K3, so each command is only offered where the
controller it drives exists.

CONFIG_CMD_DDR4 is set by the three phycore K3 boards. No defconfig sets
CONFIG_CMD_DDR3, but a select does: every Keystone 2 board has it through
CONFIG_ARCH_KEYSTONE, and am57xx_evm through CONFIG_TARGET_AM57XX_EVM.

Return value
------------

The return value $? is 0 (true) if the test passed, the two regions compared
the same, or the error was injected.

It is 1 (false) if the test or the comparison found a word which did not
match, if ECC is off, if <addr> is outside the ECC address ranges or the DRAM,
or if <range> is above 2.

The usage message is shown, and $? is 1, if the sub-command is not one of
those above or the number of arguments does not suit it, and for *test* and
*compare* if an address lies outside the DRAM or the two are the wrong way
round.

See also
--------

* :doc:`mtest<../mtest>` for the generic memory test, which works on any
  board and reports every word it finds wrong rather than stopping at the
  first
* :doc:`cmp<../cmp>` for comparing two regions without the DRAM range checks
* :doc:`meminfo<../meminfo>` for where the DRAM of this board starts and how
  much of it there is
* :doc:`pd<pd>` for the other command the TI SoC code provides, which switches
  the power domains of a K3 device
* :doc:`ddrm<../uniphier/ddrm>` for UniPhier's DDR PHY dump commands, one of
  which is an unrelated command also called ddr: it reports the delays the
  PHY trained to rather than exercising the DRAM
