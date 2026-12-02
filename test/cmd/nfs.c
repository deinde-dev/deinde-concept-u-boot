// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the nfs command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <env.h>
#include <mapmem.h>
#include <net.h>
#include <asm/eth.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>
#include "../../net/nfs.h"
#include "../../net/nfs-common.h"

/* Ethernet device used by the tests */
#define NFS_ETHACT	"eth@10002000"

/* Address sandbox starts with, which the command sends from */
#define NFS_OWN_IP	"192.0.2.1"

/* Address of the emulated server */
#define NFS_SERVER_IP	"192.0.2.2"

/* Another address the same emulated server answers on */
#define NFS_OTHER_IP	"192.0.2.3"

/* Ports the emulated portmapper hands out for the mount and NFS services */
#define NFS_MOUNT_PORT	635
#define NFS_SERVICE_PORT 2049

/* Directory the emulated server exports, and the file it holds */
#define NFS_DIR		"/export"
#define NFS_FILE	"image.bin"
#define NFS_PATH	NFS_DIR "/" NFS_FILE

/* Name of a file the emulated server does not have */
#define NFS_MISSING	"missing.bin"

/* Path the command makes up for itself, from the client address above */
#define NFS_DEFAULT_DIR	 "/nfsroot"
#define NFS_DEFAULT_FILE "C0000201.img"

/* Contents of the file, and its length */
#define NFS_DATA	"U-Boot nfs test file\n"
#define NFS_SIZE	((int)sizeof(NFS_DATA) - 1)

/* Address the tests load the file to */
#define NFS_ADDR	0x1000000

/* Size of a file long enough to need more than one read */
#define NFS_BIG_SIZE	1500

/* Length of the file handles the emulated server hands out */
#define NFS_TEST_FHSIZE	32

/* Number of words a file handle of that length occupies */
#define NFS_TEST_FHWORDS (NFS_TEST_FHSIZE / sizeof(u32))

/* Byte each handle is filled with, so that the two can be told apart */
#define NFS_DIR_FH_BYTE	 0x11
#define NFS_FILE_FH_BYTE 0x22

/*
 * Number of words rpc_add_credentials() writes before the arguments of a
 * mount or NFS call: an AUTH_UNIX credential of seven words and an AUTH_NONE
 * verifier of two
 */
#define NFS_CRED_WORDS	9

/* Word of a portmap GETPORT call holding the program being asked about */
#define NFS_PORTMAP_PROG 4

/**
 * struct nfs_ctx - state shared with the transmit handler
 *
 * @uts: test state, used by the ut_assert macros in the handler
 * @portmaps: number of GETPORT calls the portmapper has answered
 * @mounts: number of mount calls the server has seen
 * @umounts: number of unmount calls the server has seen
 * @lookups: number of lookup calls the server has seen
 * @reads: number of read calls the server has seen
 * @path: path the last mount call asked for
 * @fname: name the last lookup call asked for
 * @dir_fh_ok: true if the last lookup presented the handle the mount returned
 * @file_fh_ok: true if the last read presented the handle the lookup returned
 * @no_mount: refuse the mount call, as a server which does not export the
 *	directory would
 * @no_file: fail the lookup call, as a server without the file would
 * @data: bytes the server serves
 * @size: number of bytes in @data
 * @old_loadaddr: value of the loadaddr variable before the test, or NULL
 * @old_bootfile: value of the bootfile variable before the test, or NULL
 * @old_autostart: value of the autostart variable before the test, or NULL
 */
struct nfs_ctx {
	struct unit_test_state *uts;
	int portmaps;
	int mounts;
	int umounts;
	int lookups;
	int reads;
	char path[128];
	char fname[128];
	bool dir_fh_ok;
	bool file_fh_ok;
	bool no_mount;
	bool no_file;
	const u8 *data;
	int size;
	char *old_loadaddr;
	char *old_bootfile;
	char *old_autostart;
};

/* Buffer holding the file the multi-read test asks for */
static u8 nfs_big[NFS_BIG_SIZE];

