// SPDX-License-Identifier: GPL-2.0+
/*
 * RK3399 support for MON, the secure monitor
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 *
 * mon_board_init() and the registers it uses are based on secure_sgrf_init()
 * in plat/rockchip/rk3399/drivers/secure/ of TF-A. Starting and stopping the
 * CPUs is based on cpus_power_domain_on() and cpus_power_domain_off() in
 * plat/rockchip/rk3399/drivers/pmu/ and on cci_enable_snoop_dvm_reqs() in
 * drivers/arm/cci/ of TF-A. TF-A is under the BSD-3-Clause licence:
 *
 * Copyright (c) 2016-2019, ARM Limited and Contributors. All rights reserved.
 */

#include <errno.h>
#include <asm/io.h>
#include <asm/mon.h>
#include <asm/psci.h>
#include <asm/secure.h>
#include <asm/system.h>
#include <asm/arch-rockchip/cru_rk3399.h>
#include <linux/bitops.h>
#include <linux/build_bug.h>

#define RK3399_CCI_BASE		0xffb00000
#define RK3399_CRU_BASE		0xff760000
#define RK3399_PMU_BASE		0xff310000
#define RK3399_SGRF_BASE	0xff330000

/*
 * Value which starts a first global reset when written to the CRU, as used in
 * drivers/sysreset/sysreset_rockchip.c
 */
#define GLB_SRST_FST_VALUE	0xfdb9

/* Secure GRF registers which say which masters and slaves are secure */
#define SGRF_SOC_CON(n)		(0xe00c + ((n) - 3) * 4)
#define SGRF_PMU_SLV_CON(n)	(0xc240 + (n) * 4)
#define SGRF_SLV_SECURE_CON(n)	(0xe3c0 + (n) * 4)

/* The top 16 bits of each register are a write mask for the bottom 16 */
#define SGRF_WMSK		0xffff0000

/*
 * Address at which a CPU starts when it is powered on, in units of 64KB. MON
 * sets this to its own entry point
 */
#define SGRF_CPU_BOOT_ADDR	0xc004
#define CPU_BOOT_ADDR_SHIFT	16

/* PMU registers which control the power to each CPU */
#define PMU_PWRDN_CON		0x14	/* set a bit to power off a domain */
#define PMU_PWRDN_ST		0x18	/* a bit is set if a domain is off */
#define PMU_CORE_PWR_ST		0x7c	/* which CPUs are waiting */
#define PMU_CORE_PM_CON(cpu)	(0xc0 + (cpu) * 4)

/*
 * Bits in PMU_CORE_PM_CON: power off when the CPU waits for an interrupt,
 * and power it on again
 */
#define CORE_PM_EN		BIT(0)
#define CORE_PM_SFT_WAKEUP_EN	BIT(3)

/*
 * Bits in PMU_CORE_PWR_ST which show that a CPU is waiting for an event or an
 * interrupt, for the little cluster (CPUs 0-3) and the big one (4 and 5)
 */
#define CLSTL_CPU_WFE(n)	BIT(2 + (n))
#define CLSTL_CPU_WFI(n)	BIT(6 + (n))
#define CLSTB_CPU_WFE(n)	BIT(12 + (n))
#define CLSTB_CPU_WFI(n)	BIT(16 + (n))
#define CLSTL_CPUS		4

/*
 * CCI-500 registers. The interconnect only keeps the clusters coherent with
 * each other once snoops and DVM messages are enabled for each one
 */
#define CCI_STATUS		0xc
#define CCI_CHANGE_PENDING	BIT(0)
#define CCI_SNOOP_CTRL(cluster)	(0x1000 + (cluster) * 0x1000)
#define CCI_SNOOP_EN		BIT(0)
#define CCI_DVM_EN		BIT(1)

/* Number of times to check the PMU before giving up */
#define PMU_LOOPS		100000

/*
 * How each CPU is powered off: either its power domain is switched off
 * directly, or it is powered off by the PMU when it waits for an interrupt.
 * CPU_ON must use the same method to power it on again
 */
enum cpu_pwr_mode {
	CPU_PWR_DOMAIN,
	CPU_PWR_WFI,
};

static u8 cpu_pwr_mode[CONFIG_MON_CPUS];

static bool pd_is_on(void __iomem *pmu, int cpu)
{
	return !(readl(pmu + PMU_PWRDN_ST) & BIT(cpu));
}

/**
 * pd_set() - Switch the power domain of a CPU on or off
 *
 * @pmu: PMU registers
 * @cpu: CPU number, which is also the number of its power domain
 * @on: true to power it on, false to power it off
 * Return: 0 if OK, -ETIMEDOUT if the domain did not change
 */
static int pd_set(void __iomem *pmu, int cpu, bool on)
{
	int i;

	if (on)
		clrbits_le32(pmu + PMU_PWRDN_CON, BIT(cpu));
	else
		setbits_le32(pmu + PMU_PWRDN_CON, BIT(cpu));
	dsb();
	for (i = 0; i < PMU_LOOPS; i++) {
		if (pd_is_on(pmu, cpu) == on)
			return 0;
	}

	return -ETIMEDOUT;
}

/**
 * cpu_is_waiting() - Check whether a CPU is waiting for an event or interrupt
 *
 * @pmu: PMU registers
 * @cpu: CPU number
 * Return: true if it is waiting, so that it can be powered off
 */
