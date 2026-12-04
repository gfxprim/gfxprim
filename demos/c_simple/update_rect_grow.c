// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Partial update test.
 *
 * Starts with a white screen, a black rectangle grows from the top left
 * corner by a pixel in each step until it covers the whole screen, then it
 * shrinks towards the bottom right corner until the screen is white again,
 * in a loop.
 *
 * Only the pixels that changed are updated with gp_backend_update_rect(), one
 * pixel wide column and row in each step, which tests partial updates at
 * every possible offset.
 */

#include <unistd.h>
#include <gfxprim.h>

static gp_pixel black;
static gp_pixel white;

static gp_backend *backend;

/* Current black rectangle [x0, x1) x [y0, y1) */
static gp_coord x0, y0, x1, y1;
static int shrinking;

static void init_colors(gp_pixel_type pixel_type)
{
	black = gp_rgb_to_pixel(0x00, 0x00, 0x00, pixel_type);
	white = gp_rgb_to_pixel(0xff, 0xff, 0xff, pixel_type);
}

static void reset(void)
{
	gp_pixmap *pix = backend->pixmap;

	if (!pix)
		return;

	x0 = y0 = x1 = y1 = 0;
	shrinking = 0;

	gp_fill(pix, white);
	gp_backend_flip(backend);
}

/* Fills [x0, x1) x [y0, y1) and updates it, skips empty rectangles */
static void fill_update(gp_coord rx0, gp_coord ry0, gp_coord rx1, gp_coord ry1,
                        gp_pixel color)
{
	if (rx0 >= rx1 || ry0 >= ry1)
		return;

	gp_fill_rect_xyxy(backend->pixmap, rx0, ry0, rx1 - 1, ry1 - 1, color);
	gp_backend_update_rect_xyxy(backend, rx0, ry0, rx1 - 1, ry1 - 1);
}

static void step(void)
{
	gp_pixmap *pix = backend->pixmap;
	gp_coord w, h;

	if (!pix)
		return;

	w = gp_pixmap_w(pix);
	h = gp_pixmap_h(pix);

	if (!shrinking) {
		gp_coord nx1 = GP_MIN(x1 + 1, w);
		gp_coord ny1 = GP_MIN(y1 + 1, h);

		/* new column right of the rectangle, then new row below it */
		fill_update(x1, 0, nx1, ny1, black);
		fill_update(0, y1, x1, ny1, black);

		x1 = nx1;
		y1 = ny1;

		if (x1 == w && y1 == h)
			shrinking = 1;
	} else {
		gp_coord nx0 = GP_MIN(x0 + 1, w);
		gp_coord ny0 = GP_MIN(y0 + 1, h);

		/* column left of the rectangle, then row above it */
		fill_update(x0, y0, nx0, h, white);
		fill_update(nx0, y0, w, ny0, white);

		x0 = nx0;
		y0 = ny0;

		if (x0 == w && y0 == h) {
			x0 = y0 = x1 = y1 = 0;
			shrinking = 0;
		}
	}
}

static uint32_t step_callback(gp_timer *self)
{
	step();

	return self->period;
}

static void event_loop(void)
{
	gp_event *ev;

	while ((ev = gp_backend_ev_wait(backend))) {
		switch (ev->type) {
		case GP_EV_KEY:
			if (ev->code != GP_EV_KEY_DOWN)
				continue;

			switch (ev->key.key) {
			case GP_KEY_ESC:
			case GP_KEY_Q:
				gp_backend_exit(backend);
				exit(0);
			break;
			}
		break;
		case GP_EV_SYS:
			switch (ev->code) {
			case GP_EV_SYS_QUIT:
				gp_backend_exit(backend);
				exit(0);
			break;
			case GP_EV_SYS_RENDER_STOP:
				gp_backend_render_stopped(backend);
			break;
			case GP_EV_SYS_RENDER_START:
				reset();
			break;
			case GP_EV_SYS_RENDER_PIXEL_TYPE:
				init_colors(ev->pixel_type);
			break;
			}
		break;
		}
	}
}

int main(int argc, char *argv[])
{
	const char *backend_opts = NULL;
	unsigned int period = 500;
	int opt;

	while ((opt = getopt(argc, argv, "b:i:h")) != -1) {
		switch (opt) {
		case 'b':
			backend_opts = optarg;
		break;
		case 'i':
			period = atoi(optarg);
		break;
		case 'h':
			fprintf(stderr, "Usage: %s [-b backend] [-i step_interval_ms]\n\n", argv[0]);
			gp_backend_init_help();
			return 0;
		default:
			fprintf(stderr, "Invalid paramter '%c'\n", opt);
			return 1;
		}
	}

	backend = gp_backend_init(backend_opts, 0, 0, "Update Rect Grow Test");
	if (!backend) {
		fprintf(stderr, "Failed to initalize backend '%s'\n",
		        backend_opts);
		return 1;
	}

	gp_timer timer = {
		.expires = period,
		.period = period,
		.id = "Step",
		.callback = step_callback,
	};

	gp_backend_timer_start(backend, &timer);

	event_loop();

	return 0;
}
