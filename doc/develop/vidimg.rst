.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2026 Simon Glass <sjg@chromium.org>

Drawing images (vidimg)
=======================

vidimg draws images on a video device. It is used for the logo, the splash
screen, the ``bmp`` command, expo images, the expo mouse pointer and the PXE
menu background.

Drawing is split from decoding. A decoder for each image format checks the
image and passes it to the core one row at a time, as 32-bit pixels of the form
0xAARRGGBB. The core does the rest:

- clipping the image to the display, so it can be partly off any edge
- skipping pixels of a colour key, if one is given
- blending pixels which are partly transparent with what is on the display
- packing each pixel for the display's format, with ``video_rgb_to_pixel()``

so that each of these works the same way for every format. BMP, PNG and JPEG
images are supported.

Drawing an image
----------------

Call ``vidimg_draw()`` with an abuf holding the image data and its size::

    struct abuf img;

    abuf_init_const(&img, data, size);
    ret = vidimg_draw(dev, &img, x, y, 0, 0);

The size is used to check that the image's header and pixels lie within the
data, which is important for an image read from a disk or the network. If only
the address of the image is known, for example from an environment variable,
use ``VIDIMG_SIZE_UNKNOWN`` as the size and the image's header is trusted.

The return value is ``-ERANGE`` if no part of the image is on the display,
``-ENOENT`` if the format is not recognised, ``-EINVAL`` if the image is not
valid and ``-EPROTONOSUPPORT`` if it uses a feature which is not supported, or
cannot be shown on the display. Images must be smaller than 4GB, so
``-EFBIG`` means that the size is too large.

``vidimg_probe()`` reads the width and height of an image without drawing it.

vidimg is only built in with ``CONFIG_VIDIMG``, or ``CONFIG_SPL_VIDIMG`` in SPL.
The features which draw images select it, so code which calls vidimg must
select it too.

Positioning
-----------

The x and y coordinates are normally the position of the image's top left
corner. With ``VIDIMG_F_ALIGN`` they are first adjusted by ``vidimg_align()``:

- ``BMP_ALIGN_CENTER`` centres the image in that direction
- a negative value puts the image that many pixels (less one) from the right or
  bottom edge, so -1 puts it against the edge
- any other value is left as it is

For example, the logo is drawn near the top right with::

    vidimg_draw(dev, &img, -4, 4, VIDIMG_F_ALIGN, 0);

Transparency
------------

An image with an alpha channel is blended with what is on the display. A pixel
with an alpha of zero is not drawn at all. Blending needs
``CONFIG_VIDEO_BLEND``, which is enabled for the formats which can have an alpha
channel, e.g. with ``CONFIG_BMP_32BPP`` or ``CONFIG_VIDEO_PNG``. Without it, a
pixel which is partly transparent is drawn as it is.

For an image without an alpha channel, ``VIDIMG_F_KEY`` treats one colour, given
as 0xRRGGBB, as transparent. The expo mouse pointer uses this with white.

Compression
-----------

With ``CONFIG_VIDEO_BMP_GZIP`` an image compressed with gzip is decompressed
before it is drawn, whatever its format. ``CONFIG_VIDEO_LOGO_MAX_SIZE`` sets the
size of the buffer used for this, which limits the size of the image.

BMP images
----------

These BMP images are supported:

- 8 bits per pixel, with a palette, optionally with RLE8 compression
  (``CONFIG_VIDEO_BMP_RLE8``)
- 16 bits per pixel, either five bits per colour or with colour masks
  (``CONFIG_BMP_16BPP``)
- 24 bits per pixel (``CONFIG_BMP_24BPP``)
- 32 bits per pixel, optionally with colour masks, including one for alpha
  (``CONFIG_BMP_32BPP``)

Images may be stored either way up. Pixels which an RLE8 image does not set,
for example with a delta escape, are left as they are on the display.

A display with a palette, with 8 bits per pixel, can only show 8-bit images,
whose palette entries are written to the display unchanged.

PNG images
----------

