.. SPDX-License-Identifier: GPL-2.0+
.. sectionauthor:: Simon Glass <sjg@chromium.org>

Packed relocation tables
========================

U-Boot is linked as a position-independent executable, so the linker
emits a relocation table, '.rela.dyn', which the start-up code uses to
fix up the image when it is copied to the top of memory. On arm64 this
table is one of the largest parts of the image, typically 5-8% of the
binary, even though it carries very little information: every entry is a
relative relocation, so it holds only a location and an addend, and the
linker writes the addend into the image as well, so most of each 24-byte
entry is redundant.

With CONFIG_RELA_PACK enabled (the default where it is supported), the
tools/packrela tool rewrites the table in a packed format after linking,
shrinking it to about a tenth of its size, and the relocation code
decodes the packed format instead. The image shrinks accordingly, with
no change in functionality: the same locations are reset to the same
values.

Format
------

The packed table holds the locations in the DT_RELR format used by
dynamic linkers, plus a variable-length delta for each location, from
which its addend is recovered. It starts with two 64-bit words: the size
in bytes of everything which follows the first word, then the size in
bytes of the location words. Each location word is one of:

Address entry (bit 0 clear)
    The address of a location to relocate. It also sets the base address
    for any bitmap entries which follow, to the word after it.

Bitmap entry (bit 0 set)
    A bitmap in which bit n, for n from 1 to 63, indicates that the
    (n - 1)th 64-bit word after the base address must be relocated. Each
    bitmap covers 63 words and advances the base address by that amount,
    so several bitmaps can follow a single address entry.

The deltas follow the location words, one per location in the order the
locations decode; a location plus its delta is the addend. Each is held
as the step from the previous location's delta, zigzag-encoded as
ULEB128 bytes. Consecutive relocations, in a table of pointers to an
array of structures for example, step by nearly constant strides, so
most steps fit in one byte. Relocations also cluster densely, so most
locations are covered by bitmap entries, and the whole table needs a
little over two bytes per relocation.

32-bit images
-------------

A 32-bit image packs the same way at its own word size: the two size
words and the location words are 32 bits wide and a bitmap entry covers
31 words. A 32-bit image with a REL-format table has no addends to
carry: the in-image value is the only copy, so the packed table holds
locations alone and the decoder adds the relocation offset to each value
in place, exactly as the unpacked loop does on those architectures. Note
that this does not reset a word which was changed before relocation;
that has always been so with REL relocations, since there is nothing to
reset it from.

On x86, at either word size, a relocation can name any byte offset, such
as an address inside an instruction, which the DT_RELR format cannot
hold. There the location data is instead one zigzag-encoded ULEB128 gap
from each location to the next, in the same encoding as the delta steps,
at a little over one byte per relocation; on 64-bit the delta steps
still follow, since the table is RELA format. Relocations against the
16-bit start code, which is linked at a low address and never relocated,
are dropped when packing, as the runtime code has always ignored them.

The addends cannot be left out, even though the linker writes each one
into the image. Code which runs before relocation may change a word
which has a relocation entry: a driver probed before relocation may, for
example, add a node to a list head in the data section. The unpacked
relocation code stores addend plus offset at every location, resetting
such words, and the packed decoders keep that behaviour, which is why
they store a value recovered from the delta stream rather than adding
the offset to whatever the location holds.

Operation
---------

The Makefile runs tools/packrela on u-boot after linking. The tool
checks that every entry in '.rela.dyn' is a relative relocation, writes
each addend to the location it names, then sorts the locations, drops
any duplicates and encodes the result in the format above, writing it
over the start of the section. It then shrinks the section and the
program segment which ends with it, so that objcopy produces a smaller
u-boot.bin, and changes the section type from SHT_RELA to SHT_PROGBITS,
which marks the table as packed: running the tool on an image which is
already packed has no effect.

The 'rela_unpack' assembler macro in arch/arm/include/asm/macro.h
decodes the table. It is used in two places: relocate_code(), when the
image relocates itself to the top of memory, and the
position-independent start-up code in arch/arm/cpu/armv8/start.S, when
CONFIG_POSITION_INDEPENDENT fixes up the image at its load address.
On RISC-V the decoder is in the fix_rela_dyn code in
arch/riscv/cpu/start.S and on x86_64 it is written in C, in
arch/x86/lib/relocate.c.

The packed table makes CONFIG_STATIC_RELA and the prelink-riscv step
unnecessary, since these exist only to write the relocated values into
the image, which packrela itself does. On RISC-V it also resolves the
few absolute relocations against symbols, using the dynamic-symbol
table, so the start-up code no longer needs that table at run time.

A devicetree appended to the image, as the SPL FIT loader does, follows
the packed table rather than the '_end' symbol, so fdt_find_separate()
computes the end of the image from the size word at the start of the
table when CONFIG_RELA_PACK is enabled.

Usage
-----

The tool runs automatically as part of the build. To run it by hand on a
freshly linked image::

    tools/packrela u-boot

It modifies the ELF file in place. Use -h to show help.
