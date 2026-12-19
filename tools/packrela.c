// SPDX-License-Identifier: GPL-2.0+
/*
 * Pack the relocation table of a U-Boot ELF image
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 *
 * Almost all the relocations in a U-Boot image are relative, and the
 * linker writes each addend into the image as well as into the
 * relocation entry, so the 24-byte Elf64_Rela entries carry little
 * information beyond the location they name. The few absolute
 * relocations, against symbols, resolve to link-time addresses, which
 * move by the same offset, so they pack the same way once this tool
 * writes the resolved value into the image. The tool rewrites the
 * '.rela.dyn' section contents as a packed table and shrinks the
 * section, so that objcopy produces a smaller binary. A packed table is
 * typically about a tenth of the size of the original section.
 *
 * The locations cannot stand alone: code which runs before relocation
 * may change a word which has a relocation, such as a list head in the
 * data section, and the start-up code must then reset it, as it does
 * with an unpacked table, by storing the addend plus the relocation
 * offset. The packed table therefore keeps a delta for each location,
 * from which the decoder recovers the addend.
 *
 * The packed table starts with a word holding the size in bytes of
 * everything which follows it, then a second word holding the size in
 * bytes of the location words. Each location word is either an address
 * entry (bit 0 clear), naming a location to relocate and setting the
 * base for bitmaps which follow, or a bitmap entry (bit 0 set), where
 * bit n set means that the (n - 1)th word after the base must be
 * relocated. Each bitmap entry covers one word's worth of bits less the
 * tag, so 63 words on a 64-bit image and 31 on a 32-bit one, and
 * advances the base. This is the DT_RELR format, at the image's word
 * size. After the location words comes one variable-length value for
 * each location, in the order the locations decode. Each value is the
 * step from the previous location's delta to this one's, zigzag-encoded
 * as ULEB128 bytes, where a delta is the addend for a location minus
 * the location itself. Consecutive relocations step by nearly constant
 * strides, so most steps fit in one byte.
 *
 * A 32-bit image with a '.rel.dyn' section is packed as locations
 * alone, with no delta steps. REL entries have no addend field, so the
 * in-image value is the only copy and the runtime code adds the offset
 * to it in place, as it always has on those architectures.
 *
 * The code in arch/arm/lib/relocate_64.S decodes this format.
 */

#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define ARRAY_SIZE(x)		(sizeof(x) / sizeof((x)[0]))

static const char *prog = "packrela";

/**
 * struct sec - Neutral view of an ELF section
 *
 * @name: Section name
 * @type: Section type (SHT_...)
 * @flags: Section flags (SHF_...)
 * @addr: Virtual address
 * @off: File offset of the contents
 * @size: Size in bytes
 * @shdr: The section header in the image, for writing changes back
 */
struct sec {
	const char *name;
	uint32_t type;
	uint64_t flags;
	uint64_t addr;
	uint64_t off;
	uint64_t size;
	void *shdr;
};

/**
 * struct image - A mapped ELF image at either word size
 *
 * @buf: Mapped file contents
 * @is64: true for a 64-bit image, false for 32-bit
 * @machine: ELF machine number
 * @secs: Neutral section list
 * @nsec: Number of sections
 */
struct image {
	uint8_t *buf;
	bool is64;
	int machine;
	struct sec *secs;
	size_t nsec;
};

/**
 * struct reloc - A single relocation to pack
 *
 * @off: Location (virtual address) to relocate
 * @val: Linked value for the location (the addend)
 */
struct reloc {
	uint64_t off;
	uint64_t val;
};

/**
 * struct machine_info - Relocation types for a machine
 *
 * @machine: ELF machine number
 * @is64: true for the 64-bit form of the machine
 * @gaps: encode the locations as variable-length gaps rather than in
 *	the DT_RELR format, for machines whose relocations can sit at
 *	any byte offset, such as inside an x86 instruction; linked-in
 *	libraries like openSIL produce these on x86_64 too
 * @rel_type: type number of a relative relocation
 * @abs_type: type number of an absolute (symbol) relocation, or 0 if
 *	these are not allowed
 */
