// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2025 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_display_eink.h
 * @brief Implements asynchronous e-ink display repaint.
 *
 * When display is idle we set up a GPIO as an interrupt source, request
 * repaint and return to the application. When application requests repaints
 * while the display is busy, we queue and merge the area to be repainted and
 * send the request to the display only after the previous repaint finished.
 *
 * The code also manages partial vs full refreshes. All repaints requested by
 * the application, including the whole screen updates, are done as partial
 * refreshes, which do not flash. The only exception is the first repaint,
 * before that we do not know what is on the display, so it has to be a full
 * refresh.
 *
 * Partial refreshes introduce a bit of noise on the screen and the pixels
 * that were not changed fade a bit. The full refresh cleans that up, but it
 * flashes the whole display, so we never do that in the middle of the
 * application updates. Once there was a partial refresh we wait for the
 * display to be idle for a while and do the full refresh then.
 *
 * The drivers leave the display powered on after a partial refresh, so that
 * the next one starts faster, and power it off at the end of the full
 * refresh.
 */

#ifndef GP_DISPLAY_EINK_H
#define GP_DISPLAY_EINK_H

#include <utils/gp_bbox.h>
#include <utils/gp_timer.h>
#include <backends/gp_backend.h>

#include "gp_display_spi.h"

/*
 * How long has to be the display idle before we do the full refresh, in
 * seconds.
 *
 * The full refresh is done if there was at least one partial refresh since
 * the last full one.
 */
#define GP_DISPLAY_EINK_IDLE_MS_MIN 1000
#define GP_DISPLAY_EINK_IDLE_MS_MAX 10000
#define GP_DISPLAY_EINK_IDLE_MS_DEF 5000

/**
 * @brief An e-ink display.
 */
struct gp_display_eink {
	/**
	 * @brief display SPI connection.
	 */
	struct gp_display_spi spi;

	/**
	 * @brief Partial refresh counter.
	 */
	unsigned int part_cnt;

	/**
	 * @brief How long has to be the display idle before the full refresh, in ms.
	 */
	unsigned int idle_ms;

	/* flags */
	unsigned int part_in_progress:1;
	unsigned int full_in_progress:1;
	unsigned int do_full:1;
	unsigned int do_part:1;
	unsigned int exitting:1;
	/*
	 * Set once a full refresh was started. Until then we do not know what
	 * is on the display, it keeps the image from the previous run.
	 */
	unsigned int full_done:1;

	/**
	 * @brief Accumulated partial refresh area.
	 *
	 * While display is busy any partial refreshes are merged into these coordinates.
	 */
	gp_coord x0, y0, x1, y1;

	/**
	 * @brief File descriptor for the busy edge interrupts.
	 *
	 * This is added to the poll() loop and receives events when edge
	 * interrupts are enabled.
	 */
	gp_fd busy_fd;

	/* callbacks to driver that sends the data/commands */
	void (*repaint_full_start)(gp_backend *self);
	void (*repaint_full_finish)(gp_backend *self);

	void (*repaint_part_start)(gp_backend *self, gp_coord x0, gp_coord y0, gp_coord x1, gp_coord y1);
	void (*repaint_part_finish)(gp_backend *self);

	void (*display_exit)(gp_backend *self);

	/**
	 * @brief Timer that expires when display was idle after a partial refresh.
	 */
	gp_timer idle_timer;
};

/**
 * @brief Initializes an e-ink display.
 *
 * This is called internally by the e-ink display backends.
 *
 * @brief self An e-ink backend.
 */
void gp_display_eink_init(gp_backend *self);

/**
 * @brief Sets how long has to be the display idle before the full refresh.
 *
 * Has to be called after gp_display_eink_init(), the default is
 * GP_DISPLAY_EINK_IDLE_DEF_S.
 *
 * @param self An e-ink backend.
 * @param idle_s The idle time in seconds, clamped to
 *               [GP_DISPLAY_EINK_IDLE_MIN_S, GP_DISPLAY_EINK_IDLE_MAX_S].
 */
void gp_display_eink_idle_ms_set(gp_backend *self, unsigned int idle_ms);

#endif /* GP_DISPLAY_EINK_H */
