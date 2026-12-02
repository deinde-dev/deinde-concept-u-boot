// SPDX-License-Identifier: GPL-2.0+
/* Copyright (C) 2025 Linaro Ltd. */

#include <command.h>
#include <net.h>

#if IS_ENABLED(CONFIG_IPV6)
U_BOOT_CMD_GETOPT(nfs,	4,	1,	do_nfs,
		  "boot image via network using NFS protocol",
		  "[loadAddress] [[host:]bootfilename] [-ipv6]\n"
		  "Bracket IPv6 addresses: [IPv6address]:bootfilename"
		 );
#else
U_BOOT_CMD_NOOPTS(nfs,	3,	1,	do_nfs,
		  "boot image via network using NFS protocol",
		  "[loadAddress] [[host:]bootfilename]"
		 );
#endif