struct machine_info {
	int machine;
	bool is64;
	bool gaps;
	uint32_t rel_type;
	uint32_t abs_type;
};

static const struct machine_info machines[] = {
	{ EM_AARCH64, true, false, R_AARCH64_RELATIVE, 0 },
	{ EM_ARM, false, false, R_ARM_RELATIVE, 0 },
	{ EM_RISCV, true, false, R_RISCV_RELATIVE, R_RISCV_64 },
	{ EM_RISCV, false, false, R_RISCV_RELATIVE, R_RISCV_32 },
	{ EM_X86_64, true, true, R_X86_64_RELATIVE, 0 },
	{ EM_386, false, true, R_386_RELATIVE, 0 },
};

/**
 * err() - Show an error message on stderr
 *
 * Prefixes the message with the program name and adds a newline
 *
 * @fmt: printf() format string, followed by its arguments
 * Return: -1, so the caller can return an error in one statement
 */
static int err(const char *fmt, ...)
{
	va_list args;

	fprintf(stderr, "%s: ", prog);
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fputc('\n', stderr);

	return -1;
}

/**
 * usage() - Show help for the tool
 *
 * @out: Output stream to use
 */
static void usage(FILE *out)
{
	fprintf(out,
		"Usage: %s [-h] <u-boot-elf>\n"
		"\n"
		"Packs the relocation table of a U-Boot ELF image in place,\n"
		"writing each addend into the image and shrinking the section,\n"
		"so that objcopy produces a smaller binary. Running it on an\n"
		"image which is already packed has no effect.\n"
		"\n"
		"Options:\n"
		"  -h    show this help\n",
		prog);
}

/**
 * read_secs() - Build the neutral section list of an image
 *
 * @img: Image to process; the list is stored in it
 * Return: 0 on success, -1 if the image has no sections
 */
static int read_secs(struct image *img)
{
	uint8_t *buf = img->buf;
	const char *shstr;
	size_t i;

	if (img->is64) {
		Elf64_Ehdr *ehdr = (Elf64_Ehdr *)buf;
		Elf64_Shdr *shdr = (Elf64_Shdr *)(buf + ehdr->e_shoff);

		img->machine = ehdr->e_machine;
		img->nsec = ehdr->e_shnum;
		shstr = (char *)buf + shdr[ehdr->e_shstrndx].sh_offset;
		img->secs = calloc(img->nsec, sizeof(struct sec));
		if (!img->secs)
			return err("Out of memory");
		for (i = 0; i < img->nsec; i++) {
			struct sec *sec = &img->secs[i];

			sec->name = shstr + shdr[i].sh_name;
			sec->type = shdr[i].sh_type;
			sec->flags = shdr[i].sh_flags;
			sec->addr = shdr[i].sh_addr;
			sec->off = shdr[i].sh_offset;
			sec->size = shdr[i].sh_size;
			sec->shdr = &shdr[i];
		}
	} else {
		Elf32_Ehdr *ehdr = (Elf32_Ehdr *)buf;
		Elf32_Shdr *shdr = (Elf32_Shdr *)(buf + ehdr->e_shoff);

		img->machine = ehdr->e_machine;
		img->nsec = ehdr->e_shnum;
		shstr = (char *)buf + shdr[ehdr->e_shstrndx].sh_offset;
		img->secs = calloc(img->nsec, sizeof(struct sec));
		if (!img->secs)
			return err("Out of memory");
		for (i = 0; i < img->nsec; i++) {
			struct sec *sec = &img->secs[i];

			sec->name = shstr + shdr[i].sh_name;
			sec->type = shdr[i].sh_type;
			sec->flags = shdr[i].sh_flags;
			sec->addr = shdr[i].sh_addr;
			sec->off = shdr[i].sh_offset;
			sec->size = shdr[i].sh_size;
			sec->shdr = &shdr[i];
		}
	}

	return 0;
}

/**
 * map_image() - Map an ELF image read-write and check its format
 *
 * @fname: Filename to map
 * @img: Returns the mapped image
 * Return: 0 on success, -1 on error, with a message shown
 */
