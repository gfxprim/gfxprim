// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2025 Cyril Hrubis <metan@ucw.cz>
 */

#include <inttypes.h>
#include <poll.h>

#include "core/gp_common.h"
#include <core/gp_transform.h>
#include "core/gp_pixmap.h"
#include <core/gp_debug.h>

#include <input/gp_ev_queue.h>
#include <input/gp_time_stamp.h>

#include <backends/gp_backend.h>
#include <backends/gp_clipboard.h>
#include <backends/gp_backend_input.h>

void gp_backend_update_rect_xyxy(gp_backend *self,
                                 gp_coord x0, gp_coord y0,
                                 gp_coord x1, gp_coord y1)
{
	if (!self->update_rect) {
		gp_backend_update(self);
		return;
	}

	GP_TRANSFORM_POINT(self->pixmap, x0, y0);
	GP_TRANSFORM_POINT(self->pixmap, x1, y1);

	if (x1 < x0)
		GP_SWAP(x0, x1);

	if (y1 < y0)
		GP_SWAP(y0, y1);

	if (x0 < 0) {
		if (x1 < 0) {
			GP_WARN("Both x0 and x1 are negative, skipping update");
			return;
		}
		GP_WARN("Negative x0 coordinate %i, clipping to 0", x0);
		x0 = 0;
	}

	if (y0 < 0) {
		if (y1 < 0) {
			GP_WARN("Both y0 and y1 are negative, skipping update");
			return;
		}
		GP_WARN("Negative y0 coordinate %i, clipping to 0", y0);
		y0 = 0;
	}

	gp_coord w = self->pixmap->w;

	if (x1 >= w) {
		if (x0 >= w) {
			GP_WARN("Both x0 and x1 are >= w, skipping update");
			return;
		}
		GP_WARN("Too large x1 coordinate %i, clipping to %u", x1, w - 1);
		x1 = w - 1;
	}

	gp_coord h = self->pixmap->h;

	if (y1 >= h) {
		if (y0 >= h) {
			GP_WARN("Both y0 and y1 are >= h, skipping update");
			return;
		}
		GP_WARN("Too large y1 coordinate %i, clipping to %u", y1, h - 1);
		y1 = h - 1;
	}

	self->update_rect(self, x0, y0, x1, y1);
}

int gp_backend_resize(gp_backend *self, uint32_t w, uint32_t h)
{
	if (!self->set_attr)
		return 1;

	if (w == 0)
		w = self->pixmap->w;

	if (h == 0)
		h = self->pixmap->h;

	if (self->pixmap->w == w && self->pixmap->h == h)
		return 0;

	int vals[] = {w, h};

	return self->set_attr(self, GP_BACKEND_ATTR_SIZE, vals);
}

int gp_backend_render_stopped(gp_backend *self)
{
	if (self->render_stopped) {
		GP_DEBUG(2, "Calling backend %s render_stopped()", self->name);
		return self->render_stopped(self);
	}

	return 0;
}

static uint32_t timer_pushevent_callback(gp_timer *self)
{
	gp_event ev;
	gp_backend *backend = self->_priv;

	ev.type = GP_EV_TMR;
	ev.time = gp_time_stamp();
	ev.tmr = self;

	gp_ev_queue_put(backend->event_queue, &ev);

	return self->period;
}

void gp_backend_timer_start(gp_backend *self, gp_timer *timer)
{
	if (!timer->callback) {
		timer->callback = timer_pushevent_callback;
		timer->_priv = self;
	}

	gp_timer_queue_ins(&self->timers, gp_time_stamp(), timer);
}

void gp_backend_timer_reschedule(gp_backend *self, gp_timer *timer, uint32_t expires_ms)
{
	if (gp_timer_is_running(timer))
		gp_timer_queue_rem(&self->timers, timer);

	timer->expires = expires_ms;

	gp_timer_queue_ins(&self->timers, gp_time_stamp(), timer);
}

void gp_backend_timer_stop(gp_backend *self, gp_timer *timer)
{
	gp_timer_queue_rem(&self->timers, timer);
}

int gp_backend_timer_timeout(gp_backend *self)
{
	gp_timer *first = gp_timer_queue_first(&self->timers);
	uint64_t now;

	if (!first)
		return -1;

	now = gp_time_stamp();

	if (now > first->expires)
		return 0;

	return first->expires - now;
}

static uint32_t backend_task_dispatch(gp_timer *self)
{
	gp_backend *backend = self->priv;

	gp_task_queue_process(backend->tasks);

	if (gp_task_queue_tasks(backend->tasks))
		return 0;

	return GP_TIMER_STOP;
}

static gp_timer backend_task_timer = {
	.id = "backend task dispatch",
	.callback = backend_task_dispatch,
};

static void start_task_timer(gp_backend *self)
{
	backend_task_timer.priv = self;
	backend_task_timer.expires = 0;
	gp_backend_timer_start(self, &backend_task_timer);
}

void gp_backend_task_queue_set(gp_backend *self, gp_task_queue *task_queue)
{
	size_t task_cnt = gp_task_queue_tasks(task_queue);

	self->tasks = task_queue;

	if (!task_cnt)
		return;

	start_task_timer(self);
}

void gp_backend_task_ins(gp_backend *self, gp_task *task)
{
	size_t task_cnt = gp_task_queue_tasks(self->tasks);

	gp_task_queue_ins(self->tasks, task);

	if (task_cnt)
		return;

	start_task_timer(self);
}

