// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the filesystem which shows block devices as files
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blk.h>
#include <command.h>
#include <devfs.h>
#include <dm.h>
#include <fs.h>
#include <fs_common.h>
#include <mapmem.h>
#include <os.h>
#include <part.h>
#include <sandbox_host.h>
#include <vfs.h>
#include <asm/unaligned.h>
#include <dm/device-internal.h>
#include <dm/test.h>
#include <test/ut.h>

/* Image which the tests attach to a host device, in the current directory */
#define IMG_FNAME	".devfs_test.img"

/* Size of the image, in 512-byte blocks */
#define IMG_BLOCKS	2048

/* Start and size of each partition, in blocks */
#define PART1_START	64
#define PART1_BLOCKS	128
#define PART2_START	256
#define PART2_BLOCKS	256

/**
 * put_dos_part() - Fill in a partition entry of an MBR
 *
 * @mbr: MBR sector
 * @num: Partition number, from 1
 * @start: First block of the partition
 * @blocks: Size of the partition in blocks
 */
static void put_dos_part(u8 *mbr, int num, u32 start, u32 blocks)
{
	u8 *ent = mbr + 0x1be + (num - 1) * 16;

	ent[4] = 0x83;	/* Linux */
	put_unaligned_le32(start, ent + 8);
	put_unaligned_le32(blocks, ent + 12);
}

/**
 * setup_disk() - Create a disk image with two partitions and attach it
 *
 * @uts: Test state
 * @name: Returns the name of the device in /dev, such as "host1"
 * @size: Size of @name
 * @devp: Returns the host device
 * Return: 0 if OK, other value on error
 */
static int setup_disk(struct unit_test_state *uts, char *name, int size,
		      struct udevice **devp)
{
	struct udevice *dev, *blk;
	struct blk_desc *desc;
	u8 mbr[512] = {};
	int fd;

	put_dos_part(mbr, 1, PART1_START, PART1_BLOCKS);
	put_dos_part(mbr, 2, PART2_START, PART2_BLOCKS);
	mbr[0x1fe] = 0x55;
	mbr[0x1ff] = 0xaa;

	/* nothing tidies up after a test which stops part-way */
	os_unlink(IMG_FNAME);
	fd = os_open(IMG_FNAME, OS_O_RDWR | OS_O_CREAT | OS_O_TRUNC);
	ut_assert(fd >= 0);
	ut_asserteq(sizeof(mbr), os_write(fd, mbr, sizeof(mbr)));
	ut_asserteq(IMG_BLOCKS * 512 - 1,
		    os_lseek(fd, IMG_BLOCKS * 512 - 1, OS_SEEK_SET));
	ut_asserteq(1, os_write(fd, "", 1));
	os_close(fd);

	ut_assertok(host_create_device("devfs", true, DEFAULT_BLKSZ, &dev));
	ut_assertok(host_attach_file(dev, IMG_FNAME));
	ut_assertok(blk_get_from_parent(dev, &blk));
	ut_assertok(device_probe(blk));
	desc = dev_get_uclass_plat(blk);
	snprintf(name, size, "host%d", desc->devnum);
	*devp = dev;

	return 0;
}

/* Detach the image and remove it */
static int remove_disk(struct unit_test_state *uts, struct udevice *dev)
{
	ut_assertok(host_detach_file(dev));
	ut_assertok(device_unbind(dev));
	os_unlink(IMG_FNAME);

	return 0;
}

