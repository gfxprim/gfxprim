// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * The fill paints a pixel if and only if its center is inside of the path, so
 * all the expected patterns below can be computed by hand: a shape from 1.0 to
 * 4.0 covers the centers 1.5, 2.5 and 3.5 and paints three pixels.
 */

#include <math.h>
#include <string.h>

#include <core/gp_pixmap.h>
#include <gfx/gp_path.h>

#include "tst_test.h"

#include "common.h"

struct testcase {
	/* builds the path to be filled */
	void (*build)(gp_path *path);

	enum gp_fill_rule fill_rule;

	/* mirrors the pixmap horizontally, exercises gp_fill_path() transformations */
	int x_swap;

	/* strokes the path with this radius plus one instead of filling it */
	gp_size stroke;

	/* expected result */
	gp_size w, h;
	const char pixmap[];
};

static int test_fill_path(struct testcase *t)
{
	gp_pixmap *c;
	gp_path *path;
	int err;

	c = pixmap_alloc_canary(t->w, t->h, GP_PIXEL_G8);

	if (!c) {
		tst_err("Failed to allocate pixmap");
		return TST_UNTESTED;
	}

	/* zero the pixels buffer */
	memset(c->pixels, 0, c->w * c->h);

	c->x_swap = t->x_swap;

	path = gp_path_new();

	if (!path) {
		tst_err("Failed to allocate path");
		return TST_UNTESTED;
	}

	t->build(path);

	if (t->stroke)
		gp_stroke_path(c, 0, 0, path, t->stroke - 1, GP_LINE_CAP_BUTT,
		               GP_LINE_JOIN_MITER, 1);
	else
		gp_fill_path(c, 0, 0, path, t->fill_rule, 1);

	gp_path_free(path);

	err = compare_buffers(t->pixmap, c) || check_canary(c);

	if (err) {
		tst_msg("Patterns are different");
		return TST_FAILED;
	}

	return TST_PASSED;
}

static void rect(gp_path *path, float x0, float y0, float x1, float y1)
{
	gp_path_move_to(path, x0, y0);
	gp_path_line_to(path, x1, y0);
	gp_path_line_to(path, x1, y1);
	gp_path_line_to(path, x0, y1);
}

static void rect_ccw(gp_path *path, float x0, float y0, float x1, float y1)
{
	gp_path_move_to(path, x0, y0);
	gp_path_line_to(path, x0, y1);
	gp_path_line_to(path, x1, y1);
	gp_path_line_to(path, x1, y0);
}

static void build_square(gp_path *path)
{
	rect(path, 1, 1, 4, 4);
}

struct testcase testcase_square = {
	.build = build_square,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 1, 1, 0,
		0, 1, 1, 1, 0,
		0, 1, 1, 1, 0,
		0, 0, 0, 0, 0,
	}
};

/*
 * The corners sit exactly on the pixel centers. The top left one is inside,
 * the bottom right one is not, which is what makes two shapes that share an
 * edge fit together without a gap or an overlap.
 */
static void build_square_half_px(gp_path *path)
{
	rect(path, 1.5, 1.5, 3.5, 3.5);
}

struct testcase testcase_square_half_px = {
	.build = build_square_half_px,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 1, 0, 0,
		0, 1, 1, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
	}
};

/* Two rectangles that share the edge at x = 3, there must be no seam. */
static void build_abutting(gp_path *path)
{
	rect(path, 1, 1, 3, 4);
	rect(path, 3, 1, 5, 4);
}

struct testcase testcase_abutting = {
	.build = build_abutting,
	.w = 6,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0, 0,
		0, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 0,
		0, 0, 0, 0, 0, 0,
	}
};

/*
 * Two contours that wind the same way. The winding number inside the inner one
 * is two, so the non-zero rule fills it solid while the even-odd rule cuts a
 * hole. This is the difference the SVG fill-rule property is about.
 */
static void build_concentric(gp_path *path)
{
	rect(path, 0, 0, 7, 7);
	rect(path, 2, 2, 5, 5);
}

