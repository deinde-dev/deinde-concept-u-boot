.. SPDX-License-Identifier: GPL-2.0

.. index::
   single: config (command)

config command
==============

Synopsis
--------

::

    config [<str>]

Description
-----------

The config command prints the `.config` file used when building U-Boot
to the console. Note that the `.config` file is usually several 1000
lines long.

If the optional argument is given, only lines containing that string
(case insensitively) are printed. That can be useful if one wants to
check whether a specific option is enabled, or just to limit the
output to the subsystem of interest. An option which is disabled is a
comment line in the file, so a search finds that as well.

The `.config` file is stored inside the U-Boot binary in
gzip-compressed format.

str
    string to look for, matched anywhere in a line

Example
-------

This shows the first few lines of the file::

    => config
    #
    # Automatically generated file; DO NOT EDIT.
    # U-Boot 2026.12-rc3 Configuration
    #
    ...

This looks for the options controlling gzip, showing those which are set and
those which are not::

    => config gzip
    # CONFIG_VIDEO_BMP_GZIP is not set
    CONFIG_GZIP=y
    CONFIG_GZIP_COMPRESSED=y
    # CONFIG_SPL_GZIP is not set
    # CONFIG_TPL_GZIP is not set

Configuration
-------------

The command is only available if CONFIG_CMD_CONFIG=y.
CONFIG_CMD_CONFIG_EXTRA_TEXT holds text to embed along with the options, for
example information about the build; it appears in the output as the value of
that option.

Return value
------------

The return value $? is set to 0 (true) unless the embedded file cannot be
uncompressed. A string which matches no line is not an error.

See also
--------

* :doc:`license<license>` for the GPL text, which is embedded in the same way
* :doc:`help<help>` for the commands these options have built in
