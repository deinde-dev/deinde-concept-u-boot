.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: kgdb (command)

kgdb command
============

Synopsis
--------

::

    kgdb [arg0 arg1 .. argN]

Description
-----------

The kgdb command hands the board over to a gdb running on the other end of
the serial line. It executes a breakpoint instruction, which the exception
handler passes to U-Boot's gdb stub, and the stub then speaks the gdb remote
serial protocol on the console device until gdb lets U-Boot carry on. That
allows single-stepping, reading and writing memory and inspecting or
changing the CPU registers.

The command is available only on PowerPC, since the stub needs an
architecture-specific half to save and restore the registers and to raise
the breakpoint; CONFIG_CMD_KGDB depends on PPC for that reason.

arg0 arg1 .. argN
  arguments for a program loaded by the remote gdb. They are passed on to
  that program if gdb runs it; see the hello_world example in the U-Boot
  examples directory. The command itself does not look at them.

The stub is set up at the end of U-Boot's start-up, by kgdb_init(), which
reports itself on the console and installs the exception handler. Enabling
CONFIG_CMD_KGDB therefore changes what an unexpected exception does as well:
rather than showing the registers and panicking, the board waits for a
debugger to connect.

These gdb packets are answered:

?
  report the signal the board stopped with

g, G
  read or write the whole register set

P
  write one register

m, M
  read or write memory

c, s
  continue, or single-step, optionally from a given address

k
  let U-Boot carry on, as the *quit* command does

Nothing else is implemented, so gdb builds whatever it offers out of these.
A packet which cannot be parsed, or which names memory the board cannot
read, draws an error reply rather than disturbing U-Boot.

Example
-------

This is qemu-ppce500, which enables the command. kgdb_init() reports the
stub while the console is being set up::

    In:    serial@4500
    Out:   serial@4500
    Err:   serial@4500
    KGDB:  [on serial] ready
    Net:   eth0: virtio-net#0

The usage message lists what the command takes::

    => help kgdb
    kgdb - enter gdb remote debug mode

    Usage:
    kgdb [arg0 arg1 .. argN]
        - executes a breakpoint so that kgdb mode is
          entered via the exception handler. To return
          to the monitor, the remote gdb debugger must
          execute a "continue" or "quit" command.

          if a program is loaded by the remote gdb, any args
          passed to the kgdb command are given to the loaded
          program if it is executed (see the "hello_world"
          example program in the U-Boot examples directory).

Running the command announces the switch and takes the breakpoint. The
stub reports the trap number it is entered with, and then sends gdb a T
packet carrying the signal, the program counter and the stack pointer::

    => kgdb
    Entering KGDB mode via exception handler...

    kgdb: handle_exception; trap [0x700]

On the host, gdb is pointed at the same serial line and takes over from
there::

    $ powerpc-linux-gdb u-boot
    (gdb) target remote /dev/ttyS0

Nothing further appears on the console until gdb is told to continue or to
quit, at which point the command reports the return and the prompt comes
back::

    Returned from KGDB mode
    =>

The boot line, the usage message and the first line of the session are
from a qemu-ppce500 run. The trap number and the return are worked out
from the code, because the stub does not yet resume correctly on e500: it
reports a program counter of 0 and a trap number which is not the 0x700
the Program Check vector sets, and the board does not reach the prompt
again. Anything the stub is asked to do with the registers is unreliable
there until the exception frame it is handed is fixed.

Return value
------------

The return value $? is 0 (true) once gdb releases the board. The command
has nothing else to report, since whether the debugging session achieved
anything is a question for the debugger rather than for U-Boot. It does not
return at all while the stub is waiting, so a session which is never opened
leaves the board sitting there.

See also
--------

* :doc:`exception<exception>` for raising a fault deliberately, which with
  this command enabled drops into the stub as well
* :doc:`backtrace<backtrace>` for the call stack at a point of your own
  choosing, without a debugger attached
* :doc:`reginfo<reginfo>` for the SoC's own registers, which gdb cannot
  name