/**
 * queue_reply() - hand an RPC reply to the client
 *
 * The reply comes from the port the call went to, so that a call sent to
 * either of the server's addresses is answered from that one.
 *
 * @dev: sandbox Ethernet device
 * @packet: packet U-Boot has just sent
 * @payload: RPC reply to send
 * @payload_len: number of bytes in @payload
 * Return: 0 if the reply was queued, -EAGAIN if there was no room
 */
static int queue_reply(struct udevice *dev, void *packet, const void *payload,
		       int payload_len)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct ethernet_hdr *eth = packet, *eth_recv;
	struct ip_udp_hdr *ip = packet + ETHER_HDR_SIZE, *ip_recv;

	/* Don't allow the buffer to overrun */
	if (priv->recv_packets >= PKTBUFSRX)
		return -EAGAIN;

	eth_recv = (void *)priv->recv_packet_buffer[priv->recv_packets];
	memcpy(eth_recv->et_dest, eth->et_src, ARP_HLEN);
	memcpy(eth_recv->et_src, priv->fake_host_hwaddr, ARP_HLEN);
	eth_recv->et_protlen = htons(PROT_IP);

	ip_recv = (void *)eth_recv + ETHER_HDR_SIZE;
	ip_recv->ip_hl_v = 0x45;
	ip_recv->ip_tos = 0;
	ip_recv->ip_len = htons(IP_UDP_HDR_SIZE + payload_len);
	ip_recv->ip_id = htons(1);
	ip_recv->ip_off = htons(IP_FLAGS_DFRAG);
	ip_recv->ip_ttl = 64;
	ip_recv->ip_p = IPPROTO_UDP;
	ip_recv->ip_sum = 0;
	ip_recv->ip_src = ip->ip_dst;
	ip_recv->ip_dst = ip->ip_src;
	ip_recv->ip_sum = compute_ip_checksum(ip_recv, IP_HDR_SIZE);
	ip_recv->udp_src = ip->udp_dst;
	ip_recv->udp_dst = ip->udp_src;
	ip_recv->udp_len = htons(UDP_HDR_SIZE + payload_len);
	ip_recv->udp_xsum = 0;

	memcpy((void *)ip_recv + IP_UDP_HDR_SIZE, payload, payload_len);

	priv->recv_packet_length[priv->recv_packets] =
		ETHER_HDR_SIZE + IP_UDP_HDR_SIZE + payload_len;
	++priv->recv_packets;

	return 0;
}

/**
 * start_reply() - fill in the header of an accepted RPC reply
 *
 * The transaction ID is copied from the call, since the client drops a reply
 * carrying any other. The reply status, the verifier and the accept status are
 * all zero, which says the call was accepted and ran.
 *
 * @reply: reply being built
 * @call: call being answered
 * Return: pointer to the first word of the results
 */
static u32 *start_reply(struct rpc_t *reply, const struct rpc_t *call)
{
	memset(reply, '\0', sizeof(*reply));
	reply->u.reply.id = call->u.call.id;
	reply->u.reply.type = htonl(MSG_REPLY);

	return reply->u.reply.data;
}

/**
 * add_handle() - add a file handle to a reply
 *
 * @p: position in the results, updated on return
 * @byte: byte to fill the handle with
 */
static void add_handle(u32 **p, int byte)
{
	u32 *ptr = *p;

	*ptr++ = htonl(NFS_TEST_FHSIZE);
	memset(ptr, byte, NFS_TEST_FHSIZE);
	*p = ptr + NFS_TEST_FHWORDS;
}

/**
 * check_handle() - see whether a call presents the handle it was given
 *
 * @data: arguments of the call, which begin with the handle
 * @byte: byte the expected handle is filled with
 * Return: true if the handle is the expected one
 */
static bool check_handle(const u32 *data, int byte)
{
	u8 expect[NFS_TEST_FHSIZE];

	memset(expect, byte, NFS_TEST_FHSIZE);

	return ntohl(data[0]) == NFS_TEST_FHSIZE &&
		!memcmp(&data[1], expect, NFS_TEST_FHSIZE);
}

