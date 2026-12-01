.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: nfs (command)

nfs command
===========

Synopsis
--------

::

    nfs [loadAddress] [[hostIPaddr:]bootfilename]

Description
-----------

The nfs command downloads a file from an NFS server into memory. Like
:doc:`tftpboot<tftpboot>` it asks for no network settings, so the address of
the board and of the server must already be known.

loadAddress
    memory address the file is loaded to. If not given, the address comes from
    the *loadaddr* environment variable

hostIPaddr
    address of the NFS server, in place of the *serverip* environment
    variable. It applies to this transfer alone and *serverip* is left as it
    is

bootfilename
    path of the file to download, in place of the *bootfile* environment
    variable. With neither, the address of the board is used to make up a
    path, so 192.0.2.1 asks for /nfsroot/C0000201.img, and the made-up path is
    reported

A single argument is taken as the load address where it reads as a hexadecimal
number and as a path where it does not, so a file whose name looks like a
number needs the address given as well.

The path is split into the directory to mount and the file to look up within
it, so it has to be an absolute path on the server.

The command asks the portmapper of the server for the port of the mount
service and of the NFS service, mounts the directory, looks the file up in it
and then reads it 1KB at a time until a read returns nothing. The directory is
unmounted at the end, which is what prints the 'done' line. A '#' is shown for
each 5KB which arrives, and a line of 65 of them is as much as is printed
before the output moves on to the next line. Where the file is a symbolic link
the target is read and the whole exchange starts again, so a link is followed
to the file it names.

NFS version 3 is asked for first. A server which reports that it does not
support that version is asked again with the highest version it does report,
down to version 1.

A call which goes unanswered for CONFIG_NFS_TIMEOUT milliseconds is sent
again, showing a 'T', and the wait grows by that much for each attempt, up to
30 of them. The command then reports 'Retry count exceeded' and fails, unless
the *netretry* environment variable asks for the whole transfer to be tried
again.

Once the file is loaded, *filesize* and *fileaddr* are set to describe it, so
that a command which uses it needs no numbers typing in. The command then
boots the file, as the :doc:`bootm<bootm>` command would, if the *autostart*
environment variable is set to 'yes'.

Example
-------

This downloads a file from the server named by *serverip*::

    => setenv serverip 192.0.2.2
    => nfs 1000000 /export/image.bin
    Using eth@10002000 device
    File transfer via NFS from server 192.0.2.2; our IP address is 192.0.2.1
    Filename '/export/image.bin'.
    Load address: 0x1000000
    Loading: #
    done
    Bytes transferred = 21 (15 hex)
    => printenv filesize fileaddr
    filesize=15
    fileaddr=1000000

With no path on the command line and no *bootfile* variable, the command makes
one up from the address of the board::

    => nfs 1000000
    *** Warning: no boot file name; using '/nfsroot/C0000201.img'
    Using eth@10002000 device
    File transfer via NFS from server 192.0.2.2; our IP address is 192.0.2.1
    Filename '/nfsroot/C0000201.img'.
    Load address: 0x1000000
    Loading: #
    done
    Bytes transferred = 21 (15 hex)

A file the server does not have is reported where the lookup fails, and the
directory is unmounted as it would be after a transfer::

    => nfs 1000000 /export/missing.bin
    Using eth@10002000 device
    File transfer via NFS from server 192.0.2.2; our IP address is 192.0.2.1
    Filename '/export/missing.bin'.
    Load address: 0x1000000
    Loading: *** ERROR: File lookup fail

    done

A directory the server does not export stops the command at the mount::

    => nfs 1000000 /private/image.bin
    Using eth@10002000 device
    File transfer via NFS from server 192.0.2.2; our IP address is 192.0.2.1
    Filename '/private/image.bin'.
    Load address: 0x1000000
    Loading: *** ERROR: Cannot mount

Return value
------------

The return value $? is set to 0 (true) if the file was downloaded, and to 1
(false) if the directory cannot be mounted, if the file cannot be read, if no
server answers or if the arguments cannot be parsed. Where *autostart* is set
to 'yes' the value is that of the boot, which does not return if it succeeds.

The 'done' line comes from the unmount rather than from the transfer, so it is
printed for a lookup which fails as well; the return value is what tells the
two apart.

A command line with more arguments than the command takes shows the usage
message instead.

Configuration
-------------

The command is only available if CONFIG_CMD_NFS=y.

CONFIG_NFS_TIMEOUT sets the wait for a reply in milliseconds, which defaults
to 2000. A server which reports 'Cannot umount' wants a longer one.

With CONFIG_SYS_DIRECT_FLASH_NFS=y a block which lands in flash is written
with flash_write() rather than copied to memory.

The *autoload* environment variable selects NFS for the download which
:doc:`bootp<bootp>` and :doc:`dhcp<dhcp>` make: with autoload set to 'NFS' the
boot file is fetched over NFS in place of TFTP. Where the settings that needs
are missing, the lease is reported as obtained and no file is loaded if
CONFIG_BOOTP_SERVERIP=y, and the download reports 'Cannot autoload with NFS'
without it.

The lwIP network stack (CONFIG_NET_LWIP=y) provides the command as well. It
takes the server from *nfsserverip* where that is set, in preference to
*serverip*, and has no made-up path: a transfer with no path, or none with a
load address, is an error. Its own timeout is the same CONFIG_NFS_TIMEOUT.

See also
--------

* :doc:`tftpboot<tftpboot>` for downloading a file over TFTP instead
* :doc:`wget<wget>` for downloading a file over HTTP instead
* :doc:`bootp<bootp>` for obtaining the network settings before a download
* :doc:`dhcp<dhcp>` for obtaining the settings and the file in one command
* :doc:`net<net>` for listing the Ethernet devices a download may go over
* :doc:`bootm<bootm>` for booting the image once it is in memory
