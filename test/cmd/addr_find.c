// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for 'addr_find' command
 *
 * Copyright 2024 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <env.h>
#include <lmb.h>
#include <os.h>
#include <asm/global_data.h>
#include <linux/sizes.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/* file on the host which the tests ask for an address for, and its size */
#define FILENAME	".cmd_test_addr_find.bin"
#define FILE_SIZE	0x200

/* file in the first partition of mmc 1, which test.py sets up */
#define MMC_FILE	"vmlinuz-5.3.7-301.fc31.armv7hl"

/* alignment which the command asks LMB for */
#define FIND_ALIGN	SZ_2M

/*
 * the name of the command's function, right-aligned in CONFIG_LOGF_FUNC_PAD
 * (20) characters as the log emits it
 */
#define FUNC_FIND	"        do_addr_find"

/* lines of the usage message which are too long to write inline */
#define USAGE_TOP \
	"addr_find - find a load address suitable for a file"
#define USAGE_REGION \
	"- find a consecutive region of memory sufficiently large to hold"
#define USAGE_FILE \
	"  the file called 'filename' from 'dev' on 'interface'. If"
#define USAGE_LOADADDR \
	"  successful, 'loadaddr' will be set to the located address."

/**
 * save_var() - keep the value of a variable the test is about to change
 *
 * @uts: Test state
 * @name: Name of the variable
 * @copyp: Returns a copy of the value, which restore_var() frees, or NULL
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
 * @uts: Test state
 * @name: Name of the variable
 * @copyp: Copy taken by save_var(), freed here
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
 * make_file() - Write the file which the tests ask for an address for
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int make_file(struct unit_test_state *uts)
{
	char buf[FILE_SIZE];
	int fd;

	memset(buf, 'a', sizeof(buf));
	fd = os_open(FILENAME, OS_O_WRONLY | OS_O_CREAT | OS_O_TRUNC);
	ut_assert(fd >= 0);
	ut_asserteq(FILE_SIZE, os_write(fd, buf, sizeof(buf)));
	ut_assertok(os_close(fd));

	return 0;
}

/**
 * check_log() - Check the next console line, which the command logs
 *
 * The log shows the function name only when CONFIG_LOGF_FUNC is enabled,
 * which is true of sandbox but of none of the other sandbox variants, so the
 * expected line differs between them.
 *
 * @uts: Test state
 * @msg: Rest of the line
 * Return: 0 if OK, 1 on failure
 */
static int check_log(struct unit_test_state *uts, const char *msg)
{
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline("%s() %s", FUNC_FIND, msg);
	else
		ut_assert_nextline("%s", msg);

	return 0;
}

/**
 * check_usage() - Check the usage message which the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline(USAGE_TOP);
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("addr_find <interface> [<dev[:part]>] <filename>");
	ut_assert_nextline(USAGE_REGION);
	ut_assert_nextline(USAGE_FILE);
	ut_assert_nextline(USAGE_LOADADDR);
	ut_assert_console_end();

	return 0;
}

/**
 * check_loadaddr() - Check the address which the command has found
 *
 * The address must have the alignment the command asks LMB for and must lie
 * inside RAM.
 *
 * @uts: Test state
 * @addrp: Returns the address
 * Return: 0 if OK, 1 on failure
 */
static int check_loadaddr(struct unit_test_state *uts, ulong *addrp)
{
	const char *val;
	ulong addr;

	val = env_get("loadaddr");
	ut_assertnonnull(val);
	addr = hextoul(val, NULL);
	ut_asserteq(0, addr & (FIND_ALIGN - 1));
	ut_assert(addr >= gd->ram_base);
	ut_assert(addr < gd->ram_base + gd->ram_size);
	*addrp = addr;

	return 0;
}

/*
 * Each test which lets the command find an address puts the LMB state back,
 * since the command reserves the region and the tests which follow would
 * otherwise see it. LMB tells the EFI subsystem about the reservation as well,
 * which lmb_restore() cannot undo, so those tests take UTF_EFI and get an EFI
 * memory map of their own; without it the EFI map keeps every region the
 * command found and lib_test_efi_alloc_aligned_pages(), which wants 4MB of
 * aligned memory, has nowhere left to put it.
 */

