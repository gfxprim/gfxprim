// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * A fill writes the pixel value as it is, which is right for an opaque color
 * and wrong for anything else: a translucent shape replaced what it was drawn
 * over instead of showing through it, and a fully transparent one cleared it.
 *
 * The second one is not a cosmetic difference. Inkscape shades a shape by
 * drawing the same outline again on top of it, filled with a gradient that
 * runs to stop-opacity:0; approximated by a single color that is the
 * transparent end, it punched the shape out of the drawing. That is what the
 * car in demos/spiv/svg-files/car.svg lost its tires to.
 *
 * So: paint a shape, paint another over it, and check what the pixels ended up
 * as. The numbers are the source-over ones and can be worked out by hand --
 * half of 0xff over an opaque black is 0x80, and the alpha of an opaque
 * destination stays opaque whatever is painted onto it.
 */

#include <string.h>

#include <core/gp_pixmap.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_convert.h>
#include <gfx/gp_path.h>

#include "tst_test.h"

#define W 8
#define H 4

struct testcase {
	gp_pixel_type ptype;

	/* painted first, then this one over it */
	uint32_t under;
	uint32_t over;

	/* what a pixel of the overlap has to be, as r, g, b, a */
	uint32_t res;
};

#define RGBA(r, g, b, a) (((r) << 24) | ((g) << 16) | ((b) << 8) | (a))

static void fill_area(gp_pixmap *pixmap, gp_pixel pixel)
{
	gp_path *path = gp_path_new();

	if (!path)
		return;

	gp_path_move_to(path, 1, 1);
	gp_path_line_to(path, W - 1, 1);
	gp_path_line_to(path, W - 1, H - 1);
	gp_path_line_to(path, 1, H - 1);

	gp_fill_path(pixmap, 0, 0, path, GP_FILL_NONZERO, pixel);

	gp_path_free(path);
}

static gp_pixel to_pixel(gp_pixmap *pixmap, uint32_t rgba)
{
	return gp_rgba_to_pixmap_pixel(rgba >> 24, (rgba >> 16) & 0xff,
	                               (rgba >> 8) & 0xff, rgba & 0xff,
	                               pixmap);
}

static int test_blend(struct testcase *t)
{
	gp_pixmap *c = gp_pixmap_alloc(W, H, t->ptype);
	gp_pixel got, want;

	if (!c) {
		tst_err("Failed to allocate pixmap");
		return TST_UNTESTED;
	}

	memset(c->pixels, 0, c->bytes_per_row * H);

	fill_area(c, to_pixel(c, t->under));
	fill_area(c, to_pixel(c, t->over));

	got = gp_getpixel(c, 2, 2);
	want = to_pixel(c, t->res);

	if (got != want) {
		tst_msg("Pixel is %08x, expected %08x",
		        (unsigned int)got, (unsigned int)want);
		gp_pixmap_free(c);
		return TST_FAILED;
	}

	gp_pixmap_free(c);

	return TST_PASSED;
}

/*
 * A fully transparent fill must leave what is under it alone. Painted over an
 * empty canvas it must also leave it empty rather than stamp its color in with
 * a zero alpha.
 */
static struct testcase tc_clear_over_black = {
	GP_PIXEL_RGBA8888, RGBA(0, 0, 0, 0xff), RGBA(0x44, 0x3c, 0x30, 0),
	RGBA(0, 0, 0, 0xff)
};

static struct testcase tc_clear_over_nothing = {
	GP_PIXEL_RGBA8888, RGBA(0, 0, 0, 0), RGBA(0x44, 0x3c, 0x30, 0),
	RGBA(0, 0, 0, 0)
};

/* Half of a full red over an opaque black is half a red, still opaque. */
static struct testcase tc_half_over_black = {
	GP_PIXEL_RGBA8888, RGBA(0, 0, 0, 0xff), RGBA(0xff, 0, 0, 0x80),
	RGBA(0x80, 0, 0, 0xff)
};

/*
 * The same onto an empty canvas keeps its own alpha and its own color: there
 * is nothing to show through it, so nothing dilutes it.
 */
static struct testcase tc_half_over_nothing = {
	GP_PIXEL_RGBA8888, RGBA(0, 0, 0, 0), RGBA(0xff, 0, 0, 0x80),
	RGBA(0xff, 0, 0, 0x80)
};

/* An opaque fill still replaces, whatever is under it. */
static struct testcase tc_opaque_over_black = {
	GP_PIXEL_RGBA8888, RGBA(0, 0, 0, 0xff), RGBA(0, 0xff, 0, 0xff),
	RGBA(0, 0xff, 0, 0xff)
};

/*
 * A pixel type with no alpha channel has no translucency to blend: the fill
 * writes what it is given, as it always has.
 */
static struct testcase tc_rgb888 = {
	GP_PIXEL_RGB888, RGBA(0, 0, 0, 0xff), RGBA(0x44, 0x3c, 0x30, 0),
	RGBA(0x44, 0x3c, 0x30, 0xff)
};

/* A gray with an alpha channel of its own blends exactly the same way. */
static struct testcase tc_ga88 = {
	GP_PIXEL_GA88, RGBA(0, 0, 0, 0xff), RGBA(0xff, 0xff, 0xff, 0x80),
	RGBA(0x80, 0x80, 0x80, 0xff)
};

const struct tst_suite tst_suite = {
	.suite_name = "Path fill blending",
	.tests = {
		{.name = "Transparent over black RGBA8888",
		 .tst_fn = test_blend, .data = &tc_clear_over_black},

		{.name = "Transparent over nothing RGBA8888",
		 .tst_fn = test_blend, .data = &tc_clear_over_nothing},

		{.name = "Half over black RGBA8888",
		 .tst_fn = test_blend, .data = &tc_half_over_black},

		{.name = "Half over nothing RGBA8888",
		 .tst_fn = test_blend, .data = &tc_half_over_nothing},

		{.name = "Opaque over black RGBA8888",
		 .tst_fn = test_blend, .data = &tc_opaque_over_black},

		{.name = "Transparent over black RGB888",
		 .tst_fn = test_blend, .data = &tc_rgb888},

		{.name = "Half over black GA88",
		 .tst_fn = test_blend, .data = &tc_ga88},

		{.name = NULL}
	}
};
