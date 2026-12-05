.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: efigetenv (command)

efigetenv command
=================

Synopsis
--------

::

    efigetenv [-s] [--] name guid envvar

Description
-----------

The efigetenv command reads a UEFI variable and stores its value in a U-Boot
environment variable, so that the shell can act on it.

The UEFI variable is named by a string and a vendor GUID, since UEFI allows
the same name to be used by more than one vendor. The value is a string of
bytes with no type information, so efigetenv stores it as hexadecimal by
default: two lower-case digits per byte, in the order the bytes are held, with
no separator. A variable holding a UTF-16 string can be stored as text instead
with the *-s* option.

The command starts the UEFI sub-system if it is not running already.

-s
    Interpret the value as a UTF-16 string and store it as UTF-8, rather than
    as hexadecimal. An invalid code unit becomes a question mark, and the
    string ends at the first L'\\0', so any bytes after it are lost.

--
    End the options, so that a name beginning with a dash can be given.

name
    name of the UEFI variable, for example *SecureBoot*

guid
    vendor GUID of the UEFI variable, in the usual
    *xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx* form. The UEFI specification calls
    8be4df61-93ca-11d2-aa0d-00e098032b8c the global variable GUID and uses it
    for the variables it defines itself

envvar
    name of the U-Boot environment variable to set

Example
-------

This reads two of the variables which the UEFI specification defines. SecureBoot
is a single byte, so it arrives as two digits, and PlatformLang is an ASCII
language code with its terminator included::

    => efigetenv SecureBoot 8be4df61-93ca-11d2-aa0d-00e098032b8c secureboot
    => print secureboot
    secureboot=00
    => efigetenv PlatformLang 8be4df61-93ca-11d2-aa0d-00e098032b8c lang
    => print lang
    lang=656e2d555300

This creates a UEFI variable holding the UTF-16 string L"Test" and reads it
back both ways, to show what *-s* does::

    => mw.l 1000000 00650054
    => mw.l 1000004 00740073
    => env set -e -guid 2a9a3d7a-58f9-4d93-b4b0-5f0d1b4b1e5a -nv -bs \
          -i 1000000:8 MyName
    => efigetenv -s MyName 2a9a3d7a-58f9-4d93-b4b0-5f0d1b4b1e5a myname
    => print myname
    myname=Test
    => efigetenv MyName 2a9a3d7a-58f9-4d93-b4b0-5f0d1b4b1e5a raw
    => print raw
    raw=5400650073007400

A variable which does not exist is reported, naming it as UEFI holds it::

    => efigetenv NoSuch 8be4df61-93ca-11d2-aa0d-00e098032b8c value
    Error: "NoSuch" not defined

Configuration
-------------

The command is only available if CONFIG_CMD_EFI_GET_ENV=y, which needs
CONFIG_EFI_LOADER=y.

Return value
------------

The return value $? is set to 0 (true) if the command succeeds. It is set to 1
(false) if the UEFI sub-system cannot be started, the variable does not exist,
it cannot be read, or the environment variable cannot be set. A missing or
malformed argument shows the usage message, which also sets $? to 1.

See also
--------

* :doc:`env<env>` for *env set -e* and *env print -e*, which write and list
  UEFI variables directly
* :doc:`efidebug<efidebug>` for the boot options and signature databases held
  in UEFI variables
* :doc:`eficonfig<eficonfig>` for managing those boot options through a menu
