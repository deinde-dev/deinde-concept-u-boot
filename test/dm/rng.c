// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (c) 2019, Linaro Limited
 */

#include <command.h>
#include <dm.h>
#include <log.h>
#include <rng.h>
#include <dm/test.h>
#include <test/ut.h>

/* The first and the last line of the command's usage message */
#define USAGE_HEAD \
	"rng - print bytes from the hardware random number generator"
#define USAGE_BYTES \
	"rng [dev [n]] - print n random bytes (max 64) read from dev"

/* Basic test of the rng uclass */
static int dm_test_rng_read(struct unit_test_state *uts)
{
	unsigned long rand1 = 0, rand2 = 0;
	struct udevice *dev;

	ut_assertok(uclass_get_device(UCLASS_RNG, 0, &dev));
	ut_assertnonnull(dev);
	ut_assertok(dm_rng_read(dev, &rand1, sizeof(rand1)));
	ut_assertok(dm_rng_read(dev, &rand2, sizeof(rand2)));
	ut_assert(rand1 != rand2);

	return 0;
}
DM_TEST(dm_test_rng_read, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test the rng command */
static int dm_test_rng_cmd_base(struct unit_test_state *uts)
{
	struct udevice *dev;

	ut_assertok(uclass_get_device(UCLASS_RNG, 0, &dev));
	ut_assertnonnull(dev);

	run_command("rng", 0);
	ut_assert_nextlinen("00000000:");
	ut_assert_nextlinen("00000010:");
	ut_assert_nextlinen("00000020:");
	ut_assert_nextlinen("00000030:");
	ut_assert_console_end();

	run_command("rng 0 10", 0);
	ut_assert_nextlinen("00000000:");
	ut_assert_console_end();

	run_command("rng 20", 0);
	ut_assert_nextlinen("No RNG device");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_rng_cmd_base, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test listing the available rng devices */
static int dm_test_rng_cmd_list(struct unit_test_state *uts)
{
	ut_assertok(run_command("rng list", 0));
	ut_assert_nextline("RNG #0 - rng");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_rng_cmd_list, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test asking for no bytes at all */
static int dm_test_rng_cmd_zero(struct unit_test_state *uts)
{
	ut_assertok(run_command("rng 0 0", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_rng_cmd_zero, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test that too many arguments show the usage message */
static int dm_test_rng_cmd_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("rng 0 10 20", 0));
	ut_assert_nextline(USAGE_HEAD);
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("rng list          - list all probed rng devices");
	ut_assert_nextline(USAGE_BYTES);
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_rng_cmd_usage, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test that an option is refused rather than read as a device number */
static int dm_test_rng_cmd_opt(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("rng -x", 0));
	ut_assert_nextline(USAGE_HEAD);
	ut_assert_skip_to_line(USAGE_BYTES);
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_rng_cmd_opt, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);

/* Test a device which cannot produce any random bytes */
static int dm_test_rng_cmd_fail(struct unit_test_state *uts)
{
	struct udevice *dev;

	if (!IS_ENABLED(CONFIG_TPM_RNG))
		return -EAGAIN;

	/*
	 * The TPM uclass binds an rng device on each TPM it probes, and the
	 * sandbox TPM does not implement the command which reads random
	 * bytes, so that device fails every read
	 */
	ut_assertok(uclass_get_device_by_name(UCLASS_TPM, "tpm2", &dev));
	ut_assertok(uclass_get_device_by_name(UCLASS_RNG, "tpm-rng", &dev));
	console_record_reset();

	ut_asserteq(1, run_commandf("rng %d 8", dev_seq(dev)));
	ut_assert_skip_to_line("Reading RNG failed");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_rng_cmd_fail, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_CONSOLE);
