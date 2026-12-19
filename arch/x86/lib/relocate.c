// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2008-2011
 * Graeme Russ, <graeme.russ@gmail.com>
 *
 * (C) Copyright 2002
 * Daniel Engström, Omicron Ceti AB, <daniel@omicron.se>
 *
 * (C) Copyright 2002
 * Wolfgang Denk, DENX Software Engineering, <wd@denx.de>
 *
 * (C) Copyright 2002
 * Sysgo Real-Time Solutions, GmbH <www.elinos.com>
 * Marius Groeger <mgroeger@sysgo.de>
 */

#include <log.h>
#include <relocate.h>
#include <asm/global_data.h>
#include <asm/u-boot-x86.h>
#include <asm/sections.h>
#include <elf.h>

DECLARE_GLOBAL_DATA_PTR;

int copy_uboot_to_ram(void)
{
	size_t len = (uintptr_t)__data_end - (uintptr_t)__text_start;

	if (gd->flags & GD_FLG_SKIP_RELOC)
		return 0;
	memcpy((void *)gd->relocaddr, (void *)__text_start, len);

	return 0;
}

#ifndef CONFIG_EFI_APP
int clear_bss(void)
{
	ulong dst_addr = (ulong)__bss_start + gd->reloc_off;
	size_t len = (uintptr_t)__bss_end - (uintptr_t)__bss_start;

	if (gd->flags & GD_FLG_SKIP_RELOC)
		return 0;
	memset((void *)dst_addr, 0x00, len);

	return 0;
}
#endif

#if IS_ENABLED(CONFIG_X86_64)
static void do_elf_reloc_fixups64(unsigned int text_base, uintptr_t size,
				  Elf64_Rela *re_src, Elf64_Rela *re_end)
{
	Elf64_Addr *offset_ptr_rom;
	Elf64_Addr *offset_ptr_ram;

	do {
		unsigned long long type = ELF64_R_TYPE(re_src->r_info);

		if (type != R_X86_64_RELATIVE) {
			printf("%s: unsupported relocation type 0x%llx "
			       "at %p, ", __func__, type, re_src);
			printf("offset = 0x%llx\n", re_src->r_offset);
			continue;
		}

		/* Get the location from the relocation entry */
		offset_ptr_rom = (Elf64_Addr *)(uintptr_t)re_src->r_offset;

		/* Check that the location of the relocation is in .text */
		if (offset_ptr_rom >= (Elf64_Addr *)(uintptr_t)text_base &&
		    offset_ptr_rom < (Elf64_Addr *)(text_base + size)) {
			/* Switch to the in-RAM version */
			offset_ptr_ram = (Elf64_Addr *)((ulong)offset_ptr_rom +
							gd->reloc_off);

			/* Check that the target points into .text */
			if (*offset_ptr_ram >= text_base &&
			    *offset_ptr_ram <= text_base + size) {
				*offset_ptr_ram = gd->reloc_off +
							re_src->r_addend;
			} else {
				debug("   %p: %lx: rom reloc %lx, ram %p, value %lx, limit %lX\n",
				      re_src, (ulong)re_src->r_info,
				      (ulong)re_src->r_offset, offset_ptr_ram,
				      (ulong)*offset_ptr_ram, text_base + size);
			}
		} else {
			debug("   %p: %lx: rom reloc %lx outside image\n", re_src,
			      (ulong)re_src->r_info, (ulong)re_src->r_offset);
		}

	} while (++re_src < re_end);
}
#else
static void do_elf_reloc_fixups32(unsigned int text_base, uintptr_t size,
				  Elf32_Rel *re_src, Elf32_Rel *re_end)
{
	Elf32_Addr *offset_ptr_rom;
	Elf32_Addr *offset_ptr_ram;

	do {
		unsigned int type = ELF32_R_TYPE(re_src->r_info);

		if (type != R_386_RELATIVE) {
			printf("%s: unsupported relocation type 0x%x "
			       "at %p, ", __func__, type, re_src);
			printf("offset = 0x%x\n", re_src->r_offset);
			continue;
		}

		/* Get the location from the relocation entry */
		offset_ptr_rom = (Elf32_Addr *)(uintptr_t)re_src->r_offset;

		/* Check that the location of the relocation is in .text */
		if (offset_ptr_rom >= (Elf32_Addr *)(uintptr_t)text_base &&
		    offset_ptr_rom < (Elf32_Addr *)(text_base + size)) {

			/* Switch to the in-RAM version */
			offset_ptr_ram = (Elf32_Addr *)((ulong)offset_ptr_rom +
							gd->reloc_off);

			/* Check that the target points into .text */
			if (*offset_ptr_ram >= text_base &&
			    *offset_ptr_ram <= text_base + size) {
				*offset_ptr_ram += gd->reloc_off;
			} else {
				debug("   %p: rom reloc %x, ram %p, value %x, limit %lX\n",
				      re_src, re_src->r_offset, offset_ptr_ram,
				      *offset_ptr_ram, text_base + size);
			}
		} else {
			debug("   %p: rom reloc %x outside image\n", re_src,
			      re_src->r_offset);
		}

	} while (++re_src < re_end);
}
#endif

