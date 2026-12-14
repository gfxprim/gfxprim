// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * The images under data/tvg/ are tiny on purpose -- the whole "every command"
 * image below is 241 bytes and a filled 16x16 square is 19 -- so the expected
 * pixels can be reasoned about rather than captured. A pixel is painted if and
 * only if its center is inside the shape, so a rectangle at 2,2 sized 12x12
 * covers the pixels 2 to 13.
 */

#include <string.h>
#include <errno.h>

#include <core/gp_pixmap.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_convert.h>
#include <loaders/gp_loaders.h>

#include "tst_test.h"

#define RGBA(r, g, b, a) gp_rgba_to_pixel(r, g, b, a, GP_PIXEL_RGBA8888)

#define TRANSPARENT RGBA(255, 255, 255, 0)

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
 * There is no gp_loader for a vector image: a loader answers with a bitmap of
 * exactly one size, and a drawing does not have one. So the tests render at
 * the intrinsic size themselves.
 */
static gp_pixmap *load_tvg(const char *path)
{
	gp_tvg *tvg = gp_tvg_load(path);
	gp_pixmap *img;
	gp_size w, h;

	if (!tvg)
		return NULL;

	gp_tvg_size(tvg, &w, &h);

	img = gp_tvg_render(tvg, w, h);

	gp_tvg_free(tvg);

	return img;
}

