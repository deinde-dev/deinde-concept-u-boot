// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <console.h>
#include <dm.h>
#include <env.h>
#include <net.h>
#include <time.h>
#include <asm/eth.h>
#include <net/wol.h>
#include <dm/test.h>
#include <test/ut.h>

static int dm_test_wol_magic(struct unit_test_state *uts)
{
	static const u8 mac[] = { 2, 3, 4, 5, 6, 7 };
	u8 packet[sizeof(struct wol_hdr) + WOL_PASSWORD_6B + 1];
	struct wol_hdr *wol = (void *)(packet + 1);
	int i;

	memset(wol->wol_sync, WOL_SYNC_BYTE, WOL_SYNC_COUNT);
	for (i = 0; i < WOL_MAC_REPETITIONS; i++)
		memcpy(wol->wol_dest + i * ARP_HLEN, mac, ARP_HLEN);

	ut_assert(wol_check_magic(wol, sizeof(*wol), mac));
	for (i = 0; i < sizeof(*wol); i++)
		ut_assert(!wol_check_magic(wol, i, mac));
	for (i = 0; i < sizeof(*wol); i++) {
		packet[i + 1] ^= 1;
		ut_assert(!wol_check_magic(wol, sizeof(*wol), mac));
		packet[i + 1] ^= 1;
	}

	return 0;
}

DM_TEST(dm_test_wol_magic, 0);

static int wol_password_check(struct unit_test_state *uts)
{
	u8 packet[sizeof(struct wol_hdr) + WOL_PASSWORD_6B + 1] = {};
	struct wol_hdr *wol = (void *)(packet + 1);
	int i;

	for (i = 0; i < WOL_PASSWORD_6B; i++)
		wol->wol_passwd[i] = i + 1;
	ut_assertok(env_set("wolpassword", "keep"));
	wol_save_password(wol, sizeof(*wol));
	ut_asserteq_str("keep", env_get("wolpassword"));
	wol_save_password(wol, sizeof(*wol) + 3);
	ut_asserteq_str("keep", env_get("wolpassword"));
	wol_save_password(wol, sizeof(*wol) + WOL_PASSWORD_4B);
	ut_asserteq_str("1.2.3.4", env_get("wolpassword"));
	wol_save_password(wol, sizeof(*wol) + WOL_PASSWORD_6B);
	ut_asserteq_str("01:02:03:04:05:06", env_get("wolpassword"));
	/* Passwords are not MAC-address variables with write-once semantics. */
	ut_assertok(env_set("wolpassword", "02:00:00:00:00:01"));
	wol_save_password(wol, sizeof(*wol) + WOL_PASSWORD_6B);
	ut_asserteq_str("01:02:03:04:05:06", env_get("wolpassword"));

	return 0;
}

static int dm_test_wol_password(struct unit_test_state *uts)
{
	const char *value = env_get("wolpassword");
	char *saved = value ? strdup(value) : NULL;
	int ret;

	if (value)
		ut_assertnonnull(saved);
	ret = wol_password_check(uts);
	env_set("wolpassword", saved);
	free(saved);

	return ret;
}

DM_TEST(dm_test_wol_password, 0);

static int dm_test_wol_args(struct unit_test_state *uts)
{
	const char * const commands[] = {
		"wol", "wol ''", "wol -1", "wol abc", "wol 1x", "wol 0x10",
		"wol 18446744073709551616", "wol 18446744073709552",
		"wol 999999999999999999999999999999999", "wol 1 extra",
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(commands); i++)
		ut_assert(run_command(commands[i], 0));

	return 0;
}

DM_TEST(dm_test_wol_args, UTF_CONSOLE);

#if IS_ENABLED(CONFIG_NET_LEGACY)

/* Ethernet device the command tests use */
#define WOL_ETHACT	"eth@10002000"

/* Timeout the tests give the command, in seconds */
#define WOL_SECONDS	2

