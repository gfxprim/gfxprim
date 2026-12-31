// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*

  Tests for gp_text_fit_width(), gp_text_fit() and gp_print_fit().

 */

#include <string.h>

#include <core/gp_common.h>
#include <core/gp_pixmap.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_fill.h>
#include <text/gp_text.h>

#include "tst_test.h"
#include "bearing_font.h"

struct fit_test {
	const char *str;
	/* The width is measured on this prefix of the string */
	const char *fits;
	gp_utf8_pos exp;
};

static const struct fit_test fit_tests[] = {
	{"abcdef", "abc", {3, 3}},
	{"abcdef", "abcdef", {6, 6}},
	/* Two bytes per character */
	{"\xc3\xa1\xc3\xa1\xc3\xa1\xc3\xa1", "\xc3\xa1\xc3\xa1", {4, 2}},
	{"\xc3\xa1\xc3\xa1\xc3\xa1\xc3\xa1", "\xc3\xa1\xc3\xa1\xc3\xa1\xc3\xa1", {8, 4}},
	/* Mixed widths */
	{"a\xe2\x82\xac" "b\xe2\x82\xac", "a\xe2\x82\xac" "b", {5, 3}},
	/* Stops before a truncated character */
	{"ab\xc3", "abcdef", {2, 2}},
	{"ab\xe2\x82", "abcdef", {2, 2}},
};

static int text_fit_width(void)
{
	gp_text_style style = GP_DEFAULT_TEXT_STYLE;
	unsigned int i;
	int fail = 0;

	for (i = 0; i < GP_ARRAY_SIZE(fit_tests); i++) {
		const struct fit_test *t = &fit_tests[i];
		gp_size width = gp_text_width(&style, GP_TEXT_BOX, t->fits);
		gp_utf8_pos ret = gp_text_fit_width(&style, t->str, width);

		if (ret.bytes != t->exp.bytes || ret.chars != t->exp.chars) {
			tst_msg("Test %u: fit %zu bytes %zu characters expected %zu bytes %zu characters",
			        i, ret.bytes, ret.chars, t->exp.bytes, t->exp.chars);
			fail++;
		}
	}

	/* Nothing fits into zero width */
	if (gp_text_fit_width(&style, "abc", 0).bytes) {
		tst_msg("Characters fit into zero width");
		fail++;
	}

	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * A shortened text must not be drawn out of the given width regardless of the
 * bearing of the first letter, and has to use as much of it as possible.
 */
static int text_fit_bearing(void)
{
	static const char *const texts[] = {"jabajaba", "babababa", "abababab"};
	const gp_coord off = 10, max_advance = 8;
	gp_pixmap *pixmap = gp_pixmap_alloc(100, 10, GP_PIXEL_RGB888);
	unsigned int i;
	int fail = 0;

	if (!pixmap) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	for (i = 0; i < GP_ARRAY_SIZE(texts); i++) {
		gp_coord box = gp_text_width(&bearing_font, GP_TEXT_BOX, texts[i]);
		gp_coord w, x, right;

		/* The dots and one letter fit in 24 pixels */
		for (w = 24; w < box; w++) {
			gp_fill(pixmap, 0xffffff);
			gp_text_fit(pixmap, &bearing_font, off, 0, w,
			            GP_ALIGN_RIGHT | GP_VALIGN_BELOW,
			            0x000000, 0xffffff, texts[i]);

			right = 0;
			for (x = 0; x < (gp_coord)pixmap->w; x++) {
				if (gp_getpixel(pixmap, x, 0) != 0xffffff)
					right = x + 1 - off;
			}

			if (right > w || right + max_advance <= w) {
				tst_msg("'%s' in %i pixels is %i pixels wide",
				        texts[i], w, right);
				fail++;
			}
		}
	}

	gp_pixmap_free(pixmap);
	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * All the characters look the same so the shortened texts have to look the same
 * as well, regardless of how many bytes the characters have.
 */
static int text_fit_utf8(void)
{
	const char *ascii = "aaaaaaaa";
	const char *utf8 = "a\xc3\xa1\xe2\x82\xac" "a\xc3\xa1\xe2\x82\xac" "a\xc3\xa1";
	gp_pixmap *exp = gp_pixmap_alloc(60, 10, GP_PIXEL_RGB888);
	gp_pixmap *res = gp_pixmap_alloc(60, 10, GP_PIXEL_RGB888);
	gp_size w;
	int fail = 0;

	if (!exp || !res) {
		tst_msg("Allocation failure");
		fail++;
		goto exit;
	}

	for (w = 12; w <= gp_text_width(&bearing_font, GP_TEXT_BOX, ascii); w++) {
		gp_fill(exp, 0xffffff);
		gp_fill(res, 0xffffff);

		gp_text_fit(exp, &bearing_font, 0, 0, w, GP_ALIGN_RIGHT | GP_VALIGN_BELOW,
		            0x000000, 0xffffff, ascii);
		gp_text_fit(res, &bearing_font, 0, 0, w, GP_ALIGN_RIGHT | GP_VALIGN_BELOW,
		            0x000000, 0xffffff, utf8);

		if (memcmp(exp->pixels, res->pixels, exp->bytes_per_row * exp->h)) {
			tst_msg("Multibyte text cut differently in %u pixels", w);
			fail++;
		}
	}

exit:
	gp_pixmap_free(exp);
	gp_pixmap_free(res);
	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * The gp_print_fit() has to draw the same as gp_text_fit() with the formatted
 * text, both for a text that fits and for a shortened one.
 */
static int print_fit(void)
{
	static const int aligns[] = {GP_ALIGN_LEFT, GP_ALIGN_CENTER, GP_ALIGN_RIGHT};
	const char *str = "jab -12 ba";
	gp_pixmap *exp = gp_pixmap_alloc(100, 10, GP_PIXEL_RGB888);
	gp_pixmap *res = gp_pixmap_alloc(100, 10, GP_PIXEL_RGB888);
	unsigned int i;
	gp_size w;
	int fail = 0;

	if (!exp || !res) {
		tst_msg("Allocation failure");
		fail++;
		goto exit;
	}

	for (i = 0; i < GP_ARRAY_SIZE(aligns); i++) {
		int flags = aligns[i] | GP_VALIGN_BELOW;

		for (w = 24; w < 90; w++) {
			gp_size exp_w, res_w;

			gp_fill(exp, 0xffffff);
			gp_fill(res, 0xffffff);

			exp_w = gp_text_fit(exp, &bearing_font, 5, 0, w, flags,
			                    0x000000, 0xffffff, str);
			res_w = gp_print_fit(res, &bearing_font, 5, 0, w, flags,
			                     0x000000, 0xffffff, "%s %i %s", "jab", -12, "ba");

			if (exp_w != res_w || exp_w > w) {
				tst_msg("Align %i width %u returned %u expected %u",
				        aligns[i], w, res_w, exp_w);
				fail++;
			}

			if (memcmp(exp->pixels, res->pixels, exp->bytes_per_row * exp->h)) {
				tst_msg("Align %i width %u drawn differently", aligns[i], w);
				fail++;
			}
		}
	}

exit:
	gp_pixmap_free(exp);
	gp_pixmap_free(res);
	return fail ? TST_FAILED : TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "Text fit testsuite",
	.tests = {
		{.name = "Text fit width",
		 .tst_fn = text_fit_width},
		{.name = "Text fit bearing",
		 .tst_fn = text_fit_bearing},
		{.name = "Text fit utf8",
		 .tst_fn = text_fit_utf8},
		{.name = "Print fit",
		 .tst_fn = print_fit},
		{}
	}
};
