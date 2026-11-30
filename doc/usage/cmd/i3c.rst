.. SPDX-License-Identifier: GPL-2.0

.. index::
   single: i3c (command)

i3c command
===========

Synopsis
--------

::

    i3c <host_controller>
    i3c current
    i3c list
    i3c device_list
    i3c write <mem_addr> <length> <device_number>
    i3c read <mem_addr> <length> <device_number>

Description
-----------

The ``i3c`` command is used to probe the i3c host controller and perform
read and write operations on the connected i3c devices.

i3c <host_controller>
~~~~~~~~~~~~~~~~~~~~~

Select the i3c host controller to work with and make it the current one.
A name which is not that of an i3c controller leaves the current
controller as it is; where none has been selected, the command lists the
controllers it does have and reports an error.

i3c current
~~~~~~~~~~~

Display the currently selected i3c host controller.

i3c list
~~~~~~~~

List all the i3c hosts defined in the device-tree.

i3c device_list
~~~~~~~~~~~~~~~

List all the i3c devices' device number, static address, dynamic address,
PID, BCR, DCR, Max Write Speed, and Max Read Speed of the probed i3c host
controller.

i3c write
~~~~~~~~~

Perform a write operation from memory to the connected i3c device. The data
is read from a specified memory address and written to the selected i3c
device, which is identified by its device number.

Between 1 and 4 bytes can be written, since the command sends them in a
single transfer. The bytes are sent in the reverse of the order they are
held in memory, so the last byte in memory goes out first.

i3c read
~~~~~~~~

Perform a read operation from the connected i3c device to memory. The data
is read from the selected i3c device and stored at the specified memory
address, then shown as a hex dump. Any length greater than zero may be
read.

Arguments
~~~~~~~~~

host_controller
    The name of the i3c host controller defined in the device-tree.

mem_addr
    The start address in memory from which to read or write the data.

length
    The size of the data to be read or written, in bytes.

device_number
    The device number in the driver model of the device connected to the i3c
    host controller. It must be below 0x100.

Example
-------

List the controllers and select one (sandbox)::

    => i3c list
    i3c0 (i3c_sandbox)
    i3c1 (i3c_sandbox)
    => i3c i3c0
    i3c: Current controller: i3c0
    => i3c current
    i3c: Current controller: i3c0

Write four bytes of memory to device 0, which the write sends starting with
the last byte::

    => mw 2000 11223344 1
    => md.b 2000 4
    00002000: 44 33 22 11                                      D3".
    => i3c write 2000 4 0

On a board with a real device attached, read four bytes back into the same
place::

    => i3c read 2000 4 0
    i3c read: 00000000: aa bb cc dd

and show the devices which the controller has found::

    => i3c device_list
    Device 0:
      Static Address  : 0x00
      Dynamic Address : 0x8
      PID             : 02a000c123450000
      BCR             : 0x6
      DCR             : 0x63
      Max Read DS     : 0x0
      Max Write DS    : 0x0

Return value
------------

The return value $? is 0 (true) on success and 1 (false) on failure, which
happens when there is no current controller, when the named controller does
not exist and none has been selected before, when the controller has no
device list, or when the transfer itself fails. A missing or out-of-range
argument shows the usage message and also gives 1.

Configuration
-------------

The ``i3c`` command is only available if CONFIG_CMD_I3C=y.

See also
--------

* :doc:`i2c<i2c>` for devices on an I2C bus, which I3C is designed to
  supersede
* :doc:`sspi<sspi>` for the same sort of low-level access to a SPI bus
* :doc:`w1<w1>` for devices on a 1-Wire bus, which carries power and data on a
  single wire
