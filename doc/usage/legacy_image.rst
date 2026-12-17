.. SPDX-License-Identifier: GPL-2.0+

Legacy image format
===================

U-Boot can boot, and perform other operations on, images in two formats:

- :doc:`fit/index` (FIT), which can hold several components (kernels,
  ramdisks, devicetrees, etc.) protected by hashes and signatures. This is
  the recommended format.

- The legacy image format, enabled by CONFIG_LEGACY_IMAGE_FORMAT, described
  here. It is quite limited and insecure, and is kept for old boards which
  still use it.

A legacy image (often called a uImage) is a binary file, which can be anything,
preceded by a 64-byte header. The header is defined by
``struct legacy_img_hdr`` in include/image.h and holds:

- a magic number which marks the header
- the target operating system, such as Linux, NetBSD, VxWorks, QNX, RTEMS or
  INTEGRITY
- the target CPU architecture
- the image type (see below)
- the compression type: none, gzip, bzip2, lzma, lzo, lz4 or zstd
- the load address
- the entry point
- the image name
- the time the image was created
- the size of the data

The header and the data are each protected against corruption by a CRC32
checksum.

Image types
-----------

Standalone programs
    These run directly in the environment provided by U-Boot. If they behave
    well, you can continue to use U-Boot after the program returns.

OS kernel images
    These are usually images of an embedded OS which takes over control
    completely. They typically install their own exception handlers and
    device drivers, set up the MMU, etc. so you cannot expect to re-enter
    U-Boot except by resetting the CPU.

RAM-disk images
    These are more or less just data blocks. Their address and size are
    passed to the OS kernel being started.

Multi-file images
    These contain several images, typically an OS kernel and one or more
    data images such as RAM disks. This is useful, for example, when booting
    over the network with BOOTP, where the server provides a single image
    file but the kernel and RAM disk are both needed.

    The data starts with a list of image sizes, each an uint32_t in network
    byte order, giving the size in bytes. A zero ends the list. The images
    follow immediately, one after another, each aligned to a uint32_t
    boundary, i.e. with its size rounded up to a multiple of 4 bytes.

Firmware images
    Binary images containing firmware, such as U-Boot or an FPGA image, which
    are usually programmed into flash.

Script files
    Command sequences which are run by U-Boot's command interpreter. See
    :doc:`cmd/source`.

Creating images
---------------

The mkimage tool creates legacy images and lists their contents. For example,
to package a compressed Linux kernel:

.. code-block:: bash

    mkimage -A arm64 -O linux -T kernel -C gzip -a 0x40080000 \
        -e 0x40080000 -n "Linux kernel" -d Image.gz uImage

To show the header of an image and check its checksums:

.. code-block:: bash

    mkimage -l uImage

mkimage can also create RAM-disk images (``-T ramdisk``) and multi-file
images (``-T multi``). The dumpimage tool lists the contents of an image and
extracts its parts. See the mkimage and dumpimage man pages for details.

In U-Boot, :doc:`cmd/iminfo` shows the header of an image in memory and checks
its checksums, and :doc:`cmd/bootm` boots it.
