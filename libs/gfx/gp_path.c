// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * A vector path and a scanline path fill.
 *
 * The fill is a scanline algorithm with an active edge list:
 *
 * - each contour is turned into a list of edges, horizontal ones dropped
 * - the edges are sorted by their topmost y
 * - for each scanline the active edges are sampled at the y of the pixel
 *   CENTER, which gives a list of x crossings, each with a direction
 * - the crossings are sorted and walked and the spans that the fill rule
 *   calls inside are painted
 *
 * Sampling at pixel centers is what makes this exact. A rectangle from 1.0 to
 * 4.0 covers the centers 1.5, 2.5 and 3.5 and paints three pixels, and two
 * rectangles that share an edge at 4.0 neither overlap nor leave a gap. It is
 * also why the interior fill alone is enough, and why nothing has to be
 * patched up afterwards by tracing the outline -- doing that would paint a rim
 * inside every hole.
 *
 * The coordinates are kept in a 16.16 fixed point, i.e. with a 1/65536 of a
 * pixel precision. The fill is not anti-aliased, but only the final in-or-out
 * decision is binary; the geometry that leads to it stays subpixel, which is
 * what keeps small shapes from wobbling.
 *
 * All the buffers are on the heap. The number of points in a path is driven by
 * whatever we are asked to draw, an SVG file for example, so it must never
 * size an array on the stack.
 */

#include <stdint.h>
#include <stdlib.h>
#include <math.h>

#include <core/gp_common.h>
#include <core/gp_debug.h>
#include <core/gp_pixmap.h>
#include <utils/gp_vec.h>

#include <gfx/gp_hline.h>
#include <gfx/gp_circle.h>
#include <gfx/gp_polygon.h>
#include <gfx/gp_line.h>
#include <gfx/gp_path.h>

#define FP_BITS 16
#define FP_ONE (1<<FP_BITS)
#define FP_HALF (FP_ONE>>1)

/*
 * The largest coordinate we accept, in pixels. Anything bigger is clamped, it
 * is far outside of any pixmap anyway. Coordinates come from files, so they
 * can be infinite, NaN, or simply absurd.
 */
#define COORD_MAX 16384.0f

/*
 * The largest offset we accept, in pixels. Together with COORD_MAX this keeps
 * the products in the edge sampling far away from an int64 overflow.
 */
#define OFF_MAX (1<<20)

/*
 * How far a curve may deviate from the line segments it's replaced with,
 * squared, in pixels. A quarter of a pixel is invisible without an
 * anti-aliasing.
 */
#define CURVE_TOL 0.25f

/* An emergency brake for a curve that refuses to flatten, e.g. a cusp. */
#define CURVE_DEPTH 10

/* How many points and contours a new path has the space for. */
#define PATH_INIT_CAP 32

struct pt {
	int32_t x, y;
};

struct contour {
	size_t start;
	size_t len;
	int closed;
};

struct gp_path {
	/* The bounding box, tracked as the points come in. */
	int32_t min_x, min_y, max_x, max_y;

	/* Both are gp_vec. */
	struct pt *pts;
	struct contour *cnts;
};

/*
 * An edge sampled for a single scanline, the x is where it crosses it.
 */
struct crossing {
	int64_t x;
	int dir;
};

struct edge {
	int64_t ytop;
	int64_t ybot;
	int64_t x;    /* x at ytop */
	int64_t dxdy; /* how much x changes per a single y */
	int dir;      /* 1 for an edge that runs down, -1 for one that runs up */
};

/*
 * How the paint reaches the pixels.
 *
 * A fill writes the pixel value as it is, which is right for an opaque color
 * and destroys the drawing under it for anything else -- a fully transparent
 * fill used to clear what it covered rather than leave it alone. So the alpha
 * of the paint decides: nothing at all, a plain run, or one composited pixel
 * at a time.
 *
 * The fill rule leaves a scanline's spans disjoint, so a blended pixel is
 * written once per shape and a self-overlapping outline does not darken.
 */
enum paint_mode {
	PAINT_NONE,
	PAINT_SOLID,
	PAINT_BLEND,
};

/*
 * Where the path is being drawn to. The offset is folded into the coordinates
 * when the edges are built, the transformation, if any, along with it.
 */
struct fill_ctx {
	gp_pixmap *pixmap;
	int64_t x_off;
	int64_t y_off;
	int transform;
	enum paint_mode mode;
};

void gp_path_free(gp_path *self)
{
	if (!self)
		return;

	gp_vec_free(self->pts);
	gp_vec_free(self->cnts);
	free(self);
}