/**
 * reloc_one() - Store a relocated value at one location
 *
 * Checks that the location lies within the image and that the value it
 * holds looks like a link-time address, as the fixup functions above do,
 * then stores the addend plus the relocation offset, resetting any value
 * which was changed before relocation. The 32-bit REL table carries no
 * addends, so there the offset is added to the value in place, as the
 * unpacked loop does.
 *
 * @text_base: Link address of the image
 * @size: Size of the region which runs out of RAM
 * @offset: Link address of the location to fix up
 * @delta: Difference between the addend and the location; unused on
 *	32-bit
 */
static void reloc_one(unsigned int text_base, uintptr_t size, ulong offset,
		      long delta)
{
	ulong *ptr;

	if (offset < text_base || offset >= text_base + size) {
		debug("   packed reloc %lx outside image\n", offset);
		return;
	}
	ptr = (ulong *)(offset + gd->reloc_off);
	if (*ptr >= text_base && *ptr <= text_base + size) {
		if (IS_ENABLED(CONFIG_X86_64))
			*ptr = offset + delta + gd->reloc_off;
		else
			*ptr += gd->reloc_off;
	} else {
		debug("   packed reloc %lx: value %lx, limit %lX\n", offset,
		      *ptr, text_base + size);
	}
}

/**
 * next_step() - Decode the next delta step from a packed table
 *
 * Reads one zigzag-encoded ULEB128 value and advances the cursor.
 *
 * @stepp: Cursor in the encoded bytes; updated on return
 * Return: the decoded, signed step
 */
static long next_step(const u8 **stepp)
{
	const u8 *p = *stepp;
	uint shift = 0;
	u64 val = 0;
	u8 byte;

	do {
		byte = *p++;
		val |= (u64)(byte & 0x7f) << shift;
		shift += 7;
	} while (byte & 0x80);
	*stepp = p;

	/*
	 * Accumulate at 64 bits, since on 32-bit the first gap is an
	 * absolute address whose zigzag encoding needs 33 bits; the
	 * truncation on return wraps correctly.
	 */
	return (long)((val >> 1) ^ -(s64)(val & 1));
}

/**
 * do_packed_reloc_fixups() - Decode a packed relocation table
 *
 * The table is packed (see tools/packrela.c): two size words, then the
 * location data, then on 64-bit one zigzag-encoded ULEB128 delta step
 * per location, in decode order. On x86 a relocation can sit at any
 * byte offset, such as inside an instruction, so the location data is a
 * zigzag-encoded ULEB128 gap from each location to the next, rather
 * than the DT_RELR words other architectures use. On 64-bit the running
 * sum of the delta steps gives each location's delta, and the location
 * plus its delta is the addend to store; the 32-bit REL table has no
 * addends, so there are no steps and the offset is added in place.
 *
 * @text_base: Link address of the image
 * @size: Size of the region which runs out of RAM
 */
static void do_packed_reloc_fixups(unsigned int text_base, uintptr_t size)
{
	ulong *ptr = (ulong *)__rel_dyn_start;
	const u8 *step = (u8 *)(ptr + 2) + ptr[1];
	const u8 *gap = (u8 *)(ptr + 2);
	const u8 *end = gap + ptr[1];
	long delta = 0;
	ulong base = 0;

	while (gap < end) {
		base += next_step(&gap);
		if (IS_ENABLED(CONFIG_X86_64))
			delta += next_step(&step);
		reloc_one(text_base, size, base, delta);
	}
}

/*
 * The relocation table can be corrupted by .bss writes before relocation.
 * Validate types, locations and targets to reject most corrupted entries.
 * Please see this commit message for more information:
 *    62f7970a x86: Add error checking to x86 relocation code
 */
int do_elf_reloc_fixups(void)
{
	void *re_src = (void *)__rel_dyn_start;
	void *re_end = (void *)__rel_dyn_end;
	uint text_base;

	/* The size of the region of u-boot that runs out of RAM. */
	uintptr_t size = (uintptr_t)__bss_end - (uintptr_t)__text_start;

	if (gd->flags & GD_FLG_SKIP_RELOC)
		return 0;
	if (re_src == re_end)
		panic("No relocation data");

#ifdef CONFIG_PPL_TEXT_BASE
	text_base = CONFIG_PPL_TEXT_BASE;
#else
	panic("No CONFIG_PPL_TEXT_BASE");
#endif
	if (IS_ENABLED(CONFIG_RELA_PACK)) {
		do_packed_reloc_fixups(text_base, size);
		return 0;
	}
#if IS_ENABLED(CONFIG_X86_64)
	do_elf_reloc_fixups64(text_base, size, re_src, re_end);
#else
	do_elf_reloc_fixups32(text_base, size, re_src, re_end);
#endif

	return 0;
}
