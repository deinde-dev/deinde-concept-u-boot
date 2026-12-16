.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: cdp (command)

cdp command
===========

Synopsis
--------

::

    cdp

Description
-----------

The cdp command announces the board on the wire and collects the VLAN settings
which the switch at the other end offers, using the Cisco Discovery Protocol.
It needs no address of its own, so it can run before the network is configured.

The command sends three announcements, 250ms apart, to the CDP multicast
address 01:00:0c:cc:cc:cc. Each one is an 802.2 packet carrying the SNAP header
Cisco uses for CDP. The command then reports what it has heard, so it always
takes about three quarters of a second whether or not the switch answers.

Two of the fields of a reply are read and the rest are ignored:

native VLAN
    the VLAN of untagged traffic on the port, stored in *nvlan*

appliance VLAN
    the VLAN the switch sets aside for a device such as a phone, stored in
    *vlan*

Both values are also given to the network stack, so a later network command
tags its packets with them. A field which the reply leaves out is not stored,
so the variable keeps whatever value it had.

Either network stack provides the command and the two differ in what they make
of a reply. The legacy stack stores a VLAN of 4095, which means untagged, as
*none*, and reports that nothing answered. lwIP deletes the variable for that
VLAN instead and prints nothing when nothing answers, leaving the return value
to say so.

Note that no announcement carries any information about the board. The device
ID, port ID, platform and version fields are built only when
CONFIG_CDP_DEVICE_ID and friends are defined, and no Kconfig option sets any of
them, so the packet holds nothing but a protocol version and a time-to-live. A
switch therefore learns that something is on the port but not what it is.

Example
-------

This is a board on a port offering both VLANs::

    => cdp
    Using eth@10002000 device
    CDP offered appliance VLAN 100
    CDP offered native VLAN 42
    => printenv vlan nvlan
    vlan=100
    nvlan=42

With nothing on the other end answering, the legacy stack says so::

    => cdp
    Using eth@10002000 device
    cdp failed; perhaps not a CISCO switch?

A reply which is too short to hold a CDP header, or whose checksum is wrong,
is dropped without a word, so the command behaves as if nothing had answered
at all.

Return value
------------

The return value $? is set to 0 (true) if a reply arrived and to 1 (false) if
none did. A reply which holds neither VLAN still counts as a reply, so the
command can succeed without setting anything.

Configuration
-------------

The command is only available if CONFIG_CMD_CDP=y. That builds the command for
whichever network stack the board uses, net/cdp.c for the legacy stack and
net/lwip/cdp.c for lwIP, both of which share the packet parser.

See also
--------

* :doc:`ethsw<ethsw>` for configuring an Ethernet switch which U-Boot drives
  itself, rather than asking one about its settings
* :doc:`bootp<bootp>` for obtaining an address once the VLAN is known
* :doc:`linklocal<linklocal>` for setting up the network with no server at all
* :doc:`dns<dns>` for looking up a host once the network is up
* :doc:`dhcp<dhcp>` for obtaining an address from a server instead