gp_path *gp_path_new(void)
{
	gp_path *self = calloc(1, sizeof(gp_path));

	if (!self)
		return NULL;

	self->pts = gp_vec_new2(0, sizeof(struct pt), PATH_INIT_CAP);
	self->cnts = gp_vec_new2(0, sizeof(struct contour), PATH_INIT_CAP);

	if (!self->pts || !self->cnts) {
		gp_path_free(self);
		return NULL;
	}

	return self;
}

void gp_path_reset(gp_path *self)
{
	gp_vec_truncate(self->pts, 0);
	gp_vec_truncate(self->cnts, 0);
}

int gp_path_bbox(const gp_path *self, float *x0, float *y0,
                 float *x1, float *y1)
{
	if (!gp_vec_len(self->pts))
		return 0;

	if (x0)
		*x0 = 1.00 * self->min_x / FP_ONE;

	if (y0)
		*y0 = 1.00 * self->min_y / FP_ONE;

	if (x1)
		*x1 = 1.00 * self->max_x / FP_ONE;

	if (y1)
		*y1 = 1.00 * self->max_y / FP_ONE;

	return 1;
}

static inline float clamp_coord(float v)
{
	if (isnan(v))
		return 0;

	if (v > COORD_MAX)
		return COORD_MAX;

	if (v < -COORD_MAX)
		return -COORD_MAX;

	return v;
}

static inline int32_t fp_from_float(float v)
{
	return clamp_coord(v) * FP_ONE;
}

static int add_pt(gp_path *self, int32_t x, int32_t y)
{
	struct contour *c = GP_VEC_LAST(self->cnts);
	struct pt pt = {.x = x, .y = y};

	/*
	 * Duplicate points make zero length edges that the fill throws away
	 * anyway and a curve flattened at a small scale makes plenty of them.
	 */
	if (c->len) {
		struct pt *last = &self->pts[c->start + c->len - 1];

		if (last->x == x && last->y == y)
			return 0;
	}

	if (!GP_VEC_APPEND(self->pts, pt)) {
		GP_WARN("Failed to grow a path buffer");
		return 1;
	}

	if (gp_vec_len(self->pts) == 1) {
		self->min_x = self->max_x = x;
		self->min_y = self->max_y = y;
	} else {
		self->min_x = GP_MIN(self->min_x, x);
		self->min_y = GP_MIN(self->min_y, y);
		self->max_x = GP_MAX(self->max_x, x);
		self->max_y = GP_MAX(self->max_y, y);
	}

	c->len++;

	return 0;
}

int gp_path_move_to(gp_path *self, float x, float y)
{
	struct contour c = {.start = gp_vec_len(self->pts)};

	if (!GP_VEC_APPEND(self->cnts, c)) {
		GP_WARN("Failed to grow a path buffer");
		return 1;
	}

	return add_pt(self, fp_from_float(x), fp_from_float(y));
}

int gp_path_line_to(gp_path *self, float x, float y)
{
	if (!gp_vec_len(self->cnts))
		return gp_path_move_to(self, x, y);

	return add_pt(self, fp_from_float(x), fp_from_float(y));
}

void gp_path_close(gp_path *self)
{
	struct contour *c = GP_VEC_LAST(self->cnts);

	if (!c)
		return;

	c->closed = 1;
}

static int no_cur_pt(const gp_path *self)
{
	struct contour *c = GP_VEC_LAST(self->cnts);

	return !c || !c->len;
}

static void cur_pt(const gp_path *self, float *x, float *y)
{
	const struct contour *c = GP_VEC_LAST(self->cnts);
	const struct pt *p = &self->pts[c->start + c->len - 1];

	*x = 1.00 * p->x / FP_ONE;
	*y = 1.00 * p->y / FP_ONE;
}

static int curve_rec(gp_path *self, float x0, float y0, float x1, float y1,
                     float x2, float y2, float x3, float y3, int depth)
{
	float dx = x3 - x0, dy = y3 - y0;
	float d1 = fabsf((x1 - x3) * dy - (y1 - y3) * dx);
	float d2 = fabsf((x2 - x3) * dy - (y2 - y3) * dx);
	float x01, y01, x12, y12, x23, y23, xa, ya, xb, yb, xm, ym;
	int flat;

	if (dx == 0 && dy == 0) {
		/*
		 * The endpoints coincide and the distance from the chord is
		 * zero for any control points, which would call a loop flat
		 * and swallow it. Measure against the start point instead.
		 */
		flat = fabsf(x1 - x0) + fabsf(y1 - y0) +
		       fabsf(x2 - x0) + fabsf(y2 - y0) <= CURVE_TOL;
	} else {
		flat = (d1 + d2) * (d1 + d2) <= CURVE_TOL * (dx * dx + dy * dy);
	}

	if (flat || depth >= CURVE_DEPTH)
		return add_pt(self, fp_from_float(x3), fp_from_float(y3));

	x01 = (x0 + x1)/2; y01 = (y0 + y1)/2;
	x12 = (x1 + x2)/2; y12 = (y1 + y2)/2;
	x23 = (x2 + x3)/2; y23 = (y2 + y3)/2;

	xa = (x01 + x12)/2; ya = (y01 + y12)/2;
	xb = (x12 + x23)/2; yb = (y12 + y23)/2;

	xm = (xa + xb)/2; ym = (ya + yb)/2;

	if (curve_rec(self, x0, y0, x01, y01, xa, ya, xm, ym, depth + 1))
		return 1;

	return curve_rec(self, xm, ym, xb, yb, x23, y23, x3, y3, depth + 1);
}

