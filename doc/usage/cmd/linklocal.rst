.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: linklocal (command)

linklocal command
=================

Synopsis
--------

::

    linklocal

Description
-----------

The linklocal command gives the board an IPv4 address on the 169.254.0.0/16
link-local network, following RFC 3927, so that it can talk to other machines
on the same wire with no DHCP server present.

The command picks an address, sends ARP probes to see whether any other
machine is using it and, when none answers, announces it as its own. An
address which is already taken is dropped and another is tried. The whole
exchange takes about ten seconds, since the protocol waits between probes.

The address is chosen from the value of *llipaddr*, if that variable holds one
in 169.254.0.0/16, so that a board keeps the address it had last time. If the
variable is empty the address is picked at random, seeded from the MAC address
of the interface, and an address outside the link-local range is refused.

On success these environment variables are set:

ipaddr
    the address which has been assigned

llipaddr
    the same address, so that the next run of the command reuses it

netmask
    255.255.0.0, the size of the link-local network

gatewayip
    0.0.0.0, since a link-local network has no router

With the lwIP network stack
~~~~~~~~~~~~~~~~~~~~~~~~~~~

Each stack has its own implementation of the command and they differ in a few
places. With CONFIG_NET_LWIP=y:

* an address in *llipaddr* which is outside 169.254.0.0/16 is ignored and one
  is picked instead, rather than the command refusing to run
* nothing is printed, so the address has to be read back from *ipaddr*
* on an interface other than the first the variables carry the sequence number
  of the interface, as *ipaddr2*, *netmask2* and *gatewayip2* for *eth2*;
  *llipaddr* is shared by all of them

Example
-------

This picks an address and shows what is left in the environment::

    => linklocal
    Successfully assigned 169.254.195.225
    => printenv ipaddr netmask gatewayip llipaddr
    ipaddr=169.254.195.225
    netmask=255.255.0.0
    gatewayip=0.0.0.0
    llipaddr=169.254.195.225

An address outside the link-local range cannot be claimed by the legacy
stack::

    => setenv llipaddr 192.0.2.7
    => linklocal
    invalid link address

Return value
------------

The return value $? is set to 0 (true) if an address is assigned and to 1
(false) if it is not, because *llipaddr* is outside the link-local range (the
legacy stack only), because no free address can be found, or because the
interface cannot be brought up. Passing an argument or an option shows the
usage message instead, also with a return value of 1 (false).

Configuration
-------------

The command is only available if CONFIG_CMD_LINK_LOCAL=y, which needs a source
of random numbers, either CONFIG_LIB_RAND=y or CONFIG_LIB_HW_RAND=y. Both
network stacks provide it, the legacy one from net/link_local.c and lwIP from
its own autoip module.

See also
--------

* :doc:`bootp<bootp>` for obtaining an address from a BOOTP server instead
* :doc:`rarpboot<rarpboot>` for obtaining an address from a RARP server
  instead
* :doc:`dhcp<dhcp>` for obtaining an address from a server instead
* :doc:`dns<dns>` for looking up a host once the network is up
* :doc:`cdp<cdp>` for obtaining the VLAN settings of the port, which needs no
  address either
* :doc:`ping<ping>` for checking that the address works
