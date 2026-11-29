/* See src/rpi-frame-timing.h for the license.
 *
 * Exercise the actual backend callbacks with a real Wayland event loop and
 * simulated display completion. Include the backend to reach static callbacks;
 * section garbage collection discards unexercised hardware initialization.
 */
#include "config.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

#include <stdint.h>
static uint64_t fake_now = 100000000000ULL;
static int test_clock_gettime(clockid_t id, struct timespec *ts)
{
	assert(id == CLOCK_MONOTONIC);
	ts->tv_sec = fake_now / 1000000000ULL;
	ts->tv_nsec = fake_now % 1000000000ULL;
	return 0;
}
/* Never close a real firmware display when built on a Raspberry Pi. */
#ifdef HAVE_BCM_HOST
#define vc_dispmanx_display_close test_dispmanx_display_close
#endif
#define clock_gettime test_clock_gettime
#include "../src/compositor-rpi.c"
#undef clock_gettime
#ifdef HAVE_BCM_HOST
#undef vc_dispmanx_display_close
int test_dispmanx_display_close(DISPMANX_DISPLAY_HANDLE_T display)
{
	(void)display;
	return 0;
}
#endif

static int finished, released, destroyed, disabled, enabled;
static uint32_t frame_time;
int weston_log(const char *fmt, ...) { (void)fmt; return 0; }
void rpi_renderer_finish_frame(struct weston_output *out) { (void)out; released++; }
void rpi_renderer_output_destroy(struct weston_output *out) { (void)out; destroyed++; }
void weston_output_destroy(struct weston_output *out) { wl_list_remove(&out->link); }
void weston_output_finish_frame(struct weston_output *out, uint32_t time)
{
	finished++;
	frame_time = time;
	out->repaint_scheduled = 0;
}
void udev_input_disable(struct udev_input *input) { (void)input; disabled++; }
int udev_input_enable(struct udev_input *input, struct udev *udev)
{ (void)input; (void)udev; enabled++; return 0; }
void weston_compositor_offscreen(struct weston_compositor *ec)
{ ec->state = WESTON_COMPOSITOR_OFFSCREEN; }
void weston_compositor_damage_all(struct weston_compositor *ec) { (void)ec; }

static void reset(struct rpi_output *out)
{
	finished = released = 0;
	out->base.repaint_needed = 1;
	out->base.repaint_scheduled = 1;
	out->completion_time = 0;
}
static void
input_ready(void *data)
{
	int *count = data;
	(*count)++;
}

int main(void)
{
	struct wl_display *display = wl_display_create();
	struct wl_event_loop *loop = wl_display_get_event_loop(display);
	struct rpi_compositor ec = {0};
	struct rpi_output *out = calloc(1, sizeof *out);
	int input_count = 0;
	ec.base.wl_display = display;
	ec.base.input_loop = wl_event_loop_create();
	ec.base.state = WESTON_COMPOSITOR_ACTIVE;
	ec.refresh = 50000;
	wl_list_init(&ec.base.output_list);
	out->compositor = &ec;
	out->base.compositor = &ec.base;
	wl_list_insert(&ec.base.output_list, &out->base.link);
	out->repaint_timer = wl_event_loop_add_timer(loop, rpi_output_repaint_timer, out);
	assert(out->repaint_timer);
	assert(rpi_flippipe_init(&out->flippipe, out) == 0);

	/* Default policy finishes immediately. */
	reset(out);
	rpi_output_update_complete(out, fake_now);
	assert(finished == 1 && released == 1 && !out->repaint_pending);
	assert(frame_time == 100000);

	/* Callback thread -> pipe -> main loop; finish resources before waiting. */
	reset(out);
	ec.repaint_window = 7;
	rpi_flippipe_update_complete(0, &out->flippipe);
	wl_event_loop_dispatch(loop, 0);
	assert(finished == 0 && released == 1 && out->repaint_pending);
	wl_event_loop_add_idle(ec.base.input_loop, input_ready, &input_count);
	wl_event_loop_dispatch(loop, 100);
	assert(finished == 1 && !out->repaint_pending);
	assert(input_count == 1);
	assert(frame_time == 100000);

	/* No additional repaint needed: do not arm a timer. */
	reset(out);
	out->base.repaint_needed = 0;
	rpi_output_update_complete(out, fake_now);
	assert(finished == 1 && !out->repaint_pending);

	/* Late main-loop handling never waits another refresh. */
	reset(out);
	rpi_output_update_complete(out, fake_now - 30000000ULL);
	assert(finished == 1 && !out->repaint_pending);

	/* Idle restart uses current monotonic milliseconds, including wrapping. */
	reset(out);
	fake_now = ((uint64_t)UINT32_MAX + 42) * 1000000ULL;
	rpi_output_start_repaint_loop(&out->base);
	assert(finished == 1 && frame_time == 41 && out->completion_time == 0);

	/* VT leave cancels delayed completion and clears scheduling ownership. */
	reset(out);
	rpi_output_update_complete(out, fake_now);
	assert(out->repaint_pending);
	ec.base.session_active = 0;
	session_notify(&ec.session_listener, &ec);
	assert(disabled == 1 && !out->repaint_pending);
	assert(!out->base.repaint_scheduled && !out->base.repaint_needed);
	wl_event_loop_dispatch(loop, 25);
	assert(finished == 0);
	ec.base.session_active = 1;
	session_notify(&ec.session_listener, &ec);
	assert(enabled == 1 && ec.base.state == WESTON_COMPOSITOR_ACTIVE);
	rpi_output_start_repaint_loop(&out->base);
	assert(finished == 1);

	/* Sleep/offscreen completion must not leave a timer armed. */
	reset(out);
	ec.base.state = WESTON_COMPOSITOR_SLEEPING;
	rpi_output_update_complete(out, fake_now);
	assert(finished == 1 && !out->repaint_pending);
	ec.base.state = WESTON_COMPOSITOR_ACTIVE;

	/* Destroy with an armed timer: no callback accesses the freed output. */
	reset(out);
	rpi_output_update_complete(out, fake_now);
	assert(out->repaint_pending);
	rpi_output_destroy(&out->base);
	wl_event_loop_dispatch(loop, 25);
	assert(destroyed == 1 && finished == 0);
	wl_event_loop_destroy(ec.base.input_loop);
	wl_display_destroy(display);
	puts("RPI backend event-loop integration checks passed");
	return 0;
}