With ``CONFIG_VIDEO_PNG``, PNG images of every colour type and bit depth are
supported: grey, RGB and palette images, with or without an alpha channel, and
with 1 to 16 bits per sample. A ``tRNS`` chunk gives a palette image an alpha
value for each entry, or makes one grey level or RGB colour transparent.

The image is decompressed and unfiltered one row at a time as it is drawn, so
it needs little memory beyond the image itself. Rows below the display are not
decompressed. Interlaced images are not supported, nor are images more than
16384 pixels wide or high. The CRC of each chunk is not checked, but the
compressed data has its own Adler-32 checksum, which is.

PNG images need a display with 16 or 32 bits per pixel.

JPEG images
-----------

With ``CONFIG_VIDEO_JPEG``, baseline JPEG images are supported, which is what
most tools write by default: grey or colour images, with any subsampling of the
colour (e.g. 4:2:0 or 4:2:2) and with or without restart markers. Colour images
are normally YCbCr; Adobe's marker for RGB images is understood as well. The
colour is scaled up by repeating each sample, rather than by smoothing it.

Progressive images are not supported, nor are those with arithmetic coding,
12-bit samples or four components (CMYK), nor images more than 16384 pixels wide
or high. A tool can convert an image to baseline, e.g.::

    jpegtran -copy none in.jpg > out.jpg

A JPEG image is a sequence of MCUs (minimum coded units), each covering 8 x 8
pixels, or 16 x 16 with the usual 4:2:0 subsampling, running across the image
and then down. Each line of pixels passes through a whole row of MCUs, so
drawing a line at a time would mean keeping a whole row of them, 24 bytes for
each pixel of width with 4:2:0 subsampling. Instead, each MCU is drawn as soon
as it is decoded, as a few short lines. This needs no memory from the heap,
only about 3.3KB of stack on 64-bit ARM, and keeps the samples in the cache.
Rows below the display are not decoded. The result is within a few levels of
libjpeg in each colour.

The inverse DCT, which turns each block of coefficients back into samples, is a
large part of the work. By default this uses a factored version, with 12
multiplications for each row and column of a block. Disabling
``CONFIG_VIDEO_JPEG_FAST_IDCT`` uses a matrix multiplication instead, with 64,
which saves about 300 bytes but makes the inverse DCT about three times as
slow.

JPEG images need a display with 16 or 32 bits per pixel.

Adding a decoder
----------------

A decoder is a ``struct vidimg_decoder``, declared with ``VIDIMG_DECODER()``,
which adds it to a linker list::

    VIDIMG_DECODER(bmp) = {
        .name = "bmp",
        .desc = "Windows bitmap",
        .fmt = VIDIMG_FMT_BMP,
        .detect = bmp_detect,
        .probe = bmp_probe,
        .decode = bmp_decode,
    };

Linker-list entries are always kept, so a decoder must only be built with
``CONFIG_VIDIMG``. Otherwise it would be in every image with video support,
even those which never draw an image.

Its methods are:

detect
    Check the signature of the data, to see if it is in this format

probe
    Check the image's header, including that everything which decode relies on
    lies within the size of the data, and return the image's width and height

decode
    Decode the image, passing each row to ``vidimg_put_row()``

Rows may be passed in any order and a row which is not passed is left as it is
on the display. ``vidimg_row_wanted()`` says whether a row is on the display, so
a decoder which can find a row directly need not decode the others. The core
provides a buffer for one row in ``ctx->row``.

A decoder which produces the image in tiles, such as JPEG, can draw part of a
row with ``vidimg_put_pixels()``, so that it need not keep a whole row of
tiles. It should then call ``schedule()`` from time to time, which
``vidimg_put_row()`` does for each row.

For a display with a palette, a decoder can use ``vidimg_put_raw_row()`` to copy
pixels which are already in the display's format, and
``vidimg_get_raw_row()`` to read what is on the display.

Tests
-----

The tests are in ``test/dm/vidimg.c`` and can be run with::

    ./u-boot -T -c "ut dm vidimg*"

API
---

.. kernel-doc:: include/vidimg.h
