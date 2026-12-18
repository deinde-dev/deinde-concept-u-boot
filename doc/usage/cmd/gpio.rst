.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: gpio (command)

gpio command
============

Synopsis
--------

::

    gpio <input|set|clear|toggle> <pin>
    gpio read <name> <pin>
    gpio status [-a] [<bank>|<pin>]

The gpio command is used to access General Purpose Inputs/Outputs.

A pin is named by its bank and its offset within that bank, as 'a5' for
offset 5 of bank 'a'. The names a board uses are shown by *gpio status*.
Where a driver holds the pin already, the command says so and then does as
it is asked anyway.

gpio input
----------

Switch the GPIO *pin* to input mode.

gpio set
--------

Switch the GPIO *pin* to output mode and set the signal to 1.

gpio clear
----------

Switch the GPIO *pin* to output mode and set the signal to 0.

gpio toggle
-----------

Switch the GPIO *pin* to output mode and reverse the signal state.

gpio read
---------

Read the signal state of the GPIO *pin* and save it in environment variable
*name*.

gpio status
-----------

Display the status of one or multiple GPIOs. By default only claimed GPIOs
are displayed.

The *bank* or *pin* argument is matched against the start of each bank's
name, ignoring case, and whatever is left over is read as a pin offset
within the banks which match. So *gpio status a* shows a whole bank and
*gpio status a5* shows a single pin, which is displayed whether it is
claimed or not.

gpio status command output fields are::

    <name>: <function>: <value> [x] <label>

*function* can take the following values:

output
    pin configured in gpio output, *value* indicates the pin's level

input
    pin configured in gpio input, *value* indicates the pin's level

func
    pin configured in alternate function, followed by *label*
    which shows pinmuxing label.

unused
    pin not configured

*[x]* or *[ ]* indicate respectively if the gpio is used or not.

*label* shows the gpio label.

Parameters
----------

-a
    Display GPIOs irrespective of being claimed. It is recognised only
    directly after *status*.

bank
    Name of a bank of GPIOs to be displayed.

pin
    Name of a single GPIO to be displayed or manipulated.

Examples
--------

Switch the status of a GPIO::

    => gpio set a0
    gpio: pin a0 (gpio 128) value is 1
    => gpio clear a0
    gpio: pin a0 (gpio 128) value is 0
    => gpio toggle a0
    gpio: pin a0 (gpio 128) value is 1
    => gpio read myvar a0
    gpio: pin a0 (gpio 128) value is 1
    => echo $myvar
    1
    => gpio toggle a0
    gpio: pin a0 (gpio 128) value is 0
    => gpio read myvar a0
    gpio: pin a0 (gpio 128) value is 0
    => echo $myvar
    0

Use a pin which a driver has already claimed::

    => gpio input a5
    gpio: pin a5 (gpio 133) already claimed by 'default_on.gpios'
    gpio: pin a5 (gpio 133) value is 1

Show the GPIO status::

    => gpio status
    Bank GPIOA:
    GPIOA1: func rgmii-0
    GPIOA2: func rgmii-0
    GPIOA7: func rgmii-0
    GPIOA10: output: 0 [x] hdmi-transmitter@39.reset-gpios
    GPIOA13: output: 1 [x] red.gpios

    Bank GPIOB:
    GPIOB0: func rgmii-0
    GPIOB1: func rgmii-0
    GPIOB2: func uart4-0
    GPIOB7: input: 0 [x] mmc@58005000.cd-gpios
    GPIOB11: func rgmii-0

Return value
------------

The return value $? is 0 (true) if the command succeeds and 1 (false) if
it fails, for instance when no bank provides the pin. The exception is
*gpio input*, which gives the value of the pin instead, so a pin which
reads 1 cannot be told from a failure.

Configuration
-------------

The *gpio* command is only available if CONFIG_CMD_GPIO=y.
The *gpio read* command is only available if CONFIG_CMD_GPIO_READ=y.

See also
--------

* :doc:`button<button>` for a button wired to a GPIO pin
* :doc:`led<led>` for an LED wired to a GPIO pin
* :doc:`pinmux<pinmux>` for the pin-controller which decides whether a pin
  is a GPIO at all
* :doc:`pca953x<pca953x>` for an I2C expander on a board which still uses the
  legacy driver for it, where the pins are not GPIOs to this command
* :doc:`kbd<boundary/kbd>` for the six pins a Boundary Devices board wires to
  buttons, which it reads as one keypress
* :doc:`max6957aax<work-microwave/max6957aax>` for the ports of a SPI
  expander which a WORK Microwave board drives without a GPIO driver