static int map_image(const char *fname, struct image *img)
{
	struct stat st;
	uint8_t *buf;
	int fd;

	fd = open(fname, O_RDWR);
	if (fd < 0 || fstat(fd, &st))
		return err("Cannot open %s: %s", fname, strerror(errno));
	buf = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
		   0);
	close(fd);
	if (buf == MAP_FAILED)
		return err("Cannot map %s: %s", fname, strerror(errno));

	if (memcmp(buf, ELFMAG, SELFMAG) || buf[EI_DATA] != ELFDATA2LSB ||
	    (buf[EI_CLASS] != ELFCLASS64 && buf[EI_CLASS] != ELFCLASS32))
		return err("%s is not a little-endian ELF", fname);
	img->buf = buf;
	img->is64 = buf[EI_CLASS] == ELFCLASS64;

	return read_secs(img);
}

/**
 * find_sec_by_name() - Find a section of an image by name
 *
 * @img: Image to search
 * @name: Section name to find
 * Return: the section, or NULL if there is none
 */
static struct sec *find_sec_by_name(struct image *img, const char *name)
{
	size_t i;

	for (i = 0; i < img->nsec; i++) {
		if (!strcmp(img->secs[i].name, name))
			return &img->secs[i];
	}

	return NULL;
}

/**
 * find_sec_by_type() - Find a section of an image by type
 *
 * @img: Image to search
 * @type: Section type to find
 * Return: the section, or NULL if there is none
 */
static struct sec *find_sec_by_type(struct image *img, uint32_t type)
{
	size_t i;

	for (i = 0; i < img->nsec; i++) {
		if (img->secs[i].type == type)
			return &img->secs[i];
	}

	return NULL;
}

/**
 * find_file_offset() - Map a virtual address to a file offset
 *
 * @img: Image to search
 * @addr: Virtual address to look up
 * Return: file offset holding @addr, or 0 if it is not in any section
 */
static uint64_t find_file_offset(struct image *img, uint64_t addr)
{
	size_t i;

	for (i = 0; i < img->nsec; i++) {
		const struct sec *sec = &img->secs[i];

		if (sec->type != SHT_PROGBITS || !(sec->flags & SHF_ALLOC))
			continue;
		if (addr >= sec->addr && addr < sec->addr + sec->size)
			return sec->off + addr - sec->addr;
	}

	return 0;
}

/**
 * get_reloc() - Read one relocation entry at either word size
 *
 * @img: Image holding the entry
 * @rel: Relocation section
 * @index: Entry number to read
 * @offp: Returns the location the entry names
 * @symp: Returns the symbol number
 * @addendp: Returns the addend; not changed for a REL entry
 * Return: the relocation type
 */
static uint32_t get_reloc(struct image *img, const struct sec *rel,
			  size_t index, uint64_t *offp, uint32_t *symp,
			  int64_t *addendp)
{
	const uint8_t *base = img->buf + rel->off;
	const Elf32_Rel *ent32;

	if (img->is64) {
		const Elf64_Rela *ent = (Elf64_Rela *)base + index;

		*offp = ent->r_offset;
		*symp = ELF64_R_SYM(ent->r_info);
		*addendp = ent->r_addend;
		return ELF64_R_TYPE(ent->r_info);
	}
	if (rel->type == SHT_RELA) {
		const Elf32_Rela *ent = (Elf32_Rela *)base + index;

		*offp = ent->r_offset;
		*symp = ELF32_R_SYM(ent->r_info);
		*addendp = ent->r_addend;
		return ELF32_R_TYPE(ent->r_info);
	}

	ent32 = (Elf32_Rel *)base + index;
	*offp = ent32->r_offset;
	*symp = ELF32_R_SYM(ent32->r_info);

	return ELF32_R_TYPE(ent32->r_info);
}

/**
 * sym_value() - Read the value of a dynamic symbol
 *
 * @img: Image holding the symbol table
 * @dynsym: Dynamic-symbol section
 * @index: Symbol number
 * Return: the symbol value
 */
static uint64_t sym_value(struct image *img, const struct sec *dynsym,
			  size_t index)
{
	const uint8_t *base = img->buf + dynsym->off;

	if (img->is64)
		return ((Elf64_Sym *)base)[index].st_value;

	return ((Elf32_Sym *)base)[index].st_value;
}