/**
 * copy_string() - take a copy of a counted string in a call
 *
 * @dest: buffer to copy to
 * @size: number of bytes in @dest
 * @data: position in the call, which begins with the length of the string
 * Return: 0 if OK, -E2BIG if the string does not fit
 */
static int copy_string(char *dest, int size, const u32 *data)
{
	int len = ntohl(data[0]);

	if (len >= size)
		return -E2BIG;
	memcpy(dest, &data[1], len);
	dest[len] = '\0';

	return 0;
}

/**
 * serve_mount() - answer a call to the mount service
 *
 * A mount call returns the handle of the exported directory, or an error where
 * the test asks for one. An unmount call is answered with an empty reply,
 * which is all the client looks at.
 *
 * @ctx: handler state
 * @call: call being answered
 * @reply: reply being built
 * @proc: procedure the call names
 * Return: number of bytes in @reply, or -ve on error
 */
static int serve_mount(struct nfs_ctx *ctx, const struct rpc_t *call,
		       struct rpc_t *reply, int proc)
{
	const u32 *data = call->u.call.data + NFS_CRED_WORDS;
	u32 *p = start_reply(reply, call);

	switch (proc) {
	case MOUNT_ADDENTRY:
		if (copy_string(ctx->path, sizeof(ctx->path), data))
			return -E2BIG;
		++ctx->mounts;

		if (ctx->no_mount) {
			*p++ = htonl(NFSERR_ACCES);
			break;
		}
		*p++ = 0;		/* mountstat3: OK */
		add_handle(&p, NFS_DIR_FH_BYTE);
		break;

	case MOUNT_UMOUNTALL:
		++ctx->umounts;
		break;

	default:
		return -EPROTONOSUPPORT;
	}

	return (char *)p - (char *)reply;
}

/**
 * serve_nfs() - answer a call to the NFS service
 *
 * A lookup returns the handle of the file, or an error where the test asks for
 * one. A read returns as much of the file as the call asks for, and a read
 * which starts at the end of the file returns nothing, which is how the client
 * learns that the transfer is over.
 *
 * @ctx: handler state
 * @call: call being answered
 * @reply: reply being built
 * @proc: procedure the call names
 * Return: number of bytes in @reply, or -ve on error
 */
static int serve_nfs(struct nfs_ctx *ctx, const struct rpc_t *call,
		     struct rpc_t *reply, int proc)
{
	const u32 *data = call->u.call.data + NFS_CRED_WORDS;
	u32 *p = start_reply(reply, call);
	int offset, count, size;

	switch (proc) {
	case NFS3PROC_LOOKUP:
		ctx->dir_fh_ok = check_handle(data, NFS_DIR_FH_BYTE);
		if (copy_string(ctx->fname, sizeof(ctx->fname),
				data + 1 + NFS_TEST_FHWORDS))
			return -E2BIG;
		++ctx->lookups;

		if (ctx->no_file) {
			*p++ = htonl(NFSERR_NOENT);
			break;
		}
		*p++ = 0;		/* nfsstat3: OK */
		add_handle(&p, NFS_FILE_FH_BYTE);
		break;

	case NFS_READ:
		ctx->file_fh_ok = check_handle(data, NFS_FILE_FH_BYTE);

		/* the offset is 64-bit, of which only the lower half is used */
		offset = ntohl(data[2 + NFS_TEST_FHWORDS]);
		count = ntohl(data[3 + NFS_TEST_FHWORDS]);
		if (offset > ctx->size || count > NFS_READ_SIZE)
			return -EINVAL;
		size = min(ctx->size - offset, count);
		++ctx->reads;

		*p++ = 0;			/* nfsstat3: OK */
		*p++ = 0;			/* attributes_follow: no */
		*p++ = htonl(size);		/* count */
		*p++ = htonl(offset + size == ctx->size);	/* eof */
		*p++ = htonl(size);		/* length of the data */
		memcpy(p, ctx->data + offset, size);
		p += (size + sizeof(u32) - 1) / sizeof(u32);
		break;

	default:
		return -EPROTONOSUPPORT;
	}

	return (char *)p - (char *)reply;
}

