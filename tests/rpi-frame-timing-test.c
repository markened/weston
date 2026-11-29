/* See src/rpi-frame-timing.h for the license. */
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>

#include "rpi-frame-timing.h"

int
main(void)
{
	uint64_t completed = 123456789000000ULL;
	uint64_t now, period, delay;
	int refresh, window, elapsed;
	const int rates[] = { 1000, 24000, 50000, 59940, 60000, 120000, 240000 };
	unsigned i;

	assert(rpi_frame_timing_valid(60000, 0));
	assert(rpi_frame_timing_valid(60000, 7));
	assert(!rpi_frame_timing_valid(0, 7));
	assert(!rpi_frame_timing_valid(-1, 7));
	assert(!rpi_frame_timing_valid(240001, 1));
	assert(!rpi_frame_timing_valid(60000, -1));
	assert(!rpi_frame_timing_valid(60000, 17));
	assert(!rpi_frame_timing_valid(50000, 20));
	assert(!rpi_frame_timing_valid(INT_MAX, INT_MAX));
	assert(rpi_frame_repaint_delay(completed, completed, 60000, 0) == 0);
	assert(rpi_frame_repaint_delay(completed, completed, 60000, 7) == 9);
	assert(rpi_frame_repaint_delay(completed, completed + 3000000, 60000, 7) == 6);
	assert(rpi_frame_repaint_delay(completed, completed + 10000000, 60000, 7) == 0);
	assert(rpi_frame_repaint_delay(completed, completed + 1000000000, 60000, 7) == 0);
	assert(rpi_frame_repaint_delay(completed, completed, 50000, 7) == 13);
	assert(rpi_frame_repaint_delay(completed, completed, 59940, 7) == 9);
	assert(rpi_frame_repaint_delay(completed, completed, 120000, 7) == 1);
	assert(rpi_frame_repaint_delay(completed, completed + 1000000, 120000, 7) == 0);
	assert(rpi_frame_repaint_delay(completed, completed, 0, 7) == 0);

	/* Cross the 32-bit millisecond wrap while retaining a short delay. */
	completed = (uint64_t)UINT32_MAX * 1000000ULL;
	assert(rpi_frame_repaint_delay(completed, completed + 3000000, 60000, 7) == 6);

	/* Across refresh rates and dispatch delays, never schedule later than
	 * the render deadline, or more than one timer tick early.
	 */
	for (i = 0; i < sizeof rates / sizeof rates[0]; i++) {
		refresh = rates[i];
		period = 1000000000000ULL / refresh;
		for (window = 1; rpi_frame_timing_valid(refresh, window); window++) {
			for (elapsed = 0; elapsed < 1100; elapsed++) {
				now = completed + (uint64_t)elapsed * 1000000ULL;
				delay = rpi_frame_repaint_delay(completed, now, refresh, window);
				if ((uint64_t)elapsed * 1000000ULL +
				    (uint64_t)window * 1000000ULL >= period) {
					assert(delay == 0);
				} else {
					uint64_t remaining = period -
						(uint64_t)(elapsed + window) * 1000000ULL;
					assert(delay * 1000000ULL <= remaining);
					assert(remaining - delay * 1000000ULL < 1000000ULL);
				}
			}
		}
	}
	puts("RPI frame timing tests passed");
	return 0;
}