int gp_path_curve_to(gp_path *self, float x0, float y0,
                     float x1, float y1, float x, float y)
{
	float cx, cy;

	if (no_cur_pt(self))
		return gp_path_move_to(self, x, y);

	cur_pt(self, &cx, &cy);

	/*
	 * Clamped here rather than deeper down so that the subdivision below
	 * never has to deal with an infinity or a NaN.
	 */
	return curve_rec(self, cx, cy,
	                 clamp_coord(x0), clamp_coord(y0),
	                 clamp_coord(x1), clamp_coord(y1),
	                 clamp_coord(x), clamp_coord(y), 0);
}

int gp_path_quad_to(gp_path *self, float x0, float y0, float x, float y)
{
	float cx, cy;

	if (no_cur_pt(self))
		return gp_path_move_to(self, x, y);

	cur_pt(self, &cx, &cy);

	x0 = clamp_coord(x0);
	y0 = clamp_coord(y0);
	x = clamp_coord(x);
	y = clamp_coord(y);

	/* A quadratic curve is a cubic one with the control points at 2/3. */
	return curve_rec(self, cx, cy,
	                 cx + 2.00/3 * (x0 - cx), cy + 2.00/3 * (y0 - cy),
	                 x + 2.00/3 * (x0 - x), y + 2.00/3 * (y0 - y),
	                 x, y, 0);
}

/*
 * The angle between two vectors, signed, in the -pi..pi range.
 */
static float vec_angle(float ux, float uy, float vx, float vy)
{
	float len = sqrtf((ux*ux + uy*uy) * (vx*vx + vy*vy));
	float cosa = len > 0 ? (ux*vx + uy*vy) / len : 1;
	float a;

	/* The division can leave us just outside of the acosf() domain. */
	cosa = GP_MAX(GP_MIN(cosa, 1.00f), -1.00f);

	a = acosf(cosa);

	return (ux*vy - uy*vx < 0) ? -a : a;
}

/*
 * One bezier approximation of an arc of delta radians on the ellipse. Exact at
 * the endpoints and their tangents, and well below a tenth of a pixel in
 * between as long as delta stays at or under a quarter turn.
 */
static int arc_segment(gp_path *self, float cx, float cy, float rx, float ry,
                       float cosp, float sinp, float t1, float delta)
{
	float t2 = t1 + delta;
	float a = 4.00/3 * tanf(delta/4);
	float cos1 = cosf(t1), sin1 = sinf(t1);
	float cos2 = cosf(t2), sin2 = sinf(t2);
	/* A point on the ellipse and the derivative there, both rotated. */
	float x1 = cx + rx*cos1*cosp - ry*sin1*sinp;
	float y1 = cy + rx*cos1*sinp + ry*sin1*cosp;
	float x2 = cx + rx*cos2*cosp - ry*sin2*sinp;
	float y2 = cy + rx*cos2*sinp + ry*sin2*cosp;
	float dx1 = -rx*sin1*cosp - ry*cos1*sinp;
	float dy1 = -rx*sin1*sinp + ry*cos1*cosp;
	float dx2 = -rx*sin2*cosp - ry*cos2*sinp;
	float dy2 = -rx*sin2*sinp + ry*cos2*cosp;

	return gp_path_curve_to(self, x1 + a*dx1, y1 + a*dy1,
	                        x2 - a*dx2, y2 - a*dy2, x2, y2);
}

