// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <net.h>

#if IS_ENABLED(CONFIG_IPV6)
U_BOOT_CMD_GETOPT(tftpsrv, 3, 1, do_tftpsrv,
		  "act as a TFTP server and receive the first file",
		  "[loadAddress] [-ipv6]\n"
		  "Listen for an incoming TFTP transfer and receive a file into memory.\n"
		  "The transfer is aborted if a transfer has not been started after\n"
		  "about 50 seconds or if Ctrl-C is pressed.");
#else
U_BOOT_CMD_NOOPTS(tftpsrv, 2, 1, do_tftpsrv,
		  "act as a TFTP server and receive the first file",
		  "[loadAddress]\n"
		  "Listen for an incoming TFTP transfer and receive a file into memory.\n"
		  "The transfer is aborted if a transfer has not been started after\n"
		  "about 50 seconds or if Ctrl-C is pressed.");
#endif