void gp_backend_task_rem(gp_backend *self, gp_task *task)
{
	gp_task_queue_rem(self->tasks, task);

	if (!gp_task_queue_tasks(self->tasks))
		gp_backend_timer_stop(self, &backend_task_timer);
}

static void backend_backlight_keys(gp_backend *self, int up)
{
	int brightness;

	if (up)
		brightness = gp_backend_backlight_inc(self);
	else
		brightness = gp_backend_backlight_dec(self);

	if (brightness == GP_BACKEND_NOTSUPP)
		return;

	gp_ev_queue_push(self->event_queue, GP_EV_SYS, GP_EV_SYS_BACKLIGHT, brightness, 0);
}

int gp_backend_fd(gp_backend *self)
{
	if (self->wait)
		return -1;

	if (self->fds.ep_fd <= 0)
		return -1;

	return self->fds.ep_fd;
}

gp_event *gp_backend_ev_get(gp_backend *self)
{
	gp_event *ev = gp_ev_queue_get(self->event_queue);

	if (ev) {
		switch (ev->type) {
		case GP_EV_KEY:
			switch (ev->key.key) {
			case GP_KEY_BRIGHTNESS_DOWN:
				if (ev->val)
					backend_backlight_keys(self, 0);
			break;
			case GP_KEY_BRIGHTNESS_UP:
				if (ev->val)
					backend_backlight_keys(self, 1);
			break;
			}
		break;
		}

		if (self->on_ev_ret)
			self->on_ev_ret(self, ev);
	}

	return ev;
}

void gp_backend_poll(gp_backend *self)
{
	if (gp_timer_queue_size(&self->timers)) {
		if (gp_timer_queue_process(&self->timers, gp_time_stamp()))
			return;
	}

	if (self->poll)
		self->poll(self);

	if (gp_poll_fds(&self->fds))
		gp_poll_wait(&self->fds, 0);
}

static void wait_timers_fds(gp_backend *self, uint64_t now, int timeout_ms)
{
	int timeout = gp_timer_queue_first(&self->timers)->expires - now;

	if (timeout_ms >= 0)
		timeout = GP_MIN(timeout, timeout_ms);

	gp_poll_wait(&self->fds, timeout);
}

/* Polling for backends that does not expose FD to wait on (namely aalib, SDL). */
static void wait_timers_poll(gp_backend *self, int timeout_ms)
{
	for (;;) {
		uint64_t now = gp_time_stamp();

		/* Get rid of possibly expired timers */
		if (gp_timer_queue_process(&self->timers, now))
			return;

		/* Poll for backend events */
		self->poll(self);

		/* Poll file descriptors, if any */
		if (gp_poll_fds(&self->fds))
			gp_poll_wait(&self->fds, 0);

		if (gp_backend_ev_queued(self))
			return;

		if (timeout_ms == 0)
			return;

		if (timeout_ms > 0)
			timeout_ms--;

		usleep(1000);
	}
}

void gp_backend_wait_timeout(gp_backend *self, int timeout_ms)
{
	uint64_t now = gp_time_stamp();

	if (gp_backend_ev_queued(self))
		return;

	/* Get rid of possibly expired timers */
	if (gp_timer_queue_process(&self->timers, now))
		return;

	/*
	 * If timers or file descriptors are registered we need to poll
	 * backends that does not expose file descriptor(s).
	 */
	if (gp_timer_queue_size(&self->timers) || gp_poll_fds(&self->fds)) {
		if (self->poll) {
			wait_timers_poll(self, timeout_ms);
			return;
		}
	}

	/*
	 * If timers are registered and we have file descriptors we need to
	 * calculate the timeout until either timeout or closest timer.
	 */
	if (gp_timer_queue_size(&self->timers)) {
		wait_timers_fds(self, now, timeout_ms);
		return;
	}

	if (self->wait)
		self->wait(self, timeout_ms);
	else
		gp_poll_wait(&self->fds, timeout_ms);
}

gp_event *gp_backend_ev_wait_timeout(gp_backend *self, int timeout_ms)
{
	gp_event *ev;

	for (;;) {
		if ((ev = gp_backend_ev_get(self)))
			return ev;

		gp_backend_wait_timeout(self, timeout_ms);
	}
}

gp_event *gp_backend_ev_poll(gp_backend *self)
{
	gp_event *ev;

	if ((ev = gp_backend_ev_get(self)))
		return ev;

	gp_backend_poll(self);

	if ((ev = gp_backend_ev_get(self)))
		return ev;

	return NULL;
}

static enum gp_poll_event_ret fd_pushevent_callback(gp_fd *self)
{
	gp_event ev;
	gp_backend *backend = self->_priv;

	ev.type = GP_EV_FD;
	ev.time = gp_time_stamp();
	ev.fd = self;

	gp_ev_queue_put(backend->event_queue, &ev);

	return GP_POLL_RET_OK;
}

void gp_backend_poll_add(gp_backend *self, gp_fd *fd)
{
	if (!fd->event) {
		fd->event = fd_pushevent_callback;
		fd->_priv = self;
	}

	gp_poll_add(&self->fds, fd);
}

void gp_backend_exit(gp_backend *self)
{
	struct gp_clipboard op = {.op = GP_CLIPBOARD_CLEAR};

	if (!self)
		return;

	gp_backend_clipboard(self, &op);

	gp_backend_input_destroy(self);

	gp_poll fds = self->fds;

	self->exit(self);

	gp_poll_clear(&fds);
}