int gp_path_arc_to(gp_path *self, float rx, float ry, float rot,
                   int large_arc, int sweep, float x, float y)
{
	float x0, y0, phi, cosp, sinp, dx2, dy2, x1, y1;
	float lambda, num, den, co, cx1, cy1, cx, cy;
	float theta, delta;
	int i, segs;

	if (no_cur_pt(self))
		return gp_path_move_to(self, x, y);

	cur_pt(self, &x0, &y0);

	rx = fabsf(clamp_coord(rx));
	ry = fabsf(clamp_coord(ry));
	x = clamp_coord(x);
	y = clamp_coord(y);

	/* Nothing to bend around, or nowhere to bend to. */
	if (rx < 1.00/FP_ONE || ry < 1.00/FP_ONE || (x0 == x && y0 == y))
		return gp_path_line_to(self, x, y);

	phi = clamp_coord(rot) * M_PI / 180;
	cosp = cosf(phi);
	sinp = sinf(phi);

	/* The end points in the coordinate system of the unrotated ellipse. */
	dx2 = (x0 - x) / 2;
	dy2 = (y0 - y) / 2;

	x1 = cosp * dx2 + sinp * dy2;
	y1 = -sinp * dx2 + cosp * dy2;

	/* An ellipse too small to reach is grown until it fits exactly. */
	lambda = (x1*x1)/(rx*rx) + (y1*y1)/(ry*ry);
	if (lambda > 1) {
		float s = sqrtf(lambda);

		rx *= s;
		ry *= s;
	}

	/* The center, of the two solutions the flags pick one. */
	num = rx*rx*ry*ry - rx*rx*y1*y1 - ry*ry*x1*x1;
	den = rx*rx*y1*y1 + ry*ry*x1*x1;

	co = (num > 0 && den > 0) ? sqrtf(num/den) : 0;

	if (large_arc == !!sweep)
		co = -co;

	cx1 = co * rx * y1 / ry;
	cy1 = -co * ry * x1 / rx;

	cx = cosp*cx1 - sinp*cy1 + (x0 + x)/2;
	cy = sinp*cx1 + cosp*cy1 + (y0 + y)/2;

	/* Where on the ellipse we start and how far around we go. */
	theta = vec_angle(1, 0, (x1 - cx1)/rx, (y1 - cy1)/ry);
	delta = vec_angle((x1 - cx1)/rx, (y1 - cy1)/ry,
	                  (-x1 - cx1)/rx, (-y1 - cy1)/ry);

	if (!sweep && delta > 0)
		delta -= 2 * M_PI;
	else if (sweep && delta < 0)
		delta += 2 * M_PI;

	/* A bezier tracks a quarter turn well and a half turn poorly. */
	segs = ceilf(fabsf(delta) / (M_PI/2));
	if (segs < 1)
		segs = 1;

	delta /= segs;

	for (i = 0; i < segs; i++) {
		if (arc_segment(self, cx, cy, rx, ry, cosp, sinp,
		                theta + i * delta, delta))
			return 1;
	}

	return 0;
}

/*
 * Maps a path coordinate into the pixmap.
 *
 * The mirroring is done in a continuous space, i.e. as 'w - x' rather than the
 * 'w - x - 1' the GP_TRANSFORM_X() does on pixel indexes. The two agree: a
 * pixel center at x + 0.5 maps to w - x - 0.5, which is the center of the
 * pixel w - x - 1.
 */
static inline void map_pt(const struct fill_ctx *ctx, int64_t *x, int64_t *y)
{
	*x += ctx->x_off;
	*y += ctx->y_off;

	if (!ctx->transform)
		return;

	if (ctx->pixmap->axes_swap)
		GP_SWAP(*x, *y);

	if (ctx->pixmap->x_swap)
		*x = ((int64_t)ctx->pixmap->w << FP_BITS) - *x;

	if (ctx->pixmap->y_swap)
		*y = ((int64_t)ctx->pixmap->h << FP_BITS) - *y;
}

static size_t build_edges(const gp_path *path, const struct fill_ctx *ctx,
                          struct edge *edges)
{
	size_t i, j, cnt = 0;

	for (i = 0; i < gp_vec_len(path->cnts); i++) {
		const struct contour *c = &path->cnts[i];

		if (c->len < 2)
			continue;

		for (j = 0; j < c->len; j++) {
			/* The contours are closed implicitly. */
			const struct pt *p0 = &path->pts[c->start + j];
			const struct pt *p1 = &path->pts[c->start + (j+1) % c->len];
			int64_t x0 = p0->x, y0 = p0->y;
			int64_t x1 = p1->x, y1 = p1->y;
			struct edge *e;

			map_pt(ctx, &x0, &y0);
			map_pt(ctx, &x1, &y1);

			/* A horizontal edge is never crossed. */
			if (y0 == y1)
				continue;

			e = &edges[cnt++];

			if (y0 < y1) {
				e->ytop = y0;
				e->ybot = y1;
				e->x = x0;
				e->dir = 1;
			} else {
				e->ytop = y1;
				e->ybot = y0;
				e->x = x1;
				e->dir = -1;
			}

			e->dxdy = ((x1 - x0) << FP_BITS) / (y1 - y0);
		}
	}

