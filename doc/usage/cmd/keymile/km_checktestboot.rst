.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: km_checktestboot (command)

km_checktestboot command
========================

Synopsis
--------

::

    km_checktestboot [v]

Description
-----------

The km_checktestboot command reports whether a Keymile board should boot the
factory test software rather than the application. That is the case when
both of these hold:

* the board's self-test pin is asserted. This is a hardware input the
  factory drives: DIC26_SELFTEST, read through a QRIO GPIO, on kmcent2 and
  the PG-WCOM boards, and a bit of the BEC FPGA's test-pin register on the
  km83xx boards

* the *test_bank* environment variable is set, naming the flash bank the
  test software lives in. Without it there is nothing to boot, so the
  command reports no test boot however the pin is set

The command only reports; the boot script decides what to do. The PG-WCOM
boards' *bootcmd* uses it to choose the bank to boot from::

    if km_checktestboot; then
        setenv boot_bank ${test_bank};
    else
        setenv boot_bank ${actual_bank};
    fi

v
    verbose: show the pin, the variable and the verdict. Any argument
    starting with 'v' turns this on

Example
-------

With the pin asserted and a test bank set, the board boots the test
software::

    => km_checktestboot v
    testpin   = 1
    test_bank = 1
    boot test app : yes

With the pin asserted but no test bank, there is nothing to boot::

    => km_checktestboot v
    testpin   = 1
    test_bank = not set
    boot test app : no

The output above is derived from the code rather than captured, since no
Keymile board is available to run it on.

Configuration
-------------

The command has no CONFIG of its own. It is built with the rest of
board/keymile/common/common.c, which is part of every build of the km83xx
boards (kmcoge5ne, kmeter1, kmopti2, kmsupx5 and kmtepr2), of kmcent2 and
of the PG-WCOM LS102xA boards (pg_wcom_expu1 and pg_wcom_seli8, each with
an update variant).

Reading the pin needs CONFIG_POST, which provides post_hotkeys_pressed().
Where that option is off the command does not look at the pin at all and
takes it as not asserted, so it always reports no test boot. Of the boards
above, kmeter1, kmopti2, kmsupx5 and kmtepr2 are built that way.

Return value
------------

The return value $? is 0 (true) when the board should boot the test
software and 1 (false) when it should not, so that the command reads as a
condition in a script. Note this is the other way round from the 'testpin'
line of the verbose output, which is 1 when the pin is asserted.

See also
--------

* :doc:`km_checkbidhwk` for the other check the boot command makes, that
  the software matches the board
* :doc:`printenv<../printenv>` for showing *test_bank* and the other
  variables the boot script uses
* :doc:`if<../if>` for the shell conditional this command is meant to be
  used in
