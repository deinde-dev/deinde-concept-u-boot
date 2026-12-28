// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Brivo Inc.
 */

#include <env.h>
#include <event.h>
#include <net-common.h>
#include <asm/io.h>

#define SYSCTRL_SEC_STATUS_REG18	0xfe010348

static int vim1s_set_mac(void)
{
	/* This procedure copied from Khadas's downstream fork */
	u32 val = readl(SYSCTRL_SEC_STATUS_REG18);
	unsigned char addr[ARP_HLEN] = {
		0x02,
		0xad,
		val >> 24,
		0x01,
		(val >> 8) & 0xff,
		val & 0xff,
	};

	return eth_env_set_enetaddr("ethaddr", addr);
}
EVENT_SPY_SIMPLE(EVT_MISC_INIT_R, vim1s_set_mac);
