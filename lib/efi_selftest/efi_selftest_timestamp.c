// SPDX-License-Identifier: GPL-2.0+
/*
 * efi_selftest_timestamp
 *
 * Test the EFI_TIMESTAMP_PROTOCOL.
 */

#include <efi_selftest.h>
#include <efi_timestamp.h>

/* Give up waiting for the next RTC second after this many polls */
#define MAX_POLLS 3000

/* Number of times to measure before deciding that the frequency is wrong */
#define MAX_TRIES 3

static struct efi_boot_services *boottime;
static struct efi_runtime_services *runtime;
static efi_guid_t efi_timestamp_guid = EFI_TIMESTAMP_PROTOCOL_GUID;

/*
 * Setup unit test.
 *
 * @handle:	handle of the loaded image
 * @systable:	system table
 * Return:	EFI_ST_SUCCESS for success
 */
static int setup(const efi_handle_t handle,
		 const struct efi_system_table *systable)
{
	boottime = systable->boottime;
	runtime = systable->runtime;
	return EFI_ST_SUCCESS;
}

/*
 * wait_next_second() - wait until the RTC seconds value changes
 *
 * @ts:		timestamp protocol
 * @stamp:	receives the timestamp taken right after the change
 * @secondp:	receives the new seconds value
 * Return:	EFI_SUCCESS, EFI_UNSUPPORTED if there is no RTC, or
 *		EFI_TIMEOUT if the RTC does not advance
 */
static efi_status_t wait_next_second(struct efi_timestamp_protocol *ts,
				     u64 *stamp, u8 *secondp)
{
	struct efi_time tm;
	efi_status_t ret;
	u8 second;
	int i;

	ret = runtime->get_time(&tm, NULL);
	if (ret != EFI_SUCCESS)
		return ret;
	second = tm.second;

	for (i = 0; i < MAX_POLLS; ++i) {
		ret = runtime->get_time(&tm, NULL);
		if (ret != EFI_SUCCESS)
			return ret;
		if (tm.second != second) {
			*stamp = ts->get_timestamp();
			*secondp = tm.second;
			return EFI_SUCCESS;
		}
		boottime->stall(1000);
	}

	return EFI_TIMEOUT;
}

/*
 * Execute unit test.
 *
 * Check the properties of the timestamp counter. Then compare the reported
 * frequency against the real-time clock by counting the ticks between two
 * RTC seconds edges.
 *
 * Return:	EFI_ST_SUCCESS for success
 */
static int execute(void)
{
	struct efi_timestamp_protocol *ts;
	struct efi_timestamp_properties props;
	efi_status_t ret;
	u64 t0, t1, delta = 0, tolerance;
	u8 s0, s1;
	uint secs;
	int i;

	ret = boottime->locate_protocol(&efi_timestamp_guid, NULL,
					(void **)&ts);
	if (ret != EFI_SUCCESS) {
		efi_st_error("Timestamp protocol not available\n");
		return EFI_ST_FAILURE;
	}

	ret = ts->get_properties(NULL);
	if (ret != EFI_INVALID_PARAMETER) {
		efi_st_error("GetProperties(NULL) did not fail\n");
		return EFI_ST_FAILURE;
	}

	ret = ts->get_properties(&props);
	if (ret != EFI_SUCCESS) {
		efi_st_error("GetProperties failed\n");
		return EFI_ST_FAILURE;
	}
	if (!props.frequency) {
		efi_st_error("Frequency is zero\n");
		return EFI_ST_FAILURE;
	}
	if (props.end_value != ~0ULL) {
		efi_st_error("Unexpected end value\n");
		return EFI_ST_FAILURE;
	}

	/* Allow for the 1 ms polling interval and RTC update jitter */
	tolerance = props.frequency / 20;

	/*
	 * Align to a seconds edge, then measure up to the next one. A busy
	 * host can hold up a poll for long enough to miss an edge, so divide
	 * by the number of seconds which actually passed. It can also hold
	 * up the timestamp read after an edge, so try again if the result is
	 * out of range: a wrong frequency is wrong every time
	 */
	for (i = 0; i < MAX_TRIES; i++) {
		ret = wait_next_second(ts, &t0, &s0);
		if (ret == EFI_SUCCESS)
			ret = wait_next_second(ts, &t1, &s1);
		if (ret == EFI_UNSUPPORTED) {
			efi_st_printf("No RTC, skipping frequency check\n");
			return EFI_ST_SUCCESS;
		}
		if (ret == EFI_TIMEOUT) {
			efi_st_error("RTC did not advance in %d polls, is Stall() too short?\n",
				     MAX_POLLS);
			return EFI_ST_FAILURE;
		}
		if (ret != EFI_SUCCESS) {
			efi_st_error("Could not read RTC\n");
			return EFI_ST_FAILURE;
		}

		secs = (s1 + 60 - s0) % 60;
		if (!secs)
			continue;
		delta = (t1 - t0) / secs;
		if (delta >= props.frequency - tolerance &&
		    delta <= props.frequency + tolerance)
			return EFI_ST_SUCCESS;
	}

	efi_st_error("Frequency mismatch: %u kHz measured, expected %u kHz\n",
		     (unsigned int)(delta / 1000),
		     (unsigned int)(props.frequency / 1000));

	return EFI_ST_FAILURE;
}

EFI_UNIT_TEST(timestamp) = {
	.name = "timestamp",
	.phase = EFI_EXECUTE_BEFORE_BOOTTIME_EXIT,
	.setup = setup,
	.execute = execute,
};
