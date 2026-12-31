// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <stdio.h>
#include <string.h>
#include <errno.h>

#include <core/gp_pixmap.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_convert.h>
#include <loaders/gp_loaders.h>

#include "tst_test.h"

#define RGBA(r, g, b, a) gp_rgba_to_pixel(r, g, b, a, GP_PIXEL_RGBA8888)

/* What a drawing does not cover */
#define TRANSPARENT RGBA(255, 255, 255, 0)

/*
 * A GA11 pixel: V in bit 0 and A in bit 1, so an opaque black is 2, an opaque
 * white 3, and the transparent white a drawing does not cover 1.
 */
#define BLACK 0x02
#define WHITE 0x03
#define CLEAR 0x01


static int check_pixel(gp_pixmap *img, gp_coord x, gp_coord y, gp_pixel exp)
{
	gp_pixel px = gp_getpixel(img, x, y);

	if (px == exp)
		return 0;

	tst_msg("Pixel at %i,%i is %08x expected %08x",
	        x, y, (unsigned int)px, (unsigned int)exp);

	return 1;
}

static int check_size(gp_pixmap *img, gp_size w, gp_size h)
{
	if (img->w == w && img->h == h)
		return 0;

	tst_msg("Wrong size %ux%u expected %ux%u", img->w, img->h, w, h);

	return 1;
}

/*
 * How many pixels in a box are painted at all.
 *
 * Glyphs are the one thing here whose exact shape is the font's business
 * rather than the renderer's, so the tests ask where the ink is and how much
 * of it there is, never which pixels.  That survives a font change; a list of
 * coordinates would not.
 */
static unsigned int ink(gp_pixmap *img, gp_coord x, gp_coord y,
                        gp_size w, gp_size h)
{
	unsigned int n = 0;
	gp_coord i, j;

	for (j = y; j < y + (gp_coord)h; j++) {
		for (i = x; i < x + (gp_coord)w; i++) {
			if (gp_getpixel(img, i, j) != TRANSPARENT)
				n++;
		}
	}

	return n;
}

/* The colour of the first painted pixel in a box, or TRANSPARENT. */
static gp_pixel ink_color(gp_pixmap *img, gp_coord x, gp_coord y,
                          gp_size w, gp_size h)
{
	gp_coord i, j;

	for (j = y; j < y + (gp_coord)h; j++) {
		for (i = x; i < x + (gp_coord)w; i++) {
			gp_pixel px = gp_getpixel(img, i, j);

			if (px != TRANSPARENT)
				return px;
		}
	}

	return TRANSPARENT;
}

static int check_ink(gp_pixmap *img, gp_coord x, gp_coord y,
                     gp_size w, gp_size h, int want, const char *what)
{
	unsigned int n = ink(img, x, y, w, h);

	if (want && n > 0)
		return 0;

	if (!want && n == 0)
		return 0;

	tst_msg("%s: %u painted pixels in %ix%i+%i+%i, expected %s",
	        what, n, (int)w, (int)h, x, y, want ? "some" : "none");

	return 1;
}

static gp_pixmap *load_svg(const char *path)
{
	gp_svg *svg = gp_svg_load(path);
	gp_pixmap *img;
	gp_size w, h;

	if (!svg)
		return NULL;

	gp_svg_size(svg, &w, &h);

	img = gp_svg_render(svg, w, h);

	gp_svg_free(svg);

	return img;
}

/*
 * An 8x8 image with a red rectangle from 2,2 to 6,6.
 */
