// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <net.h>
#include <net/ncsi.h>

static int do_ncsi(struct cmd_tbl *cmdtp, int flag, int argc,
		   char *const argv[])
{
	struct net_lwip_ctx ctx = {};
	int ret;

	ret = net_lwip_start(&ctx, NET_LWIP_ADDR_ENV_FLEXIBLE);
	if (ret)
		return CMD_RET_FAILURE;

	if (!phy_interface_is_ncsi())
		ret = cmd_fail(0, "Device not configured for NC-SI\n");
	else if (!ncsi_active())
		ret = cmd_fail(0, "NC-SI configuration failed\n");
	else
		ret = CMD_RET_SUCCESS;
	net_lwip_stop(&ctx);

	return ret;
}

U_BOOT_CMD(ncsi, 1, 1, do_ncsi, "configure the NC-SI interface", "");
