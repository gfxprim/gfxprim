@ include source.t
/*
 * Line drawing algorithm.
 *
 * Copyright (C) 2009-2012 Jiri "BlueBear" Dluhos
 *                         <jiri.bluebear.dluhos@gmail.com>
 * Copyright (C) 2009-2018 Cyril Hrubis <metan@ucw.cz>
 */

#include <core/gp_common.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_pixel_pack.gen.h>
#include <core/gp_transform.h>

#include <gfx/gp_vline.h>
#include <gfx/gp_hline.h>
#include <gfx/gp_line.h>
#include "gp_line_clip.h"

/*
 * The classical Bresenham line drawing algorithm.
 * Please see http://en.wikipedia.org/wiki/Bresenham%27s_line_algorithm
 * for a nice and understandable description.
 *
 * The line is drawn from both ends at once, which makes it symmetric. Lines
 * that are not inside of the pixmap are not clipped, only the steps that draw
 * into the pixmap are walked, see gp_line_clip.h, so that the pixels inside
 * do not depend on the pixmap size.
 */

/* A half of the line at a step */
struct half {
	int x, y, err;
};

@ for ps in pixelpacks:
@     for ymaj in [0, 1]:
@         ma = 'y' if ymaj else 'x'
@         mi = 'x' if ymaj else 'y'
/*
 * Walks n steps of a half of the {{ ma }} major line, each step moves {{ ma }} by
 * majs and {{ mi }} by mins whenever the error underflows.
 */
static inline __attribute__((always_inline))
void walk_{{ ma }}_{{ ps.suffix }}(gp_pixmap *pixmap, struct half *h, int64_t n,
                          int majs, int mins, int d, int m, gp_pixel pixval)
{
	int x = h->x, y = h->y, err = h->err;

	while (n-- > 0) {
		gp_putpixel_raw_{{ ps.suffix }}(pixmap, x, y, pixval);

		{{ ma }} += majs;
		err -= m;
		if (err < 0) {
			{{ mi }} += mins;
			err += d;
		}
	}

	h->x = x; h->y = y; h->err = err;
}

/*
 * Walks n steps of both halves at once, the half b moves the opposite way
 * and has the same error term at the same step.
 */
static inline __attribute__((always_inline))
void walk2_{{ ma }}_{{ ps.suffix }}(gp_pixmap *pixmap, struct half *a, struct half *b,
                           int64_t n, int majs, int mins, int d, int m,
                           gp_pixel pixval)
{
	int ax = a->x, ay = a->y, bx = b->x, by = b->y, err = a->err;

	while (n-- > 0) {
		gp_putpixel_raw_{{ ps.suffix }}(pixmap, ax, ay, pixval);
		gp_putpixel_raw_{{ ps.suffix }}(pixmap, bx, by, pixval);

		a{{ ma }} += majs;
		b{{ ma }} -= majs;
		err -= m;
		if (err < 0) {
			a{{ mi }} += mins;
			b{{ mi }} -= mins;
			err += d;
		}
	}

	a->x = ax; a->y = ay; a->err = err;
	b->x = bx; b->y = by; b->err = err;
}

/* Returns zero if no step of the half from x0, y0 draws into the pixmap */
static int half_{{ ma }}_{{ ps.suffix }}(gp_pixmap *pixmap, struct gp_line_clip *s,
                         struct half *h, gp_coord x0, gp_coord y0,
                         int majs, int mins, gp_coord d, gp_coord m)
{
	if (!gp_line_clip_thin(s, {{ ma }}0, majs, pixmap->{{ 'h' if ymaj else 'w' }} - 1,
	                       {{ mi }}0, mins, pixmap->{{ 'w' if ymaj else 'h' }} - 1, d, m))
		return 0;

	h->{{ ma }} = {{ ma }}0 + majs * s->first;
	h->{{ mi }} = {{ mi }}0 + mins * s->minor;
	h->err = s->err;

	return 1;
}

/*
 * Draws the {{ ma }} major line from both ends, the {{ ma }}0 < {{ ma }}1, the steps where
 * both halves are inside of the pixmap are walked at once.
 */
