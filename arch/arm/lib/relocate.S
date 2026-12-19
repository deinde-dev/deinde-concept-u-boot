/* SPDX-License-Identifier: GPL-2.0+ */
/*
 *  relocate - common relocation function for ARM U-Boot
 *
 *  Copyright (c) 2013  Albert ARIBAUD <albert.u.boot@aribaud.net>
 */

#include <asm-offsets.h>
#include <asm/assembler.h>
#include <config.h>
#include <elf.h>
#include <linux/linkage.h>
#ifdef CONFIG_CPU_V7M_V8M
#include <asm/armv7m.h>
#endif

/*
 * Default/weak exception vectors relocation routine
 *
 * This routine covers the standard ARM cases: normal (0x00000000),
 * high (0xffff0000) and VBAR. SoCs which do not comply with any of
 * the standard cases must provide their own, strong, version.
 */

	.section	.text.relocate_vectors,"ax",%progbits

WEAK(relocate_vectors)

#ifdef CONFIG_CPU_V7M_V8M
	/*
	 * On ARMv7-M we only have to write the new vector address
	 * to VTOR register.
	 */
	ldr	r0, [r9, #GD_RELOCADDR]	/* r0 = gd->relocaddr */
	ldr	r1, =V7M_SCB_BASE
	str	r0, [r1, V7M_SCB_VTOR]
#else
#ifdef CONFIG_HAS_VBAR
	/*
	 * If the ARM processor has the security extensions,
	 * use VBAR to relocate the exception vectors.
	 */
	ldr	r0, [r9, #GD_RELOCADDR]	/* r0 = gd->relocaddr */
	mcr     p15, 0, r0, c12, c0, 0  /* Set VBAR */
#else
	/*
	 * Copy the relocated exception vectors to the
	 * correct address
	 * CP15 c1 V bit gives us the location of the vectors:
	 * 0x00000000 or 0xFFFF0000.
	 */
	ldr	r0, [r9, #GD_RELOCADDR]	/* r0 = gd->relocaddr */
	mrc	p15, 0, r2, c1, c0, 0	/* V bit (bit[13]) in CP15 c1 */
	ands	r2, r2, #(1 << 13)
	ldreq	r1, =0x00000000		/* If V=0 */
	ldrne	r1, =0xFFFF0000		/* If V=1 */
	ldmia	r0!, {r2-r8,r10}
	stmia	r1!, {r2-r8,r10}
	ldmia	r0!, {r2-r8,r10}
	stmia	r1!, {r2-r8,r10}
#endif
#endif
	ret	lr

ENDPROC(relocate_vectors)

/*
 * void relocate_code(addr_moni)
 *
 * This function relocates the monitor code.
 *
 * NOTE:
 * To prevent the code below from containing references with an R_ARM_ABS32
 * relocation record type, we never refer to linker-defined symbols directly.
 * Instead, we declare literals which contain their relative location with
 * respect to relocate_code, and at run time, add relocate_code back to them.
 */

ENTRY(relocate_code)
relocate_base:
	adr	r3, relocate_base

#ifdef CONFIG_SKIP_RELOCATE_CODE
	mov r4,	#CONFIG_SKIP_RELOCATE_CODE_DATA_OFFSET

	ldr	r1, _data_start_ofs
	add	r5, r1, r3		/* r5 <- Run &__data_start */
	ldr	r1, _data_end_ofs
	add	r6, r1, r3		/* r6 <- Run &__data_end */
#else
	ldr	r1, _image_copy_start_ofs
	add	r1, r3			/* r1 <- Run &__image_copy_start */
	subs	r4, r0, r1		/* r4 <- Run to copy offset      */
	beq	relocate_done		/* skip relocation               */
	ldr	r2, _image_copy_end_ofs
	add	r2, r3			/* r2 <- Run &__image_copy_end   */
copy_loop:
	ldmia	r1!, {r10-r11}		/* copy from source address [r1] */
	stmia	r0!, {r10-r11}		/* copy to   target address [r0] */
	cmp	r1, r2			/* until source end address [r2] */
	blo	copy_loop
#endif

	/*
	 * fix .rel.dyn relocations
	 */
	ldr	r1, _rel_dyn_start_ofs
	add	r2, r1, r3		/* r2 <- Run &__rel_dyn_start */
	ldr	r1, _rel_dyn_end_ofs
	add	r3, r1, r3		/* r3 <- Run &__rel_dyn_end */
#ifdef CONFIG_RELA_PACK
	/*
	 * The table is packed (see tools/packrela.c): two size words,
	 * then location words, which are address entries (bit 0 clear),
	 * each naming a location to fix and setting the base for bitmap
	 * entries (bit 0 set), in which bit n covers the (n - 1)th word
	 * after the base. REL entries carry no addends, so there are no
	 * delta steps: each location's value gains the offset in place,
	 * just as the unpacked loop does.
	 *
	 * rel_fix adds the offset at the location in \loc, clobbering
	 * r8 and r10.
	 */
	.macro rel_fix loc
	add	r8, \loc, r4		/* r8 <- location to fix up */
	ldr	r10, [r8]
#ifdef CONFIG_SKIP_RELOCATE_CODE
	/* Test whether this is data, if not, do not relocate. */
	cmp	r10, r5
	blt	8008f
	cmp	r10, r6
	bgt	8008f
#endif
	add	r10, r10, r4
	str	r10, [r8]
8008 :
	.endm

	ldr	r0, [r2, #4]		/* r0 <- size of the location words */
	add	r2, r2, #8		/* r2 <- the first location word */
	add	r3, r2, r0		/* r3 <- end of the location words */
	mov	r7, #0			/* r7 <- bitmap base location */
8000 :
	cmp	r2, r3
	bhs	relocate_done
	ldr	r0, [r2], #4		/* r0 <- next word */
	tst	r0, #1
	bne	8001f

	/* address entry: fix the location it names */
	add	r7, r0, #4		/* bitmaps cover the words after it */
	rel_fix	r0
	b	8000b

	/* bitmap entry: fix the locations whose bits are set */
8001 :
	mov	r1, r7			/* r1 <- location for bit 1 */
	add	r7, r7, #31 * 4		/* advance the base */
8002 :
	lsrs	r0, r0, #1
	beq	8000b
	tst	r0, #1
	beq	8004f
	rel_fix	r1
8004 :
	add	r1, r1, #4
	b	8002b
#else
fixloop:
	ldmia	r2!, {r0-r1}		/* (r0,r1) <- (SRC location,fixup) */
	and	r1, r1, #0xff
	cmp	r1, #R_ARM_RELATIVE
	bne	fixnext

	/* relative fix: increase location by offset */
	add	r0, r0, r4
	ldr	r1, [r0]

#ifdef CONFIG_SKIP_RELOCATE_CODE
	/* Test whether this is data, if not, do not relocate. */
	cmp	r1, r5
	blt	fixnext
	cmp	r1, r6
	bgt	fixnext
#endif

	add	r1, r1, r4
	str	r1, [r0]
fixnext:
	cmp	r2, r3
	blo	fixloop
#endif

relocate_done:
	ret	lr

ENDPROC(relocate_code)

_image_copy_start_ofs:
	.word	__image_copy_start - relocate_code
_image_copy_end_ofs:
	.word	__image_copy_end - relocate_code
_rel_dyn_start_ofs:
	.word	__rel_dyn_start - relocate_code
_rel_dyn_end_ofs:
	.word	__rel_dyn_end - relocate_code
#ifdef CONFIG_SKIP_RELOCATE_CODE
_data_start_ofs:
	.word	__data_start - relocate_code
_data_end_ofs:
	.word	__data_end - relocate_code
#endif
