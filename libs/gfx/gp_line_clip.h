// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Clipping for the Bresenham based line algorithms.
 *
 * Clipping a line to the pixmap and drawing a line between the clipped end
 * points draws different pixels than the original line since the error terms
 * depend on the end points. A line drawn into a pixmap shifted by a few pixels
 * then differs at the edges, which breaks for example rendering in tiles.
 *
 * Instead the lines below are walked with the original end points but only
 * the steps that may draw into the pixmap are walked. The algorithm state at
 * the first such step is computed in a closed form, the rest is walked step by
 * step as without the clipping.
 *
 * The lines are walked from both ends at once, each half is walked separately
 * here. The major coordinate of the n-th step is start + n * step, the minor
 * coordinate moves by one step at a time and stays within one pixel of the
 * ideal line, i.e. start + n * m / d where d and m are the major and minor
 * deltas.
 *
 * A half is walked from its end point, i.e. n = 0, towards the middle of the
 * line. The step range is clipped, Liang-Barsky style, on the step index n,
 * the first step is the one inside of the pixmap that is the farthest from the
 * middle, the last step the one that is the closest to it. Each half is
 * clipped on its own, a half may miss the pixmap completely, the part inside
 * may also lie in between the end point and the middle, and when the line
 * crosses the pixmap in the middle both halves end there.
 */

#ifndef GP_LINE_CLIP_H
#define GP_LINE_CLIP_H

#include <stdint.h>

#include <core/gp_common.h>
#include <core/gp_types.h>

/*
 * The closed forms multiply the deltas, the end points must lie within this
 * many pixels from the origin for these to fit into 64 bits.
 */
#define GP_LINE_CLIP_MAX (1<<28)

static inline int64_t gp_line_clip_floor_div(int64_t a, int64_t b)
{
	int64_t q = a / b;

	if ((a % b) && ((a < 0) != (b < 0)))
		q--;

	return q;
}

static inline int64_t gp_line_clip_ceil_div(int64_t a, int64_t b)
{
	return -gp_line_clip_floor_div(-a, b);
}

/*
 * A fraction in [0, 1], the numerator and the denominator are smaller than
 * 2^32 so that the products below fit into 64 bits.
 */
struct gp_line_clip_frac {
	uint64_t n, d;
};

static inline int gp_line_clip_frac_lt(struct gp_line_clip_frac a,
                                       struct gp_line_clip_frac b)
{
	return a.n * b.d < b.n * a.d;
}

/* Returns v * t rounded to the nearest integer, |v| < 2^32 */
static inline int64_t gp_line_clip_frac_mul(int64_t v,
                                            struct gp_line_clip_frac t)
{
	uint64_t a = v < 0 ? -v : v;
	int64_t r = (a * t.n + t.d / 2) / t.d;

	return v < 0 ? -r : r;
}

/*
 * Lines with end points further than GP_LINE_CLIP_MAX are cut at that
 * distance first, the cut lines may differ by a pixel from the original
 * ones. Returns zero if the line misses the box completely.
 *
 * This is Liang-Barsky with the parameters as exact fractions. The end
 * points are 32 bit integers, the deltas and the distances from the box edges
 * are computed in 64 bits and are smaller than 2^32 in absolute value. The cut
 * end points are within the box, i.e. fit into gp_coord again.
 */
