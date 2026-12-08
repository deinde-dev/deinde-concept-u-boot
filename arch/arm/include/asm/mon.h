/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Interface between MON, the secure monitor, and U-Boot proper
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __ASM_MON_H
#define __ASM_MON_H

/*
 * Offset from the start of MON of the entry point which puts MON back in
 * charge of EL3. This is called at EL3 and returns, with only x9 and x10
 * changed
 */
#define MON_RECLAIM_OFFSET	4

/* Address of that entry point */
#define MON_RECLAIM_ADDR	(CONFIG_MON_TEXT_BASE + MON_RECLAIM_OFFSET)

#ifndef __ASSEMBLY__

#include <linux/compiler.h>
#include <linux/types.h>

/**
 * mon_cpu_index() - Get the number which MON uses for a CPU
 *
 * This matches psci_get_cpu_id(), so it selects the CPU's stack too
 *
 * @mpidr: Affinity value of the CPU, as in its MPIDR_EL1
 * Return: CPU number, or -1 if MON does not support a CPU with that value
 */
int mon_cpu_index(ulong mpidr);

/**
 * mon_gic_init_cpu() - Set up the interrupt controller for this CPU
 *
 * This wakes the CPU's redistributor and lets the lower exception levels use
 * the GIC's system registers. The distributor must already be set up
 */
void mon_gic_init_cpu(void);

/**
 * mon_gic_cpu_off() - Stop this CPU's use of the interrupt controller
 *
 * This is called before the CPU is powered down, so that its redistributor
 * can go to sleep
 */
void mon_gic_cpu_off(void);

/** mon_psci_init() - Set up the PSCI state, with only this CPU running */
void mon_psci_init(void);

/**
 * mon_secondary_main() - Start the OS on a CPU which CPU_ON has started
 *
 * This is called from the entry point of MON, with this CPU's stack set up
 */
void __noreturn mon_secondary_main(void);

/**
 * mon_cpu_power_down() - Leave coherency and wait for the power to go off
 *
 * This cleans and invalidates this CPU's level-1 data cache, takes the CPU
 * out of coherency and waits for an interrupt, which is when the SoC removes
 * the power
 */
void __noreturn mon_cpu_power_down(void);

/**
 * mon_board_init() - Set up the board before U-Boot proper starts
 *
 * Boards can provide this to set up parts of the SoC which only the secure
 * monitor can
 */
void mon_board_init(void);

/**
 * mon_board_cpu_on() - Power on a CPU
 *
 * The SoC provides this to support CPU_ON. The CPU must start at
 * CONFIG_MON_TEXT_BASE at EL3, as the boot CPU does. MON then finds that it
 * is not the boot CPU and calls mon_secondary_main()
 *
 * @cpu: CPU number, from mon_cpu_index()
 * Return: 0 if OK, -ENOSYS if not supported, other -ve value on error
 */
int mon_board_cpu_on(int cpu);

/**
 * mon_board_cpu_up() - Finish starting this CPU
 *
 * The SoC can provide this to undo anything which mon_board_cpu_on() set up
 * to start the CPU. It is called on the CPU which has started
 *
 * @cpu: CPU number, from mon_cpu_index()
 */
void mon_board_cpu_up(int cpu);

/**
 * mon_board_cpu_off() - Arrange for this CPU to be powered off
 *
 * The SoC provides this to support CPU_OFF. It must arrange for the power to
 * be removed once the CPU waits for an interrupt
 *
 * @cpu: CPU number, from mon_cpu_index()
 * Return: 0 if OK, -ENOSYS if not supported, other -ve value on error
 */
int mon_board_cpu_off(int cpu);

#endif /* __ASSEMBLY__ */

#endif
