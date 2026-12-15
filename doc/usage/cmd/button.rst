.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: button (command)

button command
==============

Synopsis
--------

::

    button list
    button monitor [timeout_ms]
    button <name>

Description
-----------

The button command is used to retrieve the status of a button. To show the
status of a button with name 'button1' you would issue the command

::

    button button1

The status of the button is both written to the console as *on* or *off* and
set in the return value variable *$?* as 0 (true) or 1 (false). To retrieve
the status of a button with name *button1* and to write it to environment
variable *status1* you would execute the commands

::

    button button1
    env set status1 $?

A list of all available buttons and their status can be displayed using

::

    button list

A button appears in the list only if it has a label, which is read from the
*label* property of its devicetree node. The list does not probe anything, so
a button which nothing has asked for yet has its status shown as *<inactive>*.
Asking for the status of a button probes it, so the list shows that button's
status from then on.

Examples
--------

This shows the five buttons of the sandbox devicetree, two of them driven by
GPIOs and three by an ADC. None has been probed, so none has a status to
show. Asking for the status of *button1* probes it, after which the list has
its status too::

    => button list
    button1         <inactive>
    button2         <inactive>
    button3         <inactive>
    button4         <inactive>
    button5         <inactive>
    => button button1
    off
    => echo $?
    1
    => button list
    button1         off
    button2         <inactive>
    button3         <inactive>
    button4         <inactive>
    button5         <inactive>

A label which no button has is reported::

    => button button9
    Button 'button9' not found (err=-19)

To watch the buttons live, for example to check the wiring of a device, use

::

    button monitor [timeout_ms]

This probes all buttons, clears the screen and shows a table of their status
in the same format as *button list*: *on*, *off*, *<inactive>* if a button
failed to probe, or *Error* followed by the error code. The table is redrawn
every 100ms, together with the time left. The console must understand ANSI
escape sequences.

The command ends when *timeout_ms* milliseconds have elapsed or when Ctrl-C
is pressed. *timeout_ms* is a decimal number of milliseconds and defaults to
5000. A value of 0 means that there is no timeout, so the command runs until
Ctrl-C is pressed.

Configuration
-------------

To use the button command you must specify CONFIG_CMD_BUTTON=y and enable a
button driver. The available buttons are defined in the device-tree.

Return value
------------

The variable *$?* takes the following values

+---+-----------------------------+
| 0 | on, the button is pressed   |
+---+-----------------------------+
| 1 | off, the button is released |
+---+-----------------------------+
| 0 | the list is shown           |
+---+-----------------------------+
| 0 | button monitor ended        |
+---+-----------------------------+
| 1 | button not found            |
+---+-----------------------------+
| 1 | invalid arguments           |
+---+-----------------------------+

See also
--------

* :doc:`mouse<mouse>` for the events from a pointing device, the other sort of
  input a board may offer
* :doc:`gpio<gpio>` for the pins a GPIO-driven button is wired to
* :doc:`led<led>` for the other simple device whose state the board exposes
* :doc:`adc<adc>` for the raw value of the channel an ADC-driven button reads
* :doc:`kbd<boundary/kbd>` for the buttons of a Boundary Devices board, which
  are read from a fixed list rather than from the devicetree
* :doc:`button<lacie/button>` for the command of the same name on the LaCie
  boards, which reads one fixed pin and reports the opposite values