	return cnt;
}

static int cmp_edges(const void *a, const void *b)
{
	const struct edge *ea = a, *eb = b;

	if (ea->ytop < eb->ytop)
		return -1;

	return ea->ytop > eb->ytop;
}

static int cmp_crossings(const void *a, const void *b)
{
	const struct crossing *ca = a, *cb = b;

	if (ca->x < cb->x)
		return -1;

	return ca->x > cb->x;
}

/*
 * The crossings are nearly sorted from one scanline to the next, so an
 * insertion sort wins for all but pathological shapes. A comb with thousands
 * of teeth is a pathological shape a file can ask for though.
 */
static void sort_crossings(struct crossing *cross, size_t cnt)
{
	size_t i, j;

	if (cnt > 32) {
		qsort(cross, cnt, sizeof(struct crossing), cmp_crossings);
		return;
	}

	for (i = 1; i < cnt; i++) {
		struct crossing tmp = cross[i];

		for (j = i; j && cross[j-1].x > tmp.x; j--)
			cross[j] = cross[j-1];

		cross[j] = tmp;
	}
}

/*
 * Most of the paths are small polygons with a handful of edges, the qsort()
 * call overhead dominates for these and an insertion sort is faster.
 */
static void sort_edges(struct edge *edges, size_t cnt)
{
	size_t i, j;

	if (cnt > 32) {
		qsort(edges, cnt, sizeof(struct edge), cmp_edges);
		return;
	}

	for (i = 1; i < cnt; i++) {
		struct edge tmp = edges[i];

		for (j = i; j && edges[j-1].ytop > tmp.ytop; j--)
			edges[j] = edges[j-1];

		edges[j] = tmp;
	}
}

/* Rounds a fixed point coordinate up to a whole pixel. */
static gp_coord fp_ceil(int64_t v)
{
	return (v + FP_ONE - 1) >> FP_BITS;
}

/*
 * Paints the pixels whose centers lie in the <xa, xb) interval.
 */
static void draw_span(const struct fill_ctx *ctx, gp_coord y,
                      int64_t xa, int64_t xb, gp_pixel pixel)
{
	gp_coord x0 = fp_ceil(xa - FP_HALF);
	gp_coord x1 = fp_ceil(xb - FP_HALF) - 1;

	if (x1 < x0)
		return;

	if (ctx->mode == PAINT_BLEND)
		gp_hline_blend_raw(ctx->pixmap, x0, x1, y, pixel);
	else
		gp_hline_raw(ctx->pixmap, x0, x1, y, pixel);
}

static void draw_spans(const struct fill_ctx *ctx, gp_coord y,
                       const struct crossing *cross, size_t cnt,
                       enum gp_fill_rule fill_rule, gp_pixel pixel)
{
	size_t i;
	int wind = 0;
	int64_t start = 0;

	if (fill_rule == GP_FILL_EVENODD) {
		for (i = 0; i + 1 < cnt; i += 2)
			draw_span(ctx, y, cross[i].x, cross[i+1].x, pixel);

		return;
	}

	for (i = 0; i < cnt; i++) {
		int prev = wind;

		wind += cross[i].dir;

		if (!prev && wind)
			start = cross[i].x;
		else if (prev && !wind)
			draw_span(ctx, y, start, cross[i].x, pixel);
	}
}

static void fill_path(const gp_path *path, const struct fill_ctx *ctx,
                      enum gp_fill_rule fill_rule, gp_pixel pixel)
{
	gp_pixmap *pixmap = ctx->pixmap;
	struct edge *edges;
	struct crossing *cross;
	size_t *act;
	size_t ecnt, act_cnt = 0, next = 0, i;
	int64_t ymin, ymax;
	gp_coord y, y_start, y_end;

	/* Each point starts at most one edge. */
	edges = malloc(gp_vec_len(path->pts) * sizeof(struct edge));
	cross = malloc(gp_vec_len(path->pts) * sizeof(struct crossing));
	act = malloc(gp_vec_len(path->pts) * sizeof(size_t));

	if (!edges || !cross || !act) {
		GP_WARN("Failed to allocate a path edge list");
		goto out;
	}

	ecnt = build_edges(path, ctx, edges);
	if (!ecnt)
		goto out;

	sort_edges(edges, ecnt);

	ymin = edges[0].ytop;
	ymax = edges[0].ybot;

	for (i = 1; i < ecnt; i++)
		ymax = GP_MAX(ymax, edges[i].ybot);

