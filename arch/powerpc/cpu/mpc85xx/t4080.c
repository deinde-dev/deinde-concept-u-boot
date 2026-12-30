// SPDX-License-Identifier: GPL-2.0+
/*
 * Set-up for the T4080, a T4240 with only one cluster
 *
 * Copyright 2004,2007-2011 Freescale Semiconductor, Inc.
 */

#include <config.h>
#include <cpu_func.h>
#include <event.h>
#include <asm/io.h>
#include <asm/ppc.h>
#include <asm/processor.h>

/**
 * t4080_disable_cores() - Disable the parts of a T4240 which T4080 lacks
 *
 * This turns off the second cluster of cores, along with some peripherals. It
 * does nothing on other SoCs.
 *
 * Return: 0 (always)
 */
static int t4080_disable_cores(void)
{
	ccsr_rcpm_t *rcpm = (void __iomem *)(CFG_SYS_FSL_CORENET_RCPM_ADDR);
	ccsr_gur_t __iomem *gur = (void __iomem *)(CFG_SYS_MPC85xx_GUTS_ADDR);
	int i;

	if (SVR_SOC_VER(get_svr()) != SVR_T4080)
		return 0;

	setbits_be32(&gur->devdisr2, FSL_CORENET_DEVDISR2_DTSEC1_6 ||
		     FSL_CORENET_DEVDISR2_DTSEC1_9);
	setbits_be32(&gur->devdisr3, FSL_CORENET_DEVDISR3_PCIE3);
	setbits_be32(&gur->devdisr5, FSL_CORENET_DEVDISR5_DDR3);

	/* It needs SW to disable core4~7 as HW design sake on T4080 */
	for (i = 4; i < 8; i++)
		cpu_disable(i);

	/*
	 * request core4~7 into PH20 state, prior to entering PCL10 state, all
	 * cores in cluster should be placed in PH20 state.
	 */
	setbits_be32(&rcpm->pcph20setr, 0xf0);

	/* put the 2nd cluster into PCL10 state */
	setbits_be32(&rcpm->clpcl10setr, 1 << 1);

	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_EVENT_CONSOLE_READY, EVT_CONSOLE_READY,
		    t4080_disable_cores);
