.. SPDX-License-Identifier: GPL-2.0+
.. sectionauthor:: Simon Glass <sjg@chromium.org>

Compressed printf() formats
===========================

The format strings for printf() take up a lot of space. For example,
firefly-rk3399 has about 1,400 of them, using 42KB. With CONFIG_PRINTF_PACK
enabled, the build compresses these to a little over half their size and
printf() expands each string when it needs it. The output is the same.

What is compressed
------------------

The option affects U-Boot proper only. It covers each printf() call where the
format is a string literal of up to 255 characters. This includes macros which
use printf(), such as debug().

Log messages are covered too, i.e. log(), log_err(), dev_err(), pr_err() and
similar. Without CONFIG_LOG these use printf(). With CONFIG_LOG, the log() macro
compresses its format string in the same way.

These are left as they are:

- formats which are not literals, e.g. a variable, or a choice between two
  literals with '?:'
- longer strings
- strings used with other functions, such as puts() and sprintf(), or as an
  argument to printf()

There is nothing special to do when writing code. The compiler checks the
arguments against the format as normal. If a call must not use the compressed
strings for some reason, put brackets around the name:

.. code-block:: c

    (printf)("Hello %s\n", name);

With the option enabled printf() is a macro as well as a function. A function
pointer works as normal, since the macro is only used when printf is followed by
an opening bracket. Any other declaration or definition of printf() needs
brackets around the name, as above.

How it works
------------

The printf() macro in include/printf_pack.h puts the string in a section called
.printf_fmt and calls zprintf() with its address. The section is not in the
image: common/printf_fmt.lds gives it the same address as the code, but marks it
as not loaded. The address is relocated along with everything else, so the
distance from the start of the section always gives the position of the string.

The Makefile links U-Boot twice. The first link collects the strings.
tools/packstr then compresses them and the second link includes the result. The
strings must be the same in both links, so the Makefile checks this.

The log() macro does the same, but calls zlog(). The string is only expanded if a
log device needs the message, so there is no extra work for a message which is
filtered out.

The linker drops duplicate strings. It also drops strings which are only used by
functions which are themselves dropped. For this to work, each string must have
its own section, so the section name includes the filename and a counter.

Code size
---------

Each printf() has its own copy of the string until the linker merges them, so the
compiler sees each call as different. This can stop it from combining similar
pieces of code. If a macro with a printf() is used many times in one function,
put the brackets around the name in that macro. See INITCALL() for an example.

Format
------

The strings use byte-pair encoding. The tool finds the pair of bytes which
appears most often and replaces it everywhere with a byte value which is not
used in the strings. It repeats this until there are no byte values left. A pair
can include the result of an earlier replacement, so a single byte can stand for
a common word.

There are three tables, all in read-only data:

__printf_fmt_table
    Two bytes for each of the 256 byte values. If the first is zero, the value is
    a normal character. If not, the value expands to the two bytes, each of
    which may expand further.

__printf_fmt_index
    Position in the compressed data for each 256-byte block of the original
    text, as the difference from the expected position. This is a signed 16-bit
    value. The expected position assumes that each block compresses to 128 bytes.

__printf_fmt_data
    The compressed strings

To find a string, zprintf() starts at the beginning of the block it is in, then
expands and drops characters until it gets there. A pair never crosses the start
of a block, nor the end of a string. The string is expanded into a buffer on the
stack, then passed to vprintf(), or to vsnprintf() for a log message.

This does not need malloc() or any set-up, so it works before relocation.

Debugging
---------

The original strings are in common/printf_fmt.txt in the build directory. The
second line of common/printf_fmt.S shows the size before and after compression.

The strings are also in the .printf_fmt section of the U-Boot ELF file, but tools
which look at the binary image, such as 'strings', cannot find them.