/* Test 'addr_find' with a file in a partition of an mmc device */
static int cmd_test_addr_find_base(struct unit_test_state *uts)
{
	char *old_loadaddr;
	struct lmb store;
	ulong addr;

	ut_assertok(save_var(uts, "loadaddr", &old_loadaddr));
	ut_assertok(lmb_save(&store));

	ut_assertok(run_command("addr_find mmc 1:1 " MMC_FILE, 0));
	ut_assert_console_end();
	ut_assertok(check_loadaddr(uts, &addr));

	lmb_restore(&store);
	ut_assertok(restore_var(uts, "loadaddr", &old_loadaddr));

	return 0;
}
CMD_TEST(cmd_test_addr_find_base,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT | UTF_EFI);

/* Test that 'addr_find' keeps clear of a region it has already found */
static int cmd_test_addr_find_file(struct unit_test_state *uts)
{
	ulong addr, second;
	char *old_loadaddr;
	struct lmb store;

	ut_assertok(make_file(uts));
	ut_assertok(save_var(uts, "loadaddr", &old_loadaddr));
	ut_assertok(lmb_save(&store));

	ut_assertok(run_command("addr_find sandbox 0 " FILENAME, 0));
	ut_assert_console_end();
	ut_assertok(check_loadaddr(uts, &addr));

	/* the region is reserved, so the second call must find another one */
	ut_assertok(run_command("addr_find sandbox 0 " FILENAME, 0));
	ut_assert_console_end();
	ut_assertok(check_loadaddr(uts, &second));
	ut_assert(second != addr);

	lmb_restore(&store);
	ut_assertok(restore_var(uts, "loadaddr", &old_loadaddr));

	return 0;
}
CMD_TEST(cmd_test_addr_find_file,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT | UTF_EFI);

/* Test that 'addr_find' takes the filename from the bootfile variable */
static int cmd_test_addr_find_bootfile(struct unit_test_state *uts)
{
	char *old_bootfile, *old_loadaddr;
	struct lmb store;
	ulong addr;

	ut_assertok(make_file(uts));
	ut_assertok(save_var(uts, "bootfile", &old_bootfile));
	ut_assertok(save_var(uts, "loadaddr", &old_loadaddr));
	ut_assertok(lmb_save(&store));
	ut_assertok(env_set("bootfile", FILENAME));

	/* with no device given, sandboxfs reads the host's own filesystem */
	ut_assertok(run_command("addr_find sandbox", 0));
	ut_assert_console_end();
	ut_assertok(check_loadaddr(uts, &addr));

	lmb_restore(&store);
	ut_assertok(restore_var(uts, "loadaddr", &old_loadaddr));
	ut_assertok(restore_var(uts, "bootfile", &old_bootfile));

	return 0;
}
CMD_TEST(cmd_test_addr_find_bootfile,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT | UTF_EFI);

/* Test the errors which 'addr_find' reports */
static int cmd_test_addr_find_err(struct unit_test_state *uts)
{
	char *old_bootfile;

	/* an interface which does not exist */
	ut_asserteq(1, run_command("addr_find foo 0", 0));
	ut_assert_nextline("** Bad device specification foo 0 **");
	ut_assert_nextline("Couldn't find partition foo 0");
	ut_assertok(check_log(uts, "Can't set block device"));
	ut_assert_console_end();

	/* no filename, with no bootfile variable to fall back on */
	ut_assertok(save_var(uts, "bootfile", &old_bootfile));
	ut_assertok(env_set("bootfile", NULL));
	ut_asserteq(1, run_command("addr_find sandbox", 0));
	ut_assertok(check_log(uts, "No boot file defined"));
	ut_assert_console_end();
	ut_assertok(restore_var(uts, "bootfile", &old_bootfile));

	/* a file which is not there */
	ut_asserteq(1, run_command("addr_find sandbox 0 nosuchfile", 0));
	ut_assertok(check_log(uts, "Failed to get file size"));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_addr_find_err, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test that 'addr_find' shows its usage message */
static int cmd_test_addr_find_usage(struct unit_test_state *uts)
{
	/* the interface is required */
	ut_asserteq(1, run_command("addr_find", 0));
	ut_assertok(check_usage(uts));

	/* only the interface, the device and the filename are accepted */
	ut_asserteq(1, run_command("addr_find sandbox 0 " FILENAME " extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_addr_find_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
