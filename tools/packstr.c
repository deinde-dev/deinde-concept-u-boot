// SPDX-License-Identifier: GPL-2.0+
/*
 * Compress a list of strings, so that each can be expanded by itself
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 *
 * The input is a file of nul-terminated strings. The output is an assembler
 * file with three tables, which lib/printf_pack.c describes.
 *
 * This uses byte-pair encoding: find the pair of bytes which appears most often
 * and replace it everywhere with a byte value which the strings do not use,
 * then repeat until there are no more values left. A pair can include the
 * result of an earlier replacement, so one byte may expand to a long sequence.
 *
 * Expansion starts either at the start of a string or the start of a block, so
 * a pair must not cross these.
 */

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <printf_pack.h>

/* A pair must appear more often than this to save space */
#define MIN_COUNT	2

/**
 * struct code - What each byte value expands to
 *
 * @pair: Bytes this expands to; the first is 0 if this is a character
 * @used: true if this value is in use, either for a character or a pair
 * @ends: true if this expands to something with a terminator at the end
 * @depth: Number of bytes of stack needed to expand this
 */
struct code {
	uint8_t pair[2];
	bool used;
	bool ends;
	int depth;
};

/**
 * struct packer - Information about the compression
 *
 * @raw: Strings to compress
 * @raw_size: Number of bytes in @raw
 * @data: Compressed strings
 * @pos: Position in @raw of each byte in @data
 * @size: Number of bytes in @data
 * @codes: Meaning of each byte value
 */
struct packer {
	uint8_t *raw;
	int raw_size;
	uint8_t *data;
	int *pos;
	int size;
	struct code codes[256];
};

static void __attribute__((format(printf, 1, 2), noreturn))
fatal(const char *fmt, ...)
{
	va_list args;

	fprintf(stderr, "packstr: ");
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fprintf(stderr, "\n");
	exit(1);
}

/* Read the strings and check them */
static void read_strings(struct packer *pk, const char *fname)
{
	int max_size = 0, len, i;
	FILE *f;

	f = fopen(fname, "rb");
	if (!f)
		fatal("cannot open '%s'", fname);
	do {
		if (pk->raw_size == max_size) {
			max_size += 0x10000;
			pk->raw = realloc(pk->raw, max_size);
			if (!pk->raw)
				fatal("out of memory");
		}
		len = fread(pk->raw + pk->raw_size, 1, max_size - pk->raw_size,
			    f);
		pk->raw_size += len;
	} while (len);
	if (ferror(f))
		fatal("cannot read '%s'", fname);
	fclose(f);

	if (pk->raw_size && pk->raw[pk->raw_size - 1])
		fatal("the last string has no terminator");

	for (i = 0; i < pk->raw_size; i += len + 1) {
		len = strlen((char *)pk->raw + i);
		if (len >= PRINTF_PACK_MAX_LEN)
			fatal("string has %d characters (max %d): %.40s...",
			      len, PRINTF_PACK_MAX_LEN - 1, pk->raw + i);
	}
}

static void setup_codes(struct packer *pk)
{
	int i;

	pk->data = malloc(pk->raw_size + 1);
	pk->pos = malloc((pk->raw_size + 1) * sizeof(int));
	if (!pk->data || !pk->pos)
		fatal("out of memory");
	pk->size = pk->raw_size;

	pk->codes[0].used = true;
	pk->codes[0].ends = true;
	for (i = 0; i < 256; i++)
		pk->codes[i].depth = 1;
	for (i = 0; i < pk->size; i++) {
		pk->data[i] = pk->raw[i];
		pk->pos[i] = i;
		pk->codes[pk->raw[i]].used = true;
	}
}

/* Check whether the two bytes at position @i can be replaced */
static bool pair_ok(const struct packer *pk, int i)
{
	const struct code *first = &pk->codes[pk->data[i]];
	const struct code *second = &pk->codes[pk->data[i + 1]];

	return !first->ends && first->depth < PRINTF_PACK_STACK &&
		second->depth <= PRINTF_PACK_STACK &&
		pk->pos[i + 1] % PRINTF_PACK_BLOCK_SIZE;
}

/* Find the most common pair and return how many times it appears */
static int find_pair(const struct packer *pk, uint8_t *pair)
{
	static int count[256][256];
	int best = 0, i, j;

	memset(count, '\0', sizeof(count));
	for (i = 0; i < pk->size - 1; i++) {
		if (!pair_ok(pk, i))
			continue;
		count[pk->data[i]][pk->data[i + 1]]++;

		/* 'aaa' only has one pair which can be replaced */
		if (i < pk->size - 2 && pk->data[i] == pk->data[i + 1] &&
		    pk->data[i] == pk->data[i + 2])
			i++;
	}

	for (i = 0; i < 256; i++) {
		for (j = 0; j < 256; j++) {
			if (count[i][j] > best) {
				best = count[i][j];
				pair[0] = i;
				pair[1] = j;
			}
		}
	}

	return best;
}