struct testcase testcase_concentric_nonzero = {
	.build = build_concentric,
	.fill_rule = GP_FILL_NONZERO,
	.w = 7,
	.h = 7,
	.pixmap = {
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
	}
};

struct testcase testcase_concentric_evenodd = {
	.build = build_concentric,
	.fill_rule = GP_FILL_EVENODD,
	.w = 7,
	.h = 7,
	.pixmap = {
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 0, 0, 0, 1, 1,
		1, 1, 0, 0, 0, 1, 1,
		1, 1, 0, 0, 0, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
	}
};

/* The inner contour runs the other way, so it's a hole under both rules. */
static void build_concentric_hole(gp_path *path)
{
	rect(path, 0, 0, 7, 7);
	rect_ccw(path, 2, 2, 5, 5);
}

struct testcase testcase_concentric_hole = {
	.build = build_concentric_hole,
	.fill_rule = GP_FILL_NONZERO,
	.w = 7,
	.h = 7,
	.pixmap = {
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 0, 0, 0, 1, 1,
		1, 1, 0, 0, 0, 1, 1,
		1, 1, 0, 0, 0, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1,
	}
};

static void build_triangle(gp_path *path)
{
	gp_path_move_to(path, 3.5, 1);
	gp_path_line_to(path, 6, 6);
	gp_path_line_to(path, 1, 6);
}

struct testcase testcase_triangle = {
	.build = build_triangle,
	.w = 7,
	.h = 7,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 1, 0, 0, 0,
		0, 0, 0, 1, 0, 0, 0,
		0, 0, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 0,
		0, 0, 0, 0, 0, 0, 0,
	}
};

/*
 * A circle out of the four cubic segments everyone draws it with. Each
 * scanline here matches the analytic circle, i.e. the flattening is well
 * inside of a half of a pixel.
 */
static void build_circle(gp_path *path)
{
	float cx = 6, cy = 6, r = 5;
	float k = 0.5522847f * r;

	gp_path_move_to(path, cx, cy - r);
	gp_path_curve_to(path, cx + k, cy - r, cx + r, cy - k, cx + r, cy);
	gp_path_curve_to(path, cx + r, cy + k, cx + k, cy + r, cx, cy + r);
	gp_path_curve_to(path, cx - k, cy + r, cx - r, cy + k, cx - r, cy);
	gp_path_curve_to(path, cx - r, cy - k, cx - k, cy - r, cx, cy - r);
}

struct testcase testcase_circle = {
	.build = build_circle,
	.w = 12,
	.h = 12,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

/* A quadratic curve ends up as a cubic one, here a straight line. */
static void build_quad(gp_path *path)
{
	gp_path_move_to(path, 1, 1);
	gp_path_quad_to(path, 2.5, 2.5, 4, 4);
	gp_path_line_to(path, 1, 4);
}

struct testcase testcase_quad = {
	.build = build_quad,
	.w = 6,
	.h = 6,
	.pixmap = {
		0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0,
		0, 1, 0, 0, 0, 0,
		0, 1, 1, 0, 0, 0,
		0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0,
	}
};

/* The path hangs off of the pixmap on every side, the canary must survive. */
static void build_oversized(gp_path *path)
{
	rect(path, -100, -100, 100, 100);
}

struct testcase testcase_oversized = {
	.build = build_oversized,
	.w = 5,
	.h = 5,
	.pixmap = {
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
	}
};

/*
 * A NaN has no sane clamp, so it becomes a zero. Here that collapses every
 * point of the rectangle into a single one and the curve into a line back to
 * the origin, neither of which encloses an area.
 */
static void build_nan(gp_path *path)
{
	rect(path, NAN, NAN, NAN, NAN);

	gp_path_move_to(path, 1, 1);
	gp_path_curve_to(path, NAN, NAN, NAN, NAN, NAN, NAN);
}

struct testcase testcase_nan = {
	.build = build_nan,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
	}
};

/*
 * An infinity is clamped to a coordinate far outside of any pixmap, i.e. an
 * infinite rectangle covers everything rather than overflowing anything.
 */
static void build_inf(gp_path *path)
{
	rect(path, -INFINITY, -INFINITY, INFINITY, INFINITY);
}

