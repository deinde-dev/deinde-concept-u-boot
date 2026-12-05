/* SPDX-License-Identifier: BSD-2-Clause */
/* Copyright 2026 Simon Glass <sjg@chromium.org> */

#ifndef __TA_HELLO_WORLD_H
#define __TA_HELLO_WORLD_H

/* This must match the UUID of the Hello World TA in optee_examples */
#define TA_HELLO_WORLD_UUID { 0x8aaaf200, 0x2450, 0x11e4, \
		      { 0xab, 0xe2, 0x00, 0x02, 0xa5, 0xd5, 0xc5, 0x1b } }

/*
 * Increments the value passed in by one.
 *
 * inout	params[0].value.a:	the value to increment
 */
#define TA_HELLO_WORLD_CMD_INC_VALUE	0

#endif /* __TA_HELLO_WORLD_H */
