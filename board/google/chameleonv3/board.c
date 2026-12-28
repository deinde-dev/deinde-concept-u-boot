// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright 2022 Google LLC
 */

#include <env.h>
#include <event.h>
#include <net.h>
#include <errno.h>
#include "mercury_aa1.h"

static int chameleonv3_set_mac(void)
{
	u8 mac[ARP_HLEN];
	int res;

	if (env_get("ethaddr"))
		return 0;

	res = mercury_aa1_read_mac(mac);
	if (res) {
		printf("couldn't read mac address: %s\n", errno_str(res));
		return 0;
	}

	if (is_valid_ethaddr(mac))
		eth_env_set_enetaddr("ethaddr", mac);

	return 0;
}
EVENT_SPY_SIMPLE(EVT_MISC_INIT_R, chameleonv3_set_mac);
