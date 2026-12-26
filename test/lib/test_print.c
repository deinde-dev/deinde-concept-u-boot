// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for print functions
 *
 * Copyright 2020, Heinrich Schuchadt <xypron.glpk@gmx.de>
 */

#include <command.h>
#include <display_options.h>
#include <membuf.h>
#include <vsprintf.h>
#include <asm/global_data.h>
#include <linux/string.h>
#include <test/lib.h>
#include <test/test.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

static int test_print_freq(struct unit_test_state *uts,
			   uint64_t freq, char *expected)
{
	print_freq(freq, ";\n");
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_asserteq_str(expected, uts->actual_str);
	ut_assert_console_end();

	return 0;
}

static int lib_test_print_freq(struct unit_test_state *uts)
{
	ut_assertok(test_print_freq(uts, 321, "321 Hz;"));
	ut_assertok(test_print_freq(uts, 4321, "4.32 kHz;"));
	ut_assertok(test_print_freq(uts, 54321, "54.32 kHz;"));
	ut_assertok(test_print_freq(uts, 654321, "654.32 kHz;"));
	ut_assertok(test_print_freq(uts, 7654321, "7.66 MHz;"));
	ut_assertok(test_print_freq(uts, 87654321, "87.66 MHz;"));
	ut_assertok(test_print_freq(uts, 987654321, "987.66 MHz;"));
	ut_assertok(test_print_freq(uts, 1987654321, "1.99 GHz;"));
	ut_assertok(test_print_freq(uts, 54321987654321, "54321.99 GHz;"));
	return 0;
}
LIB_TEST(lib_test_print_freq, UTF_CONSOLE);

static int test_print_size(struct unit_test_state *uts,
			   uint64_t freq, char *expected)
{
	print_size(freq, ";\n");
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_asserteq_str(expected, uts->actual_str);
	ut_assert_console_end();

	return 0;
}

static int lib_test_print_size(struct unit_test_state *uts)
{
	ut_assertok(test_print_size(uts, 321, "321 Bytes;"));
	ut_assertok(test_print_size(uts, 4321, "4.2 KiB;"));
	ut_assertok(test_print_size(uts, 54321, "53 KiB;"));
	ut_assertok(test_print_size(uts, 654321, "639 KiB;"));
	ut_assertok(test_print_size(uts, 7654321, "7.3 MiB;"));
	ut_assertok(test_print_size(uts, 87654321, "83.6 MiB;"));
	ut_assertok(test_print_size(uts, 987654321, "941.9 MiB;"));
	ut_assertok(test_print_size(uts, 1073689395, "1023.9 MiB;"));
	ut_assertok(test_print_size(uts, 1073689396, "1 GiB;"));
	ut_assertok(test_print_size(uts, 1073741824, "1 GiB;"));
	ut_assertok(test_print_size(uts, 1987654321, "1.9 GiB;"));
	ut_assertok(test_print_size(uts, 54321987654321, "49.4 TiB;"));
	return 0;
}
LIB_TEST(lib_test_print_size, UTF_CONSOLE);

static int lib_test_format_size(struct unit_test_state *uts)
{
	char buf[12];

	ut_asserteq_str("321 Bytes", format_size(buf, 321));
	ut_asserteq_str("4.2 KiB", format_size(buf, 4321));
	ut_asserteq_str("53 KiB", format_size(buf, 54321));
	ut_asserteq_str("1 GiB", format_size(buf, 1073741824));
	ut_asserteq_str("49.4 TiB", format_size(buf, 54321987654321));

	return 0;
}
LIB_TEST(lib_test_format_size, 0);

static int test_print_grouped(struct unit_test_state *uts,
			      unsigned long long val, int digits,
			      const char *expected)
{
	print_grouped_ull(val, digits);
	printf("\n");
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_asserteq_str(expected, uts->actual_str);
	ut_assert_console_end();

	return 0;
}

