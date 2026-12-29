.. SPDX-License-Identifier: GPL-2.0+

CFG settings
============

Some settings are still made with C preprocessor macros in a board or SoC
header file, rather than in Kconfig or the devicetree. See
:doc:`system_configuration` for when this is appropriate. Most of these macros
have the ``CFG_`` prefix. This page describes the ones in common use.

Where a driver provides a default, a board only needs to define the macro to
change it.

Memory
------

CFG_SYS_INIT_RAM_ADDR
    Start address of the memory used for the initial data and stack. This
    must be writable memory which works without special initialisation, so it
    cannot be normal RAM, which only becomes available once the memory
    controller has been programmed. On MPC8xx, for example, this is the
    internal memory of the CPU (IMMR).

CFG_PRAM
    Number of KiB of 'protected RAM' to reserve at the top of memory, which
    U-Boot does not overwrite. The board must also select CONFIG_PRAM, as
    otherwise this setting is ignored. The ``pram`` environment variable overrides
    this. The board-info structure still shows the full amount of RAM. When
    pRAM is reserved, U-Boot sets the ``mem`` environment variable to the
    remaining RAM, in a form which can be passed to Linux, for example::

        env set bootargs ... mem=\${mem}

    Linux then leaves this memory alone too, so it is not affected by
    reboots. If the board detects the RAM size automatically, the memory test
    must be non-destructive.

Freescale / NXP SoCs
--------------------

CFG_SYS_CCSRBAR
    Virtual address of CCSR. On a 32-bit build this is typically the same as
    CONFIG_SYS_CCSRBAR_DEFAULT.

CFG_SYS_CCSRBAR_PHYS
    Physical address of CCSR. CCSR can be relocated to a new physical address,
    for example on 36-bit builds; this is then that address. Otherwise it is
    the same as CONFIG_SYS_CCSRBAR_DEFAULT. Define it from the ``_HIGH`` and
    ``_LOW`` values::

        #define CFG_SYS_CCSRBAR_PHYS ((CFG_SYS_CCSRBAR_PHYS_HIGH * 1ull) << 32 | \
                                      CFG_SYS_CCSRBAR_PHYS_LOW)

CFG_SYS_CCSRBAR_PHYS_HIGH
    Bits 33-36 of CFG_SYS_CCSRBAR_PHYS, typically 0 for a 32-bit build or 0xf
    for a 36-bit build. This is used in assembly code, so it must not contain
    typecasts or integer-size suffixes such as ``ULL``.

CFG_SYS_CCSRBAR_PHYS_LOW
    Lower 32 bits of CFG_SYS_CCSRBAR_PHYS, with the same restrictions as
    CFG_SYS_CCSRBAR_PHYS_HIGH.

CFG_SYS_FSL_DDR_ADDR
    Base address of the Freescale DDR controller's registers.

CFG_SYS_FSL_DDR_SDRAM_BASE_PHY
    Physical address of the memory as seen by the DDR controllers. This is the
    same as CFG_SYS_DDR_SDRAM_BASE on all PowerPC SoCs, but may differ on ARM
    SoCs.

CFG_SYS_SRIOn_MEM_VIRT, CFG_SYS_SRIOn_MEM_PHYS, CFG_SYS_SRIOn_MEM_SIZE
    Virtual address, physical address and size of the memory region of Serial
    RapidIO port 'n'.

COUNTER_FREQUENCY_REAL
    Frequency of the generic-timer clock source, on Layerscape SoCs where this
    differs from CONFIG_COUNTER_FREQUENCY and can only be determined at run
    time.

ARM
---

CFG_SYS_EXCEPTION_VECTORS_HIGH
    Use the high exception vectors of the ARM core, i.e. do not clear the V bit
    of the c1 register of CP15.

CFG_SYS_PL310_BASE
    Physical base address of the PL310 cache controller's registers.

Serial ports
------------

