// SPDX-License-Identifier: GPL-2.0+
/*
 * Uclass for para-virtualized block devices
 *
 * (C) Copyright 2020 EPAM Systems Inc.
 */

#define LOG_CATEGORY UCLASS_PVBLOCK

#include <dm.h>

UCLASS_DRIVER(pvblock) = {
	.name		= "pvblock",
	.id		= UCLASS_PVBLOCK,
};