static inline int gp_line_clip_limit(gp_coord *x0, gp_coord *y0,
                                     gp_coord *x1, gp_coord *y1)
{
	const int64_t lim = GP_LINE_CLIP_MAX;
	struct gp_line_clip_frac t0 = {0, 1}, t1 = {1, 1};
	int64_t px = *x0, py = *y0;
	int64_t dx = (int64_t)*x1 - *x0, dy = (int64_t)*y1 - *y0;
	int64_t p[4] = {-dx, dx, -dy, dy};
	int64_t q[4] = {px + lim, lim - px, py + lim, lim - py};
	int i;

	if (GP_ABS(px) <= lim && GP_ABS(py) <= lim &&
	    GP_ABS((int64_t)*x1) <= lim && GP_ABS((int64_t)*y1) <= lim)
		return 1;

	for (i = 0; i < 4; i++) {
		struct gp_line_clip_frac t;

		if (p[i] == 0) {
			if (q[i] < 0)
				return 0;
			continue;
		}

		/* Entering the box at t = q / p */
		if (p[i] < 0) {
			/* Before the start */
			if (q[i] >= 0)
				continue;
			/* After the end */
			if (-q[i] > -p[i])
				return 0;

			t = (struct gp_line_clip_frac){-q[i], -p[i]};

			if (gp_line_clip_frac_lt(t1, t))
				return 0;
			if (gp_line_clip_frac_lt(t0, t))
				t0 = t;

			continue;
		}

		/* Leaving the box at t = q / p, before the start */
		if (q[i] < 0)
			return 0;
		/* After the end */
		if (q[i] >= p[i])
			continue;

		t = (struct gp_line_clip_frac){q[i], p[i]};

		if (gp_line_clip_frac_lt(t, t0))
			return 0;
		if (gp_line_clip_frac_lt(t, t1))
			t1 = t;
	}

	*x0 = px + gp_line_clip_frac_mul(dx, t0);
	*y0 = py + gp_line_clip_frac_mul(dy, t0);
	*x1 = px + gp_line_clip_frac_mul(dx, t1);
	*y1 = py + gp_line_clip_frac_mul(dy, t1);

	return 1;
}

/*
 * The steps of a half of a line that lie within the [-margin, max + margin]
 * range on both axes, together with the algorithm state at the first step.
 *
 * The deltas are at most 2 * GP_LINE_CLIP_MAX, the steps and the error
 * terms fit into an int, only the intermediate results of the closed forms
 * need 64 bits.
 */
struct gp_line_clip {
	/* The first and the last step */
	int first, last;
	/* Number of minor steps done before the first step */
	int minor;
	/* The error term */
	int err;
	/* The thick line perpendicular error term */
	int perr;
};

/*
 * Liang-Barsky on the step index, limits the range of steps to the ones that
 * satisfy p * n <= q. Returns zero if no step is left.
 */
static inline int gp_line_clip_steps(int *first, int *last,
                                     int64_t p, int64_t q)
{
	int64_t n;

	if (!p)
		return q >= 0;

	if (p < 0) {
		n = gp_line_clip_ceil_div(q, p);
		if (n > *last)
			return 0;
		*first = GP_MAX(*first, n);
	} else {
		n = gp_line_clip_floor_div(q, p);
		if (n < *first)
			return 0;
		*last = GP_MIN(*last, n);
	}

	return 1;
}

/*
 * Limits the steps of a half of a line to the ones whose major coordinate is
 * within the [-margin, maj_max + margin] range and returns the range of the
 * number of minor steps for which the minor coordinate is within the
 * [-margin, min_max + margin] range.
 */
static inline int gp_line_clip_box(int *first, int *last,
                                   gp_coord smaj, int majs, gp_coord maj_max,
                                   gp_coord smin, int mins, gp_coord min_max,
                                   gp_coord margin,
                                   int64_t *kmin, int64_t *kmax)
{
	int64_t mg = margin;

	/* The major coordinate is smaj + majs * n */
	if (!gp_line_clip_steps(first, last, -majs, smaj + mg) ||
	    !gp_line_clip_steps(first, last, majs, maj_max + mg - smaj))
		return 0;

	/* The minor coordinate is smin + mins * k */
	if (mins > 0) {
		*kmin = -mg - smin;
		*kmax = min_max + mg - smin;
	} else {
		*kmin = smin - min_max - mg;
		*kmax = smin + mg;
	}

	return 1;
}

/*
 * Returns non-zero if both ends of the line are inside of the box grown by
 * the margin, then all the steps are and there is nothing to clip. The line
 * ends at the step d, which moves the minor coordinate m times.
 */
static inline int gp_line_clip_inside(gp_coord smaj, int majs, gp_coord maj_max,
                                      gp_coord smin, int mins, gp_coord min_max,
                                      gp_coord d, gp_coord m, gp_coord margin)
{
	gp_coord emaj = smaj + majs * d, emin = smin + mins * m;

	return GP_MIN(smaj, emaj) >= -margin &&
	       GP_MAX(smaj, emaj) <= maj_max + margin &&
	       GP_MIN(smin, emin) >= -margin &&
	       GP_MAX(smin, emin) <= min_max + margin;
}