/**
 * sb_nfs_tx() - act as a portmapper, a mount service and an NFS server
 *
 * @dev: sandbox Ethernet device
 * @packet: packet U-Boot has just sent
 * @len: length of @packet in bytes
 * Return: 0 if a reply was queued, -ve on error
 */
static int sb_nfs_tx(struct udevice *dev, void *packet, unsigned int len)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct nfs_ctx *ctx = priv->priv;
	struct ethernet_hdr *eth = packet;
	struct ip_udp_hdr *ip = packet + ETHER_HDR_SIZE;
	int hdr_len = ETHER_HDR_SIZE + IP_UDP_HDR_SIZE;
	struct rpc_t call, reply;
	int proc, reply_len;

	if (ntohs(eth->et_protlen) == PROT_ARP)
		return sandbox_eth_arp_req_to_reply(dev, packet, len);

	if (ntohs(eth->et_protlen) != PROT_IP || ip->ip_p != IPPROTO_UDP)
		return -EPROTONOSUPPORT;

	/* the call is not aligned within the packet, so work on a copy */
	if (len <= hdr_len || len - hdr_len > sizeof(call))
		return -EPROTONOSUPPORT;
	memset(&call, '\0', sizeof(call));
	memcpy(&call, packet + hdr_len, len - hdr_len);

	if (ntohl(call.u.call.type) != MSG_CALL)
		return -EPROTONOSUPPORT;

	proc = ntohl(call.u.call.proc);
	switch (ntohl(call.u.call.prog)) {
	case PROG_PORTMAP: {
		u32 *p = start_reply(&reply, &call);

		if (ntohs(ip->udp_dst) != SUNRPC_PORT ||
		    proc != PORTMAP_GETPORT)
			return -EPROTONOSUPPORT;

		/*
		 * A portmap call carries empty credentials of its own rather
		 * than those rpc_add_credentials() provides
		 */
		*p++ = htonl(ntohl(call.u.call.data[NFS_PORTMAP_PROG]) ==
			     PROG_MOUNT ? NFS_MOUNT_PORT : NFS_SERVICE_PORT);
		++ctx->portmaps;
		reply_len = (char *)p - (char *)&reply;
		break;
	}
	case PROG_MOUNT:
		if (ntohs(ip->udp_dst) != NFS_MOUNT_PORT)
			return -EPROTONOSUPPORT;
		reply_len = serve_mount(ctx, &call, &reply, proc);
		break;

	case PROG_NFS:
		if (ntohs(ip->udp_dst) != NFS_SERVICE_PORT)
			return -EPROTONOSUPPORT;
		reply_len = serve_nfs(ctx, &call, &reply, proc);
		break;

	default:
		return -EPROTONOSUPPORT;
	}
	if (reply_len < 0)
		return reply_len;

	return queue_reply(dev, packet, &reply, reply_len);
}

/**
 * save_var() - keep the value of a variable the test is about to change
 *
 * @uts: test state
 * @name: name of the variable
 * @copyp: returns a copy of the value, which restore_var() frees, or NULL
 *	where the variable is unset
 * Return: 0 if OK, 1 on failure
 */
static int save_var(struct unit_test_state *uts, const char *name,
		    char **copyp)
{
	const char *val = env_get(name);

	*copyp = NULL;
	if (val) {
		*copyp = strdup(val);
		ut_assertnonnull(*copyp);
	}

	return 0;
}

/**
 * restore_var() - put a variable back as save_var() found it
 *
 * @uts: test state
 * @name: name of the variable
 * @copyp: copy taken by save_var(), freed here
 * Return: 0 if OK, 1 on failure
 */
static int restore_var(struct unit_test_state *uts, const char *name,
		       char **copyp)
{
	ut_assertok(env_set(name, *copyp));
	free(*copyp);
	*copyp = NULL;

	return 0;
}

/**
 * nfs_setup() - point the command at the emulated server
 *
 * @uts: test state
 * @ctx: handler state, which must live until nfs_restore() is called
 * Return: 0 if OK, 1 on failure
 */