	/* The first and the last scanline whose center is inside. */
	y_start = GP_MAX(fp_ceil(ymin - FP_HALF), 0);
	y_end = GP_MIN(fp_ceil(ymax - FP_HALF) - 1, (gp_coord)pixmap->h - 1);

	for (y = y_start; y <= y_end; y++) {
		int64_t yc = ((int64_t)y << FP_BITS) + FP_HALF;
		size_t cnt = 0, keep = 0;

		while (next < ecnt && edges[next].ytop <= yc)
			act[act_cnt++] = next++;

		for (i = 0; i < act_cnt; i++) {
			struct edge *e = &edges[act[i]];

			/* The edge ends above this scanline, drop it. */
			if (e->ybot <= yc)
				continue;

			act[keep++] = act[i];

			cross[cnt].x = e->x + (((yc - e->ytop) * e->dxdy) >> FP_BITS);
			cross[cnt].dir = e->dir;
			cnt++;
		}

		act_cnt = keep;

		if (!cnt)
			continue;

		sort_crossings(cross, cnt);

		draw_spans(ctx, y, cross, cnt, fill_rule, pixel);
	}
out:
	free(edges);
	free(cross);
	free(act);
}

static int64_t off_to_fp(gp_coord off)
{
	return (int64_t)GP_MAX(GP_MIN(off, OFF_MAX), -OFF_MAX) << FP_BITS;
}

/*
 * A pattern pixel is a drawing instruction rather than a color -- it carries
 * its own alpha pattern and skips the pixels it does not cover, so it paints
 * itself and its bits must not be read as channels.
 *
 * It only exists where a pixel is at most four bits, which is the same gate
 * the drawing primitives use. Above that the pattern fields are ordinary color
 * bits: reading them there says "pattern" for nearly every color there is.
 */
static enum paint_mode paint_mode(const gp_pixmap *pixmap, gp_pixel pixel)
{
	const gp_pixel_type_desc *desc = gp_pixel_desc(pixmap->pixel_type);
	const gp_pixel_channel *alpha;
	unsigned int a, max;

	//TODO: add gp_pixel_can_pattern()
	if (desc->size <= 4 && gp_pixel_is_pattern(pixel))
		return PAINT_SOLID;

	alpha = gp_pixel_desc_channel_by_name(desc, 'A');
	if (!alpha)
		return PAINT_SOLID;

	max = (1u << alpha->size) - 1;
	a = (pixel >> alpha->offset) & max;

	if (!a)
		return PAINT_NONE;

	if (a == max)
		return PAINT_SOLID;

	return PAINT_BLEND;
}

static void fill_path_raw(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                          const gp_path *path, enum gp_fill_rule fill_rule,
                          gp_pixel pixel, int transform)
{
	struct fill_ctx ctx = {};

	GP_CHECK_PIXMAP(pixmap);

	if (!path || !gp_vec_len(path->pts))
		return;

	ctx.pixmap = pixmap;
	ctx.x_off = off_to_fp(x_off);
	ctx.y_off = off_to_fp(y_off);
	ctx.mode = paint_mode(pixmap, pixel);
	ctx.transform = transform;

	if (ctx.mode == PAINT_NONE)
		return;

	fill_path(path, &ctx, fill_rule, pixel);
}

void gp_fill_path(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                  const gp_path *path, enum gp_fill_rule fill_rule,
                  gp_pixel pixel)
{
	fill_path_raw(pixmap, x_off, y_off, path, fill_rule, pixel, 1);
}

void gp_fill_path_raw(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                      const gp_path *path, enum gp_fill_rule fill_rule,
                      gp_pixel pixel)
{
	fill_path_raw(pixmap, x_off, y_off, path, fill_rule, pixel, 0);
}

/*
 * Rounds a fixed point coordinate to the nearest pixel center.
 *
 * The path lives in the same space as the fill samples it, where the center
 * of the pixel i is at i + 0.5, while the line and circle primitives take the
 * pixel index. A line at y = 19.5 is the center of the row 19 and must be
 * drawn there, not rounded down to the row 20.
 */
static gp_coord fp_round(int64_t v)
{
	return v >> FP_BITS;
}

/*
 * An outline is traced one segment at a time, and a thick line has ends
 * perpendicular to its own direction. Where two segments meet at an angle the
 * two ends are perpendicular to different directions, so the outer side of the
 * turn is left with a wedge that neither of them covers.
 *
 * On a curve flattened into short segments that wedge is a pixel or two, and it
 * shows up as red specks inside a white stroke -- the rfeed.svg icon had ten of
 * them at 100 pixels and one hundred and eighty nine at 400, since the finer the
 * flattening the more joints there are to leak through.
 *
 * A disc of the line's own radius at the joint covers exactly that wedge, which
 * also makes the joins round. At these angles round and mitred are the same
 * thing; a real miter needs the outline built as one shape, which is what the
 * stroke wants anyway for the joints not to be drawn twice.
 */
