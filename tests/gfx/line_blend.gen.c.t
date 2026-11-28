@ include source.t
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * gp_hline_blend_raw() and gp_vline_blend_raw() composite the pixel over each
 * pixel of the line, are a plain line for an opaque pixel or a pixel type
 * without alpha, draw nothing for a fully transparent one and leave everything
 * off the line alone, clipping included.
 *
 * gp_hline_blend() and gp_vline_blend() transform the coordinates first, with
 * the axes swapped a horizontal line is a vertical one and the other way.
 */

#include <string.h>

#include <core/gp_pixmap.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_convert.h>
#include <core/gp_fill.h>
#include <core/gp_blend_pixel.gen.h>
#include <core/gp_pattern_fill.h>
#include <gfx/gp_hline.h>
#include <gfx/gp_vline.h>

#include "tst_test.h"

#define S 13

/* The row of a horizontal line, the column of a vertical one. */
#define AT 1

struct testcase {
	gp_pixel_type ptype;
	/* the line, may reach past the pixmap and may run backwards */
	gp_coord a0, a1;
	/* r, g, b, a of the pixel blended over */
	uint8_t r, g, b, a;
	/* a pattern pixel instead, for the types that have them */
	int pattern;
};

/* A destination that has every alpha and a bit of color in it. */
static gp_pixel dst_pixel(gp_pixmap *pixmap, gp_coord x, gp_coord y)
{
	uint8_t v = (x * 37 + y * 101) & 0xff;

	return gp_rgba_to_pixmap_pixel(v, 0xff - v, v ^ 0x5a,
	                               (x * 59 + y * 23) & 0xff, pixmap);
}

static gp_pixmap *alloc_dst(gp_pixel_type ptype)
{
	gp_pixmap *pixmap = gp_pixmap_alloc(S, S, ptype);
	gp_coord x, y;

	if (!pixmap)
		return NULL;

	for (y = 0; y < S; y++) {
		for (x = 0; x < S; x++)
			gp_putpixel_raw(pixmap, x, y, dst_pixel(pixmap, x, y));
	}

	return pixmap;
}

static gp_pixel test_pixel(struct testcase *t, gp_pixmap *pixmap)
{
	if (t->pattern) {
		return gp_pixel_pattern_alpha(0xf, 0, GP_PIXEL_PATTERN_50,
		                              GP_PIXEL_PATTERN_DOTS_25);
	}

	return gp_rgba_to_pixmap_pixel(t->r, t->g, t->b, t->a, pixmap);
}

static int compare(gp_pixmap *got, gp_pixmap *want)
{
	gp_coord x, y;

	for (y = 0; y < S; y++) {
		for (x = 0; x < S; x++) {
			gp_pixel g = gp_getpixel_raw(got, x, y);
			gp_pixel w = gp_getpixel_raw(want, x, y);

			if (g != w) {
				tst_msg("Pixel %i,%i is %08x, expected %08x",
				        x, y, (unsigned int)g, (unsigned int)w);
				return TST_FAILED;
			}
		}
	}

	return TST_PASSED;
}

/*
 * What a line has to be: a plain line for a pattern or for a pixel type
 * without alpha, otherwise a blend pixel by pixel.
 */
static int is_plain(struct testcase *t)
{
	return t->pattern || !gp_pixel_has_flags(t->ptype, GP_PIXEL_HAS_ALPHA);
}

static void blend_at(struct testcase *t, gp_pixmap *want, gp_coord x,
                     gp_coord y, gp_pixel pixel)
{
	gp_pixel dst = gp_getpixel_raw(want, x, y);

	gp_putpixel_raw(want, x, y, gp_blend_pixel(pixel, dst, t->ptype));
}

static void expected_hline(struct testcase *t, gp_pixmap *want, gp_pixel pixel)
{
	gp_coord x, x0 = GP_MIN(t->a0, t->a1), x1 = GP_MAX(t->a0, t->a1);

	if (is_plain(t)) {
		gp_hline_raw(want, t->a0, t->a1, AT, pixel);
		return;
	}

	for (x = GP_MAX(x0, 0); x <= GP_MIN(x1, S - 1); x++)
		blend_at(t, want, x, AT, pixel);
}

static void expected_vline(struct testcase *t, gp_pixmap *want, gp_pixel pixel)
{
	gp_coord y, y0 = GP_MIN(t->a0, t->a1), y1 = GP_MAX(t->a0, t->a1);

	if (is_plain(t)) {
		gp_vline_raw(want, AT, t->a0, t->a1, pixel);
		return;
	}

	for (y = GP_MAX(y0, 0); y <= GP_MIN(y1, S - 1); y++)
		blend_at(t, want, AT, y, pixel);
}

