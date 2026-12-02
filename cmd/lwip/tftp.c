// SPDX-License-Identifier: GPL-2.0+
/* Copyright (C) 2024-2025 Linaro Ltd. */

#include <command.h>
#include <net.h>

#if IS_ENABLED(CONFIG_IPV6)
U_BOOT_CMD_GETOPT(tftpboot, 4, 1, do_tftpb,
		  "boot image via network using TFTP protocol",
		  "[loadAddress] [[hostIPaddr:]bootfilename] [-ipv6]\n"
		  "IPv6 servers can also be specified as [IPv6address]:filename");
#else
U_BOOT_CMD_NOOPTS(tftpboot, 3, 1, do_tftpb,
		  "boot image via network using TFTP protocol",
		  "[loadAddress] [[hostIPaddr:]bootfilename]");
#endif
