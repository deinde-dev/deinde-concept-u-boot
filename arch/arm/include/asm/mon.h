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

/**
 * mon_gic_init_cpu() - Set up the interrupt controller for this CPU
 *
 * This wakes the CPU's redistributor and lets the lower exception levels use
 * the GIC's system registers. The distributor must already be set up
 */
void mon_gic_init_cpu(void);

#endif /* __ASSEMBLY__ */

#endif