/*
 * Allocates the pixmap to draw into and the one to draw what it should look
 * like, both filled with the same destination, and the pixel to draw.
 */
static int prep(struct testcase *t, gp_pixmap **got, gp_pixmap **want,
                gp_pixel *pixel)
{
	*got = alloc_dst(t->ptype);
	*want = alloc_dst(t->ptype);

	if (!*got || !*want) {
		tst_err("Failed to allocate pixmap");
		gp_pixmap_free(*got);
		gp_pixmap_free(*want);
		return 1;
	}

	*pixel = test_pixel(t, *got);

	return 0;
}

static int finish(gp_pixmap *got, gp_pixmap *want)
{
	int ret = compare(got, want);

	gp_pixmap_free(got);
	gp_pixmap_free(want);

	return ret;
}

static int test_hline_blend(struct testcase *t)
{
	gp_pixmap *got, *want;
	gp_pixel pixel;

	if (prep(t, &got, &want, &pixel))
		return TST_UNTESTED;

	gp_hline_blend_raw(got, t->a0, t->a1, AT, pixel);
	expected_hline(t, want, pixel);

	return finish(got, want);
}

static int test_vline_blend(struct testcase *t)
{
	gp_pixmap *got, *want;
	gp_pixel pixel;

	if (prep(t, &got, &want, &pixel))
		return TST_UNTESTED;

	gp_vline_blend_raw(got, AT, t->a0, t->a1, pixel);
	expected_vline(t, want, pixel);

	return finish(got, want);
}

/*
 * The transformed variants against the raw ones at the transformed
 * coordinates. With the axes swapped a horizontal line is a vertical one and
 * the other way around.
 */
static int test_hline_swap(struct testcase *t)
{
	gp_pixmap *got, *want;
	gp_pixel pixel;

	if (prep(t, &got, &want, &pixel))
		return TST_UNTESTED;

	got->axes_swap = 1;

	gp_hline_blend(got, t->a0, t->a1, AT, pixel);
	gp_vline_blend_raw(want, AT, t->a0, t->a1, pixel);

	return finish(got, want);
}

static int test_vline_swap(struct testcase *t)
{
	gp_pixmap *got, *want;
	gp_pixel pixel;

	if (prep(t, &got, &want, &pixel))
		return TST_UNTESTED;

	got->axes_swap = 1;

	gp_vline_blend(got, AT, t->a0, t->a1, pixel);
	gp_hline_blend_raw(want, t->a0, t->a1, AT, pixel);

	return finish(got, want);
}

/* With both axes mirrored a line is mirrored around the pixmap center. */
static int test_hline_mirror(struct testcase *t)
{
	gp_pixmap *got, *want;
	gp_pixel pixel;

	if (prep(t, &got, &want, &pixel))
		return TST_UNTESTED;

	got->x_swap = 1;
	got->y_swap = 1;

	gp_hline_blend(got, t->a0, t->a1, AT, pixel);
	gp_hline_blend_raw(want, S - 1 - t->a0, S - 1 - t->a1, S - 1 - AT, pixel);

	return finish(got, want);
}

static int test_vline_mirror(struct testcase *t)
{
	gp_pixmap *got, *want;
	gp_pixel pixel;

	if (prep(t, &got, &want, &pixel))
		return TST_UNTESTED;

	got->x_swap = 1;
	got->y_swap = 1;

	gp_vline_blend(got, AT, t->a0, t->a1, pixel);
	gp_vline_blend_raw(want, S - 1 - AT, S - 1 - t->a0, S - 1 - t->a1, pixel);

	return finish(got, want);
}

/* Known values, so that the blend itself is checked too. */
static int test_half_over_black(void)
{
	gp_pixmap *c = gp_pixmap_alloc(S, S, GP_PIXEL_RGBA8888);
	gp_pixel src, got_h, got_v, want;
	int ret = TST_PASSED;

	if (!c) {
		tst_err("Failed to allocate pixmap");
		return TST_UNTESTED;
	}

	gp_fill(c, gp_rgba_to_pixmap_pixel(0, 0, 0, 0xff, c));

	src = gp_rgba_to_pixmap_pixel(0xff, 0, 0, 0x80, c);
	gp_hline_blend_raw(c, 2, 5, 1, src);
	gp_vline_blend_raw(c, 8, 2, 5, src);

	got_h = gp_getpixel_raw(c, 3, 1);
	got_v = gp_getpixel_raw(c, 8, 3);
	want = gp_rgba_to_pixmap_pixel(0x80, 0, 0, 0xff, c);

	if (got_h != want || got_v != want) {
		tst_msg("Pixels are %08x %08x, expected %08x",
		        (unsigned int)got_h, (unsigned int)got_v,
		        (unsigned int)want);
		ret = TST_FAILED;
	}

	gp_pixmap_free(c);
	return ret;
}