struct testcase testcase_inf = {
	.build = build_inf,
	.w = 5,
	.h = 5,
	.pixmap = {
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
		1, 1, 1, 1, 1,
	}
};

/* Nothing that encloses an area, nothing painted. */
static void build_degenerate(gp_path *path)
{
	gp_path_move_to(path, 1, 1);

	gp_path_move_to(path, 2, 2);
	gp_path_line_to(path, 4, 4);

	gp_path_move_to(path, 3, 1);
	gp_path_line_to(path, 3, 1);
}

struct testcase testcase_degenerate = {
	.build = build_degenerate,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
	}
};

/*
 * A rectangle over the pixels 1 and 2 mirrored into the pixels 2 and 3, i.e.
 * the same mapping GP_TRANSFORM_X() does on a pixel index.
 */
static void build_swapped(gp_path *path)
{
	rect(path, 1, 1, 3, 4);
}

struct testcase testcase_x_swap = {
	.build = build_swapped,
	.x_swap = 1,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 0, 1, 1, 0,
		0, 0, 1, 1, 0,
		0, 0, 1, 1, 0,
		0, 0, 0, 0, 0,
	}
};

/*
 * The stroke lives in the same space as the fill: y = 2.5 is the center of
 * the row 2, and a hair line drawn there paints the row 2, from the pixel
 * whose center is at 0.5 to the one at 3.5.
 */
static void build_stroke_center(gp_path *path)
{
	gp_path_move_to(path, 0.5, 2.5);
	gp_path_line_to(path, 3.5, 2.5);
}

struct testcase testcase_stroke_center = {
	.build = build_stroke_center,
	.stroke = 1,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		1, 1, 1, 1, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
	}
};

/* A vertical line of radius 1 along x = 2.5 covers the columns 1 to 3. */
static void build_stroke_thick(gp_path *path)
{
	gp_path_move_to(path, 2.5, 1.5);
	gp_path_line_to(path, 2.5, 3.5);
}

struct testcase testcase_stroke_thick = {
	.build = build_stroke_thick,
	.stroke = 2,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 1, 1, 0,
		0, 1, 1, 1, 0,
		0, 1, 1, 1, 0,
		0, 0, 0, 0, 0,
	}
};

/* The centers 0.5 to 2.5 mirror to 4.5 to 2.5, i.e. the pixels 4 to 2. */
static void build_stroke_swapped(gp_path *path)
{
	gp_path_move_to(path, 0.5, 1.5);
	gp_path_line_to(path, 2.5, 1.5);
}

struct testcase testcase_stroke_x_swap = {
	.build = build_stroke_swapped,
	.stroke = 1,
	.x_swap = 1,
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 0, 1, 1, 1,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
	}
};


/*
 * An arc is the one path element whose four variants are easy to get backwards.
 * A circle out of two half arcs comes out round and matches the analytic
 * circle, and the four flag combinations below all differ: the sweep decides
 * which side of the chord the arc bulges to, the large arc flag decides whether
 * we take the short way round or the long one.
 */
static void build_arc_circle(gp_path *path)
{
	gp_path_move_to(path, 1, 5);
	gp_path_arc_to(path, 4, 4, 0, 0, 1, 9, 5);
	gp_path_arc_to(path, 4, 4, 0, 0, 1, 1, 5);
}

