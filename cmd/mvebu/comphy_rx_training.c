// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2017 Marvell International Ltd.
 *
 * SPDX-License-Identifier:	GPL-2.0
 */

#include <command.h>
#include <console.h>
#include <dm.h>
#include <fdtdec.h>
#include <dm/device-internal.h>
#include <mvebu/comphy.h>

int mvebu_comphy_rx_training_cmd(struct cmd_tbl *cmdtp, int flag, int argc,
				 char * const argv[])
{
	struct udevice *dev;
	struct uclass *uc;
	int ret, cp_index, comphy_index, i = 0;

	if (argc != 3)
		return CMD_RET_USAGE;

	cp_index = hextoul(argv[1], NULL);
	comphy_index = hextoul(argv[2], NULL);

	ret = uclass_get(UCLASS_MISC, &uc);
	if (ret) {
		printf("Couldn't find UCLASS_MISC\n");
		return CMD_RET_FAILURE;
	}

	uclass_foreach_dev(dev, uc) {
		if (!strncmp(dev->name, "comphy", strlen("comphy"))) {
			if (i == cp_index) {
				ret = comphy_rx_training(dev, comphy_index);
				if (ret) {
					printf("RX training failed (err=%d)\n",
					       ret);
					return CMD_RET_FAILURE;
				}

				return 0;
			}

			i++;
		}
	}

	printf("Couldn't find comphy %d\n", cp_index);

	return CMD_RET_FAILURE;
}

U_BOOT_CMD(
	mvebu_comphy_rx_training, 3, 0, mvebu_comphy_rx_training_cmd,
	"Run the COMPHY RX training sequence",
	"<cp id> <comphy id>\n"
	"\tcp id     - index of the CP, 0 or 1\n"
	"\tcomphy id - index of the COMPHY lane within that CP, 0 to 5"
);
