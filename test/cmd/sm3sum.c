// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the sm3sum command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <env.h>
#include <errno.h>
#include <mapmem.h>
#include <linux/string.h>
#include <asm/global_data.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/*
 * Address of the data the tests hash. A board with no default load address
 * leaves CONFIG_SYS_LOAD_ADDR at 0 and qemu-arm-sbsa has no memory below 4GB,
 * so each test checks these against the start of memory.
 */
#define SM3_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0xf000)

/* Address the digest is stored at by the '*address' form */
#define SM3_DEST	((ulong)CONFIG_SYS_LOAD_ADDR + 0x11000)

/* Number of bytes hashed, all of them 'a' */
#define SM3_SIZE	4

/* SM3 of those four bytes, as a string and as the bytes which get stored */
static const char sm3_sum[] =
	"11b083a0736608cf52a8b4313bc693212a108458fcc05b5925dbb61b70701577";
static const u8 sm3_bytes[] = {
	0x11, 0xb0, 0x83, 0xa0, 0x73, 0x66, 0x08, 0xcf,
	0x52, 0xa8, 0xb4, 0x31, 0x3b, 0xc6, 0x93, 0x21,
	0x2a, 0x10, 0x84, 0x58, 0xfc, 0xc0, 0x5b, 0x59,
	0x25, 0xdb, 0xb6, 0x1b, 0x70, 0x70, 0x15, 0x77
};

/* SM3 of no bytes at all, which is what a count of zero gives */
static const char sm3_empty[] =
	"1ab21d8355cfa17f8e61194831e81a8f22bec8c728fefb747ed035eb5082aa2b";

/* Write the data which the digests above are taken over */
static void setup_data(void)
{
	void *buf;

	buf = map_sysmem(SM3_ADDR, SM3_SIZE);
	memset(buf, 'a', SM3_SIZE);
	unmap_sysmem(buf);
}

/* Test computing a digest, which names the algorithm and not the command */
static int cmd_test_sm3sum_base(struct unit_test_state *uts)
{
	if (gd->ram_base > SM3_ADDR)
		return -EAGAIN;
	setup_data();

	ut_assertok(run_commandf("sm3sum %lx %x", SM3_ADDR, SM3_SIZE));
	ut_assert_nextline("sm3_256 for %08lx ... %08lx ==> %s", SM3_ADDR,
			   SM3_ADDR + SM3_SIZE - 1, sm3_sum);
	ut_assert_console_end();

	/*
	 * a count of zero hashes nothing, so the last address printed is
	 * below the first
	 */
	ut_assertok(run_commandf("sm3sum %lx 0", SM3_ADDR));
	ut_assert_nextline("sm3_256 for %08lx ... %08lx ==> %s", SM3_ADDR,
			   SM3_ADDR - 1, sm3_empty);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sm3sum_base, UTF_CONSOLE);

/* Test saving the digest to an environment variable and to memory */
static int cmd_test_sm3sum_save(struct unit_test_state *uts)
{
	void *buf;

	if (gd->ram_base > SM3_ADDR)
		return -EAGAIN;
	setup_data();

	/* a destination without a '*' is an environment variable */
	ut_assertok(run_commandf("sm3sum %lx %x sm3var", SM3_ADDR, SM3_SIZE));
	ut_assert_nextline("sm3_256 for %08lx ... %08lx ==> %s", SM3_ADDR,
			   SM3_ADDR + SM3_SIZE - 1, sm3_sum);
	ut_asserteq_str(sm3_sum, env_get("sm3var"));
	ut_assert_console_end();

	/* with a '*' it is an address, and the raw digest bytes go there */
	buf = map_sysmem(SM3_DEST, sizeof(sm3_bytes));
	memset(buf, '\0', sizeof(sm3_bytes));
	ut_assertok(run_commandf("sm3sum %lx %x *%lx", SM3_ADDR, SM3_SIZE,
				 SM3_DEST));
	ut_assert_nextline("sm3_256 for %08lx ... %08lx ==> %s", SM3_ADDR,
			   SM3_ADDR + SM3_SIZE - 1, sm3_sum);
	ut_asserteq_mem(sm3_bytes, buf, sizeof(sm3_bytes));
	unmap_sysmem(buf);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sm3sum_save, UTF_CONSOLE);

