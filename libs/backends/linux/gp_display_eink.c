// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2025 Cyril Hrubis <metan@ucw.cz>
 */

#include <pthread.h>
#include <core/gp_debug.h>
#include "gp_display_eink.h"

static pthread_mutex_t repaint_lock = PTHREAD_MUTEX_INITIALIZER;

static int can_start_repaint(gp_backend *backend)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(backend);

	return !(eink->full_in_progress || eink->part_in_progress);
}

static void schedule_full_repaint(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);

	eink->full_done = 1;

	if (can_start_repaint(self)) {
		GP_DEBUG(4, "Starting full repaint");
		eink->repaint_full_start(self);
		eink->full_in_progress = 1;
		return;
	}

	GP_DEBUG(4, "Queueing full repaint");

	eink->do_full = 1;
	eink->do_part = 0;
}

static void schedule_part_repaint(gp_backend *self, gp_coord x0, gp_coord y0, gp_coord x1, gp_coord y1)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);

	/*
	 * Partial refresh drives only pixels that differ from the previous
	 * frame. The display keeps its image when powered off, so before the
	 * first full refresh we do not know what the previous frame is and
	 * leftovers from the previous run would never be erased.
	 */
	if (!eink->full_done) {
		GP_DEBUG(4, "Display content unknown, requesting full repaint");
		schedule_full_repaint(self);
		return;
	}

	if (can_start_repaint(self)) {
		GP_DEBUG(4, "Starting partial repaint");
		eink->part_cnt++;
		eink->repaint_part_start(self, x0, y0, x1, y1);
		eink->part_in_progress = 1;
		return;
	}

	if (eink->do_full) {
		GP_DEBUG(4, "Full repaint already queued");
		return;
	}

	if (eink->do_part) {
		eink->x0 = GP_MIN(eink->x0, x0);
		eink->y0 = GP_MIN(eink->y0, y0);
		eink->x1 = GP_MAX(eink->x1, x1);
		eink->y1 = GP_MAX(eink->y1, y1);
		GP_DEBUG(4, "Merging partial repaints");
	} else {
		eink->x0 = x0;
		eink->y0 = y0;
		eink->x1 = x1;
		eink->y1 = y1;
		eink->do_part = 1;
		GP_DEBUG(4, "Queueing partial repaint");
	}
}

/*
 * The whole screen update is done as a partial refresh too, the flashing full
 * refresh is done only when the display is idle, see idle_full_repaint().
 */
static void gp_display_eink_update(gp_backend *self)
{
	pthread_mutex_lock(&repaint_lock);
	schedule_part_repaint(self, 0, 0, self->pixmap->w - 1, self->pixmap->h - 1);
	pthread_mutex_unlock(&repaint_lock);
}

static void gp_display_eink_update_rect(gp_backend *self, gp_coord x0, gp_coord y0, gp_coord x1, gp_coord y1)
{
	pthread_mutex_lock(&repaint_lock);
	schedule_part_repaint(self, x0, y0, x1, y1);
	pthread_mutex_unlock(&repaint_lock);
}

static enum gp_poll_event_ret flush_queued_repaints(gp_fd *self)
{
	gp_backend *backend = self->priv;
	struct gp_display_eink *eink = GP_BACKEND_PRIV(backend);

	pthread_mutex_lock(&repaint_lock);

	gp_display_spi_edge_read(&eink->spi);

	if (eink->full_in_progress) {
		GP_DEBUG(4, "Finishing full repaint");
		eink->full_in_progress = 0;
		eink->part_cnt = 0;
		eink->repaint_full_finish(backend);
	}

	if (eink->part_in_progress) {
		GP_DEBUG(4, "Finishing partial repaint");
		eink->part_in_progress = 0;
		eink->repaint_part_finish(backend);
	}

	if (eink->exitting) {
		GP_DEBUG(4, "Exit was scheduled during repaint");
		goto unlock;
	}

	if (eink->do_full) {
		GP_DEBUG(4, "Starting queued full repaint");
		eink->do_full = 0;
		eink->repaint_full_start(backend);
		eink->full_in_progress = 1;
		goto unlock;
	}