/*
 * Limits the steps of a half of the thin line, see gp_line.gen.c.t, to the
 * ones inside of the box extended by margin on all sides.
 *
 * The error starts at d/2, each step subtracts m and a minor step adds d
 * whenever it gets negative, hence after n steps the error is
 * d/2 - n * m + k * d in [0, d) for k minor steps, i.e.
 * k = ceil((n * m - d/2) / d), which is n * m / d rounded.
 */
static inline int gp_line_clip_range(int *first, int *last,
                                     gp_coord smaj, int majs, gp_coord maj_max,
                                     gp_coord smin, int mins, gp_coord min_max,
                                     gp_coord d, gp_coord m, gp_coord margin)
{
	int64_t kmin, kmax;

	if (gp_line_clip_inside(smaj, majs, maj_max, smin, mins, min_max,
	                        d, m, margin))
		return 1;

	if (!gp_line_clip_box(first, last, smaj, majs, maj_max,
	                      smin, mins, min_max, margin, &kmin, &kmax))
		return 0;

	/*
	 * The k >= kmin is n * m >= (kmin - 1) * d + d/2 + 1 and k <= kmax is
	 * n * m <= kmax * d + d/2.
	 */
	return gp_line_clip_steps(first, last, -m,
	                          -((kmin - 1) * d + d/2 + 1)) &&
	       gp_line_clip_steps(first, last, m, kmax * d + d/2);
}

/*
 * The thin line, the range is exact, all the steps are inside of the pixmap.
 */
static inline int gp_line_clip_thin(struct gp_line_clip *s,
                                    gp_coord smaj, int majs, gp_coord maj_max,
                                    gp_coord smin, int mins, gp_coord min_max,
                                    gp_coord d, gp_coord m)
{
	int64_t nm;

	s->first = 0;
	s->last = d/2;

	if (!gp_line_clip_range(&s->first, &s->last, smaj, majs, maj_max,
	                        smin, mins, min_max, d, m, 0))
		return 0;

	nm = (int64_t)s->first * m;

	s->minor = gp_line_clip_ceil_div(nm - d/2, d);
	s->err = d/2 - nm + (int64_t)s->minor * d;

	return 1;
}

/*
 * The thick line, see gp_line_th.gen.c.t, with the threshold t = d - 2m.
 *
 * The error starts at 0, a minor step is done when it's >= t and subtracts
 * 2d and each step adds 2m, hence after n steps it's 2nm - 2kd in
 * [-d, d) for k minor steps.
 *
 * The perpendicular error starts at 0 and changes only on minor steps, it's
 * decreased by 2d when it's > t and increased by 2m, hence after k minor
 * steps it's 2km - 2jd in (-d, d] for j decrements.
 *
 * The steps are the ones of the thin line in the box extended by margin, the
 * perpendiculars reach, and by one more pixel since the minor coordinates of
 * the thin and the thick line may differ by one.
 */
static inline int gp_line_clip_th(struct gp_line_clip *s,
                                  gp_coord smaj, int majs, gp_coord maj_max,
                                  gp_coord smin, int mins, gp_coord min_max,
                                  gp_coord d, gp_coord m, gp_coord margin)
{
	int64_t k, nm;

	s->first = 0;
	s->last = (d + 1)/2;

	if (!gp_line_clip_range(&s->first, &s->last, smaj, majs, maj_max,
	                        smin, mins, min_max, d, m, margin + 1))
		return 0;

	nm = (int64_t)s->first * m;
	k = gp_line_clip_floor_div(2 * nm - d, 2 * d) + 1;

	s->minor = k;
	s->err = 2 * nm - 2 * k * d;
	s->perr = 2 * k * m -
	          2 * d * gp_line_clip_ceil_div(2 * k * m - d, 2 * d);

	return 1;
}

#endif /* GP_LINE_CLIP_H */