/* Replace a pair everywhere */
static void replace_pair(struct packer *pk, int val, const uint8_t *pair)
{
	const struct code *second = &pk->codes[pair[1]];
	struct code *code = &pk->codes[val];
	int in, out;

	memcpy(code->pair, pair, 2);
	code->used = true;
	code->ends = second->ends;
	code->depth = pk->codes[pair[0]].depth + 1;
	if (code->depth < second->depth)
		code->depth = second->depth;

	for (in = 0, out = 0; in < pk->size; in++, out++) {
		pk->pos[out] = pk->pos[in];
		if (in < pk->size - 1 && pk->data[in] == pair[0] &&
		    pk->data[in + 1] == pair[1] && pair_ok(pk, in)) {
			pk->data[out] = val;
			in++;
		} else {
			pk->data[out] = pk->data[in];
		}
	}
	pk->size = out;
}

static void compress(struct packer *pk)
{
	uint8_t pair[2];
	int i;

	for (i = 0; i < 256; i++) {
		if (pk->codes[i].used)
			continue;
		if (find_pair(pk, pair) <= MIN_COUNT)
			break;
		replace_pair(pk, i, pair);
	}
}

/* Expand a byte and check it against the original, returning its length */
static int check_byte(const struct packer *pk, int val, int pos)
{
	const uint8_t *pair = pk->codes[val].pair;
	int len;

	if (pair[0]) {
		len = check_byte(pk, pair[0], pos);
		return len + check_byte(pk, pair[1], pos + len);
	}
	if (pos >= pk->raw_size || pk->raw[pos] != val)
		fatal("internal error: wrong data at %#x", pos);

	return 1;
}

static void check_data(const struct packer *pk)
{
	int pos, i;

	for (i = 0, pos = 0; i < pk->size; i++) {
		if (pk->pos[i] != pos)
			fatal("internal error: wrong position at %#x", pos);
		pos += check_byte(pk, pk->data[i], pos);
	}
	if (pos != pk->raw_size)
		fatal("internal error: %#x bytes, expected %#x", pos,
		      pk->raw_size);
}

/* Write an array, with an extra 0 at the end so that it is never empty */
static void write_array(FILE *f, const char *name, const char *type,
			const int *vals, int count)
{
	int i;

	fprintf(f, "\n\t.globl\t%s\n%s:", name, name);
	for (i = 0; i < count; i++)
		fprintf(f, "%s%d", i % 16 ? "," : type, vals[i]);
	fprintf(f, "%s0\n", type);
}

static void write_output(const struct packer *pk, const char *fname)
{
	int *vals, i, n, diff;
	FILE *f;

	/* The index needs less space than the data, unless both are tiny */
	vals = malloc((pk->raw_size + 512) * sizeof(int));
	if (!vals)
		fatal("out of memory");

	f = fopen(fname, "w");
	if (!f)
		fatal("cannot create '%s'", fname);
	fprintf(f, "/* Generated by packstr: do not edit */\n");
	fprintf(f, "/* %d bytes compressed to %d */\n\n", pk->raw_size,
		pk->size);
	fprintf(f, "\t.section .rodata.printf_fmt, \"a\"\n");
	fprintf(f, "\t.balign\t2\n");

	for (i = 0, n = 0; i < pk->size; i++) {
		if (pk->pos[i] % PRINTF_PACK_BLOCK_SIZE)
			continue;
		diff = i - n * PRINTF_PACK_BLOCK_EXPECT;
		if (diff != (int16_t)diff)
			fatal("too much text: %d bytes, compressed to %d",
			      pk->raw_size, pk->size);
		vals[n++] = diff;
	}
	write_array(f, "__printf_fmt_index", "\n\t.2byte\t", vals, n);

	for (i = 0; i < 512; i++)
		vals[i] = pk->codes[i / 2].pair[i % 2];
	write_array(f, "__printf_fmt_table", "\n\t.byte\t", vals, 512);

	for (i = 0; i < pk->size; i++)
		vals[i] = pk->data[i];
	write_array(f, "__printf_fmt_data", "\n\t.byte\t", vals, pk->size);

	if (ferror(f) || fclose(f))
		fatal("cannot write '%s'", fname);
	free(vals);
}

int main(int argc, char **argv)
{
	static struct packer pk;

	if (argc != 3) {
		fprintf(stderr, "Usage: packstr <strings> <output.S>\n");
		return 1;
	}

	read_strings(&pk, argv[1]);
	setup_codes(&pk);
	compress(&pk);
	check_data(&pk);
	write_output(&pk, argv[2]);

	return 0;
}
