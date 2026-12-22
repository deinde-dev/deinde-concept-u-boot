.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: esbc_halt (command)

esbc_halt command
=================

Synopsis
--------

::

    esbc_halt

Description
-----------

The esbc_halt command stops the boot core of an NXP QorIQ or Layerscape
board by putting it in a spin loop, so that nothing further runs. It is the
last step of the chain of trust: a boot script which cannot validate the
image it is about to start ends with this command rather than letting an
unsigned image run.

The command only stops the core when the board is in secure boot mode, which
it reads from the Security Fuse Processor. On a board which is not secured
there is nothing to protect, so it reports that and returns, leaving the
shell usable.

Nothing short of a reset gets the core out of the spin loop, and the
watchdog, if one is running, is no longer serviced.

The secure-boot code calls the same function itself, so a board whose
header verification fails and whose reset request does not take effect ends
up here as well.

Example
-------

On a board which is not fused for secure boot::

    => esbc_halt
    Boot Mode is Non-Secure. Not entering spin loop.

On a secured board the command prints the following and does not return::

    => esbc_halt
    Core is entering spin loop.

Configuration
-------------

The command is only available if CONFIG_NXP_ESBC=y and
CONFIG_CMD_ESBC_VALIDATE=y.

Return value
------------

The return value $? is set to 0 (true) on a board which is not in secure
boot mode. On a secured board the command does not return at all.

See also
--------

* :doc:`esbc_validate<esbc_validate>` for the validation whose failure this
  command is meant to follow
* :doc:`hab_failsafe<../imx/hab_failsafe>` for the i.MX way of stopping a board
  which fails secure boot, which puts the SoC in serial-download mode
* :doc:`reset<../reset>` for the reset needed to get the core running again
