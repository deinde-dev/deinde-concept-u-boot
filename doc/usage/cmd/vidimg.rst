.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: vidimg (command)

vidimg command
==============

Synopsis
--------

::

    vidimg info

Description
-----------

The vidimg command shows what U-Boot can do when drawing an image on a display,
e.g. with the :doc:`bmp<bmp>` command, as a splash screen or in a menu. This
helps to work out why an image is not shown, or which options to enable for it.

vidimg info
~~~~~~~~~~~

List the image formats which can be drawn, then the options which affect how
images are drawn, with 'y' for each one which is enabled and 'n' for each one
which is not.

The formats are:

bmp
    Windows bitmap, always available

jpeg
    Joint Photographic Experts Group, with CONFIG_VIDEO_JPEG=y

png
    Portable Network Graphics, with CONFIG_VIDEO_PNG=y

When CONFIG_VIDEO_BMP_GZIP=y the largest size of an image after decompression
is shown as well. This is set by CONFIG_VIDEO_LOGO_MAX_SIZE

Example
-------

::

    => vidimg info
    Formats:
       bmp   Windows bitmap
       jpeg  Joint Photographic Experts Group
       png   Portable Network Graphics

    Options:
       y  VIDEO_BMP_GZIP  Images compressed with gzip
       y  VIDEO_BMP_RLE8  BMP images with 8-bit run-length encoding
       y  BMP_16BPP       BMP images with 16 bits per pixel
       y  BMP_24BPP       BMP images with 24 bits per pixel
       y  BMP_32BPP       BMP images with 32 bits per pixel
       y  VIDEO_BLEND     Blending images which have an alpha channel

    Largest image after decompression: 0x100000 bytes

Configuration
-------------

The vidimg command is available if CONFIG_CMD_VIDIMG=y. It depends on
CONFIG_VIDIMG=y, which is selected by the features which draw images.

Return value
------------

The return value $? is 0 (true). A missing or unknown subcommand is reported as
a usage error, which is 1 (false).

See also
--------

* :doc:`bmp<bmp>` for showing information about an image and drawing it
* :doc:`/develop/vidimg` for how images are drawn and how to add a format
