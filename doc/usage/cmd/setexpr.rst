.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: setexpr (command)

setexpr command
===============

Synopsis
--------

::

    setexpr[.b, .w, .l, .q, .s] <name> [*]<value> <op> [*]<value2>
    setexpr[.b, .w, .l, .q, .s] <name> [*]<value>
    setexpr <name> fmt <format> [value]...
    setexpr <name> gsub <r> <s> [<t>]
    setexpr <name> sub <r> <s> [<t>]

Description
-----------

The setexpr command is used to set an environment variable to the result
of an evaluation.

setexpr[.b, .w, .l, .q, .s] <name> [*]<value> <op> [*]<value2>
     Set environment variable <name> to the result of the evaluated
     expression specified by <op>.

setexpr[.b, .w, .l, .q, .s] name [*]value
     Load <value> into environment variable <name>

setexpr name fmt <format> value
     Set environment variable <name> to the result of the C like
     format string <format> evaluation of <value>.

setexpr name gsub <r> <s> [<t>]
     For each substring matching the regular expression <r> in the
     string <t>, substitute the string <s>.
     The result is assigned to <name>.
     If <t> is not supplied, use the old value of <name>.
     If no substring matching <r> is found in <t>, assign <t> to <name>.

setexpr name sub <r> <s> [<t>]
     Just like gsub(), but replace only the first matching substring

All values are hexadecimal, with or without a leading '0x', and the result of
an arithmetic or logical operation is stored in hexadecimal too, without a
leading '0x'. The calculation uses the full width of a *ulong*, so it wraps
around at 32 or 64 bits depending on the target.

The setexpr command takes the following arguments:

data_size
    The size of a value read through the pointer prefix '*':

    =========  ===================
    .b         byte
    .w         word (16 bits)
    .l         long (32 bits)
    .q         quadword (64 bits)
    .s         string
    =========  ===================

    This defaults to .l. A suffix of .s makes both values strings, for which
    the only operator is '+'. The size has no effect on a value which is not
    an address: that is always read as a long, so *setexpr.b fred 1ff* sets
    'fred' to 1ff rather than truncating it.

format
    This parameter contains a C or Bash like format string.
    The number of arguments is limited to 4.
    The following format types are supported:

    c
        single character
    d, i
        decimal value
    o
        octal value
    s
        string
    u
        unsigned decimal value
    x, X
        hexadecimal value
    '%'
        no conversion, instead a % character will be written

    Backslash escapes:

    \" = double quote
    \\ = backslash
    \a = alert (bell)
    \b = backspace
    \c = produce no further output
    \f = form feed
    \n = new line
    \r = carriage return
    \t = horizontal tab
    \v = vertical tab
    \NNN = octal number (NNN is 0 to 3 digits)

name
    The name of the environment variable to be set

op
    '|'
        name = value | value2
    '&'
        name = value & value2
    '+'
        name = value + value2
        (This is the only operator supported for strings.
	It acts as concatenation operator on strings)
    '^'
        name = value ^ value2
    '-'
        name = value - value2
    '*'
        name = value * value2
    '/'
        name = value / value2
    '%'
        name = value % value2

r
    Regular expression

s
    Substitution string

t
    string

value
    Either the value itself or, with the pointer prefix '*', the address in
    memory to read it from. A string read from memory must be
    NUL-terminated and is truncated to 64KB.

value2
    See value

Example
-------

Arithmetic and logic, with everything in hexadecimal::

    => setexpr value 10 + 20
    => echo $value
    30
    => setexpr value 10 * 20
    => echo $value
    200
    => setexpr value 100 / 7
    => echo $value
    24

Reading a value from memory. The size suffix says how much to read::

    => mw.l 1000 12345678
    => setexpr.l value *1000
    => echo $value
    12345678
    => setexpr.b value *1000
    => echo $value
    78

Joining two strings::

    => setexpr.s greet 'hello' + ' world'
    => echo $greet
    hello world

Formatting a value::

    => setexpr foo fmt %d 0x100
    => echo $foo
    256
    => setexpr foo fmt 0x%08x 63
    => echo $foo
    0x00000063
    => setexpr foo fmt %%%o 8
    => echo $foo
    %10

Changing every extension in a list of filenames::

    => setenv files 'a.txt b.txt c.txt'
    => setexpr files gsub '[.]txt' .bin
    => echo $files
    a.bin b.bin c.bin

Taking the last component of a path. The variable to read is given
explicitly here, so that *path* is left alone::

    => setenv path /boot/vmlinuz
    => setexpr base sub '.*/' '' "${path}"
    => echo $base
    vmlinuz

Return value
------------

The return value $? is 0 (true) if the variable is set. It is 1 (false)
when the operator is not one of those listed above::

    => setexpr value 1 z 2
    invalid op

when the divisor of '/' or '%' is zero, when a string operation runs out of
memory or the variable cannot be set, and, for *sub* and *gsub*, when the
regular expression does not compile::

    => setexpr value sub [ x
    Error compiling regex: No closing ']' bracket

when the string to work on is longer than the 16KB buffer, and when no third
argument is given and the variable to read is not set::

    => setexpr nothere sub is us
    ## Error: variable "nothere" not defined

The wrong number of arguments shows the usage message instead. That covers a
name on its own, an operator with no second value, an operator of more than
one character, more arguments than any form takes, and *fmt* with no format
string.

Configuration
-------------

* The *setexpr* command is only available if CMD_SETEXPR=y.
* The *setexpr fmt* sub-command is only available if CMD_SETEXPR_FMT=y.
* The *setexpr gsub* and *setexpr sub* sub-commands are only available
  if CONFIG_REGEX=y. For an overview of the supported regex syntax,
  see :doc:`test`.
* Support for 64-bit values (setexpr.q) is only available on 64-bit targets.

See also
--------

* :doc:`env<env>` for setting a variable to a value without evaluating
  anything
* :doc:`itest<itest>` for comparing two values rather than combining them
* :doc:`test<test>` for the regular-expression syntax, which *sub* and *gsub*
  share with it
* :doc:`md<md>` for looking at the memory an address argument points to
