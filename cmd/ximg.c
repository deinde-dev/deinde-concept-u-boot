// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2000-2004
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 *
 * (C) Copyright 2003
 * Kai-Uwe Bloem, Auerswald GmbH & Co KG, <linux-development@auerswald.de>
 */

/*
 * Multi Image extract
 */
#include <command.h>
#include <cpu_func.h>
#include <env.h>
#include <getopt.h>
#include <gzip.h>
#if IS_ENABLED(CONFIG_ZSTD)
#include <linux/zstd.h>
#endif
#include <image.h>
#include <malloc.h>
#include <mapmem.h>
#include <watchdog.h>
#if defined(CONFIG_BZIP2)
#include <bzlib.h>
#endif
#include <asm/byteorder.h>
#include <asm/cache.h>
#include <asm/io.h>
#include <u-boot/zlib.h>

/* reported by both image formats, so too long for one line at either */
#define LOAD_ADDR_MSG	"Must specify load address for imxtract command " \
			"with compressed image\n"

static int do_imgextract(struct getopt_state *gs)
{
	int		argc = gs->argc;
	char *const	*argv = gs->argv;
	ulong		addr = image_load_addr;
	ulong		dest = 0;
	ulong		data, len;
	void		*ptr, *dst;
	int		verify;
	int		ret = 1;
	int		part = 0;
#if defined(CONFIG_LEGACY_IMAGE_FORMAT)
	ulong		count;
	struct legacy_img_hdr	*hdr = NULL;
#endif
#if defined(CONFIG_FIT)
	const char	*uname = NULL;
	const void*	fit_hdr;
	int		noffset;
	const void	*fit_data;
	size_t		fit_len;
#endif
#ifdef CONFIG_GZIP
	uint		unc_len = CONFIG_SYS_XIMG_LEN;
#endif
	uint8_t		comp;

	verify = env_get_yesno("verify");

	if (argc > 1) {
		addr = hextoul(argv[1], NULL);
	}
	if (argc > 2) {
		part = hextoul(argv[2], NULL);
#if defined(CONFIG_FIT)
		uname = argv[2];
#endif
	}
	if (argc > 3) {
		dest = hextoul(argv[3], NULL);
	}

	/*
	 * Map both addresses here, so that the single exit path can unmap
	 * them. The destination is mapped even when the command is not asked
	 * to copy anything, in which case it is unused
	 */
	ptr = map_sysmem(addr, 0);
	dst = map_sysmem(dest, 0);

	switch (genimg_get_format(ptr)) {
#if defined(CONFIG_LEGACY_IMAGE_FORMAT)
	case IMAGE_FORMAT_LEGACY:

		printf("## Copying part %d from legacy image "
			"at %08lx ...\n", part, addr);

		hdr = ptr;
		if (!image_check_magic(hdr)) {
			cmd_err("Bad Magic Number\n");
			goto done;
		}

		if (!image_check_hcrc(hdr)) {
			cmd_err("Bad Header Checksum\n");
			goto done;
		}
#ifdef DEBUG
		image_print_contents(hdr);
#endif

		if (!image_check_type(hdr, IH_TYPE_MULTI) &&
		    !image_check_type(hdr, IH_TYPE_SCRIPT)) {
			cmd_err("Wrong Image Type for imxtract command\n");
			goto done;
		}

		comp = image_get_comp(hdr);
		if ((comp != IH_COMP_NONE) && (argc < 4)) {
			cmd_err(LOAD_ADDR_MSG);
			goto done;
		}

		if (verify) {
			printf("   Verifying Checksum ... ");
			if (!image_check_dcrc(hdr)) {
				printf("Bad Data CRC\n");
				goto done;
			}
			printf("OK\n");
		}

		count = image_multi_count(hdr);
		if (part >= count) {
			cmd_err("Bad Image Part\n");
			goto done;
		}

		image_multi_getimg(hdr, part, &data, &len);
		break;
#endif
#if defined(CONFIG_FIT)
	case IMAGE_FORMAT_FIT:
		if (uname == NULL) {
			cmd_err("No FIT subimage unit name\n");
			goto done;
		}

		printf("## Copying '%s' subimage from FIT image "
			"at %08lx ...\n", uname, addr);

		fit_hdr = ptr;
		if (fit_check_format(fit_hdr, IMAGE_SIZE_INVAL)) {
			cmd_err("Bad FIT image format\n");
			goto done;
		}

		/* get subimage node offset */
		noffset = fit_image_get_node(fit_hdr, uname);
		if (noffset < 0) {
			cmd_err("Can't find '%s' FIT subimage\n", uname);
			goto done;
		}

		if (!fit_image_check_comp(fit_hdr, noffset, IH_COMP_NONE)
		    && (argc < 4)) {
			cmd_err(LOAD_ADDR_MSG);
			goto done;
		}

		/* verify integrity */
		if (verify) {
			if (!fit_image_verify(fit_hdr, noffset)) {
				puts("Bad Data Hash\n");
				goto done;
			}
		}

		/* get subimage/external data address and length */
		if (fit_image_get_data(fit_hdr, noffset, &fit_data, &fit_len)) {
			cmd_err("Could not find script subimage data\n");
			goto done;
		}

		if (fit_image_get_comp(fit_hdr, noffset, &comp))
			comp = IH_COMP_NONE;

		data = (ulong)fit_data;
		len = (ulong)fit_len;
		break;
#endif
	default:
		cmd_err("Invalid image type for imxtract\n");
		goto done;
	}

	if (argc > 3) {
		switch (comp) {
		case IH_COMP_NONE:
#if defined(CONFIG_HW_WATCHDOG) || defined(CONFIG_WATCHDOG)
			{
				size_t l = len;
				size_t tail;
				void *to = dst;
				void *from = (void *)data;

				printf("   Loading part %d ... ", part);

				while (l > 0) {
					tail = (l > CHUNKSZ) ? CHUNKSZ : l;
					schedule();
					memmove(to, from, tail);
					to += tail;
					from += tail;
					l -= tail;
				}
			}
#else	/* !(CONFIG_HW_WATCHDOG || CONFIG_WATCHDOG) */
			printf("   Loading part %d ... ", part);
			memmove(dst, (char *)data, len);
#endif	/* CONFIG_HW_WATCHDOG || CONFIG_WATCHDOG */
			break;
#ifdef CONFIG_GZIP
		case IH_COMP_GZIP:
			{
				int err;

				printf("   Uncompressing part %d ... ", part);
				err = gunzip(dst, unc_len, (uchar *)data,
					     &len);
				if (err == Z_BUF_ERROR) {
					cmd_err("Image too large: increase CONFIG_SYS_XIMG_LEN\n");
					goto done;
				} else if (err != 0) {
					cmd_err("GUNZIP ERROR - image not loaded\n");
					goto done;
				}
			}
			break;
#endif
#if defined(CONFIG_BZIP2) && defined(CONFIG_LEGACY_IMAGE_FORMAT)
		case IH_COMP_BZIP2:
			{
				int i;

				printf("   Uncompressing part %d ... ", part);
				/*
				 * If we've got less than 4 MB of malloc()
				 * space, use slower decompression algorithm
				 * which requires at most 2300 KB of memory.
				 */
				i = BZ2_bzBuffToBuffDecompress(
					map_sysmem(ntohl(hdr->ih_load), 0),
					&unc_len, (char *)data, len,
					CONFIG_SYS_MALLOC_LEN < (4096 * 1024),
					0);
				if (i != BZ_OK) {
					cmd_err("BUNZIP2 ERROR %d - "
						"image not loaded\n", i);
					goto done;
				}
			}
			break;
#endif /* CONFIG_BZIP2 */
#if IS_ENABLED(CONFIG_ZSTD)
		case IH_COMP_ZSTD:
			{
				int err;
				struct abuf in, out;

				printf("   Uncompressing part %d ... ", part);

				abuf_init_set(&in, (void *)data, len);
				abuf_init_set(&out, dst, unc_len);
				err = zstd_decompress(&in, &out);
				if (err < 0) {
					cmd_err("ZSTD ERROR %d - image not loaded\n",
						err);
					goto done;
				}
				len = err;
			}
			break;
#endif
		default:
			cmd_err("Unimplemented compression type %d\n", comp);
			goto done;
		}
		puts("OK\n");
	}

	flush_cache(dest, ALIGN(len, ARCH_DMA_MINALIGN));

	env_set_hex("fileaddr", map_to_sysmem((void *)data));
	env_set_hex("filesize", len);

	ret = 0;
done:
	unmap_sysmem(dst);
	unmap_sysmem(ptr);

	return ret;
}

U_BOOT_LONGHELP(imgextract,
	"addr part [dest]\n"
	"    - extract <part> from legacy image at <addr> and copy to <dest>"
#if defined(CONFIG_FIT)
	"\n"
	"addr uname [dest]\n"
	"    - extract <uname> subimage from FIT image at <addr> and copy to <dest>"
#endif
	);

U_BOOT_CMD_NOOPTS(
	imxtract, 4, 1, do_imgextract,
	"extract a part of a multi-image", imgextract_help_text
);