static int nfs_setup(struct unit_test_state *uts, struct nfs_ctx *ctx)
{
	ctx->data = (const u8 *)NFS_DATA;
	ctx->size = NFS_SIZE;

	sandbox_eth_set_tx_handler(0, sb_nfs_tx);
	sandbox_eth_set_priv(0, ctx);
	ut_assertok(env_set("ethact", NFS_ETHACT));

	/*
	 * The setenv command is used rather than env_set(), since on_ipaddr()
	 * and on_serverip() ignore a programmatic write and so net_ip and
	 * net_server_ip would keep their old values
	 */
	ut_assertok(run_command("setenv ipaddr " NFS_OWN_IP, 0));
	ut_assertok(run_command("setenv serverip " NFS_SERVER_IP, 0));

	/*
	 * Under test.py the environment comes from a file which earlier runs
	 * have written to, so none of these can be assumed to be unset, and
	 * each must go back as it was
	 */
	ut_assertok(save_var(uts, "bootfile", &ctx->old_bootfile));
	ut_assertok(save_var(uts, "loadaddr", &ctx->old_loadaddr));
	ut_assertok(save_var(uts, "autostart", &ctx->old_autostart));
	ut_assertok(env_set("bootfile", NULL));
	ut_assertok(env_set("loadaddr", NULL));
	ut_assertok(env_set("autostart", NULL));

	return 0;
}

/**
 * nfs_restore() - put back the environment and the transmit handler
 *
 * The filesize and fileaddr variables are left as the command set them, as
 * they would be after a transfer on a real board.
 *
 * @uts: test state
 * @ctx: handler state
 * Return: 0 if OK, 1 on failure
 */
static int nfs_restore(struct unit_test_state *uts, struct nfs_ctx *ctx)
{
	sandbox_eth_set_tx_handler(0, NULL);
	sandbox_eth_set_priv(0, NULL);
	ut_assertok(env_set("ethact", NULL));
	ut_assertok(run_command("setenv serverip", 0));
	ut_assertok(restore_var(uts, "bootfile", &ctx->old_bootfile));
	ut_assertok(restore_var(uts, "loadaddr", &ctx->old_loadaddr));
	ut_assertok(restore_var(uts, "autostart", &ctx->old_autostart));

	return 0;
}

/**
 * check_header() - check the lines the command prints before the transfer
 *
 * @uts: test state
 * @server: address the file is expected to come from
 * @path: path the file is expected to be read as
 * @addr: address the file is expected to be loaded to
 * Return: 0 if OK, 1 on failure
 */
static int check_header(struct unit_test_state *uts, const char *server,
			const char *path, ulong addr)
{
	ut_assert_nextline("Using %s device", NFS_ETHACT);
	ut_assert_nextline("File transfer via NFS from server %s; our IP address is %s",
			   server, NFS_OWN_IP);
	ut_assert_nextline("Filename '%s'.", path);
	ut_assert_nextline("Load address: 0x%lx", addr);

	return 0;
}

/**
 * check_transfer() - check the output the command produces for a transfer
 *
 * @uts: test state
 * @server: address the file is expected to come from
 * @path: path the file is expected to be read as
 * @addr: address the file is expected to be loaded to
 * @size: number of bytes the file is expected to hold
 * Return: 0 if OK, 1 on failure
 */
static int check_transfer(struct unit_test_state *uts, const char *server,
			  const char *path, ulong addr, int size)
{
	ut_assertok(check_header(uts, server, path, addr));

	/*
	 * The progress line starts with a star which the command backspaces
	 * over, and holds a hash for each 5KB of the file, so one here
	 */
	ut_assert_nextline("Loading: *\b#");
	ut_assert_nextline("done");
	ut_assert_nextline("Bytes transferred = %d (%x hex)", size, size);
	ut_assert_console_end();

	/* the file is available for the commands which follow */
	ut_asserteq(size, env_get_hex("filesize", 0));
	ut_asserteq(addr, env_get_hex("fileaddr", 0));

	return 0;
}