static int lib_test_print_grouped_ull(struct unit_test_state *uts)
{
	/* a value which fits is right-aligned in the field */
	ut_assertok(test_print_grouped(uts, 0, 12, "              0"));
	ut_assertok(test_print_grouped(uts, 1234, 12, "          1,234"));
	ut_assertok(test_print_grouped(uts, 1234, 6, "  1,234"));

	/* a value which fills the field exactly */
	ut_assertok(test_print_grouped(uts, 123687390424ULL, 12,
				       "123,687,390,424"));

	/* a value too wide for the field is still grouped from the end */
	ut_assertok(test_print_grouped(uts, 1234567, 6, "1,234,567"));
	ut_assertok(test_print_grouped(uts, 1234567890123ULL, 12,
				       "1,234,567,890,123"));
	ut_assertok(test_print_grouped(uts, 18446744073709551615ULL, 12,
				       "18,446,744,073,709,551,615"));

	return 0;
}
LIB_TEST(lib_test_print_grouped_ull, UTF_CONSOLE);

/* 64 characters, for building long format strings */
#define STR64	"The quick brown fox jumps over the lazy dog, then goes to sleep."

/*
 * Print several strings from the same line of code. The first is used elsewhere
 * too, so the linker removes one copy, which moves the strings after it
 */
#define PRINT_SAME_LINE()	do {	\
		printf("plain\n");	\
		printf("same %d\n", 1);	\
		printf("line %d\n", 2);	\
	} while (0)

/*
 * Test the different types of format string which printf() can have, since with
 * CONFIG_PRINTF_PACK a literal is compressed
 */
static int lib_test_printf_fmt(struct unit_test_state *uts)
{
	static const char const_fmt[] = "const %d\n";
	const char *ptr = "pointer %d\n";
	char fmt[20], buf[20];
	int i;

	/* literals, including two which are the same */
	ut_asserteq(6, printf("plain\n"));
	ut_assert_nextline("plain");
	ut_asserteq(16, printf("dec %d hex %x\n", 123, 0xabc));
	ut_assert_nextline("dec 123 hex abc");
	printf("%s", "just a string\n");
	ut_assert_nextline("just a string");
	printf("dec %d hex %x\n", -1, 1);
	ut_assert_nextline("dec -1 hex 1");
	printf("%#018llx %-5s|%5s|%c%%\n", 0x123456789abcdefULL, "ab", "cd",
	       'x');
	ut_assert_nextline("0x0123456789abcdef ab   |   cd|x%%");

	PRINT_SAME_LINE();
	ut_assert_nextline("plain");
	ut_assert_nextline("same 1");
	ut_assert_nextline("line 2");

	/*
	 * these bytes may otherwise be used as codes; reading a line stops at
	 * the first one, so read the bytes directly
	 */
	ut_asserteq(12, printf("caf\xc3\xa9 \x01\x7f\x80\xff\t\n"));
	ut_asserteq(12, membuf_get((struct membuf *)&gd->console_out, buf,
				   sizeof(buf)));
	ut_asserteq_mem("caf\xc3\xa9 \x01\x7f\x80\xff\t\n", buf, 12);

	/* a format within an argument */
	printf("outer %d\n", printf("inner\n"));
	ut_assert_nextline("inner");
	ut_assert_nextline("outer 6");

	/* not a literal */
	printf(ptr, 1);
	ut_assert_nextline("pointer 1");
	printf(const_fmt, 2);
	ut_assert_nextline("const 2");
	strlcpy(fmt, "array %d\n", sizeof(fmt));
	printf(fmt, 3);
	ut_assert_nextline("array 3");
	for (i = 0; i < 2; i++)
		printf(i ? "one %d\n" : "zero %d\n", i);
	ut_assert_nextline("zero 0");
	ut_assert_nextline("one 1");

	/*
	 * the longest literal which is compressed, then one which is not; keep
	 * the output short enough for boards with a small CONFIG_SYS_PBSIZE
	 */
	printf(STR64 STR64 STR64
	       "The quick brown fox jumps over the lazy dog, then goes to %d\n",
	       1234);
	ut_assert_nextline("%s%s%s%s", STR64, STR64, STR64,
			   "The quick brown fox jumps over the lazy dog, then goes to 1234");
	printf(STR64 STR64 STR64 STR64 " %d\n", 5);
	ut_assert_nextline("%s%s%s%s 5", STR64, STR64, STR64, STR64);
	ut_assert_console_end();

	return 0;
}
LIB_TEST(lib_test_printf_fmt, UTF_CONSOLE);
