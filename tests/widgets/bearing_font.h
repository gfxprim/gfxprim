// SPDX-License-Identifier: GPL-2.1-or-later

#ifndef TESTS_WIDGETS_BEARING_FONT_H
#define TESTS_WIDGETS_BEARING_FONT_H

#include <text/gp_font.h>
#include <text/gp_text_style.h>

/*
 * A font where all characters are the same 4x4 rectangle, only the 'b' has a
 * positive and the 'j' a negative bearing and there is no space after the '.'.
 */
static uint8_t bearing_glyphs[] = {
	/* width, height, bearing_x, bearing_y, advance_x, bitmap */
	4, 4, 0, 4, 6, 0xf0, 0xf0, 0xf0, 0xf0,
	/* 'b' */
	4, 4, 2, 4, 8, 0xf0, 0xf0, 0xf0, 0xf0,
	/* 'j' */
	4, 4, (uint8_t)-2, 4, 6, 0xf0, 0xf0, 0xf0, 0xf0,
	/* '.' */
	4, 4, 0, 4, 4, 0xf0, 0xf0, 0xf0, 0xf0,
};

static gp_glyph_offset bearing_offsets[0x60] = {
	['.' - 0x20] = 27,
	['b' - 0x20] = 9,
	['j' - 0x20] = 18,
};

static gp_font_face bearing_face = {
	.family_name = "bearing",
	.ascent = 4,
	.descent = 1,
	.max_glyph_width = 4,
	.max_glyph_advance = 8,
	.glyph_bitmap_format = GP_FONT_BITMAP_1BPP,
	.glyph_tables = 1,
	.glyphs = {
		{
			.glyphs = bearing_glyphs,
			.offsets = bearing_offsets,
			.min_glyph = 0x20,
			.max_glyph = 0x7f,
		},
	},
};

static gp_text_style bearing_font = {
	.font = &bearing_face,
	.pixel_xmul = 1,
	.pixel_ymul = 1,
};

#endif /* TESTS_WIDGETS_BEARING_FONT_H */