/* UDP port the magic packet is sent to */
#define WOL_UDP_PORT	9

/* Value left in $wolpassword, to show whether a packet overwrites it */
#define WOL_KEEP	"keep"

/* Password the magic packet carries, as wol_save_password() reports it */
#define WOL_PASSWORD	"01:02:03:04:05:06"

/**
 * enum wol_kind - packet the emulated host sends
 *
 * @WOL_NONE: nothing at all, so the command waits for its timeout
 * @WOL_ETHER: a magic packet of EtherType 0x0842
 * @WOL_ETHER_PASSWORD: the same, carrying a six-byte password
 * @WOL_UDP: a magic packet in a UDP datagram, also carrying a password
 * @WOL_BAD_MAC: an EtherType packet which repeats some other MAC address
 */
enum wol_kind {
	WOL_NONE,
	WOL_ETHER,
	WOL_ETHER_PASSWORD,
	WOL_UDP,
	WOL_BAD_MAC,
};

/**
 * struct wol_ctx - state shared with the receive handler
 *
 * @kind: packet to send on the first idle poll
 * @polls: number of times the handler has run
 * @ethact: value of $ethact before the test
 * @netretry: value of $netretry before the test
 * @wolpassword: value of $wolpassword before the test
 */
struct wol_ctx {
	enum wol_kind kind;
	int polls;
	char *ethact;
	char *netretry;
	char *wolpassword;
};

/**
 * wol_queue_packet() - hand a packet to the Ethernet device
 *
 * The magic bytes repeat net_ethaddr, which is the address the command looks
 * for, so that the test works whatever the device's address turns out to be.
 *
 * @dev: sandbox Ethernet device
 * @kind: packet to build
 * Return: 0 if queued, -ENOSPC if the device has no room for it
 */
static int wol_queue_packet(struct udevice *dev, enum wol_kind kind)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	bool udp = kind == WOL_UDP;
	struct ethernet_hdr *eth;
	struct ip_udp_hdr *ip;
	struct wol_hdr *wol;
	uint len = sizeof(*wol);
	uint wirelen;
	int i;

	if (priv->recv_packets >= PKTBUFSRX)
		return -ENOSPC;

	eth = (void *)priv->recv_packet_buffer[priv->recv_packets];
	memset(eth, '\0', PKTSIZE_ALIGN);
	memcpy(eth->et_dest, net_bcast_ethaddr, ARP_HLEN);
	memcpy(eth->et_src, priv->fake_host_hwaddr, ARP_HLEN);
	eth->et_protlen = htons(udp ? PROT_IP : PROT_WOL);

	ip = (void *)(eth + 1);
	wol = udp ? (void *)(ip + 1) : (void *)(eth + 1);
	memset(wol->wol_sync, WOL_SYNC_BYTE, WOL_SYNC_COUNT);
	for (i = 0; i < WOL_MAC_REPETITIONS; i++)
		memcpy(wol->wol_dest + i * ARP_HLEN, net_ethaddr, ARP_HLEN);
	if (kind == WOL_BAD_MAC)
		wol->wol_dest[0] ^= 1;
	if (kind == WOL_ETHER_PASSWORD || udp) {
		for (i = 0; i < WOL_PASSWORD_6B; i++)
			wol->wol_passwd[i] = i + 1;
		len += WOL_PASSWORD_6B;
	}
	wirelen = ETHER_HDR_SIZE + len;

	if (udp) {
		ip->ip_hl_v = 0x45;
		ip->ip_len = htons(IP_UDP_HDR_SIZE + len);
		ip->ip_ttl = 64;
		ip->ip_p = IPPROTO_UDP;
		ip->ip_src = string_to_ip("1.1.2.2");
		ip->ip_dst.s_addr = htonl(0xffffffff);
		ip->udp_src = htons(12345);
		ip->udp_dst = htons(WOL_UDP_PORT);
		ip->udp_len = htons(UDP_HDR_SIZE + len);
		ip->ip_sum = compute_ip_checksum(ip, IP_HDR_SIZE);
		wirelen += IP_UDP_HDR_SIZE;
	}
	priv->recv_packet_length[priv->recv_packets++] = wirelen;

	return 0;
}

