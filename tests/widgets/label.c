// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2021 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <widgets/gp_widgets.h>
#include <widgets/gp_widget_gfx.h>
#include "tst_test.h"
#include "common.h"
#include "bearing_font.h"

static int label_new_free(void)
{
	const char *text = "Label text";
	gp_widget *label;

	label = gp_widget_label_new(text, 0, 0);
	if (!label) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	if (strcmp(gp_widget_label_get(label), text)) {
		tst_msg("Wrong label text");
		return TST_FAILED;
	}

	if (gp_widget_label_tattr_get(label) != 0) {
		tst_msg("Wrong label text attribute %i expected 0",
		         gp_widget_label_tattr_get(label));
		return TST_FAILED;
	}

	if (gp_widget_label_width_get(label) != 0) {
		tst_msg("Wrong label width %u expected 0",
			gp_widget_label_width_get(label));
		return TST_FAILED;
	}

	gp_widget_free(label);

	return TST_PASSED;
}

static int label_printf_new_free(void)
{
	const char *text = "A very long label text!";
	gp_widget *label;

	label = gp_widget_label_printf_new(GP_TATTR_MONO, "%s", text);
	if (!label) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	if (strcmp(gp_widget_label_get(label), text)) {
		tst_msg("Wrong label text");
		return TST_FAILED;
	}

	if (gp_widget_label_tattr_get(label) != GP_TATTR_MONO) {
		tst_msg("Wrong label text attribute %i expected %i",
		         gp_widget_label_tattr_get(label), GP_TATTR_MONO);
		return TST_FAILED;
	}

	if (gp_widget_label_width_get(label) != 0) {
		tst_msg("Wrong label width %u expected 0",
			gp_widget_label_width_get(label));
		return TST_FAILED;
	}

	gp_widget_free(label);

	return TST_PASSED;
}

static int label_append_set_printf(void)
{
	gp_widget *label;
	const char *set_text = "Now something completely different";
	const char *print_text = "My hovercraft is full of eels";

	label = gp_widget_label_new("Hello ", 0, 0);
	if (!label) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_label_append(label, "world!");

	if (strcmp(gp_widget_label_get(label), "Hello world!")) {
		tst_msg("Wrong label text after append");
		return TST_FAILED;
	}

	gp_widget_label_set(label, set_text);

	if (strcmp(gp_widget_label_get(label), set_text)) {
		tst_msg("Wrong label text after set");
		return TST_FAILED;
	}

	gp_widget_label_printf(label, "%s", print_text);

	if (strcmp(gp_widget_label_get(label), print_text)) {
		tst_msg("Wrong label text after printf");
		return TST_FAILED;
	}

	if (gp_widget_label_tattr_get(label) != 0) {
		tst_msg("Wrong label text attribute %i expected 0",
		         gp_widget_label_tattr_get(label));
		return TST_FAILED;
	}

	if (gp_widget_label_width_get(label) != 0) {
		tst_msg("Wrong label width %u expected 0",
			gp_widget_label_width_get(label));
		return TST_FAILED;
	}

	gp_widget_free(label);

	return TST_PASSED;
}

static int label_tattr_set(void)
{
	gp_widget *label;

	label = gp_widget_label_new("Label text", 0, 0);
	if (!label) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	if (gp_widget_label_tattr_get(label) != 0) {
		tst_msg("Wrong label text attribute %i expected 0",
		         gp_widget_label_tattr_get(label));
		return TST_FAILED;
	}

	gp_widget_tattr attr = GP_TATTR_LARGE | GP_TATTR_BOLD;

	gp_widget_label_tattr_set(label, attr);

	if (gp_widget_label_tattr_get(label) != attr) {
		tst_msg("Wrong label text attribute %i expected %i",
		         gp_widget_label_tattr_get(label), attr);
		return TST_FAILED;
	}

	gp_widget_free(label);

	return TST_PASSED;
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

const struct tst_suite tst_suite = {
	.suite_name = "label testsuite",
	.tests = {
		{.name = "label new free",
		 .tst_fn = label_new_free,
		 .flags = TST_CHECK_MALLOC},

		{.name = "label printf new free",
		 .tst_fn = label_printf_new_free,
		 .flags = TST_CHECK_MALLOC},

		{.name = "label append set printf",
		 .tst_fn = label_append_set_printf,
		 .flags = TST_CHECK_MALLOC},

		{.name = "label tattr set",
		 .tst_fn = label_tattr_set,
		 .flags = TST_CHECK_MALLOC},

		{.name = "text fit bearing",
		 .tst_fn = text_fit_bearing},

		{.name = "text fit utf8",
		 .tst_fn = text_fit_utf8},

		{.name = NULL},
	}
};
