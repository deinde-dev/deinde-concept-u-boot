// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2018, STMicroelectronics
 */

#include <log.h>
#include <serial.h>
#include <dm.h>
#include <asm/serial.h>
#include <dm/test.h>
#include <test/test.h>
#include <test/ut.h>

static const char test_message[] =
	"This is a test message\n"
	"consisting of multiple lines\n";

static int dm_test_serial(struct unit_test_state *uts)
{
	int i;
	struct serial_device_info info_serial = {0};
	struct udevice *dev_serial;
	size_t start, putc_written;

	uint value_serial;

	ut_assertok(uclass_get_device_by_name(UCLASS_SERIAL, "serial",
					      &dev_serial));

	ut_assertok(serial_tstc());
	ut_asserteq(115200, fetch_baud_from_dtb());
	/*
	 * test with default config which is the only one supported by
	 * sandbox_serial driver
	 */
	ut_assertok(serial_setconfig(dev_serial, SERIAL_DEFAULT_CONFIG));
	ut_assertok(serial_getconfig(dev_serial, &value_serial));
	ut_assert(value_serial == SERIAL_DEFAULT_CONFIG);
	ut_assertok(serial_getinfo(dev_serial, &info_serial));
	ut_assert(info_serial.type == SERIAL_CHIP_UNKNOWN);
	ut_assert(info_serial.addr == SERIAL_DEFAULT_ADDRESS);
	ut_assert(info_serial.clock == SERIAL_DEFAULT_CLOCK);
	/*
	 * test with a parameter which is NULL pointer
	 */
	ut_asserteq(-EINVAL, serial_getconfig(dev_serial, NULL));
	ut_asserteq(-EINVAL, serial_getinfo(dev_serial, NULL));
	/*
	 * test with a serial config which is not supported by
	 * sandbox_serial driver: test with wrong parity
	 */
	ut_asserteq(-ENOTSUPP,
		    serial_setconfig(dev_serial,
				     SERIAL_CONFIG(SERIAL_PAR_ODD,
						   SERIAL_8_BITS,
						   SERIAL_ONE_STOP)));
	/*
	 * test with a serial config which is not supported by
	 * sandbox_serial driver: test with wrong bits number
	 */
	ut_asserteq(-ENOTSUPP,
		    serial_setconfig(dev_serial,
				     SERIAL_CONFIG(SERIAL_PAR_NONE,
						   SERIAL_6_BITS,
						   SERIAL_ONE_STOP)));

	/*
	 * test with a serial config which is not supported by
	 * sandbox_serial driver: test with wrong stop bits number
	 */
	ut_asserteq(-ENOTSUPP,
		    serial_setconfig(dev_serial,
				     SERIAL_CONFIG(SERIAL_PAR_NONE,
						   SERIAL_8_BITS,
						   SERIAL_TWO_STOP)));

	/* Verify that putc and puts print the same number of characters */
	sandbox_serial_endisable(false);
	start = sandbox_serial_written();
	for (i = 0; i < sizeof(test_message) - 1; i++)
		serial_putc(test_message[i]);
	putc_written = sandbox_serial_written();
	serial_puts(test_message);
	sandbox_serial_endisable(true);
	ut_asserteq(putc_written - start,
		    sandbox_serial_written() - putc_written);

	return 0;
}
DM_TEST(dm_test_serial, UTF_SCAN_FDT);

/* Test serial_putsn() function */
static int dm_test_serial_putsn(struct unit_test_state *uts)
{
	const char *test_str = "testing string";
	size_t test_len = 4;
	size_t start, written;

	/* Test that serial_putsn() writes the correct number of characters */
	sandbox_serial_endisable(false);
	start = sandbox_serial_written();
	serial_putsn(test_str, test_len);
	sandbox_serial_endisable(true);

	written = sandbox_serial_written() - start;
	ut_asserteq(test_len, written);

	return 0;
}
DM_TEST(dm_test_serial_putsn, UTF_SCAN_FDT);

/* Check that a loopback port returns what is sent to it */
static int dm_test_serial_loopback(struct unit_test_state *uts)
{
	struct dm_serial_ops *ops;
	struct udevice *dev;
	int i;

	ut_assertok(uclass_get_device_by_name(UCLASS_SERIAL, "serial-loop",
					      &dev));
	ops = serial_get_ops(dev);
	ut_asserteq(0, ops->pending(dev, true));

	ut_assertok(ops->putc(dev, 'a'));
	ut_asserteq(3, ops->puts(dev, "bcd", 3));
	ut_asserteq(4, ops->pending(dev, true));
	ut_asserteq('a', ops->getc(dev));
	ut_asserteq('b', ops->getc(dev));
	ut_asserteq('c', ops->getc(dev));
	ut_asserteq('d', ops->getc(dev));
	ut_asserteq(0, ops->pending(dev, true));
	ut_asserteq(-EAGAIN, ops->getc(dev));

	/* characters beyond the size of the input buffer are dropped */
	for (i = 0; i < 20; i++)
		ut_assertok(ops->putc(dev, 'A' + i));
	ut_asserteq(15, ops->pending(dev, true));
	for (i = 0; i < 15; i++)
		ut_asserteq('A' + i, ops->getc(dev));
	ut_asserteq(-EAGAIN, ops->getc(dev));

	return 0;
}
DM_TEST(dm_test_serial_loopback, UTF_SCAN_FDT);
