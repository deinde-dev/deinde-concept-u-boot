// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2015 Andreas Bießmann <andreas@biessmann.org>
 *
 * Copyright (c) 2011 The Chromium OS Authors.
 * (C) Copyright 2002-2006
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 *
 * (C) Copyright 2002
 * Sysgo Real-Time Solutions, GmbH <www.elinos.com>
 * Marius Groeger <mgroeger@sysgo.de>
 */
#include <init.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

int reserve_irq_stack(void)
{
	/* setup stack pointer for exceptions */
	gd->irq_sp = gd->start_addr_sp;

	/* leave 3 words for abort-stack, plus 1 for alignment */
	if (!IS_ENABLED(CONFIG_ARM64))
		gd->start_addr_sp -= 16;

	return 0;
}
