.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mpxy (command)

mpxy command
============

Synopsis
--------

::

    mpxy list
    mpxy readattr <chan> <attr>
    mpxy readattrall <chan>
    mpxy writeattr <chan> <attr> <val>
    mpxy send <chan> <msg_id> [<word> ...]

Description
-----------

The mpxy command looks at the message proxy (MPXY) channels which the RISC-V
supervisor binary interface offers, and sends raw messages over them. The
firmware below U-Boot — OpenSBI, say — presents each path to a platform
microcontroller as a channel with a numeric identity, a message protocol and
a set of attributes, and U-Boot reaches the microcontroller by sending
messages to a channel rather than by driving the hardware itself.

The only message protocol defined so far is the RISC-V Platform Management
Interface (RPMI), in which each channel carries one service group: clocks,
voltages, system reset and so on. The drivers which use those services need
nothing from this command; it is a way of looking at the channels and of
trying a service by hand while a platform is brought up.

mpxy list
~~~~~~~~~

This shows each channel the firmware reports, with its identity, the message
protocol it carries and the version of that protocol, followed by the number
of channels found. The channels are discovered when the driver probes, so the
listing costs nothing.

mpxy readattr
~~~~~~~~~~~~~

This reads one attribute of a channel and shows its value in hex. Attributes
below 0x80000000 are the standard ones managed by the proxy itself;
0x80000000 upwards belong to the message protocol.

mpxy readattrall
~~~~~~~~~~~~~~~~

This reads every standard attribute of a channel, and then the protocol
attributes until the firmware refuses one. Each is shown with its name and,
where the value means something which can be put into words, a decoded form
in brackets: a protocol name, a version, a timeout in milliseconds, or the
list of things the channel can do.

mpxy writeattr
~~~~~~~~~~~~~~

This writes one attribute of a channel. Most attributes are read-only and
the firmware refuses a write to them; the message timeouts and the message
signalled interrupt settings are the ones which can usually be changed.

mpxy send
~~~~~~~~~

This sends a message to a channel and shows the response as a hex dump of
32-bit words. For RPMI the message identity is the service identity within
the channel's service group, and the words which follow are the request
payload, in the order the service expects them. A response is always asked
for, so a service which sends none reports an error.

chan
    channel identity, as shown by *mpxy list*

attr
    attribute identity

val
    value to write

msg_id
    message identity within the channel's protocol

word
    one 32-bit word of the request payload, of which at most 64 are accepted

Example
-------

The output below is derived from the code rather than captured, since this
needs firmware which implements the proxy extension and a platform
microcontroller behind it. This lists the channels of a platform with two::

    => mpxy list
    Channel 0x1: proto_id=0x0 (RPMI), ver=0x10000
    Channel 0x2: proto_id=0x0 (RPMI), ver=0x10000
    sbi_mpxy: found 2 channels

This shows everything known about the first of them, which carries the RPMI
base service group::

    => mpxy readattrall 0x1
    Channel 0x1 standard attributes:
      [0x00] MSG_PROT_ID                 : 0x00000000 (RPMI)
      [0x01] MSG_PROT_VER                : 0x00010000 (v1.0)
      [0x02] MSG_MAX_LEN                 : 0x000000fc (252 bytes)
      [0x03] MSG_SEND_TIMEOUT            : 0x000003e8 (1000 ms)
      [0x04] MSG_COMPLETION_TIMEOUT      : 0x000003e8 (1000 ms)
      [0x05] CHANNEL_CAPABILITY          : 0x00000018 (SEND_WITH_RESP|SEND_WITHOUT_RESP)
      [0x06] SSE_EVENT_ID                : 0x00000000
      [0x07] MSI_CONTROL                 : 0x00000000
      [0x08] MSI_ADDR_LO                 : 0x00000000
      [0x09] MSI_ADDR_HI                 : 0x00000000
      [0x0a] MSI_DATA                    : 0x00000000
      [0x0b] EVENTS_STATE_CONTROL        : 0x00000000
    Channel 0x1 protocol attributes:
      [0x80000000] SERVICEGROUP_ID         : 0x00000001
      [0x80000001] SERVICEGROUP_VERSION    : 0x00010000 (v1.0)
      [0x80000002] IMPLEMENTATION_ID       : 0x00000000
      [0x80000003] IMPLEMENTATION_VER      : 0x00010001 (v1.1)

This asks that service group for the version of the implementation behind it
(service 0x02), which answers with a status word and the version::

    => mpxy send 0x1 0x2
    Response (2 word(s)):
     00000000: 00000000  ....
     00000004: 00010001  ....

A single attribute is read on its own as well::

    => mpxy readattr 0x1 0x2
    Channel 0x1: attr[0x2] = 0xfc

A channel which the firmware does not know is reported rather than ignored::

    => mpxy readattrall 0x9
    Read attr on channel 0x9 failed (-22)

Configuration
-------------

The command is only available if CONFIG_CMD_MPXY=y, which needs
CONFIG_RPMI_SBI_MPXY=y and so a RISC-V board with the supervisor binary
interface. It is not built for SPL.

Return value
------------

The return value $? is 0 (true) if the sub-command does its work, and 1
(false) if the proxy driver is not present, if the channel is not one the
firmware reports, or if the firmware refuses the read, the write or the
message. A sub-command given too few arguments, or a name which is not one of
those listed, shows the usage message and returns 1 as well.

See also
--------

* :doc:`sbi<riscv/sbi>` for the extensions the firmware implements, of which
  the message proxy is one