static void stroke_joint(const gp_pixmap *pixmap, int64_t x, int64_t y,
                         gp_size r, gp_pixel pixel)
{
	if (!r)
		return;

	gp_fill_circle_raw((gp_pixmap *)pixmap, fp_round(x), fp_round(y), r,
	                   pixel);
}

/*
 * The free end of an open contour.
 *
 * A butt cap is what the thick line already draws, an end perpendicular to the
 * last segment, so there is nothing to add. A round cap is the same disc the
 * joints get. A square cap carries the line on for its own radius, which is
 * one more segment along the direction it was already going.
 */
static void stroke_cap(const struct fill_ctx *ctx, enum gp_line_cap cap,
                       int64_t x, int64_t y, int64_t px, int64_t py,
                       gp_size r, gp_pixel pixel)
{
	double dx = x - px, dy = y - py;
	double len = sqrt(dx * dx + dy * dy);

	if (!r || cap == GP_LINE_CAP_BUTT)
		return;

	if (cap == GP_LINE_CAP_ROUND) {
		stroke_joint(ctx->pixmap, x, y, r, pixel);
		return;
	}

	/* A degenerate segment says nothing about which way to carry on. */
	if (len < 1)
		return;

	dx = dx * r / len;
	dy = dy * r / len;

	gp_line_th_raw(ctx->pixmap, fp_round(x), fp_round(y),
	               fp_round(x) + lround(dx), fp_round(y) + lround(dy),
	               r, pixel);
}

/*
 * A miter that long is a spike, so it becomes a bevel instead. Four times the
 * line width is what SVG defaults to.
 */
#define MITER_LIMIT 4.00

/*
 * The corner two consecutive segments leave between them.
 *
 * A thick line has ends perpendicular to its own direction, so where the
 * outline turns, the outer side of the turn is a wedge that neither segment
 * covers: the corner (p1) and the two outer ends, r away from it along each
 * segment's own normal. A bevel is that triangle. A miter carries the two
 * outer edges on until they meet, which is the triangle plus the one out to
 * the meeting point. A round join is a disc, which covers the wedge whichever
 * way the outline turns and needs none of this.
 */
static void stroke_join(const struct fill_ctx *ctx, enum gp_line_join join,
                        int64_t x0, int64_t y0, int64_t x1, int64_t y1,
                        int64_t x2, int64_t y2, gp_size r, gp_pixel pixel)
{
	double ax = x1 - x0, ay = y1 - y0;
	double bx = x2 - x1, by = y2 - y1;
	double la = sqrt(ax * ax + ay * ay);
	double lb = sqrt(bx * bx + by * by);
	double cross, nax, nay, nbx, nby, mx, my, dot, len;
	gp_coord cx = fp_round(x1), cy = fp_round(y1);
	gp_coord xy[8];
	int mitered;

	if (!r || join == GP_LINE_JOIN_ROUND) {
		stroke_joint(ctx->pixmap, x1, y1, r, pixel);
		return;
	}

	if (la < 1 || lb < 1)
		return;

	ax /= la; ay /= la;
	bx /= lb; by /= lb;

	cross = ax * by - ay * bx;

	/* Straight on, or straight back: no corner to fill. */
	if (cross > -1e-9 && cross < 1e-9)
		return;

	/* The normals, pointing to the outer side of the turn. */
	nax = cross > 0 ? ay : -ay;
	nay = cross > 0 ? -ax : ax;
	nbx = cross > 0 ? by : -by;
	nby = cross > 0 ? -bx : bx;

	/* The bisector of the two normals, which both the miter and the
	 * bulge test below are measured along. */
	mx = nax + nbx;
	my = nay + nby;
	len = sqrt(mx * mx + my * my);

	/* Doubled straight back, so there is no outer side to speak of. */
	if (len < 1e-9)
		return;

	mx /= len;
	my /= len;

	/* The cosine of the half angle: the chord sits r * dot from here. */
	dot = mx * nax + my * nay;

	if (dot < 1e-9)
		return;

	/*
	 * A disc of the line radius is inside a mitered corner whatever the
	 * angle, since both of its outer edges are r away from here -- but not
	 * inside the bevel a miter past its limit falls back to. Against a
	 * bevel it bulges past the chord by r * (1 - dot), which is less than a
	 * pixel on the shallow turns a flattened curve is made of.
	 *
	 * Where it fits, draw it: the polygon alone leaves the odd pixel of the
	 * wedge uncovered once its vertices round to the same one, and that
	 * shows as the background leaking through the middle of the stroke.
	 */
	mitered = join == GP_LINE_JOIN_MITER && 1.00 / dot <= MITER_LIMIT;

	if (mitered || r * (1.00 - dot) < 1.00)
		stroke_joint(ctx->pixmap, x1, y1, r, pixel);

	xy[0] = cx;
	xy[1] = cy;
	/*
	 * The corners are offsets from the joint in whole pixels, as the line
	 * ends are, which gp_line_th_raw() measures from the pixel the joint
	 * is in. Offsetting first and rounding the sum would put them up to a
	 * pixel away from the ends they are meant to meet.
	 */
	xy[2] = cx + lround(nax * r);
	xy[3] = cy + lround(nay * r);
	xy[6] = cx + lround(nbx * r);
	xy[7] = cy + lround(nby * r);

	if (mitered) {
		xy[4] = cx + lround(mx * r / dot);
		xy[5] = cy + lround(my * r / dot);

		gp_fill_polygon_raw(ctx->pixmap, 0, 0, 4, xy, pixel);
		return;
	}

	/* A bevel, and what a miter falls back to past its limit. */
	xy[4] = xy[6];
	xy[5] = xy[7];

	gp_fill_polygon_raw(ctx->pixmap, 0, 0, 3, xy, pixel);
}