static int test_load_rect(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	errno = 0;

	img = load_tvg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	if (img->pixel_type != GP_PIXEL_RGBA8888) {
		tst_msg("Wrong pixel type %s",
		        gp_pixel_type_name(img->pixel_type));
		err++;
	}

	err += check_size(img, 16, 16);

	err += check_pixel(img, 2, 2, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 13, 13, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 0, 0, TRANSPARENT);
	err += check_pixel(img, 14, 14, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}


/*
 * TinyVG fills with the even-odd rule throughout, so a path of two nested
 * contours is a frame rather than a solid square.
 */
static int test_fill_rule(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_tvg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_pixel(img, 0, 0, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 15, 15, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 3, 3, RGBA(0, 0, 0, 255));

	err += check_pixel(img, 4, 4, TRANSPARENT);
	err += check_pixel(img, 11, 11, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * One image with every command in it.
 */
static int test_commands(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_tvg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 40, 40);

	/* fill polygon, a triangle with its apex pointing down */
	err += check_pixel(img, 5, 2, RGBA(0, 0, 0, 255));
	err += check_pixel(img, 1, 8, TRANSPARENT);

	/*
	 * fill rectangles, two of them overlapping. They are painted one
	 * after another, so the overlap must be solid -- filling them as a
	 * single even-odd path would carve a hole right here.
	 */
	err += check_pixel(img, 16, 6, RGBA(255, 0, 0, 255));

	/* fill path */
	err += check_pixel(img, 24, 2, RGBA(0, 255, 0, 255));

	/* draw lines, an X */
	err += check_pixel(img, 1, 12, RGBA(0, 0, 255, 255));

	/* draw line loop, a closed square outline */
	err += check_pixel(img, 12, 16, RGBA(0, 0, 0, 255));

	/*
	 * draw line strip over the same shape, which leaves the closing edge
	 * out -- that is the whole difference between the two commands.
	 */
	err += check_pixel(img, 27, 12, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 23, 16, TRANSPARENT);

	/* outline fill polygon, green inside a black outline */
	err += check_pixel(img, 16, 25, RGBA(0, 255, 0, 255));
	err += check_pixel(img, 16, 23, RGBA(0, 0, 0, 255));

	/* outline fill rectangles */
	err += check_pixel(img, 27, 27, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 23, 23, RGBA(0, 0, 0, 255));

	/*
	 * A rectangle that sits after the text hint command in the file. The
	 * hint carries no graphics, but getting its length wrong would lose
	 * everything that follows it.
	 */
	err += check_pixel(img, 36, 36, RGBA(0, 0, 0, 255));

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * The same orange square stored with a different color encoding or a different
 * coordinate range each time. Only RGB565 loses anything, and only what 5 and
 * 6 bits per channel cannot hold.
 */
static int test_encoding(const char *path)
{
	gp_pixmap *img;
	int err = 0;
	int is_565 = !!strstr(path, "rgb565");

	img = load_tvg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_size(img, 16, 16);
	err += check_pixel(img, 8, 8, RGBA(255, is_565 ? 125 : 128, 0, 255));
	err += check_pixel(img, 2, 2, RGBA(255, is_565 ? 125 : 128, 0, 255));
	err += check_pixel(img, 14, 14, TRANSPARENT);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * A gradient is flattened into the color halfway along it, interpolated in
 * linear space as the specification asks: halfway between full red and full
 * blue is 255 * 0.5^(1/2.2) = 186 of each.
 */
static int test_gradient(const char *path)
{
	gp_pixmap *img;
	int err = 0;

	img = load_tvg(path);

	if (!img) {
		tst_msg("Failed to load: %s", strerror(errno));
		return TST_FAILED;
	}

	err += check_pixel(img, 8, 4, RGBA(186, 0, 186, 255));
	err += check_pixel(img, 8, 12, RGBA(186, 0, 186, 255));

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * Parse once, render as often as wanted, at whatever size.
 */
static int test_render_at_size(const char *path)
{
	gp_tvg *tvg;
	gp_pixmap *img;
	gp_size w = 0, h = 0;
	int err = 0;

	tvg = gp_tvg_load(path);

	if (!tvg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	gp_tvg_size(tvg, &w, &h);

	if (w != 16 || h != 16) {
		tst_msg("Wrong intrinsic size %ux%u", w, h);
		err++;
	}

	img = gp_tvg_render(tvg, 32, 32);

	if (!img) {
		tst_msg("Failed to render: %s", strerror(errno));
		gp_tvg_free(tvg);
		return TST_FAILED;
	}

	err += check_size(img, 32, 32);

	/* The rectangle scales with the image, 2..13 becomes 4..27. */
	err += check_pixel(img, 4, 4, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 27, 27, RGBA(255, 0, 0, 255));
	err += check_pixel(img, 3, 3, TRANSPARENT);
	err += check_pixel(img, 28, 28, TRANSPARENT);

	gp_pixmap_free(img);

	/* A second rendering must not be disturbed by the first. */
	img = gp_tvg_render(tvg, 16, 16);

	if (!img) {
		tst_msg("Failed to render the second time: %s", strerror(errno));
		gp_tvg_free(tvg);
		return TST_FAILED;
	}

	err += check_pixel(img, 2, 2, RGBA(255, 0, 0, 255));

	gp_pixmap_free(img);

	gp_tvg_free(tvg);

	return err ? TST_FAILED : TST_PASSED;
}

/*
 * Wrong magic, wrong version, a coordinate range and a color encoding the
 * format does not define, a file cut in half, an empty one, and a size no one
 * should try to allocate.
 */
static int test_invalid(const char *path)
{
	gp_pixmap *img;

	errno = 0;

	img = load_tvg(path);

	if (img) {
		tst_msg("Loaded %ux%u out of an invalid file", img->w, img->h);
		gp_pixmap_free(img);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/*
 * A count is a VarUInt, so a twenty byte file can ask for four billion
 * rectangles. Nothing is allocated for them and nothing is drawn, but the file
 * has a valid header so it still loads -- as an empty image.
 */
static int test_bogus_count(const char *path)
{
	gp_pixmap *img;
	unsigned int x, y;

	img = load_tvg(path);

	if (!img) {
		/* Refusing it outright is fine too. */
		return TST_PASSED;
	}

	for (y = 0; y < img->h; y++) {
		for (x = 0; x < img->w; x++) {
			if (gp_getpixel(img, x, y) != TRANSPARENT) {
				tst_msg("Something was drawn at %u,%u", x, y);
				gp_pixmap_free(img);
				return TST_FAILED;
			}
		}
	}

	gp_pixmap_free(img);

	return TST_PASSED;
}


/*
 * A single bit of gray has no shade to paint a mid gray with, so a large enough
 * shape is filled with a pattern instead. The image has a black quadrant, a mid
 * gray one, a nearly white one, a 4x4 gray square of the SAME gray, and a
 * 75%, 25%, 87.5% and 6.25% shade below those.
 *
 * A G1 display is asked for, GA11 is what comes back: a drawing has transparent
 * parts and G1 has nowhere to keep them. Everything here is opaque though, so
 * only two of the three values it can hold turn up.
 */
#define BLACK 0x02
#define WHITE 0x03
#define CLEAR 0x00
static int test_mono_pattern(const char *path)
{
	gp_tvg *tvg;
	gp_pixmap *img;
	int err = 0;

	tvg = gp_tvg_load(path);

	if (!tvg) {
		tst_msg("Failed to open: %s", strerror(errno));
		return TST_FAILED;
	}

	img = gp_tvg_render_ex(tvg, 32, 64, GP_PIXEL_G1_DB);

	gp_tvg_free(tvg);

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
	 * beside half gray tall ones misreads its own data.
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
	 * An 87.5% shade, two holes per 4x4 tile sitting on a diagonal, and a
	 * shade light enough to reach the sparsest step of the ladder, which is
	 * a single dot per tile. The svg testsuite has the same image with a
	 * step of its own for each of the two, this one is a step apart.
	 */
	err += check_pixel(img, 0, 48, WHITE);
	err += check_pixel(img, 1, 48, BLACK);
	err += check_pixel(img, 0, 49, BLACK);
	err += check_pixel(img, 2, 50, WHITE);

	err += check_pixel(img, 16, 48, BLACK);
	err += check_pixel(img, 17, 48, WHITE);
	err += check_pixel(img, 16, 49, WHITE);
	err += check_pixel(img, 18, 50, WHITE);

	gp_pixmap_free(img);

	return err ? TST_FAILED : TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "tvg",
	.tests = {
		{.name = "tvg Load 16x16 rect",
		 .tst_fn = test_load_rect,
		 .res_path = "data/tvg/valid/rect.tvg",
		 .data = "rect.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Even-odd fill rule",
		 .tst_fn = test_fill_rule,
		 .res_path = "data/tvg/valid/hole.tvg",
		 .data = "hole.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Every command",
		 .tst_fn = test_commands,
		 .res_path = "data/tvg/valid/commands.tvg",
		 .data = "commands.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg RGB565 color table",
		 .tst_fn = test_encoding,
		 .res_path = "data/tvg/valid/rgb565.tvg",
		 .data = "rgb565.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg RGBA F32 color table",
		 .tst_fn = test_encoding,
		 .res_path = "data/tvg/valid/f32.tvg",
		 .data = "f32.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Reduced coordinate range",
		 .tst_fn = test_encoding,
		 .res_path = "data/tvg/valid/reduced.tvg",
		 .data = "reduced.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Enhanced coordinate range",
		 .tst_fn = test_encoding,
		 .res_path = "data/tvg/valid/enhanced.tvg",
		 .data = "enhanced.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Gradients",
		 .tst_fn = test_gradient,
		 .res_path = "data/tvg/valid/gradient.tvg",
		 .data = "gradient.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Render at another size",
		 .tst_fn = test_render_at_size,
		 .res_path = "data/tvg/valid/rect.tvg",
		 .data = "rect.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Wrong magic",
		 .tst_fn = test_invalid,
		 .res_path = "data/tvg/invalid/magic.tvg",
		 .data = "magic.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Unsupported version",
		 .tst_fn = test_invalid,
		 .res_path = "data/tvg/invalid/version.tvg",
		 .data = "version.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Invalid coordinate range",
		 .tst_fn = test_invalid,
		 .res_path = "data/tvg/invalid/coord_range.tvg",
		 .data = "coord_range.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Custom color encoding",
		 .tst_fn = test_invalid,
		 .res_path = "data/tvg/invalid/custom_color.tvg",
		 .data = "custom_color.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Truncated file",
		 .tst_fn = test_invalid,
		 .res_path = "data/tvg/invalid/truncated.tvg",
		 .data = "truncated.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Empty file",
		 .tst_fn = test_invalid,
		 .res_path = "data/tvg/invalid/empty.tvg",
		 .data = "empty.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Absurd size",
		 .tst_fn = test_invalid,
		 .res_path = "data/tvg/invalid/max_size.tvg",
		 .data = "max_size.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Four billion rectangles",
		 .tst_fn = test_bogus_count,
		 .res_path = "data/tvg/invalid/huge_count.tvg",
		 .data = "huge_count.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Overlong VarUInt",
		 .tst_fn = test_bogus_count,
		 .res_path = "data/tvg/invalid/varuint_long.tvg",
		 .data = "varuint_long.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "tvg Monochrome pattern fill",
		 .tst_fn = test_mono_pattern,
		 .res_path = "data/tvg/valid/shades.tvg",
		 .data = "shades.tvg",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = NULL},
	}
};