/**
 * sb_wol_handler() - act as the host which sends the magic packet
 *
 * The command sends nothing, so there is no transmission to answer and this
 * runs on each idle poll instead. It sends its packet on the first poll.
 *
 * Where the test expects a timeout it then moves the sandbox clock past it,
 * rather than waiting two real seconds. Only such a test may move the clock:
 * eth_rx() polls once more after delivering a packet, and net_loop() looks for
 * a timeout after processing what it received, so an offset added on that poll
 * turns the success the loop has just recorded into a failure as soon as real
 * time crosses a millisecond — which cost 2 runs in 400.
 *
 * @dev: sandbox Ethernet device
 * Return: 0 if a packet was queued, -EAGAIN if not
 */
static int sb_wol_handler(struct udevice *dev)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct wol_ctx *ctx = priv->priv;

	if (!ctx->polls++ && ctx->kind != WOL_NONE)
		return wol_queue_packet(dev, ctx->kind);

	if (ctx->kind == WOL_NONE || ctx->kind == WOL_BAD_MAC)
		timer_test_add_offset(WOL_SECONDS * 1000);

	return -EAGAIN;
}

/**
 * wol_save() - keep a copy of an environment variable
 *
 * @name: variable to read
 * @copyp: returns a copy of its value, or NULL if it is not set
 * Return: 0 if OK, -ENOMEM if out of memory
 */
static int wol_save(const char *name, char **copyp)
{
	const char *value = env_get(name);

	*copyp = NULL;
	if (!value)
		return 0;
	*copyp = strdup(value);

	return *copyp ? 0 : -ENOMEM;
}

/**
 * wol_setup() - point the wol command at the emulated host
 *
 * @uts: test state
 * @ctx: handler state, which must live until wol_restore() is called
 * @kind: packet the host should send
 * Return: 0 if OK, 1 on failure
 */
static int wol_setup(struct unit_test_state *uts, struct wol_ctx *ctx,
		     enum wol_kind kind)
{
	memset(ctx, '\0', sizeof(*ctx));
	ctx->kind = kind;

	ut_assertok(wol_save("ethact", &ctx->ethact));
	ut_assertok(wol_save("netretry", &ctx->netretry));
	ut_assertok(wol_save("wolpassword", &ctx->wolpassword));

	sandbox_eth_set_rx_handler(0, sb_wol_handler);
	sandbox_eth_set_priv(0, ctx);
	ut_assertok(env_set("ethact", WOL_ETHACT));

	/* One timeout is enough; a retry would wait for the clock again */
	ut_assertok(env_set("netretry", "no"));
	ut_assertok(env_set("wolpassword", WOL_KEEP));

	return 0;
}

/**
 * wol_restore() - put back the receive handler and the environment
 *
 * @uts: test state
 * @ctx: handler state
 * Return: 0 if OK, 1 on failure
 */
static int wol_restore(struct unit_test_state *uts, struct wol_ctx *ctx)
{
	sandbox_eth_set_rx_handler(0, NULL);
	sandbox_eth_set_priv(0, NULL);
	ut_assertok(env_set("ethact", ctx->ethact));
	ut_assertok(env_set("netretry", ctx->netretry));
	ut_assertok(env_set("wolpassword", ctx->wolpassword));
	free(ctx->ethact);
	free(ctx->netretry);
	free(ctx->wolpassword);

	return 0;
}