static int test_load_rect(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	errno = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	if (img->pixel_type != GP_PIXEL_RGBA8888) {
		tst_msg("Wrong pixel type %s",
		        gp_pixel_type_name(img->pixel_type));
		err++;
	}

	err += check_size(img, 8, 8);

	/* Inside of the rectangle. */
	err += check_pixel(img, 2, 2, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 5, 5, RGBA(255, 0, 0, 255));

	/* Outside of it the canvas stays transparent. */
	err += check_pixel(img, 0, 0, TRANSPARENT);
	err += check_pixel(img, 6, 6, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * Two contours winding the same way with the even-odd rule, i.e. a frame with
 * a hole rather than a solid square.
 */
static int test_fill_rule(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 8, 8);

	/* The frame. */
	err += check_pixel(img, 0, 0, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 7, 7, RGBA(0, 0, 0, 255));

	/* The hole the even-odd rule cuts. */
	err += check_pixel(img, 2, 2, TRANSPARENT);
	err += check_pixel(img, 5, 5, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * Whether the file stated a dimension, as opposed to being measured by its
 * viewBox. The gp_svg_size() cannot say, because by then the two look alike.
 */
static int check_stated(const char *path, int want)
{
	gp_svg *svg = gp_svg_load(path);
	int got;

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return 1;
	}

	got = gp_svg_size_stated(svg);

	gp_svg_free(svg);

	if (got == want)
		return 0;

	tst_msg("Stated size is %i, expected %i", got, want);

	return 1;
}

/*
 * A file with no width and height takes its size from the viewBox -- and says
 * that is where it came from, so that a caller sizing the drawing to a box of
 * its own knows it may.
 */
static int test_viewbox_size(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 16, 8);
	err += check_pixel(img, 8, 4, RGBA(0, 255, 0, 255));
	err += check_stated(path, 0);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A percentage is a size relative to a box the file does not know, so it is no
 * more a size of its own than an absent attribute is.
 */
static int test_percent_size(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 16, 8);
	err += check_stated(path, 0);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A <use> instantiates the element it names, at its own x/y, with its own
 * paint reaching whatever the target left unset -- and only that.
 */
static int test_use(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 20, 20);

	/* No fill anywhere: the initial value, black. */
	err += check_pixel(img, 4, 4, RGBA(0, 0, 0, 255));
	/* The use names one and the target does not, so the use wins. */
	err += check_pixel(img, 14, 4, RGBA(255, 0, 0, 255));
	/* The target names one, so it keeps it -- green must not appear. */
	err += check_pixel(img, 4, 14, RGBA(0, 0, 255, 255));

	/* x/y translate the copy; nothing was drawn at 10,10. */
	err += check_pixel(img, 14, 14, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/* text-anchor decides which side of its x a string is drawn on. */
static int test_text_anchor(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 120, 60);

	/* start: to the right of x=60, and nothing to the left of it. */
	err += check_ink(img, 61, 0, 59, 18, 1, "start, right of x");
	err += check_ink(img, 0, 0, 59, 18, 0, "start, left of x");

	/* end: the mirror image. */
	err += check_ink(img, 0, 18, 59, 18, 1, "end, left of x");
	err += check_ink(img, 61, 18, 59, 18, 0, "end, right of x");

	/* middle: ink on both sides. */
	err += check_ink(img, 0, 36, 59, 18, 1, "middle, left of x");
	err += check_ink(img, 61, 36, 59, 18, 1, "middle, right of x");

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/* The column after the rightmost painted pixel in a band of rows */
static gp_coord ink_end(gp_pixmap *img, gp_coord y, gp_size h)
{
	gp_coord i;

	for (i = img->w; i > 0; i--) {
		if (ink(img, i - 1, y, 1, h))
			return i;
	}

	return 0;
}

/* font-family picks the monospace or the proportional face */
static int test_text_family(const char *path)
{
	static const int mono[] = {0, 1, 1, 0, 1, 0, 1, 0};
	gp_coord end[8], prop_end = 0, mono_end = 0;
	gp_pixmap *img;
	int i, err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 120, 132);

	for (i = 0; i < 8; i++) {
		end[i] = ink_end(img, 16 * i, 16);

		if (mono[i] && !mono_end)
			mono_end = end[i];

		if (!mono[i] && !prop_end)
			prop_end = end[i];
	}

	if (!prop_end || mono_end <= prop_end) {
		tst_msg("monospace ends at %i, proportional at %i",
		        (int)mono_end, (int)prop_end);
		err++;
	}

	for (i = 0; i < 8; i++) {
		gp_coord exp = mono[i] ? mono_end : prop_end;

		if (end[i] != exp) {
			tst_msg("line %i ends at %i expected %i (%s)", i + 1,
			        (int)end[i], (int)exp,
			        mono[i] ? "monospace" : "proportional");
			err++;
		}
	}

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/* font-weight picks the bold face; the weights collapse to one level. */
static int test_text_bold(const char *path)
{
	gp_pixmap *img;
	unsigned int regular, bold, seven, three, unknown;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 120, 88);

	regular = ink(img, 0, 0, 120, 16);
	bold = ink(img, 0, 16, 120, 16);
	seven = ink(img, 0, 32, 120, 16);
	three = ink(img, 0, 48, 120, 16);
	unknown = ink(img, 0, 64, 120, 16);

	if (!regular) {
		tst_msg("Nothing was drawn at all");
		err++;
	}
	if (bold <= regular) {
		tst_msg("bold set %u pixels, regular %u", bold, regular);
		err++;
	}
	if (seven != bold) {
		tst_msg("700 set %u pixels, bold %u", seven, bold);
		err++;
	}
	if (three != regular) {
		tst_msg("300 set %u pixels, regular %u", three, regular);
		err++;
	}
	if (unknown != bold) {
		tst_msg("unknown under bold set %u pixels, bold %u", unknown, bold);
		err++;
	}

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/* Text is carried into the viewBox with everything else. */
static int test_text_viewbox(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 100, 60);

	/* The baseline is 10 in user space and the scale is 2, so 20. */
	err += check_ink(img, 0, 12, 100, 9, 1, "scaled to the viewBox");
	err += check_ink(img, 0, 0, 100, 10, 0, "left at unscaled coordinates");

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/* A use copies a text, string and all, and its paint rule is unchanged. */
static int test_text_use(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 120, 60);

	err += check_ink(img, 0, 0, 120, 18, 1, "copy of a text in defs");

	if (ink_color(img, 0, 0, 120, 18) != RGBA(0, 0, 0, 255)) {
		tst_msg("Neither names a fill, so the copy should be black");
		err++;
	}
	if (ink_color(img, 0, 18, 120, 18) != RGBA(0, 0, 255, 255)) {
		tst_msg("The use names a fill the target left unset");
		err++;
	}
	if (ink_color(img, 0, 36, 120, 18) != RGBA(255, 0, 0, 255)) {
		tst_msg("The target names its own fill and must keep it");
		err++;
	}

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/* An unresolvable reference draws nothing -- and, above all, terminates. */
static int test_use_dangling(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 20, 20);
	err += check_pixel(img, 4, 4, TRANSPARENT);
	err += check_pixel(img, 10, 17, RGBA(128, 128, 128, 255));

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/* A shape on the canvas can be the target, and copying it terminates. */
static int test_use_canvas(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 20, 20);
	err += check_pixel(img, 3, 3, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 10, 3, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 3, 10, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 10, 10, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * The children of a non-rendering container never reach the canvas, even
 * when the container is written outside <defs> -- but a <use> may still
 * copy one out of it.
 */
static int test_use_hidden(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 20, 20);

	/* The clip path's own square, which must not be painted. */
	err += check_pixel(img, 4, 4, TRANSPARENT);
	/* The copy the <use> made of it, which must be. */
	err += check_pixel(img, 14, 14, RGBA(255, 0, 0, 255));

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

static int test_aspect_default(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 20, 20);

	/* The bar: 5 units scaled by 1 and centred, i.e. 7,0 to 11,19. */
	err += check_pixel(img, 7, 0, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 11, 19, RGBA(0, 0, 0, 255));

	/* Both margins. A stretch would fill them, and a "meet" that
	 * aligned to the minimum instead of the middle would fill the left
	 * one and widen the right. */
	err += check_pixel(img, 6, 10, TRANSPARENT);
	err += check_pixel(img, 12, 10, TRANSPARENT);
	err += check_pixel(img, 0, 10, TRANSPARENT);
	err += check_pixel(img, 19, 10, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * The point of the whole interface: the same document rendered at a size that
 * is not its own, without going through a bitmap first.
 */
static int test_render_at_size(const char *path)
{
	gp_svg *svg;
	gp_pixmap *img;
	gp_size w = 0, h = 0;
	int err = 0;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	gp_svg_size(svg, &w, &h);

	if (w != 8 || h != 8) {
		tst_msg("Wrong intrinsic size %ux%u", w, h);
		err++;
	}

	if (gp_svg_size_stated(svg) != (GP_SVG_WIDTH | GP_SVG_HEIGHT)) {
		tst_msg("A stated 8x8 does not read as stated");
		err++;
	}

	img = gp_svg_render(svg, 32, 32);

	if (!img) {
		tst_msg("Failed to render: %s", strerror(errno));
		gp_svg_free(svg);
		return TST_FAILED;
	}

	err += check_size(img, 32, 32);

	/* The rectangle scales with the image, 2,2-6,6 becomes 8,8-24,24. */
	err += check_pixel(img, 8, 8, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 23, 23, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 7, 7, TRANSPARENT);
	err += check_pixel(img, 24, 24, TRANSPARENT);

	gp_pixmap_free(img);

	/* A second rendering must not be disturbed by the first. */
	img = gp_svg_render(svg, 8, 8);

	if (!img) {
		tst_msg("Failed to render the second time: %s", strerror(errno));
		gp_svg_free(svg);
		return TST_FAILED;
	}

	err += check_size(img, 8, 8);
	err += check_pixel(img, 3, 3, RGBA(255, 0, 0, 255));

	gp_pixmap_free(img);

	gp_svg_free(svg);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A file that is not an SVG, or that is empty, has to be refused rather than
 * turned into an empty image.
 */
static int test_invalid(const char *path)
{
	gp_pixmap *img;

	errno = 0;

	img = load_svg(path);

	if (img) {
		tst_msg("Loaded %ux%u out of an invalid file", img->w, img->h);
		gp_pixmap_free(img);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/*
 * A file is free to ask for a billion pixels a side. The loader is not obliged
 * to try.
 */
static int test_huge(const char *path)
{
	gp_pixmap *img;

	errno = 0;

	img = load_svg(path);

	if (img) {
		tst_msg("Rendered %ux%u", img->w, img->h);
		gp_pixmap_free(img);
		return TST_FAILED;
	}

	return TST_PASSED;
}



/*
 * A light hairline is dashed rather than dropped, at every phase of the tile.
 *
 * A grid line is the case that matters: a pixel across, hundreds long, light
 * gray.  Rounded to the nearer of black and white it disappears, and it is
 * too thin to carry a shade by area -- so it is dashed instead.
 *
 * Note what is counted.  The alpha of an opaque stroke has no pattern, so the
 * pale half of the color pattern is PAINTED white rather than skipped: the
 * line is opaque everywhere and it is the black pixels that make it look
 * light.  Counting anything that is not transparent would find every pixel of
 * it and call a dashed line solid.
 */
static unsigned int dark(gp_pixmap *img, gp_coord x, gp_coord y,
                         gp_size w, gp_size h)
{
	unsigned int n = 0;
	gp_coord i, j;

	for (j = y; j < y + (gp_coord)h; j++) {
		for (i = x; i < x + (gp_coord)w; i++) {
			if (gp_getpixel(img, i, j) == BLACK)
				n++;
		}
	}

	return n;
}

/*
 * A glyph is rounded to ink, never dithered.
 *
 * Half a glyph is not a lighter glyph, it is an unreadable one: a stroke is a
 * pixel across and its shape carries the meaning. So text is the one thing
 * here that rounds its color instead of dithering it.
 *
 * The count is checked against the SAME string rendered in full color, not
 * against the other lines: a pixel carrying pattern metadata is not a color
 * gp_text() understands, and it drops glyph pixels whatever the pattern says
 * -- black included. Comparing the lines to each other would find them all
 * equally damaged and call it a pass.
 */
static int test_text_mono(const char *path)
{
	static const int y[] = {0, 16, 32, 48};
	gp_svg *svg;
	gp_pixmap *mono, *full;
	int err = 0;
	unsigned int i;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	full = gp_svg_render_ex(svg, 90, 72, GP_PIXEL_RGBA8888);
	mono = gp_svg_render_ex(svg, 90, 72, GP_PIXEL_G1_DB);
	gp_svg_free(svg);

	if (!full || !mono) {
		tst_msg("Failed to render: %s", strerror(errno));
		gp_pixmap_free(full);
		gp_pixmap_free(mono);
		return TST_FAILED;
	}

	/* The three ink colors: every pixel of the glyph, none of them lost. */
	for (i = 0; i < 3; i++) {
		unsigned int want = ink(full, 0, y[i], 90, 16);
		unsigned int got = dark(mono, 0, y[i], 90, 16);

		if (!want) {
			tst_msg("Nothing was drawn at y=%i even in color", y[i]);
			err++;
			continue;
		}
		if (got != want) {
			tst_msg("At y=%i: %u pixels of %u -- the glyphs are "
			        "dithered or damaged", y[i], got, want);
			err++;
		}
	}

	/* Nearly white is the end of the bias towards drawing: paper, not ink. */
	if (dark(mono, 0, y[3], 90, 16)) {
		tst_msg("Nearly white text was painted");
		err++;
	}

	gp_pixmap_free(full);
	gp_pixmap_free(mono);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A shape with no pattern covers the same pixels at one bit as in colour.
 *
 * One bit decides how dark a pixel is, never whether the shape reaches it.
 * The two renderings are compared pixel for pixel: the colour one says where
 * the shape is, the mono one where the ink went, and for a solid black they
 * are the same set.
 */
static int test_solid_edges(const char *path)
{
	gp_svg *svg;
	gp_pixmap *mono, *full;
	gp_coord x, y;
	int err = 0;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	full = gp_svg_render_ex(svg, 32, 32, GP_PIXEL_RGBA8888);
	mono = gp_svg_render_ex(svg, 32, 32, GP_PIXEL_G1_DB);
	gp_svg_free(svg);

	if (!full || !mono) {
		tst_msg("Failed to render: %s", strerror(errno));
		gp_pixmap_free(full);
		gp_pixmap_free(mono);
		return TST_FAILED;
	}

	for (y = 0; y < 32; y++) {
		for (x = 0; x < 32; x++) {
			int covered = gp_getpixel(full, x, y) != TRANSPARENT;
			int inked = gp_getpixel(mono, x, y) == BLACK;

			if (covered == inked)
				continue;

			tst_msg("At %i,%i the shape is %s in colour and %s "
			        "in mono", x, y,
			        covered ? "covered" : "not covered",
			        inked ? "ink" : "not ink");
			err++;
			if (err > 4)
				goto out;
		}
	}
out:
	gp_pixmap_free(full);
	gp_pixmap_free(mono);

	return err ? TST_FAILED : TST_PASSED;
}

/* How many pixels in a box came out opaque white, i.e. paper rather than ink. */
static unsigned int pale(gp_pixmap *img, gp_coord x, gp_coord y,
                         gp_size w, gp_size h)
{
	unsigned int n = 0;
	gp_coord i, j;

	for (j = y; j < y + (gp_coord)h; j++) {
		for (i = x; i < x + (gp_coord)w; i++) {
			if (gp_getpixel(img, i, j) == WHITE)
				n++;
		}
	}

	return n;
}

/*
 * A light stroke or text over a dark shape is painted white.
 *
 * Both are rounded rather than patterned, and rounding a light color to
 * nothing would leave the dark shape under it showing through.
 */
static int test_light_stroke(const char *path)
{
	gp_svg *svg;
	gp_pixmap *mono;
	int err = 0;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	mono = gp_svg_render_ex(svg, 64, 32, GP_PIXEL_G1_DB);
	gp_svg_free(svg);

	if (!mono) {
		tst_msg("Failed to render: %s", strerror(errno));
		return TST_FAILED;
	}

	/* On the ring, left, right, top and bottom of the center */
	if (gp_getpixel(mono, 6, 16) != WHITE || gp_getpixel(mono, 26, 16) != WHITE ||
	    gp_getpixel(mono, 16, 6) != WHITE || gp_getpixel(mono, 16, 26) != WHITE) {
		tst_msg("The light stroke over the dark one is not white");
		err++;
	}

	/* The outline the dark stroke leaves on both sides */
	if (gp_getpixel(mono, 16, 2) != BLACK || gp_getpixel(mono, 16, 10) != BLACK) {
		tst_msg("The dark stroke outline is missing");
		err++;
	}

	if (!pale(mono, 32, 0, 32, 32)) {
		tst_msg("The light text on the black square was not painted");
		err++;
	}

	gp_pixmap_free(mono);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A drawing small enough to be an icon is rounded rather than dithered, and
 * the same drawing asked for larger is not.
 *
 * What is measured is the share of the opaque pixels that are ink.  A rounded
 * shape is all ink but for the odd pixel the filler leaves pale at an edge; a
 * patterned one of this colour is half.  The two are far enough apart that
 * neither the rasterizer's edges nor the exact step of the ladder matters.
 */
static int test_icon_coarse(const char *path)
{
	static const struct { gp_size px; int rounded; } at[] = {
		{16, 1}, {24, 1}, {32, 0}, {64, 0},
	};
	gp_svg *svg;
	int err = 0;
	unsigned int i;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	for (i = 0; i < GP_ARRAY_SIZE(at); i++) {
		gp_size n = at[i].px;
		gp_pixmap *img = gp_svg_render_ex(svg, n, n, GP_PIXEL_G1_DB);
		unsigned int black, white, opaque;

		if (!img) {
			tst_msg("Failed to render at %u: %s", n,
			        strerror(errno));
			err++;
			continue;
		}

		black = dark(img, 0, 0, n, n);
		white = pale(img, 0, 0, n, n);
		opaque = black + white;

		if (!opaque) {
			tst_msg("Nothing was drawn at %upx", n);
			err++;
		} else if (at[i].rounded && 10 * black < 9 * opaque) {
			tst_msg("At %upx the icon is dithered: %u of %u "
			        "opaque pixels are ink", n, black, opaque);
			err++;
		} else if (!at[i].rounded && 10 * black > 6 * opaque) {
			tst_msg("At %upx the drawing is not patterned: %u of "
			        "%u opaque pixels are ink", n, black, opaque);
			err++;
		}

		gp_pixmap_free(img);
	}

	gp_svg_free(svg);

	return err ? TST_FAILED : TST_PASSED;
}

static int test_hairline(const char *path)
{
	gp_svg *svg;
	gp_pixmap *img;
	int err = 0;
	int i;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	img = gp_svg_render_ex(svg, 40, 40, GP_PIXEL_G1_DB);
	gp_svg_free(svg);

	if (!img) {
		tst_msg("Failed to render: %s", strerror(errno));
		return TST_FAILED;
	}

	/*
	 * Four horizontal hairlines, one on each row of the tile, and four
	 * vertical ones on each column.  Every one must be dashed: present,
	 * and not solid.  A pattern with an empty row would leave one of the
	 * four blank, which is the whole reason a thin shape has a ladder of
	 * its own.
	 */
	for (i = 4; i < 8; i++) {
		unsigned int h = dark(img, 0, i, 40, 1);
		unsigned int v = dark(img, i, 12, 1, 12);

		if (!h || h >= 40) {
			tst_msg("Horizontal hairline at y=%i: %u of 40 black",
			        i, h);
			err++;
		}
		if (!v || v >= 12) {
			tst_msg("Vertical hairline at x=%i: %u of 12 black",
			        i, v);
			err++;
		}
	}

	/*
	 * Only a hairline is dashed.  The 3px stroke is drawn solid -- it has
	 * the room to carry a pattern, but breaking a line that has real width
	 * reads as damage rather than as shade, and a data curve with half of
	 * it missing looks wrong in a way that one drawn too dark does not.
	 */
	if (dark(img, 0, 31, 40, 3) != 3 * 40) {
		tst_msg("The 3px stroke is not solid: %u of %u",
		        dark(img, 0, 31, 40, 3), 3 * 40);
		err++;
	}

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * An .svgz is the same file in a gzip stream, and it has to come out identical.
 * The file name is not what says so -- the magic is, so that a compressed file
 * called .svg works too.
 */
static int test_load_gzip(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	errno = 0;

	img = load_svg(path);

	if (!img) {
		if (errno == ENOSYS)
			return TST_SKIPPED;

		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 8, 8);

	/* The very pixels data/svg/valid/rect.svg renders. */
	err += check_pixel(img, 2, 2, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 5, 5, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 0, 0, TRANSPARENT);
	err += check_pixel(img, 6, 6, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A shape painted over another composites with it instead of replacing it, and
 * a gradient is approximated by the mean of its ramp.
 *
 * The file has a band for each: a fill with no alpha at all, a half
 * transparent one, and how Inkscape shades -- the same outline drawn again,
 * filled with a gradient running to stop-opacity:0. That last one used to be
 * approximated by an end of the ramp, and both ends are wrong: the opaque end
 * buried the shape under a flat slab, which is what turned car.svg's yellow
 * body gray, and the transparent end erased it, which is what punched out its
 * tires.
 */
static int test_blend(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	errno = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	/* Nothing painted over the red, so the red is untouched. */
	err += check_pixel(img, 4, 2, RGBA(255, 0, 0, 255));

	/* Half a white over an opaque black is a mid gray, still opaque. */
	err += check_pixel(img, 4, 12, RGBA(127, 127, 127, 255));

	/*
	 * The fade runs from an opaque red to a transparent one, so its mean
	 * is a red at half the alpha, and over the white band that is a pink.
	 * The same pink at both ends of the ramp: one color for the shape
	 * cannot keep the direction of the fade, only its weight.
	 */
	err += check_pixel(img, 4, 20, RGBA(255, 127, 127, 255));
	err += check_pixel(img, 12, 20, RGBA(255, 127, 127, 255));

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A class from a <style> element is applied.
 *
 * The parser used to read one byte past the end of the style string while
 * splitting its declarations, which valgrind sees on this file and a plain run
 * does not -- so this pins the behaviour a wrong trim would also break, and
 * leaves the memory error to be caught by whatever runs the suite under
 * valgrind.
 */
static int test_style_class(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	errno = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	/* Inside the rect the class colors it, outside nothing is painted. */
	err += check_pixel(img, 8, 8, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 2, 2, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * The three stroke-linecap styles differ.
 *
 * The parser has always read stroke-linecap and the renderer has always
 * ignored it, so a round cap came out as butt -- which is what the RSS icon in
 * demos/spiv/svg-files/rfeed.svg asks for and did not get.
 *
 * Each band is the same 10 wide stroke from x=10 to x=20. Butt stops at the
 * end point, so nothing reaches x=9. Round and square both carry on for the
 * line radius, to x=5, and are told apart at the corner of that extension,
 * which only square fills.
 */
static int test_line_caps(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	errno = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	/* butt: the stroke is exactly the segment. */
	err += check_pixel(img, 10, 6, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 9, 6, TRANSPARENT);

	/* round: a half disc past it, so the corner of that square stays out. */
	err += check_pixel(img, 5, 20, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 4, 20, TRANSPARENT);
	err += check_pixel(img, 5, 16, TRANSPARENT);

	/* square: the same reach, corner and all. */
	err += check_pixel(img, 5, 34, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 5, 30, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 4, 34, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * The three stroke-linejoin styles differ, and a miter is limited.
 *
 * Where the outline turns a corner the outer side is left with a wedge that
 * neither segment covers. A miter carries the two outer edges on until they
 * meet, a bevel closes them with a straight edge, a round join covers the
 * wedge with a disc -- and the renderer used to draw the disc whatever the
 * file asked for.
 *
 * Each chevron has its apex at y=6, and how far above that the join reaches is
 * what tells the three apart. The fourth is a needle, where an unlimited miter
 * grows a spike without bound; past four times the line width it becomes a
 * bevel and reaches no further than the apex itself.
 */
static int test_line_joins(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	errno = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	/* miter: a point, six pixels above the apex and nothing beside it. */
	err += check_pixel(img, 20, 0, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 16, 0, TRANSPARENT);

	/* round: a disc of the line radius, so four. */
	err += check_pixel(img, 60, 2, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 60, 1, TRANSPARENT);

	/* bevel: the chord between the two outer corners, so two. */
	err += check_pixel(img, 100, 4, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 100, 3, TRANSPARENT);

	/* the needle, where the limit turns the miter into a bevel. */
	err += check_pixel(img, 140, 6, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 140, 5, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A thick stroke must not leak the background through its own joints.
 *
 * An outline is traced one segment at a time and a thick line has ends
 * perpendicular to its own direction, so where two segments meet at an angle
 * the outer side of the turn is left with a wedge that neither of them covers.
 * On a flattened curve that is a pixel or two of the background showing
 * through the middle of the stroke -- the rfeed.svg icon had ten of them at
 * 100 pixels and one hundred and eighty nine at 400, since the finer the
 * flattening the more joints there are to leak through.
 *
 * So render at two sizes and look for a background pixel that is surrounded by
 * the stroke. Without the joints covered this file leaks 18 of them at 100 and
 * 104 at 300.
 */
static int is_white(gp_pixmap *img, int x, int y)
{
	gp_pixel p;

	if (x < 0 || y < 0 || x >= (int)img->w || y >= (int)img->h)
		return 0;

	p = gp_getpixel(img, x, y);

	return ((p >> 24) & 0xff) > 200 && ((p >> 16) & 0xff) > 200 &&
	       ((p >> 8) & 0xff) > 200;
}

static int count_holes(gp_pixmap *img)
{
	int x, y, holes = 0;

	for (y = 0; y < (int)img->h; y++) {
		for (x = 0; x < (int)img->w; x++) {
			int n = 0, dx, dy;

			if (is_white(img, x, y))
				continue;

			for (dy = -1; dy <= 1; dy++) {
				for (dx = -1; dx <= 1; dx++) {
					if (dx || dy)
						n += is_white(img, x + dx, y + dy);
				}
			}

			if (n >= 6)
				holes++;
		}
	}

	return holes;
}

static int test_stroke_joints(const char *path)
{
	gp_svg *svg = gp_svg_load(path);
	unsigned int sizes[] = {100, 300};
	unsigned int i;
	int err = 0;

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	for (i = 0; i < GP_ARRAY_SIZE(sizes); i++) {
		gp_pixmap *img = gp_svg_render(svg, sizes[i], sizes[i]);
		int holes;

		if (!img) {
			tst_msg("Failed to render at %u", sizes[i]);
			err++;
			continue;
		}

		holes = count_holes(img);

		if (holes) {
			tst_msg("%i pixels leak through the stroke at %u",
			        holes, sizes[i]);
			err++;
		}

		gp_pixmap_free(img);
	}

	gp_svg_free(svg);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * The alpha channel gets a pattern of its own. A half transparent black over
 * a single bit of gray and a single bit of alpha is not a shade of gray, it is
 * every other pixel painted opaque black and the rest left alone -- which is
 * the thing one pattern cannot express and two can.
 *
 * The decoders share the code that picks the pixel, so testing this on one
 * side of it is enough.
 */
static int test_alpha_pattern(const char *path)
{
	gp_svg *svg;
	gp_pixmap *img;
	int err = 0;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	img = gp_svg_render_ex(svg, 32, 32, GP_PIXEL_G1_DB);

	gp_svg_free(svg);

	if (!img) {
		tst_msg("Failed to render: %s", strerror(errno));
		return TST_FAILED;
	}

	/* The half transparent band, opaque and clear alternating both ways. */
	err += check_pixel(img, 0, 0, CLEAR);
	err += check_pixel(img, 1, 0, BLACK);
	err += check_pixel(img, 0, 1, BLACK);
	err += check_pixel(img, 1, 1, CLEAR);

	/* Nothing white anywhere in it, the color is black throughout. */
	err += check_pixel(img, 2, 0, CLEAR);
	err += check_pixel(img, 3, 0, BLACK);

	/* The opaque band below it is solid. */
	err += check_pixel(img, 0, 16, BLACK);
	err += check_pixel(img, 1, 16, BLACK);
	err += check_pixel(img, 1, 17, BLACK);

	/* And what neither of them covers is not painted at all. */
	err += check_pixel(img, 0, 13, CLEAR);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A single bit of gray has no shade to paint a mid gray with, so a large enough
 * shape is filled with a pattern instead. The image has a black quadrant, a mid
 * gray one, a nearly white one, a 4x4 gray square that is too small to hold a
 * pattern, and a 75%, 25%, 87.5%, 12.5%, 93.75% and 6.25% shade below those.
 *
 * A G1 display is asked for, GA11 is what comes back: a drawing has transparent
 * parts and G1 has nowhere to keep them. Everything here is opaque though, so
 * only two of the three values it can hold turn up.
 */
static int test_mono_pattern(const char *path)
{
	gp_svg *svg;
	gp_pixmap *img;
	int err = 0;

	svg = gp_svg_load(path);

	if (!svg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	img = gp_svg_render_ex(svg, 32, 80, GP_PIXEL_G1_DB);

	gp_svg_free(svg);

	if (!img) {
		tst_msg("Failed to render: %s", strerror(errno));
		return TST_FAILED;
	}

	if (img->pixel_type != GP_PIXEL_GA11_UB) {
		tst_msg("Wrong pixel type %s",
		        gp_pixel_type_name(img->pixel_type));
		err++;
	}

	/* Black stays solid. */
	err += check_pixel(img, 4, 4, BLACK);
	err += check_pixel(img, 5, 4, BLACK);

	/* Mid gray is a checkerboard, alternating along both axes. */
	err += check_pixel(img, 20, 4, WHITE);
	err += check_pixel(img, 21, 4, BLACK);
	err += check_pixel(img, 20, 5, BLACK);
	err += check_pixel(img, 21, 5, WHITE);

	/* Nearly white is painted white rather than left uncovered. */
	err += check_pixel(img, 4, 20, WHITE);

	/*
	 * The same gray in a 4x4 square comes out the SAME shade.  It used to
	 * be drawn solid, on the grounds that a pattern in a shape that small
	 * is scattered pixels rather than a shade -- but then one color has
	 * two appearances, and a bar chart whose short bars are solid black
	 * beside half gray tall ones misreads its own data.  How big a shape
	 * is decides which patterns it can carry, never what shade it is.
	 */
	err += check_pixel(img, 20, 20, WHITE);
	err += check_pixel(img, 21, 20, BLACK);
	err += check_pixel(img, 20, 21, BLACK);
	err += check_pixel(img, 21, 21, WHITE);

	/*
	 * A 75% and a 25% shade, the two steps between the middle and the
	 * ends. The 75% one alternates solid rows with dotted ones, the 25%
	 * one is a dot every other row and column.
	 */
	err += check_pixel(img, 2, 34, WHITE);
	err += check_pixel(img, 3, 34, BLACK);
	err += check_pixel(img, 2, 35, BLACK);

	err += check_pixel(img, 18, 34, BLACK);
	err += check_pixel(img, 19, 34, WHITE);
	err += check_pixel(img, 18, 35, WHITE);

	/*
	 * A 87.5% and a 12.5% shade. Both are two dots (or two holes) per 4x4
	 * tile, sitting on a diagonal.
	 */
	err += check_pixel(img, 0, 48, WHITE);
	err += check_pixel(img, 1, 48, BLACK);
	err += check_pixel(img, 0, 49, BLACK);
	err += check_pixel(img, 2, 50, WHITE);

	err += check_pixel(img, 16, 48, BLACK);
	err += check_pixel(img, 17, 48, WHITE);
	err += check_pixel(img, 16, 49, WHITE);
	err += check_pixel(img, 18, 50, BLACK);

	/*
	 * A 93.75% and a 6.25% shade, the two steps nearest the ends: a single
	 * hole, and a single dot, per 4x4 tile.
	 */
	err += check_pixel(img, 0, 64, WHITE);
	err += check_pixel(img, 1, 64, BLACK);
	err += check_pixel(img, 0, 65, BLACK);
	err += check_pixel(img, 4, 68, WHITE);

	err += check_pixel(img, 16, 64, BLACK);
	err += check_pixel(img, 17, 64, WHITE);
	err += check_pixel(img, 16, 65, WHITE);
	err += check_pixel(img, 20, 68, BLACK);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

struct exp_px {
	gp_coord x;
	gp_coord y;
	uint8_t r, g, b, a;
};

/* Loads the file at its own size and checks a list of pixels. */
static int check_pixels(const char *path, const struct exp_px *exp, size_t cnt)
{
	gp_pixmap *img;
	size_t i;
	int err = 0;

	errno = 0;

	img = load_svg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	for (i = 0; i < cnt; i++)
		err += check_pixel(img, exp[i].x, exp[i].y,
		                   RGBA(exp[i].r, exp[i].g, exp[i].b, exp[i].a));

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

#define CHECK_PIXELS(path, exp) check_pixels(path, exp, GP_ARRAY_SIZE(exp))

#define C_RED 255, 0, 0, 255
#define C_GREEN 0, 255, 0, 255
#define C_BLUE 0, 0, 255, 255
#define C_YELLOW 255, 255, 0, 255
#define C_NONE 255, 255, 255, 0

static int test_path_data(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_RED},
		{20, 4, C_GREEN},
		{4, 20, C_BLUE},
		{20, 20, C_YELLOW},
		/* The arc bulges to the left of its chord only */
		{26, 28, 0, 255, 255, 255},
		{30, 28, C_NONE},
		/* The curves without area paint nothing */
		{20, 26, C_NONE},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_transforms(const char *path)
{
	static const struct exp_px exp[] = {
		/* A 8x4 bar turned upright about 4,4 covers x 4 to 8 */
		{6, 6, C_RED},
		{2, 6, C_NONE},
		{20, 4, C_GREEN},
		{6, 22, C_BLUE},
		{22, 22, C_YELLOW},
		{25, 25, C_NONE},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_colors(const char *path)
{
	static const struct exp_px exp[] = {
		{2, 2, 255, 136, 0, 255},
		{6, 2, 255, 128, 0, 255},
		{10, 2, 255, 128, 0, 255},
		{14, 2, 255, 0, 0, 255},
		{18, 2, 70, 130, 180, 255},
		{22, 2, 0x12, 0x34, 0x56, 255},
		/* An unknown color is ignored, the fill stays black */
		{10, 10, 0, 0, 0, 255},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_percent_len(const char *path)
{
	static const struct exp_px exp[] = {
		{2, 5, C_RED},
		{15, 5, C_NONE},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_opacity(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, 255, 0, 0, 127},
		{12, 4, C_NONE},
		{20, 4, 255, 0, 0, 127},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_style_attr(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_GREEN},
		{12, 4, C_BLUE},
		{20, 4, C_GREEN},
		{28, 4, C_RED},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_style_rules(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_GREEN},
		{12, 4, C_GREEN},
		{20, 4, C_GREEN},
		{28, 4, C_GREEN},
		{36, 4, C_GREEN},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_style_combinators(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_GREEN},
		{12, 4, C_GREEN},
		{20, 4, C_GREEN},
		{28, 4, C_GREEN},
		{36, 4, C_GREEN},
		{44, 4, C_GREEN},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_style_index(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_GREEN},
		{12, 4, C_GREEN},
		{20, 4, C_GREEN},
		{28, 4, C_GREEN},
		{36, 4, C_GREEN},
		{44, 4, C_GREEN},
	};

	return CHECK_PIXELS(path, exp);
}

/*
 * Every rule is a candidate for every rect, there are 4096 * 8192 rule tests
 * to do, twice the SVG_MAX_CSS_MATCHES. The first rect is styled, the last
 * one is left as it is once the budget runs out.
 */
static int test_style_budget(void)
{
	static const struct exp_px exp[] = {
		{4, 4, C_GREEN},
		{12, 4, 0, 0, 255, 255},
	};
	FILE *f = fopen("budget.svg", "w");
	int i;

	if (!f) {
		tst_msg("fopen() failed: %s", strerror(errno));
		return TST_UNTESTED;
	}

	fprintf(f, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"8\"><style>");

	for (i = 0; i < 4095; i++)
		fprintf(f, ".a.b%i{fill:#f00}", i);

	fprintf(f, ".a{fill:#0f0}</style>");

	fprintf(f, "<rect class=\"a\" width=\"8\" height=\"8\" fill=\"#00f\"/>");

	for (i = 0; i < 8190; i++)
		fprintf(f, "<rect class=\"a\"/>");

	fprintf(f, "<rect class=\"a\" x=\"8\" width=\"8\" height=\"8\" fill=\"#00f\"/></svg>");

	if (fclose(f)) {
		tst_msg("fclose() failed: %s", strerror(errno));
		return TST_UNTESTED;
	}

	return CHECK_PIXELS("budget.svg", exp);
}

static int test_color_alpha(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_NONE},
		{12, 4, 255, 0, 0, 136},
		{20, 4, 255, 0, 0, 128},
		{28, 4, 255, 0, 0, 128},
		{36, 4, 0, 0, 255, 128},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_units(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_GREEN},
		{12, 4, C_GREEN},
		{20, 4, C_NONE},
		{28, 4, C_GREEN},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_paint_fallback(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, C_BLUE},
		{12, 4, C_NONE},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_gradient(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, 128, 128, 128, 255},
		{12, 4, 128, 128, 128, 255},
		{20, 4, 128, 128, 128, 127},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_mask(const char *path)
{
	static const struct exp_px exp[] = {
		{4, 4, 255, 0, 0, 127},
		{12, 4, 255, 0, 0, 127},
		{20, 4, C_NONE},
		{28, 4, C_NONE},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_filter_shadow(const char *path)
{
	static const struct exp_px exp[] = {
		/* A shadow on top of the shape */
		{4, 4, C_RED},
		/* A group turned into a shadow by a filter defined later */
		{12, 4, C_NONE},
		/* The filters that draw the shape, or something else, too */
		{20, 4, C_RED},
		{28, 4, C_RED},
		{36, 4, C_RED},
		{44, 4, C_RED},
		/* No such filter and not a filter */
		{52, 4, C_RED},
		{60, 4, C_RED},
	};

	return CHECK_PIXELS(path, exp);
}

static int test_clip(const char *path)
{
	static const struct exp_px exp[] = {
		/* Two clips with a common edge, a fill and a stroke */
		{4, 7, C_RED},
		{4, 8, C_BLUE},
		{12, 7, C_RED},
		{12, 8, C_BLUE},
		/* A clip in a clipped group, only the common part is left */
		{18, 4, C_RED},
		{22, 4, C_NONE},
		{18, 12, C_NONE},
		/* An empty clip path hides the shape */
		{28, 4, C_NONE},
		/* Unsupported units and a missing clip path do not clip */
		{36, 12, C_RED},
		{44, 12, C_RED},
	};

	return CHECK_PIXELS(path, exp);
}

const struct tst_suite tst_suite = {
	.suite_name = "svg",
	.tests = {
		{.name = "svg Load 8x8 rect",
		 .tst_fn = test_load_rect,
		 .res_path = "data/svg/valid/rect.svg",
		 .data = "rect.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Even-odd fill rule",
		 .tst_fn = test_fill_rule,
		 .res_path = "data/svg/valid/hole.svg",
		 .data = "hole.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Size from a viewBox",
		 .tst_fn = test_viewbox_size,
		 .res_path = "data/svg/valid/viewbox-only.svg",
		 .data = "viewbox-only.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg A percentage size is no size",
		 .tst_fn = test_percent_size,
		 .res_path = "data/svg/valid/size-percent.svg",
		 .data = "size-percent.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Render at another size",
		 .tst_fn = test_render_at_size,
		 .res_path = "data/svg/valid/rect.svg",
		 .data = "rect.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Empty file",
		 .tst_fn = test_invalid,
		 .res_path = "data/svg/invalid/empty.svg",
		 .data = "empty.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Not an SVG",
		 .tst_fn = test_invalid,
		 .res_path = "data/svg/invalid/html.svg",
		 .data = "html.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Absurd size",
		 .tst_fn = test_huge,
		 .res_path = "data/svg/invalid/huge.svg",
		 .data = "huge.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Monochrome pattern fill",
		 .tst_fn = test_mono_pattern,
		 .res_path = "data/svg/valid/shades.svg",
		 .data = "shades.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Painting over a shape blends",
		 .tst_fn = test_blend,
		 .res_path = "data/svg/valid/shaded.svg",
		 .data = "shaded.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg preserveAspectRatio defaults to xMidYMid meet",
		 .tst_fn = test_aspect_default,
		 .res_path = "data/svg/valid/aspect.svg",
		 .data = "aspect.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg use copies a same-document reference",
		 .tst_fn = test_use,
		 .res_path = "data/svg/valid/use.svg",
		 .data = "use.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg text-anchor places the string",
		 .tst_fn = test_text_anchor,
		 .res_path = "data/svg/valid/text_anchor.svg",
		 .data = "text_anchor.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Text is rounded to ink, not dithered",
		 .tst_fn = test_text_mono,
		 .res_path = "data/svg/valid/text_mono.svg",
		 .data = "text_mono.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg An icon is rounded, not dithered",
		 .tst_fn = test_icon_coarse,
		 .res_path = "data/svg/valid/icon.svg",
		 .data = "icon.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg A solid shape has the same edges at one bit",
		 .tst_fn = test_solid_edges,
		 .res_path = "data/svg/valid/solid_edges.svg",
		 .data = "solid_edges.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg A light stroke and text over a dark shape are white",
		 .tst_fn = test_light_stroke,
		 .res_path = "data/svg/valid/light_stroke.svg",
		 .data = "light_stroke.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg A light hairline is dashed, not dropped",
		 .tst_fn = test_hairline,
		 .res_path = "data/svg/valid/hairline.svg",
		 .data = "hairline.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg font-family picks a monospace face",
		 .tst_fn = test_text_family,
		 .res_path = "data/svg/valid/text_family.svg",
		 .data = "text_family.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg font-weight picks the bold face",
		 .tst_fn = test_text_bold,
		 .res_path = "data/svg/valid/text_bold.svg",
		 .data = "text_bold.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg text scales with the viewBox",
		 .tst_fn = test_text_viewbox,
		 .res_path = "data/svg/valid/text_viewbox.svg",
		 .data = "text_viewbox.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg use of a text element",
		 .tst_fn = test_text_use,
		 .res_path = "data/svg/valid/text_use.svg",
		 .data = "text_use.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg use of a reference that resolves to nothing",
		 .tst_fn = test_use_dangling,
		 .res_path = "data/svg/valid/use_dangling.svg",
		 .data = "use_dangling.svg",
		 .timeout = 10,
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg use of a shape on the canvas",
		 .tst_fn = test_use_canvas,
		 .res_path = "data/svg/valid/use_canvas.svg",
		 .data = "use_canvas.svg",
		 .timeout = 10,
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg A non-rendering container paints nothing",
		 .tst_fn = test_use_hidden,
		 .res_path = "data/svg/valid/use_hidden.svg",
		 .data = "use_hidden.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Class from a style element",
		 .tst_fn = test_style_class,
		 .res_path = "data/svg/valid/style_class.svg",
		 .data = "style_class.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Stroke line caps",
		 .tst_fn = test_line_caps,
		 .res_path = "data/svg/valid/linecap.svg",
		 .data = "linecap.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Stroke line joins",
		 .tst_fn = test_line_joins,
		 .res_path = "data/svg/valid/linejoin.svg",
		 .data = "linejoin.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Thick stroke joints do not leak",
		 .tst_fn = test_stroke_joints,
		 .res_path = "data/svg/valid/thick_stroke.svg",
		 .data = "thick_stroke.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Alpha pattern fill",
		 .tst_fn = test_alpha_pattern,
		 .res_path = "data/svg/valid/translucent.svg",
		 .data = "translucent.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Load a gzip compressed svgz",
		 .tst_fn = test_load_gzip,
		 .res_path = "data/svg/valid/rect.svgz",
		 .data = "rect.svgz",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Truncated svgz",
		 .tst_fn = test_invalid,
		 .res_path = "data/svg/invalid/truncated.svgz",
		 .data = "truncated.svgz",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Decompression bomb",
		 .tst_fn = test_invalid,
		 .res_path = "data/svg/invalid/bomb.svgz",
		 .data = "bomb.svgz",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Path data syntax",
		 .tst_fn = test_path_data,
		 .res_path = "data/svg/valid/path_data.svg",
		 .data = "path_data.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Transform lists",
		 .tst_fn = test_transforms,
		 .res_path = "data/svg/valid/transforms.svg",
		 .data = "transforms.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Color syntax",
		 .tst_fn = test_colors,
		 .res_path = "data/svg/valid/colors.svg",
		 .data = "colors.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Lengths in percents",
		 .tst_fn = test_percent_len,
		 .res_path = "data/svg/valid/percent_len.svg",
		 .data = "percent_len.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Group opacity",
		 .tst_fn = test_opacity,
		 .res_path = "data/svg/valid/opacity.svg",
		 .data = "opacity.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg style attribute and CSS precedence",
		 .tst_fn = test_style_attr,
		 .res_path = "data/svg/valid/style_attr.svg",
		 .data = "style_attr.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg CSS specificity, ids and comments",
		 .tst_fn = test_style_rules,
		 .res_path = "data/svg/valid/style_rules.svg",
		 .data = "style_rules.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg CSS descendant and child combinators",
		 .tst_fn = test_style_combinators,
		 .res_path = "data/svg/valid/style_combinators.svg",
		 .data = "style_combinators.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg CSS rules from different index buckets",
		 .tst_fn = test_style_index,
		 .res_path = "data/svg/valid/style_index.svg",
		 .data = "style_index.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg CSS match budget",
		 .tst_fn = test_style_budget,
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Color alpha",
		 .tst_fn = test_color_alpha,
		 .res_path = "data/svg/valid/color_alpha.svg",
		 .data = "color_alpha.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Length units",
		 .tst_fn = test_units,
		 .res_path = "data/svg/valid/units.svg",
		 .data = "units.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Paint fallback color",
		 .tst_fn = test_paint_fallback,
		 .res_path = "data/svg/valid/paint_fallback.svg",
		 .data = "paint_fallback.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Gradient approximated by its mean",
		 .tst_fn = test_gradient,
		 .res_path = "data/svg/valid/gradient.svg",
		 .data = "gradient.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Mask approximated by an opacity",
		 .tst_fn = test_mask,
		 .res_path = "data/svg/valid/mask.svg",
		 .data = "mask.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Filter that draws only a shadow",
		 .tst_fn = test_filter_shadow,
		 .res_path = "data/svg/valid/filter_shadow.svg",
		 .data = "filter_shadow.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "svg Clip path",
		 .tst_fn = test_clip,
		 .res_path = "data/svg/valid/clip.svg",
		 .data = "clip.svg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = NULL},
	}
};
