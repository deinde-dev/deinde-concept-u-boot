.. SPDX-License-Identifier: GPL-2.0+

Events
======

U-Boot supports a way for various events to be handled by interested
subsystems. This provides a generic way to handle 'hooks' like setting up the
CPUs after driver model is active, or reading a partition table after a new
block device is probed.

Rather than using weak functions and direct calls across subsystems, it is
often easier to use an event.

An event consists of a type (e.g. EVT_DM_POST_INIT_F) and a pointer to some
optional data, in `union event_data`. An event spy can be created to watch for
events of a particular type. When the event is created, it is sent to each spy
in turn.


Declaring a spy
---------------

To declare a spy, use something like this::

    static int snow_check_temperature(void)
    {
        /* do something */
        return 0;
    }
    EVENT_SPY_SIMPLE(EVT_DM_POST_INIT_F, snow_check_temperature);

This function is called when EVT_DM_POST_INIT_F is emitted, i.e. after the
driver model is initialized (in U-Boot proper before and after relocation).

If you need access to the event data, use `EVENT_SPY_FULL`, like this::

    static int snow_setup_cpus(void *ctx, struct event *event)
    {
        /* do something that uses event->data */
        return 0;
    }
    EVENT_SPY_FULL(EVT_DM_POST_INIT_F, snow_setup_cpus);

Here `event->data` points to the data which the sender passed to
`event_notify()`, or is NULL if the event has none. Nothing copies the data, so
a spy can change it to send a response back to the sender. For example, a spy for
EVT_BOOT_OS_ADDR can set `event->data->os_load.addr` to move the OS.

Note that the context is always NULL for a static spy. See below for information
about how to use a dynamic spy.

The return value is handled by the event emitter. If non-zero, then the error
is returned to the function which emitted the event, i.e. the one that called
`event_notify()`.

Rarely used events
------------------

Sending an event takes a little code, even on a board which has no spy for it.
So an event which few boards need has its own hidden option, such as
`CONFIG_EVENT_BOOTCMD` for EVT_BOOTCMD, and nothing sends the event unless that
option is enabled. The code which contains the spy must select it::

    config MY_FEATURE
        bool "My feature"
        select EVENT
        select EVENT_BOOTCMD

If the option is not enabled, declaring a spy for that event produces a build
error, since the spy would never be called.

Some code is shared by several boards, only some of which enable the option. In
that case, use `EVENT_SPY_SIMPLE_IF`, which declares the spy only if the option
is enabled::

    static int my_soc_misc_init(void)
    {
        /* do something */
        return 0;
    }
    EVENT_SPY_SIMPLE_IF(CONFIG_MISC_INIT_R, EVT_MISC_INIT_R, my_soc_misc_init);

The function is still compiled when the option is disabled, but is dropped from
the image unless something else calls it.

To add an option for another event, put it in `common/Kconfig` and add the event
to `event_enabled()` in `include/event.h`. The code which sends the event does
not need to check the option, since `event_notify()` does nothing if the event
is not enabled.

Debugging
---------

Several features help to track down problems with events:

`CONFIG_EVENT_DEBUG`
    Records the name of each event type and spy, so that messages can show them.
    It also shows a message when a spy returns an error.

`CONFIG_EVENT_TRACE`
    Shows a message as each event is sent and as each spy is called.

`CONFIG_CMD_EVENT`
    Provides the :doc:`event <../usage/cmd/event>` command, which lists the static spies

`scripts/event_dump.py`
    Lists the static spies in a U-Boot executable, without running it

These options apply only to U-Boot proper. `CONFIG_EVENT_DEBUG` is enabled by
default only on sandbox, so must be enabled by hand on other boards.

Finding out which spy failed
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

If a spy fails for one of the events in the init sequence, U-Boot shows a
message and hangs::

    event 17/(unknown) failed
    ### ERROR ### Please RESET the board ###

The number is the event type in hex, i.e. its position in `enum event_t`. With
`CONFIG_EVENT_DEBUG` enabled, U-Boot also shows the name of the event, the spy
which failed and the error it returned::

    event 17/board_late_init: spy 'sandbox_check_ec_setup_acpi' failed (err=-5: I/O error)
    event 17/board_late_init failed
    ### ERROR ### Please RESET the board ###

The message about the spy appears for any event, not just those in the init
sequence. This is useful since what happens to the error is up to the code which
sends the event. The text after the error number needs `CONFIG_ERRNO_STR`.

Watching events
~~~~~~~~~~~~~~~

To see each event as it is sent, enable `CONFIG_EVENT_TRACE`, which needs
`CONFIG_EVENT_DEBUG`. This is part of the output from qemu_arm::

    event 8/misc_init_f
    DRAM:  128 MiB
    ...
    event 15/settings_r
    In:    serial,usbkbd
    Out:   serial,vidconsole
    Err:   serial,vidconsole
    event 17/board_late_init
    - spy 'qemu_arm_init_devices'
    event 4/dm_pre_probe