static bool cpu_is_waiting(void __iomem *pmu, int cpu)
{
	u32 mask;
	int i;

	if (cpu < CLSTL_CPUS)
		mask = CLSTL_CPU_WFE(cpu) | CLSTL_CPU_WFI(cpu);
	else
		mask = CLSTB_CPU_WFE(cpu - CLSTL_CPUS) |
			CLSTB_CPU_WFI(cpu - CLSTL_CPUS);
	for (i = 0; i < PMU_LOOPS; i++) {
		if (readl(pmu + PMU_CORE_PWR_ST) & mask)
			return true;
	}

	return false;
}

/**
 * cci_enable() - Bring a cluster into coherency with the rest of the SoC
 *
 * @cpu: CPU number of a CPU in the cluster
 */
static void cci_enable(int cpu)
{
	void __iomem *cci = (void __iomem *)RK3399_CCI_BASE;
	int cluster = cpu < CLSTL_CPUS ? 0 : 1;

	writel(CCI_SNOOP_EN | CCI_DVM_EN, cci + CCI_SNOOP_CTRL(cluster));
	dsb();
	while (readl(cci + CCI_STATUS) & CCI_CHANGE_PENDING)
		;
}

/**
 * cpus_init() - Set up the CPUs so that CPU_ON can start them
 *
 * Point the CPUs at MON's entry point and power off all but the boot CPU,
 * which are waiting in the boot ROM. This follows plat_rockchip_pmu_init() in
 * TF-A
 */
static void cpus_init(void)
{
	void __iomem *sgrf = (void __iomem *)RK3399_SGRF_BASE;
	void __iomem *pmu = (void __iomem *)RK3399_PMU_BASE;
	int boot_cpu = mon_cpu_index(read_mpidr());
	int cpu;

	/* The boot address is in units of 64KB */
	BUILD_BUG_ON(CONFIG_MON_TEXT_BASE & (BIT(CPU_BOOT_ADDR_SHIFT) - 1));
	writel(SGRF_WMSK | CONFIG_MON_TEXT_BASE >> CPU_BOOT_ADDR_SHIFT,
	       sgrf + SGRF_CPU_BOOT_ADDR);
	cci_enable(boot_cpu);

	for (cpu = 0; cpu < CONFIG_MON_CPUS; cpu++) {
		if (cpu == boot_cpu || !pd_is_on(pmu, cpu))
			continue;
		if (!cpu_is_waiting(pmu, cpu))
			continue;
		writel(0, pmu + PMU_CORE_PM_CON(cpu));
		pd_set(pmu, cpu, false);
	}
}

int mon_board_cpu_on(int cpu)
{
	void __iomem *pmu = (void __iomem *)RK3399_PMU_BASE;
	int i;

	if (cpu_pwr_mode[cpu] == CPU_PWR_DOMAIN) {
		writel(0, pmu + PMU_CORE_PM_CON(cpu));
		if (pd_is_on(pmu, cpu)) {
			int ret = pd_set(pmu, cpu, false);

			if (ret)
				return ret;
		}

		return pd_set(pmu, cpu, true);
	}

	/*
	 * The PMU powers the CPU off once it waits for an interrupt at the
	 * end of CPU_OFF. MON marks the CPU as off just before that, so wait
	 * for the power to go before asking the PMU to bring it back
	 */
	for (i = 0; i < PMU_LOOPS && pd_is_on(pmu, cpu); i++)
		;
	if (pd_is_on(pmu, cpu))
		return -EBUSY;
	writel(CORE_PM_SFT_WAKEUP_EN, pmu + PMU_CORE_PM_CON(cpu));
	dsb();

	return 0;
}

void mon_board_cpu_up(int cpu)
{
	void __iomem *pmu = (void __iomem *)RK3399_PMU_BASE;

	writel(0, pmu + PMU_CORE_PM_CON(cpu));
	cci_enable(cpu);
}

int mon_board_cpu_off(int cpu)
{
	void __iomem *pmu = (void __iomem *)RK3399_PMU_BASE;

	cpu_pwr_mode[cpu] = CPU_PWR_WFI;
	writel(CORE_PM_EN, pmu + PMU_CORE_PM_CON(cpu));
	dsb();

	return 0;
}

/*
 * mon_board_init() - Let the non-secure side reach the whole SoC
 *
 * Out of reset, many bus masters and slaves are secure-only, so U-Boot proper
 * and the OS, which run in the non-secure state, cannot use them
 */
void mon_board_init(void)
{
	void __iomem *sgrf = (void __iomem *)RK3399_SGRF_BASE;
	int i;

	for (i = 5; i <= 7; i++)
		writel(SGRF_WMSK | 0xffff, sgrf + SGRF_SOC_CON(i));
	for (i = 0; i <= 1; i++)
		writel(SGRF_WMSK, sgrf + SGRF_PMU_SLV_CON(i));
	for (i = 0; i <= 4; i++)
		writel(SGRF_WMSK, sgrf + SGRF_SLV_SECURE_CON(i));
	cpus_init();
}

void __secure __noreturn psci_system_reset(void)
{
	struct rockchip_cru *cru = (struct rockchip_cru *)RK3399_CRU_BASE;

	writel(GLB_SRST_FST_VALUE, &cru->glb_srst_fst_value);
	while (1)
		;
}
