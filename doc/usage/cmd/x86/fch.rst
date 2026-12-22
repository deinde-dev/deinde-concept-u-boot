.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fch (command)

fch command
===========

Synopsis
--------

::

    fch irq [-a]
    fch pm

Description
-----------

The fch command shows the state of the Fusion Controller Hub (FCH), the
southbridge of an AMD EPYC Turin processor.

irq
    Show the FCH's interrupt routing, written through the index/data pair at
    I/O ports 0xc00/0xc01. Each source (index) has an IRQ for PIC mode and
    one for I/O APIC mode. Sources which are not routed are not shown unless
    -a is given. Indexes 0x08 (Misc) and 0x09 (Misc0) hold settings rather
    than IRQs.

pm
    Dump the FCH's power-management registers (PMx00-PMxff), which control
    among other things the decoding of the I/O APIC, the HPET and the ACPI
    blocks, and how interrupts are delivered.

Configuration
-------------

The fch command is available on AMD EPYC Turin, where CONFIG_ARCH_AMD_TURIN
builds it along with the rest of the SoC's code.

Example
-------

On the Gigabyte MZ33-AR1::

    => fch irq
    Index  PIC  APIC
       00   0a    10
       01   0b    11
    ...
       09   91    00
       10   09    09
    ...
    => fch pm
    fed80300: e3060b77 00000402 021c0514 55432106  w............!CU
    ...

The irq listing has one line per routed source; with -a it has 0x80, one for
every source the FCH has. The pm dump is always 16 lines, covering PMx00 to
PMxff.

Return value
------------

The return value $? is 0 (true) once the listing or the dump is shown. The
command makes nothing of what it reads, so there is no failure to report: a
source which no interrupt controller can deliver is listed like any other.

It is 1 (false), with the usage message, if no sub-command is given, or the
sub-command is neither irq nor pm, or more than two arguments are given, or
an argument after irq is not -a, or any argument is given after pm. The last
two checks are built only with CONFIG_CMD_ARG_CHECK, which a board short of
space can turn off; the arguments are then ignored.

See also
--------

* :doc:`mca<mca>` for the machine-check banks of the same processor
* :doc:`smn<smn>` for the registers of the processor's internal blocks, which
  is where the rest of the FCH's settings live
* :doc:`ioapic<ioapic>` for the I/O APIC which the routing shown here
  delivers to in APIC mode
* :doc:`irqinfo<../irqinfo>` for the handlers installed for those interrupts
