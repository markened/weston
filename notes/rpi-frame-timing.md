Raspberry Pi frame timing and pacing
===================================

The DispmanX backend now uses CLOCK_MONOTONIC for callback timestamps,
repaint deadlines and frame callbacks. Clock adjustments no longer affect
these intervals. Other backends retain their existing clock behavior.
DispmanX completion timestamps still approximate presentation: they are
sampled when its callback executes, not supplied by the display hardware.

Usage
-----

Start with diagnostics and the existing immediate repaint policy:

    weston --backend=rpi-backend.so --frame-timing --log=timing.log

Then compare with delayed repainting, using the actual display refresh:

    weston --backend=rpi-backend.so --refresh=60000 --repaint-window=7 \
        --frame-timing --log=timing-paced.log

Refresh is in millihertz (59940 means 59.940 Hz). This option describes the
existing display mode; it does not change the hardware mode. The default
60000 is the old backend's assumption, not a detected refresh rate.
Accepted rates are 1000..240000 mHz. A nonzero repaint window must be
positive and shorter than the refresh period. Zero (the default) disables
pacing; opt in only after verifying the display's rate and measuring load.

After a completed update, the backend immediately releases finished renderer
resources. If another repaint is already needed, it waits until roughly
one refresh period minus the repaint window after completion before asking
the core to repaint. Dispatch time already spent is deducted from the wait.
Timers round down to milliseconds, leaving extra rendering margin. Late
callbacks repaint immediately rather than skipping to a later refresh.
The first repaint after idle starts immediately. New damage during the wait
is coalesced into the pending repaint. Pending timers are cancelled on VT
leave and removed on output destruction. Input is dispatched before the
delayed repaint as well as at the core's normal dispatch point.

The window must cover the entire core repaint, uploads and backend work.
Begin conservatively (for example 10 ms at 60 Hz), reduce it only if the
measured workload permits, and compare latency and smoothness on hardware.
A smaller window can miss refreshes and increase latency. This is a fixed
budget scheduler, not adaptive scheduling or a presentation-time protocol.

Diagnostics
-----------

`--frame-timing` logs two lines per submitted frame:

* `backend`: time spent in the backend repaint/submit function. Core scene
  processing and damage uploads before entering that function are excluded.
* `start-late`: backend entry time beyond its scheduled repaint time. This
  includes core work before backend entry and event-loop scheduling delay.
* `interval`: time between consecutive completion callbacks during a repaint
  sequence; zero marks the first completion after idle or session reset.
* `submit-to-callback`: approximate update completion latency measured from
  return of the submit call; very early callbacks are clamped to zero.
* `dispatch`: callback-to-main-loop handling latency, including resource cleanup.

At 60 Hz, sustained intervals near 33.3 ms instead of 16.7 ms suggest missed
refreshes. Callback jitter and firmware behavior can also affect intervals;
these logs cannot prove actual presentation times or input-to-photon latency.
Logging itself adds overhead, so disable it after diagnosis.

Validation
----------

Both deadline arithmetic and backend lifecycle tests are part of `make check`
(the latter requires the RPI backend to be enabled at build time). The lifecycle
test uses a real Wayland event loop, a controlled monotonic clock and simulated
DispmanX completion to cover delayed/immediate repaint, idle, late dispatch,
VT cancellation, sleep and destruction with an armed timer. It does not
exercise real firmware or pixels. The deadline test can also
be run without Weston dependencies:

    cc -std=c99 -Wall -Wextra -Werror -Isrc \
        tests/rpi-frame-timing-test.c -o /tmp/rpi-frame-timing.test
    /tmp/rpi-frame-timing.test

On a Raspberry Pi with the legacy Broadcom userspace stack, compare both
policies with the same display mode and workload: continuous animation,
scrolling, rapid input, idle/wake, and repeated VT switches. Check callback
interval distributions and CPU cost, inspect for tearing or stalls, and
verify that suspend/VT return restarts repainting. Try 50, 59.94 and 60 Hz
modes where available. Wall-clock changes must not cause frame-time jumps.
Actual deadline accuracy and latency improvement require this hardware test.