/**
 * find_machine() - Look up the machine information for an image
 *
 * @img: Image to look up
 * Return: the machine information, or NULL if the machine is not
 *	supported
 */
static const struct machine_info *find_machine(const struct image *img)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(machines); i++) {
		if (machines[i].machine == img->machine &&
		    machines[i].is64 == img->is64)
			return &machines[i];
	}

	return NULL;
}

/**
 * seg_bounds() - Find the load segment which holds an address
 *
 * @img: Image to search
 * @addr: Virtual address to look for
 * @startp: Returns the start address of the segment
 * @endp: Returns the end address of the segment
 * Return: 0 on success, -1 if no load segment holds the address
 */
static int seg_bounds(struct image *img, uint64_t addr, uint64_t *startp,
		      uint64_t *endp)
{
	size_t i;

	if (img->is64) {
		Elf64_Ehdr *ehdr = (Elf64_Ehdr *)img->buf;
		Elf64_Phdr *phdr = (Elf64_Phdr *)(img->buf + ehdr->e_phoff);

		for (i = 0; i < ehdr->e_phnum; i++) {
			if (phdr[i].p_type == PT_LOAD &&
			    addr >= phdr[i].p_vaddr &&
			    addr < phdr[i].p_vaddr + phdr[i].p_memsz) {
				*startp = phdr[i].p_vaddr;
				*endp = phdr[i].p_vaddr + phdr[i].p_memsz;
				return 0;
			}
		}
	} else {
		Elf32_Ehdr *ehdr = (Elf32_Ehdr *)img->buf;
		Elf32_Phdr *phdr = (Elf32_Phdr *)(img->buf + ehdr->e_phoff);

		for (i = 0; i < ehdr->e_phnum; i++) {
			if (phdr[i].p_type == PT_LOAD &&
			    addr >= phdr[i].p_vaddr &&
			    addr < phdr[i].p_vaddr + phdr[i].p_memsz) {
				*startp = phdr[i].p_vaddr;
				*endp = phdr[i].p_vaddr + phdr[i].p_memsz;
				return 0;
			}
		}
	}

	return err("No load segment holds address %#lx",
		   (unsigned long)addr);
}

static int cmp_reloc(const void *a, const void *b)
{
	const struct reloc *ra = a, *rb = b;

	if (ra->off < rb->off)
		return -1;

	return ra->off > rb->off;
}

/**
 * collect_relocs() - Check each relocation and collect it
 *
 * Checks that each relocation entry is of an allowed type and that its
 * location lies within the image, writes the linked value (the addend,
 * plus the symbol value for an absolute relocation) to the location,
 * then produces the list of relocations, sorted by location with any
 * duplicates dropped. For a REL section there are no addends: the
 * in-image values are used as they are.
 *
 * Relocations whose location lies outside the load segment holding the
 * table are dropped: on x86 the 16-bit start code is linked at a low
 * address and has relocation entries, which the runtime code has always
 * ignored, since they fall outside the image which is copied.
 *
 * @img: Mapped ELF image
 * @rel: Relocation section
 * @entsize: Size in bytes of one relocation entry
 * @rels: Returns the sorted list of relocations; must have room for one
 *	entry per relocation
 * Return: number of relocations, or -1 on error, with a message shown
 */