/* A magic packet addressed to this board ends the wait */
static int dm_test_wol_cmd_base(struct unit_test_state *uts)
{
	struct wol_ctx ctx;

	ut_assertok(wol_setup(uts, &ctx, WOL_ETHER));
	ut_assertok(run_commandf("wol %d", WOL_SECONDS));
	ut_assert_console_end();

	/* The packet carries no password, so the variable is left alone */
	ut_asserteq_str(WOL_KEEP, env_get("wolpassword"));
	ut_assertok(wol_restore(uts, &ctx));

	return 0;
}
DM_TEST(dm_test_wol_cmd_base, UTF_SCAN_FDT);

/* A six-byte password in an Ethernet packet reaches the environment */
static int dm_test_wol_cmd_password(struct unit_test_state *uts)
{
	struct wol_ctx ctx;

	ut_assertok(wol_setup(uts, &ctx, WOL_ETHER_PASSWORD));
	ut_assertok(run_commandf("wol %d", WOL_SECONDS));
	ut_assert_console_end();
	ut_asserteq_str(WOL_PASSWORD, env_get("wolpassword"));
	ut_assertok(wol_restore(uts, &ctx));

	return 0;
}
DM_TEST(dm_test_wol_cmd_password, UTF_SCAN_FDT);

/* A magic packet in a UDP datagram works, but exports no password */
static int dm_test_wol_cmd_udp(struct unit_test_state *uts)
{
	struct wol_ctx ctx;

	ut_assertok(wol_setup(uts, &ctx, WOL_UDP));
	ut_assertok(run_commandf("wol %d", WOL_SECONDS));
	ut_assert_console_end();
	ut_asserteq_str(WOL_KEEP, env_get("wolpassword"));
	ut_assertok(wol_restore(uts, &ctx));

	return 0;
}
DM_TEST(dm_test_wol_cmd_udp, UTF_SCAN_FDT);

/* With nothing arriving the command gives up when its timeout expires */
static int dm_test_wol_cmd_timeout(struct unit_test_state *uts)
{
	struct wol_ctx ctx;

	ut_assertok(wol_setup(uts, &ctx, WOL_NONE));
	ut_asserteq(1, run_commandf("wol %d", WOL_SECONDS));
	ut_assert_console_end();
	ut_asserteq_str(WOL_KEEP, env_get("wolpassword"));
	ut_assertok(wol_restore(uts, &ctx));

	return 0;
}
DM_TEST(dm_test_wol_cmd_timeout, UTF_SCAN_FDT);

/* A magic packet for another board is ignored, so the command times out */
static int dm_test_wol_cmd_other(struct unit_test_state *uts)
{
	struct wol_ctx ctx;

	ut_assertok(wol_setup(uts, &ctx, WOL_BAD_MAC));
	ut_asserteq(1, run_commandf("wol %d", WOL_SECONDS));
	ut_assert_console_end();
	ut_asserteq_str(WOL_KEEP, env_get("wolpassword"));
	ut_assertok(wol_restore(uts, &ctx));

	return 0;
}
DM_TEST(dm_test_wol_cmd_other, UTF_SCAN_FDT);

/* A timeout of zero waits for ever, until Ctrl-C arrives */
static int dm_test_wol_cmd_cancel(struct unit_test_state *uts)
{
	struct wol_ctx ctx;
	int prev;

	ut_assertok(wol_setup(uts, &ctx, WOL_NONE));

	/* sandbox_serial_probe() turns the check off unless stdin is raw */
	prev = disable_ctrlc(0);
	console_in_puts("\x03");
	ut_asserteq(1, run_command("wol 0", 0));
	disable_ctrlc(prev);
	ut_assert(had_ctrlc());
	clear_ctrlc();

	ut_assert_nextline_empty();
	ut_assert_nextline("Abort");
	ut_assert_console_end();
	ut_assertok(wol_restore(uts, &ctx));

	return 0;
}
DM_TEST(dm_test_wol_cmd_cancel, UTF_SCAN_FDT);

#endif /* CONFIG_NET_LEGACY */
