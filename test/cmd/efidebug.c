// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the efidebug command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <test/cmd.h>
#include <test/ut.h>

/**
 * efi_setup() - Bring the EFI subsystem up before the command under test
 *
 * Each test has an EFI state of its own, so its first efidebug command calls
 * efi_init_obj_list(), which emits log output of its own. A test which asserts
 * on the console has to get that out of the way first.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int efi_setup(struct unit_test_state *uts)
{
	ut_assertok(run_command("efidebug defaults", 0));
	console_record_reset();

	return 0;
}

/* Check the sub-commands which show information about the EFI environment */
static int cmd_test_efidebug_base(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	/* the default filename and the PXE architecture depend on the board */
	ut_assertok(run_command("efidebug defaults", 0));
	ut_assert_nextlinen("Default boot path: EFI\\BOOT\\BOOT");
	ut_assert_nextlinen("PXE arch: 0x");
	ut_assert_console_end();

	/* nothing has been loaded, so there are no images to show */
	ut_assertok(run_command("efidebug images", 0));
	ut_assert_console_end();

	/*
	 * each table is shown as its address, its GUID and its name; which
	 * tables are present depends on the board
	 */
	ut_assertok(run_command("efidebug tables", 0));
	ut_assert_nextline_regex("^[0-9a-f]+  [0-9a-f]+-[0-9a-f]+-");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_base, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug drivers' and 'efidebug dh' */
static int cmd_test_efidebug_handles(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	/* the drivers are all built in, so only the heading is predictable */
	ut_assertok(run_command("efidebug drivers", 0));
	ut_assert_nextlinen("Driver");
	ut_assert_nextlinen("======");
	console_record_reset();

	/* each handle is shown as a blank line, then its address */
	ut_assertok(run_command("efidebug dh", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline_regex("^[0-9a-f]+");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_handles, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug media' */
static int cmd_test_efidebug_media(struct unit_test_state *uts)
{
	/*
	 * without the uclass the command cannot look up its devices, so it
	 * reports 'Cannot get EFI media uclass' and fails
	 */
	if (!IS_ENABLED(CONFIG_EFI_MEDIA))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command("efidebug media", 0));
	ut_assert_nextline("Device               Media type       Device Path");
	ut_assert_nextline("-------------------  ---------------  -----------");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_media, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug memmap' and its option */
static int cmd_test_efidebug_memmap(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command("efidebug memmap", 0));
	ut_assert_nextline("Type                    Start            End              Attributes");
	ut_assert_nextline("======================= ================ ================ ==========");
	console_record_reset();

	/* -s sorts the entries by address */
	ut_assertok(run_command("efidebug memmap -s", 0));
	ut_assert_nextline("Type                    Start            End              Attributes");
	ut_assert_nextline("======================= ================ ================ ==========");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_memmap, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check the error paths of 'efidebug memmap' */
static int cmd_test_efidebug_memmap_err(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_asserteq(1, run_command("efidebug memmap -x", 0));
	ut_assert_nextline("Unknown option: -x");
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* an option after the first one is checked as well */
	ut_asserteq(1, run_command("efidebug memmap -s -x", 0));
	ut_assert_nextline("Unknown option: -x");
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug memmap fred", 0));
	ut_assert_nextline("Too many arguments");
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_memmap_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug query' */
static int cmd_test_efidebug_query(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	/* the sizes depend on how much of the variable store is in use */
	ut_assertok(run_command("efidebug query -bs", 0));
	ut_assert_nextlinen("Max storage size ");
	ut_assert_nextlinen("Remaining storage size ");
	ut_assert_nextlinen("Max variable size ");
	ut_assert_console_end();

	/* without an attribute there is nothing to ask about */
	ut_asserteq(1, run_command("efidebug query", 0));
	ut_assert_nextline("Error: Cannot query UEFI variables, r = 2");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_query, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug log' */
static int cmd_test_efidebug_log(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	if (IS_ENABLED(CONFIG_EFI_LOG)) {
		/* the log holds whatever the run has done so far */
		ut_assertok(run_command("efidebug log", 0));
		ut_assert_nextlinen("EFI log (size ");
		console_record_reset();
	} else {
		ut_asserteq(1, run_command("efidebug log", 0));
		ut_assert_nextline(
			"Please enable CONFIG_EFI_LOG to use the log");
		ut_assert_console_end();
	}

	return 0;
}
CMD_TEST(cmd_test_efidebug_log, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug ecpt' */
static int cmd_test_efidebug_ecpt(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_ECPT))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	/* each profile is shown as its GUID and its name */
	ut_assertok(run_command("efidebug ecpt", 0));
	ut_assert_nextline_regex("^[0-9a-f]+-[0-9a-f]+-.*  EFI ");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_ecpt, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check that a missing or unknown sub-command shows the usage message */
static int cmd_test_efidebug_err(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_asserteq(1, run_command("efidebug", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP))
		ut_assert_nextline("Usage:");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug fred", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/*
 * a load option with every piece it can hold: -i adds an initrd, -d a device
 * tree and -s the optional data
 */
#define ADD_FULL	"efidebug boot add -b 10 FULL Mem 0 /app.efi " \
			"-i Mem 0 /initrd.img -d Mem 0 /dtb " \
			"-s 'root=/dev/sda2'"

/* the same with the upper-case options, which keep the whole device path */
#define ADD_LONG	"efidebug boot add -B 10 LONG Mem 0 /app.efi " \
			"-I Mem 0 /initrd.img -D Mem 0 /dtb"

/* -b given twice, which the sub-command refuses */
#define ADD_TWICE	"efidebug boot add -b 10 L Mem 0 /app.efi " \
			"-b 11 M Mem 0 /other.efi"

/* the two lines of optional data which ADD_FULL sets, stored as UTF-16 */
#define DATA_LINE_0	"    00000000: 72 00 6f 00 6f 00 74 00 3d 00 " \
			"2f 00 64 00 65 00  r.o.o.t.=./.d.e."
#define DATA_LINE_1	"    00000010: 76 00 2f 00 73 00 64 00 61 00 " \
			"32 00 00 00        v./.s.d.a.2..."

/*
 * Check 'efidebug boot add', 'efidebug boot dump' and 'efidebug boot rm'
 *
 * The 'Mem' interface needs no block device, so the load option reads the same
 * on every board; a real interface would give a device path of its own.
 */
static int cmd_test_efidebug_boot_base(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command(ADD_FULL, 0));
	ut_assert_console_end();

	/* the option shows up in the dump, after any the board itself made */
	ut_assertok(run_command("efidebug boot dump", 0));
	ut_assert_skip_to_line("Boot0010:");
	ut_assert_nextline("attributes: A-- (0x00000001)");
	ut_assert_nextline("  label: FULL");
	ut_assert_nextline("  file_path: /\\app.efi");
	ut_assert_nextline("  initrd_path: /\\initrd.img");
	ut_assert_nextline("  device-tree path: /\\dtb");
	ut_assert_nextline("  data:");

	ut_assert_nextline(DATA_LINE_0);
	ut_assert_nextline(DATA_LINE_1);
	console_record_reset();

	ut_assertok(run_command("efidebug boot rm 10", 0));
	ut_assert_console_end();

	/* the order sub-command reports an ID which is no longer defined */
	ut_asserteq(1, run_command("efidebug boot order 10", 0));
	ut_assert_nextline("Boot0010 not defined");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_boot_base, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check that the upper-case options of 'boot add' keep the whole device path */
static int cmd_test_efidebug_boot_long(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command(ADD_LONG, 0));
	ut_assert_console_end();

	ut_assertok(run_command("efidebug boot dump", 0));
	ut_assert_skip_to_line("Boot0010:");
	ut_assert_nextline("attributes: A-- (0x00000001)");
	ut_assert_nextline("  label: LONG");
	ut_assert_nextline("  file_path: /MemoryMapped(0x0,0x0,0x0)/\\app.efi");
	ut_assert_nextline("  initrd_path: /MemoryMapped(0x0,0x0,0x0)/\\initrd.img");
	ut_assert_nextline("  device-tree path: /MemoryMapped(0x0,0x0,0x0)/\\dtb");
	ut_assert_nextline("  data:");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_boot_long, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check that 'efidebug boot rm' deletes every ID it is given */
static int cmd_test_efidebug_boot_rm(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command("efidebug boot add -b 10 ONE Mem 0 /one.efi",
				0));
	ut_assertok(run_command("efidebug boot add -b 11 TWO Mem 0 /two.efi",
				0));
	ut_assertok(run_command("efidebug boot add -b 12 TRI Mem 0 /three.efi",
				0));
	ut_assert_console_end();

	ut_assertok(run_command("efidebug boot rm 10 11 12", 0));
	ut_assert_console_end();

	/* none of the three is defined now */
	ut_asserteq(1, run_command("efidebug boot order 10", 0));
	ut_assert_nextline("Boot0010 not defined");
	ut_asserteq(1, run_command("efidebug boot order 11", 0));
	ut_assert_nextline("Boot0011 not defined");
	ut_asserteq(1, run_command("efidebug boot order 12", 0));
	ut_assert_nextline("Boot0012 not defined");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_boot_rm, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug boot order' and 'efidebug boot next' */
static int cmd_test_efidebug_boot_order(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command("efidebug boot add -b 10 ONE Mem 0 /one.efi",
				0));
	ut_assertok(run_command("efidebug boot add -b 11 TWO Mem 0 /two.efi",
				0));
	ut_assert_console_end();

	/* the order replaces whatever the board set up */
	ut_assertok(run_command("efidebug boot order 11 10", 0));
	ut_assert_console_end();

	ut_assertok(run_command("efidebug boot order", 0));
	ut_assert_nextline(" 1: Boot0011: TWO");
	ut_assert_nextline(" 2: Boot0010: ONE");
	ut_assert_console_end();

	/* an ID which is removed stays in the order, with no label to show */
	ut_assertok(run_command("efidebug boot rm 11", 0));
	ut_assertok(run_command("efidebug boot order", 0));
	ut_assert_nextline(" 1: Boot0011: (not defined)");
	ut_assert_nextline(" 2: Boot0010: ONE");
	ut_assert_console_end();

	/* no sub-command shows BootNext, so only the result can be checked */
	ut_assertok(run_command("efidebug boot next 10", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_boot_order, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check the error paths of the boot sub-commands */
static int cmd_test_efidebug_boot_err(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	/* the sub-command is missing or unknown */
	ut_asserteq(1, run_command("efidebug boot", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug boot fred", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* 'boot add' needs a binary and refuses an unknown option */
	ut_asserteq(1, run_command("efidebug boot add", 0));
	ut_assert_nextline("Missing binary");
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug boot add -x", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* an option is one letter, so -bb is not -b */
	ut_asserteq(1, run_command("efidebug boot add -bb 10 L Mem 0 /app.efi",
				   0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* an ID is 16 bits */
	ut_asserteq(1, run_command("efidebug boot add -b 10000 L Mem 0 /a.efi",
				   0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* -b reads five arguments */
	ut_asserteq(1, run_command("efidebug boot add -b 10 L Mem 0", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* each option may appear only once */
	ut_asserteq(1, run_command(ADD_TWICE, 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* 'boot rm' needs at least one ID, and each one must be hex */
	ut_asserteq(1, run_command("efidebug boot rm", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug boot rm zz", 0));
	ut_assert_nextline("Invalid ID 'zz', use '0001' for example");
	ut_assert_console_end();

	/* 'boot dump' takes nothing */
	ut_asserteq(1, run_command("efidebug boot dump extra", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* 'boot next' takes exactly one ID */
	ut_asserteq(1, run_command("efidebug boot next", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug boot next zz", 0));
	ut_assert_nextline("invalid value: zz");
	ut_assert_console_end();

	/* 'boot order' checks each ID before it writes any of them */
	ut_asserteq(1, run_command("efidebug boot order zz", 0));
	ut_assert_nextline("invalid value: zz");
	ut_assert_console_end();

	/*
	 * only 'boot add' takes options, so with CONFIG_CMD_ARG_CHECK the
	 * command framework refuses one to any of the others before the
	 * sub-command runs; an ID is hexadecimal and never starts with '-'
	 */
	ut_asserteq(1, run_command("efidebug boot rm -x", 0));
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK))
		ut_assert_nextline("efidebug - Configure UEFI environment");
	else
		ut_assert_nextline("Invalid ID '-x', use '0001' for example");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug boot next -x", 0));
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK))
		ut_assert_nextline("efidebug - Configure UEFI environment");
	else
		ut_assert_nextline("invalid value: -x");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug boot order -x", 0));
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK))
		ut_assert_nextline("efidebug - Configure UEFI environment");
	else
		ut_assert_nextline("invalid value: -x");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_boot_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);