static ssize_t collect_relocs(struct image *img, const struct sec *rel,
			      size_t entsize, struct reloc *rels)
{
	size_t count = rel->size / entsize;
	const struct machine_info *mach = NULL;
	const struct sec *dynsym = NULL;
	int wordsize = img->is64 ? 8 : 4;
	bool rela = rel->type == SHT_RELA;
	uint64_t seg_start = 0, seg_end = 0;
	size_t i, nrel, n = 0;

	if (seg_bounds(img, rel->addr, &seg_start, &seg_end))
		return -1;
	mach = find_machine(img);
	if (!mach)
		return err("Unsupported machine %d", img->machine);

	for (i = 0; i < count; i++) {
		uint64_t off, loc, value;
		int64_t addend = 0;
		uint32_t type, sym;

		type = get_reloc(img, rel, i, &off, &sym, &addend);
		if (type == mach->rel_type) {
			value = addend;
		} else if (rela && mach->abs_type && type == mach->abs_type) {
			if (!dynsym) {
				dynsym = find_sec_by_type(img, SHT_DYNSYM);
				if (!dynsym)
					return err("No dynamic-symbol table");
			}
			if (sym >= dynsym->size / (img->is64 ?
			    sizeof(Elf64_Sym) : sizeof(Elf32_Sym))) {
				return err("Invalid symbol %u at index %zu",
					   sym, i);
			}
			value = sym_value(img, dynsym, sym) + addend;
		} else {
			return err("Unsupported relocation type %u at index %zu",
				   type, i);
		}

		/* drop entries the runtime code would never look at */
		if (off < seg_start || off >= seg_end)
			continue;
		if (!mach->gaps && (off & 1)) {
			return err("Relocation offset %#lx is not even",
				   (unsigned long)off);
		}
		if (img->is64 &&
		    (int64_t)(value - off) != (int32_t)(value - off)) {
			return err("Delta for offset %#lx does not fit in 32 bits",
				   (unsigned long)off);
		}

		/* for RELA, ensure the location holds the linked value */
		loc = find_file_offset(img, off);
		if (!loc) {
			return err("Relocation offset %#lx is outside the image",
				   (unsigned long)off);
		}
		if (rela)
			memcpy(img->buf + loc, &value, wordsize);
		else
			memcpy(&value, img->buf + loc, wordsize);
		rels[n].off = off;
		rels[n].val = value;
		n++;
	}

	qsort(rels, n, sizeof(*rels), cmp_reloc);

	/* drop duplicates, which carry the same value */
	for (i = 0, nrel = 0; i < n; i++) {
		if (!nrel || rels[i].off != rels[nrel - 1].off)
			rels[nrel++] = rels[i];
		else if (rels[i].val != rels[nrel - 1].val)
			return err("Conflicting values for offset %#lx",
				   (unsigned long)rels[i].off);
	}

	return nrel;
}

/**
 * put_word() - Write one word of the packed table at the image's size
 *
 * @out: Where to write it
 * @wordsize: Word size in bytes (4 or 8)
 * @val: Value to write
 */
static void put_word(uint8_t *out, int wordsize, uint64_t val)
{
	memcpy(out, &val, wordsize);
}

/**
 * encode_relr() - Encode sorted relocation offsets in the DT_RELR format
 *
 * @rels: Sorted list of relocations
 * @count: Number of relocations
 * @wordsize: Word size in bytes (4 or 8)
 * @out: Returns the packed words; must have room for @count words
 * Return: number of words written
 */
static size_t encode_relr(const struct reloc *rels, size_t count,
			  int wordsize, uint8_t *out)
{
	size_t nbit = wordsize * 8 - 1;
	size_t i = 0, n = 0;

	while (i < count) {
		uint64_t base;

		base = rels[i].off + wordsize;
		put_word(out + wordsize * n++, wordsize, rels[i++].off);
		while (i < count && rels[i].off - base < nbit * wordsize &&
		       !((rels[i].off - base) & (wordsize - 1))) {
			uint64_t bits = 0;

			while (i < count &&
			       rels[i].off - base < nbit * wordsize &&
			       !((rels[i].off - base) & (wordsize - 1))) {
				bits |= 1ULL <<
					((rels[i].off - base) / wordsize + 1);
				i++;
			}
			put_word(out + wordsize * n++, wordsize, bits | 1);
			base += nbit * wordsize;
		}
	}

	return n;
}

/**
 * encode_gaps() - Encode sorted relocation offsets as gaps
 *
 * Writes the difference between each location and the one before it,
 * zigzag-encoded as ULEB128 bytes like the delta steps, so the decoder
 * reads both streams the same way. This suits machines whose locations
 * are not word-aligned, which the DT_RELR format cannot hold.
 *
 * @rels: Sorted list of relocations
 * @count: Number of relocations
 * @out: Returns the encoded bytes; must have room for 5 bytes per
 *	relocation plus a word
 * Return: number of bytes written
 */
