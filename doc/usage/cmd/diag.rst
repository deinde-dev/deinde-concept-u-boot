.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: diag (command)

diag command
============

Synopsis
--------

::

    diag [<test>...]
    diag run [<test>...]

Description
-----------

The diag command lists the board's Power-on Self Tests (POST), describes them
and runs them. The tests themselves belong to the board: each one is an entry
in the POST test list, selected by the CFG_POST mask in the board's
configuration header. See doc/README.POST for the framework itself.

With no argument the command lists the tests which can be run from the command
line, then shows how to ask for more detail and how to run them. With one or
more test names it prints the description of each.

test
    name of a test, as shown in the listing

The *run* sub-command runs tests instead of describing them. With no test name
every test which can be run from the command line is run, in the order they
appear in the list; with one or more names only those are run. Each run prints
the test's name followed by PASSED or FAILED.

Only a test which the board marks POST_MANUAL is listed or described, and only
one which is marked POST_RAM as well can be run. A test which belongs to the
boot sequence alone is therefore invisible here, since running it from the
command line would be too late to be useful. Boards which select no test of
either kind, sandbox among them, show an empty listing.

Example
-------

Sandbox has the command but selects no test, so the listing is empty and any
name is unknown::

    => diag
    Available hardware tests:
    Use 'diag [<test1> [<test2> ...]]' to get more info.
    Use 'diag run [<test1> [<test2> ...]]' to run tests.
    => diag memory
    memory - no such test
    => diag run memory
    memory - unable to execute the test

A board whose CFG_POST selects the RTC and parallel-flash tests, both of which
can be run from the command line, lists them, describes them and runs them::

    => diag
    Available hardware tests:
      rtc             - RTC test
      flash           - Parallel NOR flash test
    Use 'diag [<test1> [<test2> ...]]' to get more info.
    Use 'diag run [<test1> [<test2> ...]]' to run tests.
    => diag rtc
    rtc - RTC test
      This test verifies the RTC operation.
    => diag run rtc
    POST rtc PASSED

Configuration
-------------

The command is only available if CONFIG_CMD_DIAG=y, which needs
CONFIG_POST=y.

Return value
------------

The return value $? is always 0 (true). A test which does not exist, or which
cannot be run from the command line, is reported on the console but does not
make the command fail, and neither does a test which fails.

See also
--------

* :doc:`mtest<mtest>` for a memory test which needs no POST support
* :doc:`tpmtest<tpmtest>` for self tests of a TPM device
