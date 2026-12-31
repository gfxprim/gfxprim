// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <core/gp_core.h>
#include <text/gp_text.h>
#include "tst_test.h"

/*
 * A font where all characters are the same 4x4 rectangle, only the '^' has no
 * pixels and zero advance.
 */
static uint8_t mark_glyphs[] = {
	/* width, height, bearing_x, bearing_y, advance_x, bitmap */
	4, 4, 0, 4, 6, 0xf0, 0xf0, 0xf0, 0xf0,
	/* '^' */
	0, 0, 0, 0, 0,
};

static gp_glyph_offset mark_offsets[0x60] = {
	['^' - 0x20] = 9,
};

static gp_font_face mark_face = {
	.family_name = "mark",
	.ascent = 4,
	.descent = 1,
	.max_glyph_width = 4,
	.max_glyph_advance = 6,
	.glyph_bitmap_format = GP_FONT_BITMAP_1BPP,
	.glyph_tables = 1,
	.glyphs = {
		{
			.glyphs = mark_glyphs,
			.offsets = mark_offsets,
			.min_glyph = 0x20,
			.max_glyph = 0x7f,
		},
	},
};

/*
 * A glyph with zero advance must not move the text after it, not even in a
 * style with spaces between pixels.
 */
static int zero_advance(void)
{
	gp_text_style style = {
		.font = &mark_face,
		.pixel_xmul = 2,
		.pixel_ymul = 2,
		.pixel_xspace = 3,
		.pixel_yspace = 1,
	};
	int flags = GP_ALIGN_RIGHT | GP_VALIGN_BELOW;
	gp_pixmap *exp = gp_pixmap_alloc(100, 30, GP_PIXEL_RGB888);
	gp_pixmap *res = gp_pixmap_alloc(100, 30, GP_PIXEL_RGB888);
	int ret = TST_FAILED;

	if (!exp || !res) {
		tst_msg("Allocation failure");
		goto exit;
	}

	if (gp_glyph_advance_x(&style, '^')) {
		tst_msg("Zero advance is %i", (int)gp_glyph_advance_x(&style, '^'));
		goto exit;
	}

	gp_fill(exp, 0);
	gp_text(exp, &style, 10, 5, flags, 0xffffff, 0, "aa");

	gp_fill(res, 0);
	gp_text(res, &style, 10, 5, flags, 0xffffff, 0, "a^a");

	if (memcmp(exp->pixels, res->pixels, exp->bytes_per_row * exp->h)) {
		tst_msg("Zero advance glyph moved the text");
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_pixmap_free(exp);
	gp_pixmap_free(res);
	return ret;
}

const struct tst_suite tst_suite = {
	.suite_name = "Text metric testsuite",
	.tests = {
		{.name = "zero advance",
		 .tst_fn = zero_advance,
		 .flags = TST_CHECK_MALLOC},

		{.name = NULL},
	}
};
