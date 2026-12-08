// SPDX-License-Identifier: GPL-2.0+
/*
 * PSCI calls which MON provides to start and stop CPUs
 *
 * The OS starts each of the other CPUs with CPU_ON, giving the address at
 * which it should start. MON records this and asks the SoC to power on the
 * CPU, which then starts MON from its entry point. MON sees that it is not
 * the boot CPU, sets up the CPU and starts the OS at EL2 at that address.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <errno.h>
#include <asm/barriers.h>
#include <asm/mon.h>
#include <asm/psci.h>
#include <asm/secure.h>
#include <asm/system.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>

/* Affinity fields in MPIDR_EL1 */
#define MPIDR_AFF0		GENMASK(7, 0)
#define MPIDR_AFF1		GENMASK(15, 8)
#define MPIDR_AFF_HIGH		(GENMASK(23, 16) | GENMASK_ULL(39, 32))

/* Value which MIGRATE_INFO_TYPE returns when there is no trusted OS */
#define PSCI_TOS_NOT_PRESENT	2

/**
 * struct mon_cpu - State of each CPU
 *
 * @state: PSCI_AFFINITY_LEVEL_ON, _OFF or _ON_PENDING
 * @entry: Address at which the OS asked the CPU to start
 * @context: Value to pass to the OS in x0 when the CPU starts
 */
struct mon_cpu {
	u8 state;
	ulong entry;
	ulong context;
};

/*
 * MON runs with the data cache off, so CPUs see each other's changes to this
 * as soon as they make them
 */
static struct mon_cpu mon_cpus[CONFIG_MON_CPUS];

/*
 * Set once the boot CPU has set up MON, so that a CPU which starts at the
 * entry point after that knows that it is not the boot CPU. This must not be
 * in the BSS, since SPL does not clear that and memory keeps its value across
 * a reset
 */
int __section(".data") mon_running;

int mon_cpu_index(ulong mpidr)
{
	uint aff0 = FIELD_GET(MPIDR_AFF0, mpidr);
	uint aff1 = FIELD_GET(MPIDR_AFF1, mpidr);
	int cpu;

	if (mpidr & MPIDR_AFF_HIGH)
		return -1;
	if (CONFIG_MON_CPUS_PER_CLUSTER) {
		if (aff0 >= CONFIG_MON_CPUS_PER_CLUSTER)
			return -1;
		cpu = aff1 * CONFIG_MON_CPUS_PER_CLUSTER + aff0;
	} else {
		if (aff1)
			return -1;
		cpu = aff0;
	}
	if (cpu >= CONFIG_MON_CPUS)
		return -1;

	return cpu;
}

void mon_psci_init(void)
{
	int boot_cpu = mon_cpu_index(read_mpidr());
	int cpu;

	for (cpu = 0; cpu < CONFIG_MON_CPUS; cpu++)
		mon_cpus[cpu].state = cpu == boot_cpu ? PSCI_AFFINITY_LEVEL_ON :
			PSCI_AFFINITY_LEVEL_OFF;
	mon_running = 1;
	dsb();
}

__weak int mon_board_cpu_on(int cpu)
{
	return -ENOSYS;
}

__weak void mon_board_cpu_up(int cpu)
{
}

__weak int mon_board_cpu_off(int cpu)
{
	return -ENOSYS;
}

void __noreturn mon_secondary_main(void)
{
	int cpu = mon_cpu_index(read_mpidr());
	struct mon_cpu *mcpu;

	/* CPU_ON only starts CPUs which have a number */
	while (cpu < 0)
		wfi();
	mcpu = &mon_cpus[cpu];

	if (CONFIG_COUNTER_FREQUENCY)
		asm volatile("msr cntfrq_el0, %0"
			     : : "r" ((ulong)CONFIG_COUNTER_FREQUENCY));
	mon_gic_init_cpu();
	mon_board_cpu_up(cpu);
	mcpu->state = PSCI_AFFINITY_LEVEL_ON;
	dsb();

	armv8_switch_to_el2(mcpu->context, 0, 0, 0, mcpu->entry,
			    ES_TO_AARCH64);
}

s32 __secure psci_cpu_on_64(u32 __always_unused function_id, u64 mpidr,
			    u64 entry_point, u64 context_id)
{
	int cpu = mon_cpu_index(mpidr);
	struct mon_cpu *mcpu;
	int ret;

	if (cpu < 0)
		return ARM_PSCI_RET_INVAL;
	mcpu = &mon_cpus[cpu];
	if (mcpu->state == PSCI_AFFINITY_LEVEL_ON)
		return ARM_PSCI_RET_ALREADY_ON;
	if (mcpu->state == PSCI_AFFINITY_LEVEL_ON_PENDING)
		return ARM_PSCI_RET_ON_PENDING;

	mcpu->entry = entry_point;
	mcpu->context = context_id;
	mcpu->state = PSCI_AFFINITY_LEVEL_ON_PENDING;
	dsb();

	ret = mon_board_cpu_on(cpu);
	if (ret) {
		mcpu->state = PSCI_AFFINITY_LEVEL_OFF;
		return ret == -ENOSYS ? ARM_PSCI_RET_NI :
			ARM_PSCI_RET_INTERNAL_FAILURE;
	}

	return ARM_PSCI_RET_SUCCESS;
}

s32 __secure psci_cpu_on(u32 function_id, u32 mpidr, u32 entry_point,
			 u32 context_id)
{
	return psci_cpu_on_64(function_id, mpidr, entry_point, context_id);
}

s32 __secure psci_affinity_info_64(u32 __always_unused function_id,
				   u64 target_affinity,
				   u32 lowest_affinity_level)
{
	int cpu = mon_cpu_index(target_affinity);

	if (cpu < 0 || lowest_affinity_level)
		return ARM_PSCI_RET_INVAL;

	return mon_cpus[cpu].state;
}

s32 __secure psci_affinity_info(u32 function_id, u32 target_affinity,
				u32 lowest_affinity_level)
{
	return psci_affinity_info_64(function_id, target_affinity,
				     lowest_affinity_level);
}

u32 __secure psci_migrate_info_type(void)
{
	return PSCI_TOS_NOT_PRESENT;
}

s32 __secure psci_cpu_off(void)
{
	int cpu = mon_cpu_index(read_mpidr());
	int ret;

	ret = mon_board_cpu_off(cpu);
	if (ret)
		return ret == -ENOSYS ? ARM_PSCI_RET_NI : ARM_PSCI_RET_DENIED;
	mon_gic_cpu_off();
	mon_cpus[cpu].state = PSCI_AFFINITY_LEVEL_OFF;
	dsb();

	mon_cpu_power_down();
}