/* Test listing the devices and partitions */
static int dm_test_devfs_list(struct unit_test_state *uts)
{
	struct disk_partition info;
	struct fs_dirent dent;
	struct blk_desc *desc;
	struct udevice *dev;
	struct vfs_dir dir;
	char name[20], part[20];
	int found = 0;

	ut_assertok(vfs_init());
	ut_assertok(setup_disk(uts, name, sizeof(name), &dev));

	/* the device comes first, followed by its partitions */
	ut_assertok(vfs_opendir("/dev", &dir));
	while (!vfs_readdir(&dir, &dent)) {
		ut_asserteq(FS_DT_BLK, dent.type);
		if (!strcmp(name, dent.name)) {
			ut_asserteq(IMG_BLOCKS * 512, dent.size);
			found++;
		} else if (found == 1) {
			ut_asserteq_strn(name, dent.name);
			ut_asserteq_str(".1", dent.name + strlen(name));
			ut_asserteq(PART1_BLOCKS * 512, dent.size);
			found++;
		} else if (found == 2) {
			ut_asserteq_strn(name, dent.name);
			ut_asserteq_str(".2", dent.name + strlen(name));
			ut_asserteq(PART2_BLOCKS * 512, dent.size);
			found++;
		}
	}
	ut_assertok(vfs_closedir(&dir));
	ut_asserteq(3, found);

	ut_assertok(run_commandf("ls -l /dev/%s.2", name));
	ut_assert_nextline("b     131072 /dev/%s.2", name);
	ut_assertok(run_commandf("stat /dev/%s", name));
	ut_assert_nextline("  File: %s", name);
	ut_assert_nextline("  Size: %d", IMG_BLOCKS * 512);
	ut_assert_nextline("  Type: block device");
	ut_assert_console_end();

	/* a partition is found by its number */
	snprintf(part, sizeof(part), "%s.2", name);
	ut_asserteq(2, devfs_lookup(part, &desc, &info));
	ut_asserteq(PART2_START, info.start);
	ut_asserteq(0, devfs_lookup(name, &desc, &info));
	ut_asserteq(IMG_BLOCKS, info.size);
	ut_assertok(run_commandf("test -e /dev/%s.1", name));

	/* only names which are there are found */
	ut_asserteq(1, run_commandf("test -e /dev/%s.3", name));
	ut_asserteq(1, run_commandf("test -e /dev/%s.01", name));
	ut_asserteq(1, run_commandf("test -e /dev/%s.", name));
	ut_asserteq(1, run_commandf("test -e /dev/%s0", name));
	ut_asserteq(1, run_commandf("test -f /dev/%s", name));

	/* the files are all in /dev itself */
	ut_asserteq(1, run_commandf("cd /dev/%s", name));
	ut_assert_nextline("Error: -20: Not a directory");
	ut_asserteq(1, run_command("ls /dev/sub/file", 0));
	ut_assert_nextline("Cannot list '/dev/sub/file': -2: No such file or directory");
	ut_assert_console_end();

	ut_assertok(remove_disk(uts, dev));

	return 0;
}
DM_TEST(dm_test_devfs_list, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test reading and writing a partition */
static int dm_test_devfs_rw(struct unit_test_state *uts)
{
	struct udevice *dev;
	char name[20];
	char buf[8];
	int fd;

	ut_assertok(vfs_init());
	ut_assertok(setup_disk(uts, name, sizeof(name), &dev));

	/* a write in the middle of a block, running into the next one */
	memset(map_sysmem(0x1000, 0x400), 'a', 0x400);
	memcpy(map_sysmem(0x2000, 6), "abcdef", 6);
	ut_assertok(run_commandf("save 2000 /dev/%s.1 6 1fd", name));
	ut_assert_nextline("6 bytes written");
	ut_assert_console_end();

	/* the data lands in the partition, leaving the rest alone */
	fd = os_open(IMG_FNAME, OS_O_RDONLY);
	ut_assert(fd >= 0);
	ut_asserteq(PART1_START * 512 + 0x1fc,
		    os_lseek(fd, PART1_START * 512 + 0x1fc, OS_SEEK_SET));
	ut_asserteq(sizeof(buf), os_read(fd, buf, sizeof(buf)));
	os_close(fd);
	ut_asserteq_mem("\0abcdef\0", buf, sizeof(buf));

	/* reading back gives the same, from any position */
	ut_assertok(run_commandf("load 3000 /dev/%s.1 6 1fd", name));
	ut_assert_nextline("6 bytes read");
	ut_asserteq_mem("abcdef", map_sysmem(0x3000, 6), 6);

	/* whole blocks, with the whole partition read when no size is given */
	ut_assertok(run_commandf("save 1000 /dev/%s.2 400 200", name));
	ut_assert_nextline("1024 bytes written");
	ut_assertok(run_commandf("load 4000 /dev/%s.2", name));
	ut_assert_nextline("131072 bytes read");
	ut_asserteq_mem(map_sysmem(0x1000, 0x400), map_sysmem(0x4200, 0x400),
			0x400);
	ut_assert_console_end();

	/* a write is cut short at the end of the partition */
	ut_assertok(run_commandf("save 1000 /dev/%s.1 4 %x", name,
				 PART1_BLOCKS * 512 - 2));
	ut_assert_nextline("2 bytes written");
	ut_asserteq(1, run_commandf("save 1000 /dev/%s.1 4 %x", name,
				    PART1_BLOCKS * 512));
	ut_assert_nextline("Error: -28: No space left on device");
	ut_assert_console_end();

	/* the usual file commands work too */
	ut_assertok(run_command("save 1000 /file 400", 0));
	ut_assert_nextline("1024 bytes written");
	ut_assertok(run_commandf("cp /file /dev/%s.2", name));
	ut_assert_nextline("1024 bytes copied");
	ut_asserteq(1, run_commandf("cmp /file /dev/%s.2", name));
	ut_assert_nextline("'/file' and '/dev/%s.2' differ in size", name);
	ut_assert_console_end();
	ut_assertok(run_command("rm /file", 0));

	ut_assertok(remove_disk(uts, dev));

	return 0;
}
DM_TEST(dm_test_devfs_rw, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test that devfs has no bootdev and stays mounted */
static int dm_test_devfs_mount(struct unit_test_state *uts)
{
	struct udevice *fsdev, *child;

	ut_assertok(vfs_init());
	ut_assertok(uclass_get_device_by_name(UCLASS_FS, "devfs", &fsdev));
	device_foreach_child(child, fsdev)
		ut_assert(device_get_uclass_id(child) != UCLASS_BOOTDEV);

	ut_assertok(run_command("umount -a", 0));
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline("/dev                 devfs");
	ut_assert_console_end();

	/* it can be unmounted by name, then mounted again */
	ut_assertok(run_command("umount /dev", 0));
	ut_assertok(run_command("mount", 0));
	ut_assert_console_end();
	ut_assertok(run_command("mount -t devfs /dev", 0));
	ut_assertok(run_command("mount", 0));
	ut_assert_nextlinen("/dev                 devfs.");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_devfs_mount, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test mounting and unmounting a device given its path in /dev */
static int dm_test_devfs_mount_dev(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	/* with no mount point, the partition goes in a directory of its own */
	ut_assertok(run_command("mount /dev/mmc1.1", 0));
	ut_assert_nextline("/mnt/mmc1.1");
	ut_assertok(run_command("ls /mnt/mmc1.1/extlinux", 0));
	ut_assert_nextline("extlinux.conf");
	ut_assert_console_end();

	/* mounting it again just shows where it is */
	ut_assertok(run_command("mount /dev/mmc1.1", 0));
	ut_assert_nextline("/mnt/mmc1.1");
	ut_assert_console_end();

	/* unmounting the device unmounts it wherever it is */
	ut_assertok(run_command("umount /dev/mmc1.1", 0));
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline("/dev                 devfs");
	ut_assert_console_end();
	ut_asserteq(1, run_command("umount /dev/mmc1.1", 0));
	ut_assert_nextline("umount failed: -2: No such file or directory");
	ut_assert_console_end();

	/* with a mount point, and with the type given too */
	ut_assertok(run_command("mount /dev/mmc1.1 /boot", 0));
	ut_assertok(run_command("ls /boot/extlinux", 0));
	ut_assert_nextline("extlinux.conf");
	ut_assertok(run_command("umount /dev/mmc1.1", 0));
	ut_assertok(run_command("mount -t fat /dev/mmc1.1 /boot", 0));
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline("/dev                 devfs");
	ut_assert_nextlinen("/boot                fat_fs.");
	ut_assert_console_end();
	ut_assertok(run_command("umount /boot", 0));

	/* the type is only used along with a mount point */
	ut_asserteq(1, run_command("mount -t fat /dev/mmc1.1", 0));
	ut_assert_nextline("mount failed: -22: Invalid argument");
	ut_asserteq(1, run_command("mount /dev/mmc1.9", 0));
	ut_assert_nextline("mount failed: -2: No such file or directory");
	ut_assert_console_end();

	/* a relative path works, but a name with no '/' is an interface */
	ut_assertok(run_command("cd /dev", 0));
	ut_assertok(run_command("mount ./mmc1.1", 0));
	ut_assert_nextline("/mnt/mmc1.1");
	ut_assertok(run_command("umount mmc1.1", 0));
	ut_assertok(run_command("mount mmc 1:1", 0));
	ut_assert_nextline("/mnt/mmc1.1");
	ut_assertok(run_command("umount /mnt/mmc1.1", 0));
	ut_assertok(run_command("cd /", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_devfs_mount_dev, UTF_SCAN_FDT | UTF_CONSOLE);