struct testcase testcase_arc_circle = {
	.build = build_arc_circle,
	.w = 11,
	.h = 11,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

static void build_arc_00(gp_path *path)
{
	gp_path_move_to(path, 3, 7);
	gp_path_arc_to(path, 5, 5, 0, 0, 0, 11, 7);
}

struct testcase testcase_arc_00 = {
	.build = build_arc_00,
	.w = 14,
	.h = 14,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

static void build_arc_01(gp_path *path)
{
	gp_path_move_to(path, 3, 7);
	gp_path_arc_to(path, 5, 5, 0, 0, 1, 11, 7);
}

struct testcase testcase_arc_01 = {
	.build = build_arc_01,
	.w = 14,
	.h = 14,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

static void build_arc_10(gp_path *path)
{
	gp_path_move_to(path, 3, 7);
	gp_path_arc_to(path, 5, 5, 0, 1, 0, 11, 7);
}

struct testcase testcase_arc_10 = {
	.build = build_arc_10,
	.w = 14,
	.h = 14,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
	}
};

static void build_arc_11(gp_path *path)
{
	gp_path_move_to(path, 3, 7);
	gp_path_arc_to(path, 5, 5, 0, 1, 1, 11, 7);
}

struct testcase testcase_arc_11 = {
	.build = build_arc_11,
	.w = 14,
	.h = 14,
	.pixmap = {
		0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

/* A radius of zero has no arc in it, it degrades into a straight line. */
static void build_arc_degenerate(gp_path *path)
{
	gp_path_move_to(path, 1, 1);
	gp_path_arc_to(path, 0, 0, 0, 0, 0, 10, 1);
	gp_path_line_to(path, 10, 4);
	gp_path_line_to(path, 1, 4);
}

struct testcase testcase_arc_degenerate = {
	.build = build_arc_degenerate,
	.w = 12,
	.h = 6,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

const struct tst_suite tst_suite = {
	.suite_name = "FillPath Testsuite",
	.tests = {
		{.name = "Square",
		 .tst_fn = test_fill_path,
		 .data = &testcase_square},

		{.name = "Square on pixel centers",
		 .tst_fn = test_fill_path,
		 .data = &testcase_square_half_px},

		{.name = "Abutting rectangles",
		 .tst_fn = test_fill_path,
		 .data = &testcase_abutting},

		{.name = "Concentric contours nonzero",
		 .tst_fn = test_fill_path,
		 .data = &testcase_concentric_nonzero},

		{.name = "Concentric contours evenodd",
		 .tst_fn = test_fill_path,
		 .data = &testcase_concentric_evenodd},

		{.name = "Contour with a hole",
		 .tst_fn = test_fill_path,
		 .data = &testcase_concentric_hole},

		{.name = "Triangle",
		 .tst_fn = test_fill_path,
		 .data = &testcase_triangle},

		{.name = "Circle out of bezier curves",
		 .tst_fn = test_fill_path,
		 .data = &testcase_circle},

		{.name = "Quadratic curve",
		 .tst_fn = test_fill_path,
		 .data = &testcase_quad},

		{.name = "Path larger than the pixmap",
		 .tst_fn = test_fill_path,
		 .data = &testcase_oversized},

		{.name = "Path with NaN coordinates",
		 .tst_fn = test_fill_path,
		 .data = &testcase_nan},

		{.name = "Path with infinite coordinates",
		 .tst_fn = test_fill_path,
		 .data = &testcase_inf},

		{.name = "Path without an area",
		 .tst_fn = test_fill_path,
		 .data = &testcase_degenerate},


		{.name = "Circle from two arcs",
		 .tst_fn = test_fill_path,
		 .data = &testcase_arc_circle},

		{.name = "Arc small, sweep 0",
		 .tst_fn = test_fill_path,
		 .data = &testcase_arc_00},

		{.name = "Arc small, sweep 1",
		 .tst_fn = test_fill_path,
		 .data = &testcase_arc_01},

		{.name = "Arc large, sweep 0",
		 .tst_fn = test_fill_path,
		 .data = &testcase_arc_10},

		{.name = "Arc large, sweep 1",
		 .tst_fn = test_fill_path,
		 .data = &testcase_arc_11},

		{.name = "Arc with a zero radius",
		 .tst_fn = test_fill_path,
		 .data = &testcase_arc_degenerate},

		{.name = "Mirrored pixmap",
		 .tst_fn = test_fill_path,
		 .data = &testcase_x_swap},

		{.name = "Stroke on the pixel centers",
		 .tst_fn = test_fill_path,
		 .data = &testcase_stroke_center},

		{.name = "Thick stroke on the pixel centers",
		 .tst_fn = test_fill_path,
		 .data = &testcase_stroke_thick},

		{.name = "Stroke into a mirrored pixmap",
		 .tst_fn = test_fill_path,
		 .data = &testcase_stroke_x_swap},

		{.name = NULL}
	}
};