@ # The name, the description, the pixel type, the line from a0 to a1, which
@ # may reach past the pixmap and may run backwards, and the r, g, b, a of the
@ # pixel blended over or 'pattern' for a pattern pixel.
@ cases = [
@     ['rgba_half', 'Half RGBA8888', 'RGBA8888', 2, 9, [0xff, 0x40, 0x00, 0x80]],
@     ['rgba_low', 'Almost transparent RGBA8888', 'RGBA8888', 2, 9, [0x10, 0x80, 0xf0, 0x01]],
@     ['rgba_clear', 'Transparent RGBA8888', 'RGBA8888', 2, 9, [0xff, 0xff, 0xff, 0x00]],
@     ['rgba_opaque', 'Opaque RGBA8888', 'RGBA8888', 2, 9, [0x12, 0x34, 0x56, 0xff]],
@     ['rgba_clip', 'Clipped RGBA8888', 'RGBA8888', -5, 20, [0xff, 0x40, 0x00, 0x80]],
@     ['rgba_back', 'Backwards RGBA8888', 'RGBA8888', 9, 2, [0xff, 0x40, 0x00, 0x80]],
@     ['rgba_out', 'Off pixmap RGBA8888', 'RGBA8888', 20, 30, [0xff, 0x40, 0x00, 0x80]],
@     ['ga88_half', 'Half GA88', 'GA88', 1, 11, [0xc0, 0xc0, 0xc0, 0x80]],
@     ['ga44_half', 'Half GA44', 'GA44', 1, 11, [0xc0, 0xc0, 0xc0, 0x80]],
@     ['ga22_third', 'Third GA22_UB', 'GA22_UB', 1, 11, [0xff, 0xff, 0xff, 0x55]],
@     ['ga22_clip', 'Clipped GA22_UB', 'GA22_UB', -3, 7, [0x00, 0x00, 0x00, 0xaa]],
@     ['ga11_opaque', 'Opaque GA11_UB', 'GA11_UB', 1, 11, [0xff, 0xff, 0xff, 0xff]],
@     ['ga11_clear', 'Transparent GA11_UB', 'GA11_UB', 1, 11, [0xff, 0xff, 0xff, 0x00]],
@     ['ga11_pattern', 'Pattern GA11_UB', 'GA11_UB', 1, 11, 'pattern'],
@     ['ga22_pattern', 'Pattern GA22_UB', 'GA22_UB', 1, 11, 'pattern'],
@     ['rgb888', 'No alpha RGB888', 'RGB888', 2, 9, [0x12, 0x34, 0x56, 0x80]],
@     ['g4', 'No alpha G4_UB', 'G4_UB', 2, 9, [0x80, 0x80, 0x80, 0x80]],
@ ]
@
@ # The transformed variants: the test function, its description and the case.
@ transforms = [
@     ['test_hline_swap', 'HLine swapped axes', 'rgba_clip'],
@     ['test_vline_swap', 'VLine swapped axes', 'rgba_clip'],
@     ['test_hline_mirror', 'HLine mirrored', 'rgba_back'],
@     ['test_vline_mirror', 'VLine mirrored', 'rgba_back'],
@     ['test_hline_swap', 'HLine swapped axes', 'ga22_clip'],
@     ['test_vline_swap', 'VLine swapped axes', 'ga22_clip'],
@ ]
@
@ types = {c[0]: c[2] for c in cases}
@
@ for name, desc, ptype, a0, a1, pixel in cases:
static struct testcase {{ name }} = {
	.ptype = GP_PIXEL_{{ ptype }},
	.a0 = {{ a0 }},
	.a1 = {{ a1 }},
@     if pixel == 'pattern':
	.pattern = 1,
@     else:
	.r = {{ "0x%02x" % pixel[0] }},
	.g = {{ "0x%02x" % pixel[1] }},
	.b = {{ "0x%02x" % pixel[2] }},
	.a = {{ "0x%02x" % pixel[3] }},
@     end
};

@ end
const struct tst_suite tst_suite = {
	.suite_name = "Line blend",
	.tests = {
		{.name = "Half over black RGBA8888", .tst_fn = test_half_over_black},
@ for name, desc, ptype, a0, a1, pixel in cases:
@     for line in ['hline', 'vline']:
		{.name = "{{ line[0].upper() + line[1:].capitalize() }} {{ desc }}",
		 .tst_fn = test_{{ line }}_blend, .data = &{{ name }}},
@ end
@ for fn, desc, name in transforms:
		{.name = "{{ desc }} {{ types[name] }}",
		 .tst_fn = {{ fn }}, .data = &{{ name }}},
@ end
		{}
	}
};
