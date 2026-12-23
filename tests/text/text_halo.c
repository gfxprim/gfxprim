// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * The halo is the text grown by halo * pixel_mul pixels in every direction,
 * the expected halo is computed from the pixels of the text.
 */

#include <core/gp_core.h>
#include <text/gp_text.h>
#include <text/gp_fonts.h>
#include <utils/gp_utf.h>
#include "tst_test.h"

static const char *str = "Hello World! jpqy ~@#$%";

/* Returns non-zero if any text pixel is within r pixels from x, y */
static int near_text(gp_pixmap *text, gp_coord x, gp_coord y, int r)
{
	gp_coord i, j;

	if (r <= 0)
		return 0;

	for (j = y - r; j <= y + r; j++) {
		for (i = x - r; i <= x + r; i++) {
			if (i < 0 || j < 0 ||
			    i >= (gp_coord)text->w || j >= (gp_coord)text->h)
				continue;

			if (gp_getpixel_raw(text, i, j))
				return 1;
		}
	}

	return 0;
}

/* The glyphs drawn one by one, as a label along a path would be */
static void draw_glyphs(gp_pixmap *pixmap, const gp_text_style *style,
                        gp_coord x, gp_coord y, int flags,
                        gp_pixel fg, gp_pixel bg)
{
	const char *s = str;
	uint32_t ch;
	int bearing = 0;

	while ((ch = gp_utf8_next(&s))) {
		x += gp_glyph_draw(pixmap, style, x, y, flags | bearing, fg, bg, ch);
		bearing = GP_TEXT_BEARING;
	}
}

static int check(const gp_text_style *style, int r)
{
	int aa = style->font->glyph_bitmap_format == GP_FONT_BITMAP_8BPP;
	/*
	 * The gp_glyph_draw() advance differs from the gp_text() one when the
	 * pixels or the characters are spaced, e.g. embolded.
	 */
	int by_glyph = !style->pixel_xspace && !style->char_xspace;
	int flags = GP_ALIGN_RIGHT | GP_VALIGN_BELOW;
	gp_size w = gp_text_width(style, GP_TEXT_LEN_BBOX, str) + 2 * r + 20;
	gp_size h = gp_text_height(style) + 2 * r + 20;
	gp_pixmap *text = gp_pixmap_alloc(w, h, GP_PIXEL_G8);
	gp_pixmap *halo = gp_pixmap_alloc(w, h, GP_PIXEL_G8);
	gp_pixmap *both = gp_pixmap_alloc(w, h, GP_PIXEL_G8);
	gp_pixmap *glyphs = gp_pixmap_alloc(w, h, GP_PIXEL_G8);
	gp_coord x0 = r + 10, y0 = r + 10, x, y;
	int ret = TST_PASSED, fails = 0;

	if (!text || !halo || !both || !glyphs) {
		ret = TST_UNTESTED;
		goto exit;
	}

	gp_fill(text, 0);
	gp_fill(halo, 0);
	gp_fill(both, 0);
	gp_fill(glyphs, 0);

	gp_text(text, style, x0, y0, flags, 255, 0, str);
	gp_text(halo, style, x0, y0, flags | GP_TEXT_HALO_ONLY, 2, 1, str);
	gp_text(both, style, x0, y0, flags | GP_TEXT_HALO, 2, 1, str);
	draw_glyphs(glyphs, style, x0, y0, flags | GP_TEXT_HALO_ONLY, 2, 1);

	for (y = 0; y < (gp_coord)h; y++) {
		for (x = 0; x < (gp_coord)w; x++) {
			gp_pixel exp_halo = near_text(text, x, y, r);
			gp_pixel exp_both = gp_getpixel_raw(text, x, y) ? 2 : exp_halo;

			/* The anti-aliased text is mixed with the halo */
			if (gp_getpixel_raw(text, x, y) && aa)
				exp_both = gp_getpixel_raw(both, x, y);

			if (gp_getpixel_raw(halo, x, y) != exp_halo ||
			    gp_getpixel_raw(both, x, y) != exp_both ||
			    (by_glyph && gp_getpixel_raw(glyphs, x, y) != exp_halo)) {
				if (fails++ < 5) {
					tst_msg("%s %ix%i: halo %u both %u glyphs %u expected %u %u",
					        style->font->family_name, x, y,
					        (unsigned)gp_getpixel_raw(halo, x, y),
					        (unsigned)gp_getpixel_raw(both, x, y),
					        (unsigned)gp_getpixel_raw(glyphs, x, y),
					        (unsigned)exp_halo, (unsigned)exp_both);
				}
				ret = TST_FAILED;
			}
		}
	}

exit:
	gp_pixmap_free(text);
	gp_pixmap_free(halo);
	gp_pixmap_free(both);
	gp_pixmap_free(glyphs);

	return ret;
}

/* All compiled in fonts with halo radius in font pixels and pixel multiplier */
static int check_fonts(int halo, int mul, int embold)
{
	gp_fonts_iter iter;
	const gp_font_face *font;
	int ret = TST_PASSED;

	for (font = gp_fonts_iter_font(&iter, 0, GP_FONTS_ITER_FIRST); font;
	     font = gp_fonts_iter_font(&iter, 0, GP_FONTS_ITER_NEXT)) {
		gp_text_style style = GP_DEFAULT_TEXT_STYLE;

		if (embold)
			gp_text_style_embold(&style, font, mul);
		else
			gp_text_style_normal(&style, font, mul);

		style.halo = halo;

		/* The embolded pixels overlap, the halo grows by halo pixels */
		if (check(&style, embold ? halo : halo * mul) != TST_PASSED)
			ret = TST_FAILED;
	}

	return ret;
}

static int halo_1(void)
{
	return check_fonts(1, 1, 0);
}

static int halo_2(void)
{
	return check_fonts(2, 1, 0);
}

static int halo_1_mul_2(void)
{
	return check_fonts(1, 2, 0);
}

static int halo_2_mul_3(void)
{
	return check_fonts(2, 3, 0);
}

static int halo_2_embold(void)
{
	return check_fonts(2, 1, 1);
}

static int halo_8bpp(void)
{
	gp_font_face *font = gp_font_face_fc_load("DejaVu Sans", 0, 16);
	gp_text_style style = GP_DEFAULT_TEXT_STYLE;
	int ret;

	if (!font)
		return TST_UNTESTED;

	style.font = font;
	style.halo = 2;

	ret = check(&style, 2);

	gp_font_face_free(font);

	return ret;
}

static int halo_0(void)
{
	gp_text_style style = GP_DEFAULT_TEXT_STYLE;

	style.halo = 0;

	return check(&style, 0);
}

const struct tst_suite tst_suite = {
	.suite_name = "Text halo",
	.tests = {
		{.name = "halo 1", .tst_fn = halo_1,
		 .flags = TST_CHECK_MALLOC},
		{.name = "halo 2", .tst_fn = halo_2,
		 .flags = TST_CHECK_MALLOC},
		{.name = "halo 1 mul 2", .tst_fn = halo_1_mul_2,
		 .flags = TST_CHECK_MALLOC},
		{.name = "halo 2 mul 3", .tst_fn = halo_2_mul_3,
		 .flags = TST_CHECK_MALLOC},
		{.name = "halo 2 embold", .tst_fn = halo_2_embold,
		 .flags = TST_CHECK_MALLOC},
		{.name = "halo 8BPP", .tst_fn = halo_8bpp},
		{.name = "halo 0", .tst_fn = halo_0,
		 .flags = TST_CHECK_MALLOC},
		{.name = NULL},
	}
};
