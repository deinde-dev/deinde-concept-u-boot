/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Protected RAM, which U-Boot reserves at the top of memory and leaves alone
 *
 * These functions are only available with CONFIG_PRAM
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __PRAM_H
#define __PRAM_H

#include <linux/types.h>

/**
 * pram_get_size() - Get the size of the protected RAM
 *
 * This is CFG_PRAM, unless the 'pram' environment variable overrides it
 *
 * Return: size in KiB
 */
ulong pram_get_size(void);

/**
 * pram_reserve() - Reserve the protected RAM
 *
 * This is called before relocation. It moves gd->relocaddr down so that U-Boot
 * is placed below the protected RAM
 *
 * Return: 0 (always succeeds)
 */
int pram_reserve(void);

/**
 * pram_set_env() - Export the size of the remaining memory for Linux
 *
 * This sets the 'mem' environment variable to the amount of RAM, less the
 * protected RAM at the top of memory
 *
 * Return: 0 (always succeeds)
 */
int pram_set_env(void);

#endif