/* Test the three forms the -v argument can take */
static int cmd_test_sm3sum_verify(struct unit_test_state *uts)
{
	void *buf;

	if (gd->ram_base > SM3_ADDR)
		return -EAGAIN;
	setup_data();

	if (!IS_ENABLED(CONFIG_SM3SUM_VERIFY)) {
		/*
		 * without the option the command has no room for a fourth
		 * argument
		 */
		ut_asserteq(1, run_commandf("sm3sum -v %lx %x %s", SM3_ADDR,
					    SM3_SIZE, sm3_sum));
		ut_assert_nextline("sm3sum - compute SM3 message digest");

		/* the rest is the usage message, which has its own test */
		console_record_reset();

		return 0;
	}

	/* an immediate digest of the right length is used as it stands */
	ut_assertok(run_commandf("sm3sum -v %lx %x %s", SM3_ADDR, SM3_SIZE,
				 sm3_sum));
	ut_assert_console_end();

	/* anything else of the wrong length is an environment variable */
	ut_assertok(env_set("sm3var", sm3_sum));
	ut_assertok(run_commandf("sm3sum -v %lx %x sm3var", SM3_ADDR,
				 SM3_SIZE));
	ut_assert_console_end();

	/* a '*' makes it an address holding the digest */
	buf = map_sysmem(SM3_DEST, sizeof(sm3_bytes));
	memcpy(buf, sm3_bytes, sizeof(sm3_bytes));
	unmap_sysmem(buf);
	ut_assertok(run_commandf("sm3sum -v %lx %x *%lx", SM3_ADDR, SM3_SIZE,
				 SM3_DEST));
	ut_assert_console_end();

	/* a digest which does not match shows both of them */
	ut_asserteq(1, run_commandf("sm3sum -v %lx %x %s", SM3_ADDR, SM3_SIZE,
				    sm3_empty));
	ut_assert_nextline("sm3_256 for %08lx ... %08lx ==> %s != %s ** ERROR **",
			   SM3_ADDR, SM3_ADDR + SM3_SIZE - 1, sm3_sum,
			   sm3_empty);
	ut_assert_console_end();

	/* a variable whose value is the wrong length is rejected */
	ut_assertok(env_set("sm3var", "zz"));
	ut_asserteq(1, run_commandf("sm3sum -v %lx %x sm3var", SM3_ADDR,
				    SM3_SIZE));
	ut_assert_nextline("Expected 64 hex digits in env var");
	ut_assert_nextline("ERROR: sm3var does not contain a valid sm3_256 sum");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sm3sum_verify, UTF_CONSOLE);

/* Test the usage message, which shows the -v form only where it exists */
static int cmd_test_sm3sum_usage(struct unit_test_state *uts)
{
	/* the address and the count are both required; neither is read */
	ut_asserteq(1, run_commandf("sm3sum %lx", SM3_ADDR));
	ut_assert_nextline("sm3sum - compute SM3 message digest");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("sm3sum address count [[*]sum]");
	ut_assert_nextline("  - compute SM3 message digest [save to sum]");
	if (IS_ENABLED(CONFIG_SM3SUM_VERIFY)) {
		ut_assert_nextline("sm3sum -v address count [*]sum");
		ut_assert_nextline("  - verify sm3sum of memory area");
	}
	ut_assert_console_end();

	/* an option the command does not have is refused before it runs */
	ut_asserteq(1, run_commandf("sm3sum -z %lx %x", SM3_ADDR, SM3_SIZE));
	ut_assert_nextline("sm3sum - compute SM3 message digest");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_sm3sum_usage, UTF_CONSOLE);
