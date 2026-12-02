.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ubifsls (command)

ubifsls command
===============

Synopsis
--------

::

    ubifsls [directory]

Description
-----------

The ubifsls command lists a directory of the UBIFS filesystem mounted by
ubifsmount. A volume must be mounted first: the command has no argument
for a device, since UBIFS reads whichever volume is mounted.

directory
    path of the directory to list, defaults to '/'. Leading slashes are
    ignored, so 'boot' and '/boot' name the same directory, and a
    symbolic link in the path is followed.

Each entry is shown on a line of its own: the type, the size in bytes,
the modification time and the name. A directory is marked <DIR>, a
symbolic link <LNK> and a file not at all; the size of a symbolic link is
the length of its target. Entries come in the order the filesystem holds
them, which is by the hash of the name rather than by name, and no totals
are printed.

UBIFS stores no . and .. entries, so a listing holds only what was put in
the directory. A path which names a file, or an empty directory, lists
nothing and still succeeds.

Example
-------

This is on an am335x board whose NAND holds a UBI volume called 'rootfs',
with UBI already attached to the 'NAND.file-system' partition::

    => ubifsmount ubi0:rootfs
    => ubifsls
    <DIR>         160  Mon Nov 10 09:41:12 2025  bin
    <DIR>         224  Mon Nov 10 09:41:12 2025  boot
                 1242  Mon Nov 10 09:41:12 2025  README

The root is the default, so ``ubifsls /`` shows the same listing. A
sub-directory is named with or without a leading slash::

    => ubifsls /boot
              5261056  Mon Nov 10 09:41:12 2025  zImage
                56302  Mon Nov 10 09:41:12 2025  am335x-boneblack.dtb
    <LNK>           6  Mon Nov 10 09:41:12 2025  linux

A path which is not in the filesystem is reported with the path which was
asked for::

    => ubifsls /nosuch
    ** File not found /nosuch **
    => echo $?
    1

Without a volume mounted the command says which command to use first::

    => ubifsumount
    Unmounting UBIFS volume rootfs!
    => ubifsls
    UBIFS not mounted, use ubifsmount to mount volume first!
    => echo $?
    1

Configuration
-------------

The command is only available if CONFIG_CMD_UBIFS=y, which is the default
where CONFIG_CMD_UBI=y.

Return value
------------

The return value $? is 0 (true) if the directory is listed, even where it
holds nothing. It is 1 (false) if no volume is mounted or the path is not
in the filesystem. A command line with more than one path shows the usage
message instead, as does one with an option, since the command has none.

See also
--------

* :doc:`ubifsmount<ubifsmount>` for mounting the volume to list
* :doc:`ubifsload<ubifsload>` for reading one of the listed files
* :doc:`ubifsumount<ubifsumount>` for unmounting it again
* :doc:`ls<ls>` for listing the same filesystem through the 'ubi'
  interface, or a directory on any other filesystem
* :doc:`sqfsls<sqfsls>` for the same operation on a SquashFS filesystem,
  which is also read-only but held on a block device
