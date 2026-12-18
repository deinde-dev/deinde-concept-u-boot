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
 * offset. The packed table therefore keeps a 32-bit delta for each
 * location, from which the decoder recovers the addend.
 *
 * The packed table starts with a 64-bit word holding the size in bytes
 * of everything which follows it, then a second word holding the size
 * in bytes of the location words. Each location word is either an
 * address entry (bit 0 clear), naming a location to relocate and
 * setting the base for bitmaps which follow, or a bitmap entry (bit 0
 * set), where bit n set means that the (n - 1)th 64-bit word after the
 * base must be relocated. Each bitmap entry covers 63 words and
 * advances the base. This is the DT_RELR format. After the location
 * words comes one variable-length value for each location, in the order
 * the locations decode. Each value is the step from the previous
 * location's delta to this one's, zigzag-encoded as ULEB128 bytes,
 * where a delta is the addend for a location minus the location itself.
 * Consecutive relocations step by nearly constant strides, so most
 * steps fit in one byte.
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
 * @rel_type: type number of a relative relocation
 * @abs_type: type number of an absolute (symbol) relocation, or 0 if
 *	these are not allowed
 */
struct machine_info {
	int machine;
	uint32_t rel_type;
	uint32_t abs_type;
};

static const struct machine_info machines[] = {
	{ EM_AARCH64, R_AARCH64_RELATIVE, 0 },
	{ EM_RISCV, R_RISCV_RELATIVE, R_RISCV_64 },
	{ EM_X86_64, R_X86_64_RELATIVE, 0 },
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
		"Packs the '.rela.dyn' section of a U-Boot ELF image in place,\n"
		"writing each addend into the image and shrinking the section,\n"
		"so that objcopy produces a smaller binary. Running it on an\n"
		"image which is already packed has no effect.\n"
		"\n"
		"Options:\n"
		"  -h    show this help\n",
		prog);
}

/**
 * map_image() - Map an ELF image read-write and check its format
 *
 * @fname: Filename to map
 * Return: mapped image, or NULL on error, with a message shown
 */
static uint8_t *map_image(const char *fname)
{
	struct stat st;
	uint8_t *buf;
	int fd;

	fd = open(fname, O_RDWR);
	if (fd < 0 || fstat(fd, &st)) {
		err("Cannot open %s: %s", fname, strerror(errno));
		return NULL;
	}
	buf = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
		   0);
	close(fd);
	if (buf == MAP_FAILED) {
		err("Cannot map %s: %s", fname, strerror(errno));
		return NULL;
	}

	if (memcmp(buf, ELFMAG, SELFMAG) ||
	    buf[EI_CLASS] != ELFCLASS64 || buf[EI_DATA] != ELFDATA2LSB) {
		err("%s is not a little-endian 64-bit ELF", fname);
		return NULL;
	}

	return buf;
}

/**
 * find_rela() - Find the '.rela.dyn' section of an image
 *
 * @buf: Mapped ELF image
 * Return: section header for '.rela.dyn', or NULL if there is none
 */
static Elf64_Shdr *find_rela(uint8_t *buf)
{
	Elf64_Ehdr *ehdr = (Elf64_Ehdr *)buf;
	Elf64_Shdr *shdr = (Elf64_Shdr *)(buf + ehdr->e_shoff);
	const char *shstr = (char *)buf + shdr[ehdr->e_shstrndx].sh_offset;
	size_t i;

	for (i = 0; i < ehdr->e_shnum; i++) {
		if (!strcmp(shstr + shdr[i].sh_name, ".rela.dyn"))
			return &shdr[i];
	}

	return NULL;
}

/**
 * find_dynsym() - Find the dynamic-symbol table of an image
 *
 * @buf: Mapped ELF image
 * Return: section header for the SHT_DYNSYM section, or NULL if there
 *	is none
 */
static Elf64_Shdr *find_dynsym(uint8_t *buf)
{
	Elf64_Ehdr *ehdr = (Elf64_Ehdr *)buf;
	Elf64_Shdr *shdr = (Elf64_Shdr *)(buf + ehdr->e_shoff);
	size_t i;

	for (i = 0; i < ehdr->e_shnum; i++) {
		if (shdr[i].sh_type == SHT_DYNSYM)
			return &shdr[i];
	}

	return NULL;
}

/**
 * find_file_offset() - Map a virtual address to a file offset
 *
 * @shdr: Section-header table
 * @count: Number of section headers
 * @addr: Virtual address to look up
 * Return: file offset holding @addr, or 0 if it is not in any section
 */