static size_t encode_gaps(const struct reloc *rels, size_t count,
			  uint8_t *out)
{
	uint64_t prev = 0;
	size_t i, n = 0;

	for (i = 0; i < count; i++) {
		uint64_t zz = (rels[i].off - prev) << 1;

		prev = rels[i].off;
		while (zz >= 0x80) {
			out[n++] = zz | 0x80;
			zz >>= 7;
		}
		out[n++] = zz;
	}

	return n;
}

/**
 * encode_deltas() - Encode the delta steps as zigzag ULEB128 bytes
 *
 * For each relocation, in order, takes the difference between its delta
 * (addend minus location) and the previous relocation's delta, folds
 * the sign into bit 0 and writes the result in little-endian groups of
 * seven bits, with bit 7 of each byte marking a group to follow.
 *
 * @rels: Sorted list of relocations
 * @nrel: Number of relocations
 * @is64: true for a 64-bit image, so deltas are computed at 64 bits
 * @out: Returns the encoded bytes; must have room for 5 bytes per
 *	relocation
 * Return: number of bytes written
 */
static size_t encode_deltas(const struct reloc *rels, size_t nrel,
			    bool is64, uint8_t *out)
{
	int64_t prev = 0;
	size_t i, n = 0;

	for (i = 0; i < nrel; i++) {
		int64_t delta = is64 ? (int64_t)(rels[i].val - rels[i].off) :
			(int32_t)(rels[i].val - rels[i].off);
		uint64_t zz = (uint64_t)(delta - prev) << 1 ^
			((delta - prev) >> 63);

		prev = delta;
		while (zz >= 0x80) {
			out[n++] = zz | 0x80;
			zz >>= 7;
		}
		out[n++] = zz;
	}

	return n;
}

/**
 * shrink_sec() - Shrink a section and the program segment ending with it
 *
 * Sets the new size of the section, marks it as plain data and shrinks
 * the program segment which ends where it used to end.
 *
 * @img: Mapped ELF image
 * @rel: Relocation section to shrink
 * @old_size: Size the section had before packing
 */
static void shrink_sec(struct image *img, struct sec *rel, uint64_t old_size)
{
	uint64_t old_end = rel->addr + old_size;
	size_t i;

	if (img->is64) {
		Elf64_Ehdr *ehdr = (Elf64_Ehdr *)img->buf;
		Elf64_Phdr *phdr = (Elf64_Phdr *)(img->buf + ehdr->e_phoff);
		Elf64_Shdr *shdr = rel->shdr;

		shdr->sh_size = rel->size;
		shdr->sh_type = SHT_PROGBITS;
		shdr->sh_entsize = 0;
		for (i = 0; i < ehdr->e_phnum; i++) {
			Elf64_Phdr *ph = &phdr[i];

			if (ph->p_type != PT_LOAD)
				continue;
			if (rel->addr >= ph->p_vaddr &&
			    old_end == ph->p_vaddr + ph->p_filesz) {
				uint64_t newsz = rel->addr + rel->size -
					ph->p_vaddr;

				if (ph->p_memsz == ph->p_filesz)
					ph->p_memsz = newsz;
				ph->p_filesz = newsz;
			}
		}
	} else {
		Elf32_Ehdr *ehdr = (Elf32_Ehdr *)img->buf;
		Elf32_Phdr *phdr = (Elf32_Phdr *)(img->buf + ehdr->e_phoff);
		Elf32_Shdr *shdr = rel->shdr;

		shdr->sh_size = rel->size;
		shdr->sh_type = SHT_PROGBITS;
		shdr->sh_entsize = 0;
		for (i = 0; i < ehdr->e_phnum; i++) {
			Elf32_Phdr *ph = &phdr[i];

			if (ph->p_type != PT_LOAD)
				continue;
			if (rel->addr >= ph->p_vaddr &&
			    old_end == ph->p_vaddr + ph->p_filesz) {
				uint32_t newsz = rel->addr + rel->size -
					ph->p_vaddr;

				if (ph->p_memsz == ph->p_filesz)
					ph->p_memsz = newsz;
				ph->p_filesz = newsz;
			}
		}
	}
}