/* Load a file from the server named by the serverip variable */
static int cmd_test_nfs_base(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ut_assertok(run_commandf("nfs %x %s", NFS_ADDR, NFS_PATH));
	ut_assertok(check_transfer(uts, NFS_SERVER_IP, NFS_PATH, NFS_ADDR,
				   NFS_SIZE));

	/* the mount and NFS services are each looked up once */
	ut_asserteq(2, ctx.portmaps);
	ut_asserteq(1, ctx.mounts);
	ut_asserteq(1, ctx.lookups);
	ut_asserteq(1, ctx.umounts);

	/*
	 * two reads: one for the file and one which starts at the end of it
	 * and so returns nothing
	 */
	ut_asserteq(2, ctx.reads);

	/* the directory was mounted and the file looked up within it */
	ut_asserteq_str(NFS_DIR, ctx.path);
	ut_asserteq_str(NFS_FILE, ctx.fname);

	/* each handle the server returned was presented in the call after it */
	ut_asserteq(true, ctx.dir_fh_ok);
	ut_asserteq(true, ctx.file_fh_ok);

	ut_asserteq_mem(NFS_DATA, map_sysmem(NFS_ADDR, 0), NFS_SIZE);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_base, UTF_CONSOLE);

/* A file longer than one read arrives a read at a time, in order */
static int cmd_test_nfs_reads(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };
	int i;

	ut_assertok(nfs_setup(uts, &ctx));

	/* a pattern which shows up a read arriving out of order */
	for (i = 0; i < NFS_BIG_SIZE; i++)
		nfs_big[i] = i * 7 + 3;
	ctx.data = nfs_big;
	ctx.size = NFS_BIG_SIZE;

	ut_assertok(run_commandf("nfs %x %s", NFS_ADDR, NFS_PATH));
	ut_assertok(check_transfer(uts, NFS_SERVER_IP, NFS_PATH, NFS_ADDR,
				   NFS_BIG_SIZE));

	/* a read of 1KB, one for the remainder, and one which returns nothing */
	ut_asserteq(3, ctx.reads);

	ut_asserteq_mem(nfs_big, map_sysmem(NFS_ADDR, 0), NFS_BIG_SIZE);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_reads, UTF_CONSOLE);

/* The bootfile and loadaddr variables provide what the command line omits */
static int cmd_test_nfs_env(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ut_assertok(env_set("bootfile", NFS_PATH));
	ut_assertok(env_set_hex("loadaddr", NFS_ADDR));
	ut_assertok(run_command("nfs", 0));
	ut_assertok(check_transfer(uts, NFS_SERVER_IP, NFS_PATH, NFS_ADDR,
				   NFS_SIZE));

	ut_asserteq_str(NFS_FILE, ctx.fname);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_env, UTF_CONSOLE);

/* A path on its own is taken as the file, leaving the address to loadaddr */
static int cmd_test_nfs_name(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ut_assertok(env_set_hex("loadaddr", NFS_ADDR));
	ut_assertok(run_command("nfs " NFS_PATH, 0));
	ut_assertok(check_transfer(uts, NFS_SERVER_IP, NFS_PATH, NFS_ADDR,
				   NFS_SIZE));

	ut_asserteq_str(NFS_FILE, ctx.fname);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_name, UTF_CONSOLE);

/* With no path anywhere the command makes one up from the client address */
static int cmd_test_nfs_noname(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ut_assertok(run_commandf("nfs %x", NFS_ADDR));
	ut_assert_nextline("*** Warning: no boot file name; using '%s/%s'",
			   NFS_DEFAULT_DIR, NFS_DEFAULT_FILE);
	ut_assertok(check_transfer(uts, NFS_SERVER_IP,
				   NFS_DEFAULT_DIR "/" NFS_DEFAULT_FILE,
				   NFS_ADDR, NFS_SIZE));

	ut_asserteq_str(NFS_DEFAULT_DIR, ctx.path);
	ut_asserteq_str(NFS_DEFAULT_FILE, ctx.fname);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_noname, UTF_CONSOLE);

