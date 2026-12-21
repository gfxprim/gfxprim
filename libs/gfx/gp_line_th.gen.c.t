@ include source.t
/*
 * Thick line drawing algorithm.
 *
 * Copyright (C) 2009-2021 Cyril Hrubis <metan@ucw.cz>
 */

#include <limits.h>
#include <math.h>

#include <core/gp_common.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_pixel_pack.gen.h>
#include <core/gp_transform.h>

#include <gfx/gp_hline.h>
#include <gfx/gp_line.h>
#include "gp_line_clip.h"

/*
 * Murphy thick line drawing algorithm.
 *
 * This is a modified Bresenham, we run two Bresenham line algorithms, outher
 * one that track the line and inner one that draws lines perpendicular to the
 * line we track. The outher Bresenham also tracks initial errors for the inner
 * one.
 *
 * We do a nice little trick on the top of the original algorithm, we only
 * track half of the line and paint it from both sides at the same time.
 *
 * See also http://en.wikipedia.org/wiki/Bresenham%27s_line_algorithm
 */

/*
 * Lines that are not inside of the pixmap are not clipped, only the steps
 * whose perpendiculars may reach into the pixmap are walked, see
 * gp_line_clip.h, so that the pixels inside do not depend on the pixmap size.
 * The perpendiculars check each pixel.
 */

/*
 * A perpendicular is at most r * sqrt(2) + 2 pixels long, it's drawn while
 * the accumulated distance is not larger than the width.
 *
 * The reach is capped at INT_MAX/2, which is more than the distance of any
 * step from the pixmap, the end points are within GP_LINE_CLIP_MAX, i.e. the
 * whole line is walked then.
 */
static gp_coord perp_reach(gp_size r)
{
	return GP_MIN(3 * (int64_t)r / 2 + 3, INT_MAX/2);
}

/* Returns non-zero if a perpendicular from x, y stays inside of the pixmap */
static int perp_inside(gp_pixmap *pixmap, int64_t x, int64_t y, gp_coord reach)
{
	return x >= reach && x + reach < (int64_t)pixmap->w &&
	       y >= reach && y + reach < (int64_t)pixmap->h;
}

@ for ps in pixelpacks:
@     for pat in ([False, True] if ps.size <= 4 else [False]):
@         var = '_pattern' if pat else ''
@         if pat:
@             put = 'gp_putpixel_pattern_raw'
@         elif ps.size <= 4:
@             put = 'gp_putpixel_solid_raw'
@         else:
@             put = 'gp_putpixel_raw'
@         end
@         val = 'tile' if pat else 'pixval'
@         vtype = 'const gp_pixel_pattern_tile *tile' if pat else 'gp_pixel pixval'
@         for ymaj in [0, 1]:
@             ax = 'y' if ymaj else 'x'
@             ma = 'y' if ymaj else 'x'
@             mi = 'x' if ymaj else 'y'
/*
 * Draws one side of a perpendicular to the {{ ma }} major line from x, y. Each
 * step moves by mins along the {{ mi }} axis and by -majs along the {{ ma }} axis
 * whenever the error overflows. The check is a constant, the pixels are checked
 * only if the perpendicular may leave the pixmap.
 */
static inline __attribute__((always_inline))
void perp_side_{{ ax }}{{ var }}_{{ ps.suffix }}(gp_pixmap *pixmap, int64_t x, int64_t y,
                    int majs, int mins, int64_t d, int64_t m,
                    int64_t err, int64_t l, int64_t width, int check,
                    {{ vtype }})
{
	int64_t threshold = d - 2 * m;
	uint64_t w = pixmap->w, h = pixmap->h;

	while (l <= width) {
		if (!check || ((uint64_t)x < w && (uint64_t)y < h))
			{{ put }}_{{ ps.suffix }}(pixmap, x, y, {{ val }});

		if (err > threshold) {
			{{ ma }} -= majs;
			err -= 2 * d;
			l += 2 * m;
		}
		err += 2 * m;
		{{ mi }} += mins;
		l += 2 * d;
	}
}

static void perp_{{ ax }}{{ var }}_{{ ps.suffix }}(gp_pixmap *pixmap, int64_t x, int64_t y,
                    int majs, int mins, int64_t d, int64_t m,
                    int64_t errinit, int64_t width, int64_t winit,
                    gp_coord reach, {{ vtype }})
{
	if (perp_inside(pixmap, x, y, reach)) {
		perp_side_{{ ax }}{{ var }}_{{ ps.suffix }}(pixmap, x, y, majs, mins, d, m, errinit, d + m - winit, width, 0, {{ val }});
		perp_side_{{ ax }}{{ var }}_{{ ps.suffix }}(pixmap, x, y, -majs, -mins, d, m, -errinit, d + m + winit, width, 0, {{ val }});
	} else {
		perp_side_{{ ax }}{{ var }}_{{ ps.suffix }}(pixmap, x, y, majs, mins, d, m, errinit, d + m - winit, width, 1, {{ val }});
		perp_side_{{ ax }}{{ var }}_{{ ps.suffix }}(pixmap, x, y, -majs, -mins, d, m, -errinit, d + m + winit, width, 1, {{ val }});
	}
}

/*
 * Walks half of the {{ ma }} major line from x0, y0, the {{ ma }} moves by majs
 * on each step and the {{ mi }} by mins.
 */