static void line_{{ ma }}_{{ ps.suffix }}(gp_pixmap *pixmap, gp_coord x0, gp_coord y0,
                          gp_coord x1, gp_coord y1, int mins,
                          gp_coord d, gp_coord m, gp_pixel pixval)
{
	struct gp_line_clip sa, sb;
	struct half a = {}, b = {};

	/* Nothing to clip, both halves are walked from the ends for all the steps */
	if (gp_line_clip_inside({{ ma }}0, 1, pixmap->{{ 'h' if ymaj else 'w' }} - 1,
	                        {{ mi }}0, mins, pixmap->{{ 'w' if ymaj else 'h' }} - 1, d, m, 0)) {
		a = (struct half) {x0, y0, d/2};
		b = (struct half) {x1, y1, d/2};
		walk2_{{ ma }}_{{ ps.suffix }}(pixmap, &a, &b, d/2 + 1, 1, mins, d, m, pixval);
		return;
	}

	int ha = half_{{ ma }}_{{ ps.suffix }}(pixmap, &sa, &a, x0, y0, 1, mins, d, m);
	int hb = half_{{ ma }}_{{ ps.suffix }}(pixmap, &sb, &b, x1, y1, -1, -mins, d, m);
	int64_t lo = GP_MAX(sa.first, sb.first), hi = GP_MIN(sa.last, sb.last);

	if (!ha || !hb || lo > hi) {
		if (ha)
			walk_{{ ma }}_{{ ps.suffix }}(pixmap, &a, sa.last - sa.first + 1, 1, mins, d, m, pixval);
		if (hb)
			walk_{{ ma }}_{{ ps.suffix }}(pixmap, &b, sb.last - sb.first + 1, -1, -mins, d, m, pixval);
		return;
	}

	walk_{{ ma }}_{{ ps.suffix }}(pixmap, &a, lo - sa.first, 1, mins, d, m, pixval);
	walk_{{ ma }}_{{ ps.suffix }}(pixmap, &b, lo - sb.first, -1, -mins, d, m, pixval);
	walk2_{{ ma }}_{{ ps.suffix }}(pixmap, &a, &b, hi - lo + 1, 1, mins, d, m, pixval);
	walk_{{ ma }}_{{ ps.suffix }}(pixmap, &a, sa.last - hi, 1, mins, d, m, pixval);
	walk_{{ ma }}_{{ ps.suffix }}(pixmap, &b, sb.last - hi, -1, -mins, d, m, pixval);
}

@     end
void gp_line_raw_{{ ps.suffix }}(gp_pixmap *pixmap, gp_coord x0, gp_coord y0,
	gp_coord x1, gp_coord y1, gp_pixel pixval)
{
	gp_coord w = pixmap->w, h = pixmap->h;

	if (!gp_line_clip_limit(&x0, &y0, &x1, &y1))
		return;

	/* special cases: vertical line, horizontal line, single point */
	if (x0 == x1) {
		if (y0 > y1)
			GP_SWAP(y0, y1);

		if (x0 < 0 || x0 >= w || y1 < 0 || y0 >= h)
			return;

		gp_vline_raw_{{ ps.suffix }}(pixmap, x0, GP_MAX(y0, 0), GP_MIN(y1, h - 1), pixval);
		return;
	}
	if (y0 == y1) {
		if (x0 > x1)
			GP_SWAP(x0, x1);

		if (y0 < 0 || y0 >= h || x1 < 0 || x0 >= w)
			return;

		gp_hline_raw_{{ ps.suffix }}(pixmap, GP_MAX(x0, 0), GP_MIN(x1, w - 1), y0, pixval);
		return;
	}

	/* Which axis is longer? */
	if ((y1 - y0) / (x1 - x0)) {
		if (y0 > y1) {
			GP_SWAP(y0, y1);
			GP_SWAP(x0, x1);
		}

		line_y_{{ ps.suffix }}(pixmap, x0, y0, x1, y1, x0 < x1 ? 1 : -1,
		                       y1 - y0, GP_ABS(x1 - x0), pixval);
	} else {
		if (x0 > x1) {
			GP_SWAP(x0, x1);
			GP_SWAP(y0, y1);
		}

		line_x_{{ ps.suffix }}(pixmap, x0, y0, x1, y1, y0 < y1 ? 1 : -1,
		                       x1 - x0, GP_ABS(y1 - y0), pixval);
	}
}

@ end

void gp_line_raw(gp_pixmap *pixmap, gp_coord x0, gp_coord y0,
                 gp_coord x1, gp_coord y1, gp_pixel pixel)
{
	GP_CHECK_PIXMAP(pixmap);

	GP_FN_PER_PACK_PIXMAP(gp_line_raw, pixmap, pixmap, x0, y0, x1, y1,
	                      pixel);
}

void gp_line(gp_pixmap *pixmap, gp_coord x0, gp_coord y0,
             gp_coord x1, gp_coord y1, gp_pixel pixel)
{
	GP_CHECK_PIXMAP(pixmap);

	GP_TRANSFORM_POINT(pixmap, x0, y0);
	GP_TRANSFORM_POINT(pixmap, x1, y1);

	gp_line_raw(pixmap, x0, y0, x1, y1, pixel);
}