	if (eink->do_part) {
		GP_DEBUG(4, "Starting queued partial repaint");
		eink->do_part = 0;
		eink->part_cnt++;
		eink->repaint_part_start(backend, eink->x0, eink->y0, eink->x1, eink->y1);
		eink->part_in_progress = 1;
		goto unlock;
	}

	GP_DEBUG(4, "No repaint queued");

	if (eink->part_cnt)
		gp_backend_timer_reschedule(backend, &eink->idle_timer, eink->idle_ms);

unlock:
	pthread_mutex_unlock(&repaint_lock);

	return 0;
}

/*
 * The timer is restarted each time a repaint finishes and there was a partial
 * repaint since the last full one. If it expires and no repaint is in
 * progress nothing was repainted for eink->idle_ms.
 */
static uint32_t idle_full_repaint(gp_timer *self)
{
	gp_backend *backend = self->priv;
	struct gp_display_eink *eink = GP_BACKEND_PRIV(backend);

	pthread_mutex_lock(&repaint_lock);

	if (eink->exitting)
		goto unlock;

	if (!can_start_repaint(backend))
		goto unlock;

	if (eink->part_cnt) {
		GP_DEBUG(4, "Display is idle, starting full repaint");
		schedule_full_repaint(backend);
	}

unlock:
	pthread_mutex_unlock(&repaint_lock);

	return GP_TIMER_STOP;
}

/*
 * Polls until the repaint in progress, if any, is finished. The repaints that
 * were queued are not started, since the exitting flag is set.
 */
static void wait_for_repaint(gp_backend *self)
{
	while (!can_start_repaint(self))
		gp_poll_wait(&self->fds, 100);
}

/*
 * On exit we do a full refresh if there was a partial refresh since the last
 * full one, so that the image that is left on the display is clean. That also
 * shows repaints that were queued and not started.
 */
static void eink_exit(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);

	gp_backend_timer_stop(self, &eink->idle_timer);

	pthread_mutex_lock(&repaint_lock);
	eink->exitting = 1;
	pthread_mutex_unlock(&repaint_lock);

	GP_DEBUG(4, "Waiting for repaint in progress to finish");
	wait_for_repaint(self);

	pthread_mutex_lock(&repaint_lock);

	if (eink->full_done && (eink->part_cnt || eink->do_part || eink->do_full)) {
		GP_DEBUG(4, "Starting full repaint before exit");
		eink->do_full = 0;
		eink->do_part = 0;
		eink->repaint_full_start(self);
		eink->full_in_progress = 1;
	}

	pthread_mutex_unlock(&repaint_lock);

	wait_for_repaint(self);

	GP_DEBUG(4, "Exitting");
	eink->display_exit(self);
}

void gp_display_eink_init(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);

	eink->part_cnt = 0;
	eink->exitting = 0;
	eink->full_done = 0;
	eink->idle_ms = GP_DISPLAY_EINK_IDLE_MS_DEF;

	self->update = gp_display_eink_update;
	self->update_rect = gp_display_eink_update_rect;
	self->exit = eink_exit;

	eink->busy_fd = (gp_fd) {
		.fd = eink->spi.gpio_map->busy.fd,
		.event = flush_queued_repaints,
		.events = GP_POLLIN,
		.priv = self,
	};

	eink->idle_timer = (gp_timer) {
		.id = "E-ink idle full repaint",
		.callback = idle_full_repaint,
		.priv = self,
	};

	gp_backend_poll_add(self, &eink->busy_fd);
}

void gp_display_eink_idle_ms_set(gp_backend *self, unsigned int idle_ms)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);

	if (idle_ms < GP_DISPLAY_EINK_IDLE_MS_MIN) {
		GP_WARN("E-ink idle time %ums too short, using %ums",
		        idle_ms, GP_DISPLAY_EINK_IDLE_MS_MIN);
		idle_ms = GP_DISPLAY_EINK_IDLE_MS_MIN;
	}

	if (idle_ms > GP_DISPLAY_EINK_IDLE_MS_MAX) {
		GP_WARN("E-ink idle time %ums too long, using %ums",
		        idle_ms, GP_DISPLAY_EINK_IDLE_MS_MAX);
		idle_ms = GP_DISPLAY_EINK_IDLE_MS_MAX;
	}

	GP_DEBUG(1, "E-ink idle full refresh after %ums", idle_ms);

	eink->idle_ms = idle_ms;
}
