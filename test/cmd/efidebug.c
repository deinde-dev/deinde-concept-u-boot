// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the efidebug command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <efi.h>
#include <efi_api.h>
#include <mapmem.h>
#include <asm/global_data.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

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

/*
 * Address of the capsule header which the capsule tests read. A board with no
 * default load address leaves CONFIG_SYS_LOAD_ADDR at 0 and qemu-arm-sbsa has
 * no memory below 4GB, so each test which uses it checks it against the start
 * of memory.
 */
#define CAPSULE_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0xa000)

/* Size the header claims for the capsule, which holds no payload at all */
#define CAPSULE_IMAGE_SIZE	0x40

/* A capsule type which no firmware-management driver claims */
static const efi_guid_t capsule_guid =
	EFI_GUID(0x12345678, 0x9abc, 0xdef0, 0x11, 0x22, 0x33, 0x44, 0x55,
		 0x66, 0x77, 0x88);

/* The same GUID in the form 'efidebug capsule show' prints it */
#define CAPSULE_GUID_STR	"12345678-9abc-def0-1122-334455667788"

/**
 * setup_capsule() - Write a capsule header for the command to read
 *
 * The sizes are large enough to satisfy efi_update_capsule()'s own check, so
 * that 'efidebug capsule update' reaches the firmware-management drivers and
 * finds that none of them handles this type.
 */
static void setup_capsule(void)
{
	struct efi_capsule_header *capsule;

	capsule = map_sysmem(CAPSULE_ADDR, sizeof(*capsule));
	capsule->capsule_guid = capsule_guid;
	capsule->header_size = sizeof(*capsule);
	capsule->flags = 0;
	capsule->capsule_image_size = CAPSULE_IMAGE_SIZE;
	unmap_sysmem(capsule);
}

/**
 * assert_capsule_header() - Check the four lines describing that header
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int assert_capsule_header(struct unit_test_state *uts)
{
	ut_assert_nextline("Capsule guid: " CAPSULE_GUID_STR);
	ut_assert_nextline("Capsule flags: 0x0");
	ut_assert_nextline("Capsule header size: 0x%x",
			   (uint)sizeof(struct efi_capsule_header));
	ut_assert_nextline("Capsule image size: 0x%x", CAPSULE_IMAGE_SIZE);

	return 0;
}

/* Check 'efidebug capsule show', which only reads the header */
static int cmd_test_efidebug_capsule_show(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_HAVE_CAPSULE_SUPPORT) ||
	    gd->ram_base > CAPSULE_ADDR)
		return -EAGAIN;
	ut_assertok(efi_setup(uts));
	setup_capsule();

	ut_assertok(run_commandf("efidebug capsule show %lx", CAPSULE_ADDR));
	ut_assertok(assert_capsule_header(uts));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_capsule_show, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug capsule update' and its -v option */
static int cmd_test_efidebug_capsule_update(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_HAVE_CAPSULE_SUPPORT) ||
	    gd->ram_base > CAPSULE_ADDR)
		return -EAGAIN;
	ut_assertok(efi_setup(uts));
	setup_capsule();

	/*
	 * nothing handles this capsule type, so the update fails; the EFI
	 * subsystem says so first, in a log line whose presence depends on the
	 * board's CONFIG_LOGLEVEL
	 */
	ut_asserteq(1, run_commandf("efidebug capsule update %lx",
				    CAPSULE_ADDR));
	ut_assert_skip_to_line("Cannot handle a capsule at 0x%lx",
			       CAPSULE_ADDR);
	console_record_reset();

	/* -v shows the header before the capsule is processed */
	ut_asserteq(1, run_commandf("efidebug capsule update -v %lx",
				    CAPSULE_ADDR));
	ut_assertok(assert_capsule_header(uts));
	ut_assert_skip_to_line("Cannot handle a capsule at 0x%lx",
			       CAPSULE_ADDR);
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_capsule_update,
	 UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug capsule esrt' */
