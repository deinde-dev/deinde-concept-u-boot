// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the sha1sum command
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
#define SHA1_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0xd000)

/* Address the digest is stored at by the '*address' form */
#define SHA1_DEST	((ulong)CONFIG_SYS_LOAD_ADDR + 0xe000)

/* Number of bytes hashed, all of them 'a' */
#define SHA1_SIZE	4

/* SHA1 of those four bytes, as a string and as the bytes which get stored */
static const char sha1_sum[] = "70c881d4a26984ddce795f6f71817c9cf4480e79";
static const u8 sha1_bytes[] = {
	0x70, 0xc8, 0x81, 0xd4, 0xa2, 0x69, 0x84, 0xdd, 0xce, 0x79,
	0x5f, 0x6f, 0x71, 0x81, 0x7c, 0x9c, 0xf4, 0x48, 0x0e, 0x79
};

/* SHA1 of no bytes at all, which is what a count of zero gives */
static const char sha1_empty[] = "da39a3ee5e6b4b0d3255bfef95601890afd80709";

/* Write the data which the digests above are taken over */
static void setup_data(void)
{
	void *buf;

	buf = map_sysmem(SHA1_ADDR, SHA1_SIZE);
	memset(buf, 'a', SHA1_SIZE);
	unmap_sysmem(buf);
}

/* Test computing a digest, which names the algorithm and not the command */
static int cmd_test_sha1sum_base(struct unit_test_state *uts)
{
	if (gd->ram_base > SHA1_ADDR)
		return -EAGAIN;
	setup_data();

	ut_assertok(run_commandf("sha1sum %lx %x", SHA1_ADDR, SHA1_SIZE));
	ut_assert_nextline("sha1 for %08lx ... %08lx ==> %s", SHA1_ADDR,
			   SHA1_ADDR + SHA1_SIZE - 1, sha1_sum);
	ut_assert_console_end();

	/*
	 * a count of zero hashes nothing, so the last address printed is
	 * below the first
	 */
	ut_assertok(run_commandf("sha1sum %lx 0", SHA1_ADDR));
	ut_assert_nextline("sha1 for %08lx ... %08lx ==> %s", SHA1_ADDR,
			   SHA1_ADDR - 1, sha1_empty);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sha1sum_base, UTF_CONSOLE);

/* Test saving the digest to an environment variable and to memory */
static int cmd_test_sha1sum_save(struct unit_test_state *uts)
{
	void *buf;

	if (gd->ram_base > SHA1_ADDR)
		return -EAGAIN;
	setup_data();

	/* a destination without a '*' is an environment variable */
	ut_assertok(run_commandf("sha1sum %lx %x sha1var", SHA1_ADDR,
				 SHA1_SIZE));
	ut_assert_nextline("sha1 for %08lx ... %08lx ==> %s", SHA1_ADDR,
			   SHA1_ADDR + SHA1_SIZE - 1, sha1_sum);
	ut_asserteq_str(sha1_sum, env_get("sha1var"));
	ut_assert_console_end();

	/* with a '*' it is an address, and the raw digest bytes go there */
	buf = map_sysmem(SHA1_DEST, sizeof(sha1_bytes));
	memset(buf, '\0', sizeof(sha1_bytes));
	ut_assertok(run_commandf("sha1sum %lx %x *%lx", SHA1_ADDR, SHA1_SIZE,
				 SHA1_DEST));
	ut_assert_nextline("sha1 for %08lx ... %08lx ==> %s", SHA1_ADDR,
			   SHA1_ADDR + SHA1_SIZE - 1, sha1_sum);
	ut_asserteq_mem(sha1_bytes, buf, sizeof(sha1_bytes));
	unmap_sysmem(buf);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sha1sum_save, UTF_CONSOLE);

/* Test the three forms the -v argument can take */
static int cmd_test_sha1sum_verify(struct unit_test_state *uts)
{
	void *buf;

	if (gd->ram_base > SHA1_ADDR)
		return -EAGAIN;
	setup_data();

	if (!IS_ENABLED(CONFIG_SHA1SUM_VERIFY)) {
		/*
		 * without the option the command has no room for a fourth
		 * argument
		 */
		ut_asserteq(1, run_commandf("sha1sum -v %lx %x %s", SHA1_ADDR,
					    SHA1_SIZE, sha1_sum));
		ut_assert_nextline("sha1sum - compute SHA1 message digest");

		/* the rest is the usage message, which has its own test */
		console_record_reset();

		return 0;
	}

	/* an immediate digest of the right length is used as it stands */
	ut_assertok(run_commandf("sha1sum -v %lx %x %s", SHA1_ADDR, SHA1_SIZE,
				 sha1_sum));
	ut_assert_console_end();

	/* anything else of the wrong length is an environment variable */
	ut_assertok(env_set("sha1var", sha1_sum));
	ut_assertok(run_commandf("sha1sum -v %lx %x sha1var", SHA1_ADDR,
				 SHA1_SIZE));
	ut_assert_console_end();

	/* a '*' makes it an address holding the digest */
	buf = map_sysmem(SHA1_DEST, sizeof(sha1_bytes));
	memcpy(buf, sha1_bytes, sizeof(sha1_bytes));
	unmap_sysmem(buf);
	ut_assertok(run_commandf("sha1sum -v %lx %x *%lx", SHA1_ADDR,
				 SHA1_SIZE, SHA1_DEST));
	ut_assert_console_end();

	/* a digest which does not match shows both of them */
	ut_asserteq(1, run_commandf("sha1sum -v %lx %x %s", SHA1_ADDR,
				    SHA1_SIZE, sha1_empty));
	ut_assert_nextline("sha1 for %08lx ... %08lx ==> %s != %s ** ERROR **",
			   SHA1_ADDR, SHA1_ADDR + SHA1_SIZE - 1, sha1_sum,
			   sha1_empty);
	ut_assert_console_end();

	/* a variable whose value is the wrong length is rejected */
	ut_assertok(env_set("sha1var", "zz"));
	ut_asserteq(1, run_commandf("sha1sum -v %lx %x sha1var", SHA1_ADDR,
				    SHA1_SIZE));
	ut_assert_nextline("Expected 40 hex digits in env var");
	ut_assert_nextline("ERROR: sha1var does not contain a valid sha1 sum");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sha1sum_verify, UTF_CONSOLE);

/* Test the usage message, which shows the -v form only where it exists */
static int cmd_test_sha1sum_usage(struct unit_test_state *uts)
{
	/* the address and the count are both required; neither is read */
	ut_asserteq(1, run_commandf("sha1sum %lx", SHA1_ADDR));
	ut_assert_nextline("sha1sum - compute SHA1 message digest");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("sha1sum address count [[*]sum]");
	ut_assert_nextline("    - compute SHA1 message digest [save to sum]");
	if (IS_ENABLED(CONFIG_SHA1SUM_VERIFY)) {
		ut_assert_nextline("sha1sum -v address count [*]sum");
		ut_assert_nextline("    - verify sha1sum of memory area");
	}
	ut_assert_console_end();

	/* an option the command does not have is refused before it runs */
	ut_asserteq(1, run_commandf("sha1sum -z %lx %x", SHA1_ADDR,
				    SHA1_SIZE));
	ut_assert_nextline("sha1sum - compute SHA1 message digest");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_sha1sum_usage, UTF_CONSOLE);
