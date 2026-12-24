.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: pd (command)

pd command
==========

Synopsis
--------

::

    pd dump
    pd enable <psc> <lpsc>
    pd disable <psc> <lpsc>

Description
-----------

The pd command shows and changes the power domains of a Texas Instruments K3
SoC, through the raw power-domain driver which drives the Power Sleep
Controllers (PSCs) of the device directly rather than asking the system
firmware to do it.

Three things are named in the listing, nested in the order the hardware
arranges them:

PSC
    A Power Sleep Controller, the block of registers which switches the domains
    of one part of the SoC. The number is the controller's own id and the value
    beside it is the address of its registers.

PD
    A power domain, which is switched on or off as a whole. Its state is *on*,
    *off*, or *unknown* for anything else the registers report.

LPSC
    A Local Power Sleep Controller, which gates the clock of one group of
    modules inside a power domain. Its state is *swrstdis*, *syncrst*,
    *disable*, *enable*, *autosleep* or *autowake*, and *unknown* for a value
    outside that list.

Both the use count shown and the state are worth reading with care:

* the state is read from the PSC registers, so it is what the hardware holds at
  that moment, left behind by the ROM, by SPL or by whatever has run since;
* the use count is U-Boot's own, kept in the driver's table of LPSCs and
  starting at zero in each build, so the counts SPL made do not carry over. A
  domain which SPL turned on, and which nothing in U-Boot proper has asked
  for, therefore shows a state of *enable* and a use count of 0.

The power-domain driver prints a line of its own when it probes, so that line
appears before the first listing where nothing has used a power domain yet.

pd dump
~~~~~~~

Show every PSC of the SoC, the power domains of each and the LPSCs of each
domain. A PSC with no power domains in the SoC's table is still listed, with
nothing under it.

pd enable, pd disable
~~~~~~~~~~~~~~~~~~~~~

Switch one LPSC, named by the id of its PSC and its own id, both in decimal.
*enable* puts the module group into the enable state and *disable* puts it
into software reset, which is the state a K3 SoC comes out of reset in. The
domain the LPSC belongs to is brought up or let go as the driver's use count
of it requires.

Anything the command does not find is reported, and a request which names no
LPSC of that PSC leaves the hardware alone.

Example
-------

These examples are worked out from the code and the SoC tables in
arch/arm/mach-k3/r5/, since the command needs a real K3 device. The states and
the addresses are those of an AM62x; another SoC has its own set.

Listing the power domains of an AM62x, where the SoC table gives two PSCs and
puts all five power domains under the second one::

    => pd dump
    PSC0 [04000000]:
    PSC1 [00400000]:
      PD0: state=on, usecount=0:
        LPSC0: state=enable, usecount=0
        LPSC9: state=enable, usecount=0
        LPSC10: state=enable, usecount=0
        LPSC11: state=enable, usecount=0
        LPSC12: state=swrstdis, usecount=0
        LPSC13: state=swrstdis, usecount=0
        LPSC20: state=enable, usecount=0
        LPSC21: state=swrstdis, usecount=0
        LPSC23: state=enable, usecount=0
        LPSC24: state=swrstdis, usecount=0
        LPSC28: state=swrstdis, usecount=0
        LPSC34: state=enable, usecount=0
      PD2: state=off, usecount=0:
        LPSC41: state=swrstdis, usecount=0
      PD3: state=off, usecount=0:
        LPSC42: state=swrstdis, usecount=0
      PD4: state=off, usecount=0:
        LPSC45: state=swrstdis, usecount=0
      PD5: state=off, usecount=0:
        LPSC46: state=swrstdis, usecount=0

PD0 is the always-on domain of the main PSC and holds the modules the boot
needs, so it is on with several of its LPSCs enabled; the other four domains
are still off, with their module groups in software reset.

Turning one of those module groups on and off again::

    => pd enable 1 13
    Enabling pd [PSC:1,LPSC:13]...
    => pd disable 1 13
    Disabling pd [PSC:1,LPSC:13]...

Asking for an LPSC which the SoC table does not place under that PSC::

    => pd enable 0 13
    No matching psc/lpsc found.

Configuration
-------------

The command is enabled by CONFIG_CMD_PD=y, which depends on
CONFIG_TI_POWER_DOMAIN=y and so on CONFIG_POWER_DOMAIN=y and
CONFIG_ARCH_K3=y. No defconfig sets it.

The driver's tables of PSCs, power domains and LPSCs are built only for the
R5 part of a K3 build (arch/arm/mach-k3/r5/), so the command belongs to the R5
build of U-Boot proper. Its Kconfig help points out that the driver is often
enabled for SPL alone, in which case the command has no device to find; the R5
defconfigs do set CONFIG_TI_POWER_DOMAIN for U-Boot proper as well.

Return value
------------

The return value $? is 0 (true) if the listing is shown, or if the LPSC named
is found and makes the transition asked of it.

It is 1 (false) if no power-domain device of the right sort is bound, if no
LPSC of that PSC has the id given, if the transition fails, or if *enable* or
*disable* is given fewer than two numbers — that last case prints nothing.

The usage message is shown if there is no sub-command, if it is not one of the
three above, or if more than three words follow the command name. Extra words
within that limit are ignored.

See also
--------

* :doc:`clk<../clk>` for the clocks of the same SoC, which the LPSCs listed
  here gate
* :doc:`regulator<../regulator>` for the supplies the board feeds the SoC
  from, which sit outside these domains
* :doc:`ddr<ddr>` for the other command the TI SoC code provides
* :doc:`psc<../keystone/psc>` for the same job on a TI Keystone 2 SoC, which
  has one controller and takes its domain and module numbers directly
