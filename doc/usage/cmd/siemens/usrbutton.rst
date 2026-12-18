.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: usrbutton (command)

usrbutton command
=================

Synopsis
--------

::

    usrbutton [print]

Description
-----------

The usrbutton command reads the service button of a Siemens Capricorn board
and reports whether it is held down. The state is returned as the command's
result rather than printed, so that a boot script can branch on it without
reading any output.

The pin to read is named by the *button_usr1* environment variable, as a
number which simple_strtoul() parses, so a leading 0x makes it hexadecimal.
Where that variable is not set the command says which pin it falls back on
and reads GPIO 63, the service button of the board itself. The number is
truncated to eight bits before it is used and anything above 128 then falls
back on the same pin, without a message, so 300 is read as pin 44 and 200 as
pin 63.

The pin is requested, read as an input and released again, so it is left to
whatever claims it next.

print
    any argument makes the command print the state as well as return it. The
    help text names the argument 'print', but the command does not look at
    the word, only at the number of arguments

Example
-------

With no *button_usr1* in the environment the command reports the pin it falls
back on. The button is not held down here::

    => usrbutton print
    Using default: 63
    Button state: 0

Holding the button down and running it again::

    => usrbutton print
    Using default: 63
    Button state: 1
    => echo $?
    1

Without an argument the command prints nothing at all and only the result is
left to look at::

    => usrbutton
    => echo $?
    0

Configuration
-------------

The command is available on the Siemens Capricorn boards, whose board code
defines it; capricorn_cxg3_defconfig is the only defconfig which builds it.
There is no CONFIG option of its own.

Return value
------------

The return value $? is the state of the button: 1 when it is held down and 0
when it is not. This is the other way round from most commands, where 0 means
success, so a script tests for the button with::

    if usrbutton; then echo not pressed; else echo pressed; fi

See also
--------

* :doc:`dfubutton<dfubutton>` for the draco boards' equivalent, which reads
  two pins and never prints the state
* :doc:`switch_rst<switch_rst>` for the Ethernet reset on the same board
* :doc:`ddr_si<ddr_si>` for the DDR signal-integrity test on the same board
* :doc:`button<../button>` for the generic button command, which reads the
  buttons a board describes in its devicetree
* :doc:`gpio<../gpio>` for reading or driving a pin directly
* :doc:`env<../env>` for setting *button_usr1*