static uint64_t find_file_offset(const Elf64_Shdr *shdr, int count,
				 uint64_t addr)
{
	int i;

	for (i = 0; i < count; i++) {
		const Elf64_Shdr *sh = &shdr[i];

		if (sh->sh_type != SHT_PROGBITS || !(sh->sh_flags & SHF_ALLOC))
			continue;
		if (addr >= sh->sh_addr && addr < sh->sh_addr + sh->sh_size)
			return sh->sh_offset + addr - sh->sh_addr;
	}

	return 0;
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
 * duplicates dropped.
 *
 * @buf: Mapped ELF image
 * @rela: Section header for '.rela.dyn'
 * @rels: Returns the sorted list of relocations; must have room for one
 *	entry per relocation
 * Return: number of relocations, or -1 on error, with a message shown
 */
static ssize_t collect_relocs(uint8_t *buf, const Elf64_Shdr *rela,
			      struct reloc *rels)
{
	Elf64_Ehdr *ehdr = (Elf64_Ehdr *)buf;
	Elf64_Shdr *shdr = (Elf64_Shdr *)(buf + ehdr->e_shoff);
	size_t count = rela->sh_size / sizeof(Elf64_Rela);
	const struct machine_info *mach = NULL;
	const Elf64_Sym *dynsym = NULL;
	size_t i, nrel, nsym = 0;

	for (i = 0; i < ARRAY_SIZE(machines); i++) {
		if (machines[i].machine == ehdr->e_machine)
			mach = &machines[i];
	}
	if (!mach)
		return err("Unsupported machine %d", ehdr->e_machine);

	for (i = 0; i < count; i++) {
		const Elf64_Rela *ent =
			(Elf64_Rela *)(buf + rela->sh_offset) + i;
		uint32_t type = ELF64_R_TYPE(ent->r_info);
		uint64_t loc, value;

		if (type == mach->rel_type) {
			value = ent->r_addend;
		} else if (mach->abs_type && type == mach->abs_type) {
			size_t sym = ELF64_R_SYM(ent->r_info);

			if (!dynsym) {
				const Elf64_Shdr *ds = find_dynsym(buf);

				if (!ds)
					return err("No dynamic-symbol table");
				dynsym = (Elf64_Sym *)(buf + ds->sh_offset);
				nsym = ds->sh_size / sizeof(Elf64_Sym);
			}
			if (sym >= nsym) {
				return err("Invalid symbol %zu at index %zu",
					   sym, i);
			}
			value = dynsym[sym].st_value + ent->r_addend;
		} else {
			return err("Unsupported relocation type %u at index %zu",
				   type, i);
		}
		if (ent->r_offset & 1) {
			return err("Relocation offset %#lx is not even",
				   (unsigned long)ent->r_offset);
		}
		if ((int64_t)(value - ent->r_offset) != (int32_t)(value - ent->r_offset)) {
			return err("Delta for offset %#lx does not fit in 32 bits",
				   (unsigned long)ent->r_offset);
		}

		/* ensure the location holds the linked value */
		loc = find_file_offset(shdr, ehdr->e_shnum, ent->r_offset);
		if (!loc) {
			return err("Relocation offset %#lx is outside the image",
				   (unsigned long)ent->r_offset);
		}
		memcpy(buf + loc, &value, sizeof(uint64_t));
		rels[i].off = ent->r_offset;
		rels[i].val = value;
	}

	qsort(rels, count, sizeof(*rels), cmp_reloc);

	/* drop duplicates, which carry the same value */
	for (i = 0, nrel = 0; i < count; i++) {
		if (!nrel || rels[i].off != rels[nrel - 1].off)
			rels[nrel++] = rels[i];
		else if (rels[i].val != rels[nrel - 1].val)
			return err("Conflicting values for offset %#lx",
				   (unsigned long)rels[i].off);
	}

	return nrel;
}

/**
 * encode_relr() - Encode sorted relocation offsets in the DT_RELR format
 *
 * @rels: Sorted list of relocations
 * @count: Number of relocations
 * @out: Returns the packed words; must have room for @count words
 * Return: number of words written
 */
static size_t encode_relr(const struct reloc *rels, size_t count,
			  uint64_t *out)
{
	size_t i = 0, n = 0;

	while (i < count) {
		uint64_t base;

		out[n++] = rels[i++].off;
		base = out[n - 1] + 8;
		while (i < count && rels[i].off - base < 63 * 8 &&
		       !((rels[i].off - base) & 7)) {
			uint64_t bits = 0;

			while (i < count && rels[i].off - base < 63 * 8 &&
			       !((rels[i].off - base) & 7)) {
				bits |= 1ULL << ((rels[i].off - base) / 8 + 1);
				i++;
			}
			out[n++] = bits | 1;
			base += 63 * 8;
		}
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
 * @out: Returns the encoded bytes; must have room for 5 bytes per
 *	relocation
 * Return: number of bytes written
 */
static size_t encode_deltas(const struct reloc *rels, size_t nrel,
			    uint8_t *out)
{
	int64_t prev = 0;
	size_t i, n = 0;

	for (i = 0; i < nrel; i++) {
		int64_t delta = rels[i].val - rels[i].off;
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
 * write_packed() - Write the packed table and update the ELF headers
 *
 * Writes the two size words, the packed words and the encoded delta
 * steps over the old table, shrinks the section and marks it as plain
 * data, then shrinks the program segment which ends with the table.
 *
 * @buf: Mapped ELF image
 * @rela: Section header for '.rela.dyn'
 * @packed: Packed words to write
 * @nword: Number of packed words
 * @deltas: Encoded delta steps to write after them
 * @delta_size: Number of encoded bytes
 * Return: 0 on success, -1 if the packed table would not fit
 */
static int write_packed(uint8_t *buf, Elf64_Shdr *rela,
			const uint64_t *packed, size_t nword,
			const uint8_t *deltas, size_t delta_size)
{
	Elf64_Ehdr *ehdr = (Elf64_Ehdr *)buf;
	Elf64_Phdr *phdr = (Elf64_Phdr *)(buf + ehdr->e_phoff);
	uint64_t packed_size = nword * sizeof(uint64_t);
	uint64_t padded = (delta_size + 7) & ~7ULL;
	uint64_t total = sizeof(uint64_t) + packed_size + padded;
	uint64_t rela_addr = rela->sh_addr;
	uint64_t rela_size = rela->sh_size;
	uint8_t *out = buf + rela->sh_offset;
	size_t i;

	if (sizeof(uint64_t) + total > rela_size)
		return err("Packed table is larger than the original");

	memcpy(out, &total, sizeof(uint64_t));
	memcpy(out + 8, &packed_size, sizeof(uint64_t));
	memcpy(out + 16, packed, packed_size);
	out += 16 + packed_size;
	memset(out, '\0', padded);
	memcpy(out, deltas, delta_size);
	rela->sh_size = sizeof(uint64_t) + total;
	rela->sh_type = SHT_PROGBITS;
	rela->sh_entsize = 0;

	for (i = 0; i < ehdr->e_phnum; i++) {
		Elf64_Phdr *ph = &phdr[i];

		if (ph->p_type != PT_LOAD)
			continue;
		if (rela_addr >= ph->p_vaddr &&
		    rela_addr + rela_size == ph->p_vaddr + ph->p_filesz) {
			uint64_t newsz = rela_addr + rela->sh_size -
				ph->p_vaddr;

			if (ph->p_memsz == ph->p_filesz)
				ph->p_memsz = newsz;
			ph->p_filesz = newsz;
		}
	}

	return 0;
}

int main(int argc, char **argv)
{
	size_t count, nword, ndelta;
	struct reloc *rels;
	const char *fname;
	Elf64_Shdr *rela;
	uint64_t *packed;
	uint8_t *deltas;
	ssize_t nrel;
	uint8_t *buf;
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

	buf = map_image(fname);
	if (!buf)
		return 1;

	rela = find_rela(buf);
	if (!rela) {
		err("%s has no .rela.dyn section", fname);
		return 1;
	}

	/* the section type changes once it is packed, so skip it then */
	if (rela->sh_type != SHT_RELA)
		return 0;
	if (rela->sh_size % sizeof(Elf64_Rela)) {
		err("Relocation-section size %#lx invalid",
		    (unsigned long)rela->sh_size);
		return 1;
	}

	count = rela->sh_size / sizeof(Elf64_Rela);
	rels = malloc(count * sizeof(*rels));
	packed = malloc((count + 1) * sizeof(*packed));
	deltas = malloc(count * 5);
	if (!rels || !packed || !deltas) {
		err("Out of memory");
		return 1;
	}

	nrel = collect_relocs(buf, rela, rels);
	if (nrel < 0)
		return 1;

	nword = encode_relr(rels, nrel, packed);
	ndelta = encode_deltas(rels, nrel, deltas);
	if (write_packed(buf, rela, packed, nword, deltas, ndelta))
		return 1;

	free(rels);
	free(packed);
	free(deltas);

	return 0;
}