/* An address before the path overrides the server for that transfer */
static int cmd_test_nfs_server(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ut_assertok(run_commandf("nfs %x " NFS_OTHER_IP ":%s", NFS_ADDR,
				 NFS_PATH));
	ut_assertok(check_transfer(uts, NFS_OTHER_IP, NFS_PATH, NFS_ADDR,
				   NFS_SIZE));

	/* the serverip variable is left as it was */
	ut_asserteq_str(NFS_SERVER_IP, env_get("serverip"));
	ut_asserteq_str(NFS_FILE, ctx.fname);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_server, UTF_CONSOLE);

/* A file the server does not have ends the transfer with an error */
static int cmd_test_nfs_missing(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ctx.no_file = true;

	ut_asserteq(1, run_commandf("nfs %x %s/%s", NFS_ADDR, NFS_DIR,
				    NFS_MISSING));
	ut_assertok(check_header(uts, NFS_SERVER_IP, NFS_DIR "/" NFS_MISSING,
				 NFS_ADDR));

	/* the error arrives before the progress line is finished */
	ut_assert_nextline("Loading: *\b*** ERROR: File lookup fail");
	ut_assert_nextline_empty();
	ut_assert_nextline("done");
	ut_assert_console_end();

	/* the directory is mounted and unmounted, and nothing is read */
	ut_asserteq(1, ctx.mounts);
	ut_asserteq(1, ctx.lookups);
	ut_asserteq(1, ctx.umounts);
	ut_asserteq(0, ctx.reads);
	ut_asserteq_str(NFS_MISSING, ctx.fname);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_missing, UTF_CONSOLE);

/* A directory the server does not export stops the command at the mount */
static int cmd_test_nfs_nomount(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ctx.no_mount = true;

	ut_asserteq(1, run_commandf("nfs %x %s", NFS_ADDR, NFS_PATH));
	ut_assertok(check_header(uts, NFS_SERVER_IP, NFS_PATH, NFS_ADDR));
	ut_assert_nextline("Loading: *\b*** ERROR: Cannot mount");
	ut_assert_console_end();

	/* nothing was mounted, so the command does not try to unmount */
	ut_asserteq(1, ctx.mounts);
	ut_asserteq(0, ctx.umounts);
	ut_asserteq(0, ctx.lookups);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_nomount, UTF_CONSOLE);

/* Without a server address the command has nowhere to send its calls */
static int cmd_test_nfs_noserver(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	ut_assertok(nfs_setup(uts, &ctx));
	ut_assertok(run_command("setenv serverip", 0));

	ut_asserteq(1, run_commandf("nfs %x %s", NFS_ADDR, NFS_FILE));
	ut_assert_nextline("*** ERROR: `serverip' not set");
	ut_assert_console_end();

	/* the command never reached the network */
	ut_asserteq(0, ctx.portmaps);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_noserver, UTF_CONSOLE);

/**
 * check_usage() - check the usage message the command shows
 *
 * @uts: test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("nfs - boot image via network using NFS protocol");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("nfs [loadAddress] [[hostIPaddr:]bootfilename]");
	ut_assert_console_end();

	return 0;
}

/* The command takes at most two arguments */
static int cmd_test_nfs_usage(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	/* the server is attached, so a command which ran would load a file */
	ut_assertok(nfs_setup(uts, &ctx));

	ut_asserteq(1, run_commandf("nfs %x %s extra", NFS_ADDR, NFS_PATH));
	ut_assertok(check_usage(uts));

	ut_asserteq(0, ctx.portmaps);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_usage, UTF_CONSOLE);

/* An option is refused rather than being taken as a load address */
static int cmd_test_nfs_badopt(struct unit_test_state *uts)
{
	struct nfs_ctx ctx = { .uts = uts };

	/* the server is attached, so a command which ran would load a file */
	ut_assertok(nfs_setup(uts, &ctx));

	/* the option is refused only with CONFIG_CMD_ARG_CHECK */
	ut_asserteq(1, run_commandf("nfs -x %s", NFS_PATH));
	ut_assertok(check_usage(uts));

	ut_asserteq(0, ctx.portmaps);

	ut_assertok(nfs_restore(uts, &ctx));

	return 0;
}
CMD_TEST(cmd_test_nfs_badopt, UTF_CONSOLE);