/**
 * write_packed() - Write the packed table and update the ELF headers
 *
 * Writes the two size words, the packed location data and any encoded
 * delta steps over the old table, padding the total so that the image
 * still ends on an eight-byte boundary for an appended devicetree, then
 * shrinks the section.
 *
 * @img: Mapped ELF image
 * @rel: Relocation section
 * @packed: Packed location data to write
 * @packed_size: Size of the location data in bytes
 * @deltas: Encoded delta steps to write after them, or NULL for none
 * @delta_size: Number of encoded bytes
 * Return: 0 on success, -1 if the packed table would not fit
 */
static int write_packed(struct image *img, struct sec *rel,
			const uint8_t *packed, size_t packed_size,
			const uint8_t *deltas, size_t delta_size)
{
	int wordsize = img->is64 ? 8 : 4;
	uint64_t total, old_size = rel->size;
	uint8_t *out = img->buf + rel->off;

	total = wordsize + packed_size + delta_size;
	total = ((rel->addr + wordsize + total + 7) & ~7ULL) - rel->addr -
		wordsize;
	if (wordsize + total > old_size)
		return err("Packed table is larger than the original");

	put_word(out, wordsize, total);
	put_word(out + wordsize, wordsize, packed_size);
	memcpy(out + 2 * wordsize, packed, packed_size);
	out += 2 * wordsize + packed_size;
	memset(out, '\0', total - wordsize - packed_size);
	if (deltas)
		memcpy(out, deltas, delta_size);
	rel->size = wordsize + total;
	shrink_sec(img, rel, old_size);

	return 0;
}

int main(int argc, char **argv)
{
	size_t count, packed_size, ndelta = 0, entsize;
	const struct machine_info *mach;
	struct image img = { 0 };
	struct reloc *rels;
	const char *fname;
	uint8_t *packed, *deltas = NULL;
	struct sec *rel;
	ssize_t nrel;
	int opt;

	while ((opt = getopt(argc, argv, "h")) != -1) {
		switch (opt) {
		case 'h':
			usage(stdout);
			return 0;
		default:
			usage(stderr);
			return 1;
		}
	}
	if (argc - optind != 1) {
		usage(stderr);
		return 1;
	}
	fname = argv[optind];

	if (map_image(fname, &img))
		return 1;

	rel = find_sec_by_name(&img, ".rela.dyn");
	if (!rel)
		rel = find_sec_by_name(&img, ".rel.dyn");
	if (!rel) {
		err("%s has no relocation section", fname);
		return 1;
	}

	/* the section type changes once it is packed, so skip it then */
	if (rel->type != SHT_RELA && rel->type != SHT_REL)
		return 0;
	if (rel->type == SHT_RELA)
		entsize = img.is64 ? sizeof(Elf64_Rela) : sizeof(Elf32_Rela);
	else
		entsize = sizeof(Elf32_Rel);
	/*
	 * Take the whole entries: the linker script may align the end of
	 * the section, leaving part of an entry as trailing padding
	 */
	count = rel->size / entsize;
	rels = malloc(count * sizeof(*rels));
	packed = malloc((count + 2) * 8);
	if (rel->type == SHT_RELA)
		deltas = malloc(count * 5);
	if (!rels || !packed || (rel->type == SHT_RELA && !deltas)) {
		err("Out of memory");
		return 1;
	}

	nrel = collect_relocs(&img, rel, entsize, rels);
	if (nrel < 0)
		return 1;

	mach = find_machine(&img);
	if (mach->gaps)
		packed_size = encode_gaps(rels, nrel, packed);
	else
		packed_size = encode_relr(rels, nrel, img.is64 ? 8 : 4,
					  packed) * (img.is64 ? 8 : 4);
	if (deltas)
		ndelta = encode_deltas(rels, nrel, img.is64, deltas);
	if (write_packed(&img, rel, packed, packed_size, deltas, ndelta))
		return 1;

	free(rels);
	free(packed);
	free(deltas);

	return 0;
}