static void half_{{ ax }}{{ var }}_{{ ps.suffix }}(gp_pixmap *pixmap, int64_t x0, int64_t y0,
                    int majs, int mins, int64_t d, int64_t m,
                    int64_t width, gp_size r, {{ vtype }})
{
	int64_t threshold = d - 2 * m;
	gp_coord reach = perp_reach(r);
	struct gp_line_clip s;
	int64_t x, y;
	int n;

	if (!gp_line_clip_th(&s, {{ ma }}0, majs, pixmap->{{ 'h' if ymaj else 'w' }} - 1,
	                     {{ mi }}0, mins, pixmap->{{ 'w' if ymaj else 'h' }} - 1, d, m, reach))
		return;

	{{ ma }} = {{ ma }}0 + majs * s.first;
	{{ mi }} = {{ mi }}0 + mins * s.minor;

	for (n = s.first; n <= s.last; n++) {
		perp_{{ ax }}{{ var }}_{{ ps.suffix }}(pixmap, x, y, majs, mins, d, m, s.perr, width, s.err, reach, {{ val }});

		if (s.err >= threshold) {
			{{ mi }} += mins;
			s.err -= 2 * d;
			if (s.perr > threshold) {
				/* The extra perpendicular starts a pixel off the line */
				perp_{{ ax }}{{ var }}_{{ ps.suffix }}(pixmap, x, y, majs, mins, d, m, s.perr - 2 * d + 2 * m, width, s.err, reach, {{ val }});
				s.perr -= 2 * d;
			}
			s.perr += 2 * m;
		}
		s.err += 2 * m;
		{{ ma }} += majs;
	}
}

@         end
static void line{{ var }}_{{ ps.suffix }}(gp_pixmap *pixmap, int64_t x0, int64_t y0,
                    int64_t x1, int64_t y1, gp_size r, {{ vtype }})
{
	int xs = x0 < x1 ? 1 : -1, ys = y0 < y1 ? 1 : -1;
	int64_t dx = GP_ABS(x1 - x0), dy = GP_ABS(y1 - y0);
	int64_t width = 2*r*sqrt((double)dx*dx + (double)dy*dy) + 2*(dx + dy);

	/* Which axis is longer? */
	if (dy / dx) {
		half_y{{ var }}_{{ ps.suffix }}(pixmap, x0, y0, ys, xs, dy, dx, width, r, {{ val }});
		half_y{{ var }}_{{ ps.suffix }}(pixmap, x1, y1, -ys, -xs, dy, dx, width, r, {{ val }});
	} else {
		half_x{{ var }}_{{ ps.suffix }}(pixmap, x0, y0, xs, ys, dx, dy, width, r, {{ val }});
		half_x{{ var }}_{{ ps.suffix }}(pixmap, x1, y1, -xs, -ys, dx, dy, width, r, {{ val }});
	}
}

@     end

static void fill_rect_{{ ps.suffix }}(gp_pixmap *pixmap, int64_t x0, int64_t y0,
                                      int64_t x1, int64_t y1, gp_pixel pixval)
{
	int64_t y;

	x0 = GP_MAX(x0, 0);
	y0 = GP_MAX(y0, 0);
	x1 = GP_MIN(x1, (int64_t)pixmap->w - 1);
	y1 = GP_MIN(y1, (int64_t)pixmap->h - 1);

	if (x0 > x1)
		return;

	for (y = y0; y <= y1; y++)
		gp_hline_raw_{{ ps.suffix }}(pixmap, x0, x1, y, pixval);
}

void gp_line_th_raw_{{ ps.suffix }}(gp_pixmap *pixmap, int ix0, int iy0,
	int ix1, int iy1, gp_size r, gp_pixel pixval)
{
	if (!gp_line_clip_limit(&ix0, &iy0, &ix1, &iy1))
		return;

	int64_t x0 = ix0, y0 = iy0, x1 = ix1, y1 = iy1;

	/* special cases: vertical line, horizontal line, single point */
	if (x0 == x1) {
		if (y0 == y1) {
			fill_rect_{{ ps.suffix }}(pixmap, x0-r, y0-r, x0+r, y0+r, pixval);
			return;
		}
		if (y0 > y1)
			GP_SWAP(y0, y1);

		fill_rect_{{ ps.suffix }}(pixmap, x0-r, y0, x0+r, y1, pixval);
		return;
	}
	if (y0 == y1) {
		if (x0 > x1)
			GP_SWAP(x0, x1);

		fill_rect_{{ ps.suffix }}(pixmap, x0, y0-r, x1, y0+r, pixval);
		return;
	}

@     if ps.size <= 4:
	/* The pattern is resolved once for the line, solid colors are written as they are */
	if (gp_pixel_is_pattern(pixval)) {
		gp_pixel_pattern_tile tile;

		gp_pixel_pattern_tile_init(&tile, pixmap, pixval);

		line_pattern_{{ ps.suffix }}(pixmap, x0, y0, x1, y1, r, &tile);
		return;
	}

@     end
	line_{{ ps.suffix }}(pixmap, x0, y0, x1, y1, r, pixval);
}

@ end

void gp_line_th_raw(gp_pixmap *pixmap, gp_coord x0, gp_coord y0,
                    gp_coord x1, gp_coord y1, gp_size r,
                    gp_pixel pixel)
{
	if (r == 0) {
		gp_line_raw(pixmap, x0, y0, x1, y1, pixel);
		return;
	}

	GP_CHECK_PIXMAP(pixmap);

	GP_FN_PER_PACK_PIXMAP(gp_line_th_raw, pixmap, pixmap, x0, y0, x1, y1, r, pixel);
}

void gp_line_th(gp_pixmap *pixmap, gp_coord x0, gp_coord y0,
                gp_coord x1, gp_coord y1, gp_size r,
                gp_pixel pixel)
{
	GP_CHECK_PIXMAP(pixmap);

	GP_TRANSFORM_POINT(pixmap, x0, y0);
	GP_TRANSFORM_POINT(pixmap, x1, y1);

	gp_line_th_raw(pixmap, x0, y0, x1, y1, r, pixel);
}