An event is shown even if it has no spy, so this is a way to see where each
event falls in the init sequence. Each spy, static or dynamic, is shown just
before it is called, so if U-Boot hangs or crashes in a spy, its name is the
last one shown.

This does not need `CONFIG_LOG`, but if that is enabled then the name of the
function which produces the message is shown at the start of each line.

The output is quite long, since there are events for each device which is probed
or removed. These have a `dm\_` prefix in their name.

Some events are sent before the console is ready. To see these, either enable
the debug UART with `CONFIG_DEBUG_UART`, or enable `CONFIG_PRE_CONSOLE_BUFFER`
so that the messages appear once the console starts up.

Using logging
~~~~~~~~~~~~~

The same messages are available at runtime, using :doc:`logging <logging>`.
They have category `LOGC_EVENT` and level `LOGL_DEBUG`, so are only present if
`CONFIG_LOG` is enabled and `CONFIG_LOG_MAX_LEVEL` is at least 7. This is useful
for looking at what a particular command does::

    => log filter-add -c event -l debug
    => sf probe
           _event_notify() event 4/dm_pre_probe
           _event_notify() event 5/dm_post_probe
           notify_static() - spy 'efi_disk_probe'
    ...
    => log filter-remove -a

Note that while the filter is present, messages from other categories are not
shown. See :doc:`../usage/cmd/log` for details.

Listing spies
~~~~~~~~~~~~~

With `CONFIG_CMD_EVENT` enabled, `event list` shows the static spies, in the
order they are called for each event. It shows their names only if
`CONFIG_EVENT_DEBUG` is enabled.

It is also possible to list spy information from the U-Boot executable, using
the `event_dump.py` script::

    $ scripts/event_dump.py /tmp/b/sandbox/u-boot
    Event type            Id                              Source location
    --------------------  ------------------------------  ------------------------------
    EVT_BOARD_LATE_INIT   sandbox_check_ec_setup_acpi     board/sandbox/sandbox.c:163
    EVT_BOOT_OS_PREP      vbe_req_os_prep                 boot/vbe_request.c:418
    EVT_DM_POST_PROBE     efi_disk_probe                  lib/efi_loader/efi_disk.c:726
    ...

This shows each event spy in U-Boot, along with the event type, function name
(or ID) and source location. The script needs the binary-manager Python package;
see :doc:`package/index` for how to install it.

Note that if `CONFIG_EVENT_DEBUG` is not enabled, the event ID is missing, so
the function is shown instead, with an `f:` prefix. Since the ID is generally
the same as the function name, this makes little difference.

The event type is decoded by the symbol used by U-Boot for the event linker
list. Symbols have the form::

    _u_boot_list_2_evspy_info_2_EVT_MISC_INIT_F_3_sandbox_early_getopt_check

so the event type and the ID can be read from the end. To manually list spy
information in an image, use $(CROSS_COMPILE)nm::

    nm u-boot |grep evspy |grep list
    0000000000b301e0 D _u_boot_list_2_evspy_info_2_EVT_BOARD_LATE_INIT_3_sandbox_check_ec_setup_acpi

If a spy is not called
~~~~~~~~~~~~~~~~~~~~~~

If a spy does not seem to be called, check that:

- the spy is in the image, using one of the methods above. If not, the file may
  not be built, or the option given to `EVENT_SPY_SIMPLE_IF` may be disabled
- the event is sent, using `CONFIG_EVENT_TRACE`. The code which sends it may
  depend on an option which is not enabled
- no earlier spy for the same event returns an error, since that stops U-Boot
  from calling the ones after it. Static spies are called in the order shown by
  `event list`, followed by any dynamic ones


Dynamic events
--------------

Static events provide a way of dealing with events known at build time. In some
cases we want to attach an event handler at runtime. For example, we may wish
to be notified when a particular device is probed or removed.

This can be handled by enabling `CONFIG_EVENT_DYNAMIC`. It is then possible to
call `event_register()` to register a new handler for a particular event.

If some context is needed for the spy, you can pass a pointer to
`event_register()` to provide that. Note that the context is only passed to
a spy registered with `EVENT_SPY_FULL`.

Dynamic event handlers are called after all the static event spy handlers have
been processed. Of course, since dynamic event handlers are created at runtime
it is not possible to use the `event_dump.py` to see them, although
`CONFIG_EVENT_TRACE` shows them as they are called.

At present there is no way to list dynamic event handlers from the command line,
nor to deregister a dynamic event handler. These features can be added when
needed.