static int cmd_test_efidebug_capsule_esrt(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_ESRT))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	/* how many resources the table lists depends on the board */
	ut_assertok(run_command("efidebug capsule esrt", 0));
	ut_assert_nextline("========================================");
	ut_assert_nextlinen("ESRT: fw_resource_count=");
	ut_assert_nextlinen("ESRT: fw_resource_count_max=");
	ut_assert_nextline("ESRT: fw_resource_version=1");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_capsule_esrt, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug capsule result' with and without a number */
static int cmd_test_efidebug_capsule_result(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_HAVE_CAPSULE_SUPPORT))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	/* no capsule has run, so CapsuleLast names nothing */
	ut_asserteq(1, run_command("efidebug capsule result", 0));
	ut_assert_nextline("CapsuleLast doesn't exist");
	ut_assert_console_end();

	/* a number names the CapsuleXXXX variable to read */
	ut_asserteq(1, run_command("efidebug capsule result 0", 0));
	ut_assert_nextline("Failed to get Capsule0000");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_capsule_result,
	 UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug capsule disk-update', which finds no capsule to run */
static int cmd_test_efidebug_capsule_disk(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_CAPSULE_ON_DISK))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command("efidebug capsule disk-update", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_capsule_disk, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check the error paths of the capsule sub-commands */
static int cmd_test_efidebug_capsule_err(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_HAVE_CAPSULE_SUPPORT))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	/* the sub-command is missing or unknown */
	ut_asserteq(1, run_command("efidebug capsule", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug capsule fred", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* 'capsule show' and 'capsule update' each need an address */
	ut_asserteq(1, run_command("efidebug capsule show", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug capsule update", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* and that address must be a number */
	ut_asserteq(1, run_command("efidebug capsule show zz", 0));
	ut_assert_nextline("Invalid address: zz");
	ut_assert_console_end();

	ut_asserteq(1, run_command("efidebug capsule update zz", 0));
	ut_assert_nextline("Invalid address: zz");
	ut_assert_console_end();

	/* a result number is 16 bits and must be a number throughout */
	ut_asserteq(1, run_command("efidebug capsule result 10000", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug capsule result zz", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* only 'capsule update' takes an option, and only -v */
	ut_asserteq(1, run_command("efidebug capsule update -x 1000", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/*
	 * with CONFIG_CMD_ARG_CHECK the command framework refuses an option to
	 * the sub-commands which have none, before the sub-command runs; an
	 * address is hexadecimal and never starts with '-'
	 */
	ut_asserteq(1, run_command("efidebug capsule show -x", 0));
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK))
		ut_assert_nextline("efidebug - Configure UEFI environment");
	else
		ut_assert_nextline("Invalid address: -x");
	console_record_reset();

	/* an argument which the sub-command would ignore is refused too */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK) && IS_ENABLED(CONFIG_EFI_ESRT)) {
		ut_asserteq(1, run_command("efidebug capsule esrt extra", 0));
		ut_assert_nextline("efidebug - Configure UEFI environment");
		console_record_reset();
	}

	/*
	 * 'capsule disk-update' takes nothing, which its entry in the
	 * sub-command table says, so the framework refuses an argument to it
	 * whatever CONFIG_CMD_ARG_CHECK is set to
	 */
	if (IS_ENABLED(CONFIG_EFI_CAPSULE_ON_DISK)) {
		ut_asserteq(1,
			    run_command("efidebug capsule disk-update x", 0));
		ut_assert_nextline("efidebug - Configure UEFI environment");
		console_record_reset();
	}

	return 0;
}
CMD_TEST(cmd_test_efidebug_capsule_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/*
 * Check the error paths of the test sub-command
 *
 * 'efidebug test bootmgr' itself has no test: running the boot manager leaves
 * about 28KB allocated which dm_test_host_base() then frees inside its own
 * leak check, so every sandbox job running the whole suite in one U-Boot goes
 * red. That happens with master's 'bootefi bootmgr' as well, so it is not
 * something this series can fix.
 */
static int cmd_test_efidebug_test_err(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_asserteq(1, run_command("efidebug test", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug test fred", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_test_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);