CFG_PL011_CLOCK
    Clock speed of the AMBA PrimeCell PL011 UARTs.

CFG_PL01x_PORTS
    List of base addresses of the AMBA PrimeCell PL010 or PL011 UARTs on the
    board.

Watchdog
--------

CFG_SYS_WATCHDOG_FREQ
    On PowerPC and M68K boards with a watchdog, the timer interrupt
    handler calls schedule() every CFG_SYS_WATCHDOG_FREQ interrupts. The
    default is CONFIG_SYS_HZ / 2, i.e. 500. A value of 0 stops the timer
    interrupt from doing this.

Networking
----------

CFG_BOOTP_ID_CACHE_SIZE
    BOOTP packets are identified by a 32-bit ID. The server copies the ID from
    the client's request to its response, so U-Boot can tell whether an
    incoming response is for it. Some servers check that an address is not in
    use before handing it out, usually with an ARP ping, and so take up to a
    few hundred milliseconds to respond. Network congestion can add to this.
    If the response takes too long, U-Boot retransmits the request. To still
    accept earlier responses after this, the BOOTP client keeps a small cache
    of IDs. This sets its size. The default is 4, i.e. the IDs of up to four
    outstanding requests. Increase it to accept offers in networks with
    unusually high latency.

CFG_SYS_DAVINCI_EMAC_PHY_COUNT
    Number of PHYs on the DaVinci EMAC. The default is 3.

FDT_SEQ_MACADDR_FROM_ENV
    Fix up the devicetree with MAC addresses taken in order from the
    environment variables. This assumes that unusable Ethernet nodes are
    either absent from the devicetree or have status "disabled".

SPI
---

CFG_SYS_SPI_MXC_WAIT
    Time to wait for a transfer to complete on the MXC SPI controller. The
    default is CONFIG_SYS_HZ / 100, i.e. 10ms.

USB DFU
-------

DFU_DEFAULT_POLL_TIMEOUT
    Poll timeout in milliseconds which the device sends to the host. The host
    must wait this long before sending another DFU_GET_STATUS request. The
    default is 0.

DFU_MANIFEST_POLL_TIMEOUT
    Poll timeout in milliseconds which the device sends to the host on
    entering the dfuMANIFEST state. The host waits this long before sending
    another request. The default is DFU_DEFAULT_POLL_TIMEOUT.

FPGA
----

CFG_FPGA_DELAY
    A function which provides delays in the FPGA configuration driver.

CFG_SYS_FPGA_CHECK_ERROR
    Check for configuration errors while loading an FPGA bitfile. For example,
    abort a Virtex II configuration if the INIT_B line goes low, which
    indicates a CRC error.

CFG_SYS_FPGA_WAIT_INIT
    Maximum time to wait for the INIT_B line to de-assert after PROG_B has been
    de-asserted during a Virtex II configuration. The default is 500ms.

CFG_SYS_FPGA_WAIT_BUSY
    Maximum time to wait for BUSY to de-assert during a Virtex II
    configuration. The default is 5ms.

CFG_SYS_FPGA_WAIT_CONFIG
    Time to wait after configuring a Virtex II. The default is 200ms.

NAND in SPL
-----------

The size and behaviour of the NAND from which SPL reads U-Boot is set by
Kconfig options such as CONFIG_SYS_NAND_PAGE_SIZE, together with:

CFG_SYS_NAND_ECCPOS, CFG_SYS_NAND_ECCSIZE, CFG_SYS_NAND_ECCBYTES
    Positions of the ECC bytes in the out-of-band area, the number of data
    bytes per ECC step and the number of ECC bytes per step.

CFG_SYS_NAND_U_BOOT_DST
    Address in memory to load U-Boot to.

CFG_SYS_NAND_U_BOOT_SIZE
    Size of the image to load.

CFG_SYS_NAND_U_BOOT_START
    Entry point in the loaded image to jump to.
