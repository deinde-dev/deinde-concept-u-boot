.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hsdk_init (command)

hsdk_init command
=================

Synopsis
--------

::

    hsdk_init

Description
-----------

The hsdk_init command applies the hardware configuration held in the
environment to the ARC HS Development Kit (HSDK) and the ARC HS4x/HS4xD
Development Kit (HSDK-4xD), the boards documented in
board/synopsys/hsdk.

Neither board configures its cluster while U-Boot starts up: U-Boot runs
on CPU 0 with whatever the boot ROM left behind, and the caches, the
closely coupled memories and the other CPUs are set up only when this
command runs. It is therefore the first half of starting a bare-metal
application, the second being :doc:`hsdk_go<hsdk_go>`, and the
environment is how the application describes what it wants.

The command takes no arguments. It

* starts each CPU named in *core_mask* and sets up its instruction and
  data closely coupled memory (CCM) apertures and its L1 caches, leaving
  it halted and ready to be released;
* sets up the master CPU's own L1 caches, whether or not CPU 0 is one of
  the CPUs that runs, so that every running CPU has the same
  configuration;
* sets the cluster's non-volatile (uncached) limit, and on the HSDK-4xD
  the system level cache, the cluster shared memory and the aperture of
  the HAPS APB bridge.

Environment
~~~~~~~~~~~

Every variable below is mandatory, and the command stops at the first one
which is missing or out of range. All of them are read as hexadecimal.

core_mask
    which of the four CPUs the application uses, one bit each, 0x1 to 0xf.
    Bit 0 is CPU 0, the one U-Boot itself runs on

core_iccm_0 ... core_iccm_3, core_dccm_0 ... core_dccm_3
    the 256MB aperture each CPU's instruction and data CCM is mapped at,
    0x0 to 0xf, or 0x10 for a CPU which has no CCM. Only the CPUs named in
    *core_mask* are read. CPU 0 and CPU 2 have no CCM on either board, so
    their four variables must be 0x10

icache_ena, dcache_ena
    whether the L1 instruction and data caches are enabled, 0 or 1

non_volatile_limit
    the 256MB aperture below which memory is treated as non-volatile and
    so is not cached, 0x0 to 0xf

l2_cache_ena
    HSDK-4xD only: whether the system level cache is enabled, 0 or 1

csm_location
    HSDK-4xD only: the 256MB aperture the cluster shared memory is mapped
    at, 0x0 to 0xf, or 0x10 to leave it disabled

haps_apb_location
    HSDK-4xD only: which aperture the HAPS APB bridge is reached through,
    0 or 1

The default environment holds a set of helper variables — *hsdk_hs34*,
*hsdk_hs36*, *hsdk_hs36_ccm*, *hsdk_hs38*, *hsdk_hs38_ccm*,
*hsdk_hs38x2*, *hsdk_hs38x3* and *hsdk_hs38x4* — each of which sets a
consistent group of the above for one of the configurations the board
supports. Run one of them with :doc:`run<../run>` before this command
rather than setting the variables by hand.

Running it once
~~~~~~~~~~~~~~~

The hardware can only be configured once, so the command records that it
has run in one of the SoC's own registers and refuses to run a second
time. The register is not cleared by reloading U-Boot through the
debugger, only by resetting the board, so that a reloaded U-Boot does not
quietly reconfigure hardware an application is already using.

The command also checks that U-Boot is built for the board it is running
on, by comparing the processor's identity register against the configured
board type, and that it is running on CPU 0.

Example
-------

This configures the board for a single-core HS38 application and starts
it::

    hsdk# run hsdk_hs38
    hsdk# hsdk_init
    CPU start mask is 0x1

With the configuration already applied, a second run is refused::

    hsdk# hsdk_init
    HSDK HW is already initialized! Please reset the board if you want to change the configuration.

A variable which is out of range stops the command before anything is
configured::

    hsdk# setenv core_mask 0x10
    hsdk# hsdk_init
    Variable 'core_mask' must be between 0x1 and 0xf

The output above is derived from the code rather than captured, since no
HSDK board is available to run it on.

Configuration
-------------

The command has no CONFIG of its own. It is built with the rest of
board/synopsys/hsdk/hsdk.c, which is part of every build of
hsdk_defconfig and hsdk_4xd_defconfig, the only boards using it.

Return value
------------

The return value $? is 0 (true) when the configuration is applied. It is 1
(false) when U-Boot is built for the other board type, when the command
has already run since the last reset, when U-Boot is not running on CPU 0,
or when one of the variables above is missing or out of range. An argument
makes the command show its usage message, which gives 1 as well.

See also
--------

* :doc:`hsdk_go<hsdk_go>` for starting the application once the hardware
  is configured
* :doc:`hsdk_clock<hsdk_clock>` for the clock rates, which are set
  separately from the configuration this command applies
* :doc:`run<../run>` for running one of the board's helper variables
* :doc:`setenv<../setenv>` for setting the variables by hand
* :doc:`reset<../reset>` for the only way to let this command run again
