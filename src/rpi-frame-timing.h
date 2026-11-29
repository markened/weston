/*
 * Frame deadline arithmetic for the legacy DispmanX backend.
 *
 * Permission to use, copy, modify, distribute, and sell this software and its
 * documentation for any purpose is hereby granted without fee, provided that
 * the above copyright notice appear in all copies and that both that copyright
 * notice and this permission notice appear in supporting documentation.
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND.
 */

#ifndef RPI_FRAME_TIMING_H
#define RPI_FRAME_TIMING_H

#include <stdint.h>

/* Refresh is in millihertz; window is the rendering budget in milliseconds. */
static inline int
rpi_frame_timing_valid(int refresh, int window)
{
	return refresh >= 1000 && refresh <= 240000 && window >= 0 &&
	       (uint64_t)window * refresh < 1000000ULL;
}

/* All timestamps are CLOCK_MONOTONIC nanoseconds. Return zero if late, or
 * disabled. Round down to leave at least the requested rendering budget.
 * In particular, never pass zero to a Wayland timer: it would disarm it.
 */
static inline int
rpi_frame_repaint_delay(uint64_t completed, uint64_t now,
			int refresh, int window)
{
	uint64_t period, budget, elapsed;

	if (!window || !rpi_frame_timing_valid(refresh, window))
		return 0;

	period = 1000000000000ULL / refresh;
	budget = (uint64_t)window * 1000000ULL;
	elapsed = now >= completed ? now - completed : 0;
	if (elapsed >= period - budget)
		return 0;

	return (period - budget - elapsed) / 1000000ULL;
}

#endif