static void stroke_path(const gp_path *path, const struct fill_ctx *ctx,
                        gp_size r, enum gp_line_cap cap,
                        enum gp_line_join join, gp_pixel pixel)
{
	size_t i, j;

	for (i = 0; i < gp_vec_len(path->cnts); i++) {
		const struct contour *c = &path->cnts[i];
		int64_t fx = 0, fy = 0, sx = 0, sy = 0;
		size_t segs;

		if (c->len < 2)
			continue;

		segs = c->closed ? c->len : c->len - 1;

		for (j = 0; j < segs; j++) {
			const struct pt *p0 = &path->pts[c->start + j];
			const struct pt *p1 = &path->pts[c->start + (j+1) % c->len];
			int64_t x0 = p0->x, y0 = p0->y;
			int64_t x1 = p1->x, y1 = p1->y;

			map_pt(ctx, &x0, &y0);
			map_pt(ctx, &x1, &y1);

			gp_line_th_raw(ctx->pixmap,
			               fp_round(x0), fp_round(y0),
			               fp_round(x1), fp_round(y1), r, pixel);

			/*
			 * Every segment end but the last one of an open
			 * contour, which is where a cap belongs instead. The
			 * segment that follows says which way the outline
			 * turns, so the corner is filled from all three
			 * points.
			 */
			if (j + 1 < segs || c->closed) {
				const struct pt *p2 =
					&path->pts[c->start + (j+2) % c->len];
				int64_t x2 = p2->x, y2 = p2->y;

				map_pt(ctx, &x2, &y2);

				stroke_join(ctx, join, x0, y0, x1, y1, x2, y2,
				            r, pixel);
			}

			/* The two ends, and what they point away from. */
			if (!j) {
				fx = x0; fy = y0;
				sx = x1; sy = y1;
			}

			if (j + 1 == segs && !c->closed) {
				stroke_cap(ctx, cap, fx, fy, sx, sy, r, pixel);
				stroke_cap(ctx, cap, x1, y1, x0, y0, r, pixel);
			}
		}
	}
}

static void stroke_path_raw(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                            const gp_path *path, gp_size r, enum gp_line_cap cap,
                            enum gp_line_join join, gp_pixel pixel, int transform)
{
	struct fill_ctx ctx = {};

	GP_CHECK_PIXMAP(pixmap);

	if (!path || !gp_vec_len(path->pts))
		return;

	ctx.pixmap = pixmap;
	ctx.x_off = off_to_fp(x_off);
	ctx.y_off = off_to_fp(y_off);
	ctx.mode = paint_mode(pixmap, pixel);
	ctx.transform = transform;

	if (ctx.mode == PAINT_NONE)
		return;

	stroke_path(path, &ctx, r, cap, join, pixel);
}


void gp_stroke_path_raw(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                        const gp_path *path, gp_size r, enum gp_line_cap cap,
                        enum gp_line_join join, gp_pixel pixel)
{
	return stroke_path_raw(pixmap, x_off, y_off, path, r, cap, join, pixel, 0);
}

void gp_stroke_path(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                    const gp_path *path, gp_size r, enum gp_line_cap cap,
                    enum gp_line_join join, gp_pixel pixel)
{
	return stroke_path_raw(pixmap, x_off, y_off, path, r, cap, join, pixel, 1);
}
