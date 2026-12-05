.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: wol (command)

wol command
===========

Synopsis
--------

::

    wol <timeout>

Description
-----------

The wol command waits for a Wake-on-LAN magic packet to arrive on the current
Ethernet device, so that a board can hold off booting until another machine
asks it to.

A magic packet begins with six 0xff bytes followed by sixteen copies of the
MAC address of the device being woken. Both of the forms ether-wake can send
are accepted: an Ethernet frame of type 0x0842 and an IPv4 UDP datagram sent
to port 0, 7 or 9. Packets for some other MAC address, and packets which are
too short, are ignored.

timeout
    how long to wait, in whole seconds. The value must be decimal: a leading
    '0x' or any other non-digit shows the usage message, as does a value large
    enough to overflow when converted to milliseconds. A timeout of 0 waits
    for ever.

The wait is interrupted by Ctrl-C, which reports 'Abort' and fails. Nothing is
printed when a packet arrives or when the timeout expires, so the return value
is the only report.

An Ethernet-type magic packet may carry a password after the magic bytes,
which the command stores in the environment variable 'wolpassword'. Six or
more trailing bytes are stored as a MAC address and four or five as an IPv4
address; fewer leave the variable alone, as does the password of a UDP
datagram, which the command ignores. Note any Ethernet padding counts as part
of the password.

The command needs no IP address and does not configure the network: it only
listens. Both network stacks provide it, from different code: with
CONFIG_NET_LEGACY=y the network loop delivers the packet, while with
CONFIG_NET_LWIP=y the command watches Ethernet input through lwIP.

Example
-------

This waits two seconds on sandbox, where nothing sends a magic packet, so the
command fails::

    => wol 2
    => echo $?
    1

When a packet does arrive the command succeeds at once. This one carries a
six-byte password::

    => wol 30
    => echo $?
    0
    => print wolpassword
    wolpassword=01:02:03:04:05:06

Configuration
-------------

The command is only available if CONFIG_CMD_WOL=y.

Return value
------------

The return value $? is set to 0 (true) if a magic packet for this device
arrives before the timeout. It is set to 1 (false) if the timeout expires,
if Ctrl-C is pressed, if no Ethernet device can be brought up, or if the
timeout given is not a decimal number of seconds.

See also
--------

* :doc:`net<net>` for listing the Ethernet devices and choosing the current one
* :doc:`ping<ping>` for checking that the current device reaches a host
* :doc:`pcap<pcap>` for capturing the packets which arrive during the wait
