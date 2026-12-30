// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2010 Jiri "BlueBear" Dluhos
 *                         <jiri.bluebear.dluhos@gmail.com>
 *
 * Copyright (C) 2009-2021 Cyril Hrubis <metan@ucw.cz>
 */

#include <core/gp_common.h>
#include <utils/gp_utf.h>
#include <text/gp_text_metric.h>

extern gp_text_style gp_default_style;

static const gp_text_style *assert_style(const gp_text_style *style)
{
	if (style == NULL)
		style = &gp_default_style;

	GP_ASSERT(style->font != NULL);

	return style;
}

/*
 * A position w font pixels from the pen: each font pixel starts
 * pixel_xmul + pixel_xspace after the previous one, which is how the
 * renderer places a glyph bitmap at its bearing_x.
 */
static gp_coord multiply_pos(const gp_text_style *style, int w)
{
	return w * (style->pixel_xmul + style->pixel_xspace);
}

static gp_coord pen_advance(const gp_text_style *style, const gp_glyph *glyph)
{
	return gp_text_style_width(style, glyph->advance_x) + style->char_xspace;
}

/* One past the last column of a glyph bitmap drawn at the pen */
static gp_coord glyph_right(const gp_text_style *style, const gp_glyph *glyph, gp_coord pen)
{
	return pen + multiply_pos(style, glyph->bearing_x) +
	       gp_text_style_width(style, glyph->width);
}

gp_size gp_glyph_advance_x(const gp_text_style *style, uint32_t ch)
{
	style = assert_style(style);

	return pen_advance(style, gp_glyph_get(style->font, ch));
}

gp_ssize gp_glyph_bearing_x(const gp_text_style *style, uint32_t ch)
{
	style = assert_style(style);

	return multiply_pos(style, gp_glyph_get(style->font, ch)->bearing_x);
}

gp_size gp_text_width_len(const gp_text_style *style, enum gp_text_width_type type,
                          const char *str, size_t len)
{
	gp_coord pen = 0, box = 0, first_bearing = 0;
	size_t i;
	uint32_t ch;

	style = assert_style(style);

	for (i = 0; str && i < len && (ch = gp_utf8_next(&str)); i++) {
		const gp_glyph *glyph = gp_glyph_get(style->font, ch);

		if (!i)
			first_bearing = multiply_pos(style, glyph->bearing_x);

		if (glyph->width)
			box = GP_MAX(box, glyph_right(style, glyph, pen) - first_bearing);

		pen += pen_advance(style, glyph);
	}

	switch (type) {
	case GP_TEXT_ADVANCE:
		return pen;
	case GP_TEXT_BOX:
		return box;
	case GP_TEXT_BOX_BEARING:
		return box ? GP_MAX(0, box + first_bearing) : 0;
	case GP_TEXT_BOX_ADVANCE:
		return GP_MAX(0, pen - first_bearing);
	}

	return 0;
}

gp_size gp_text_width(const gp_text_style *style, enum gp_text_width_type type, const char *str)
{
	return gp_text_width_len(style, type, str, SIZE_MAX);
}

gp_size gp_text_max_width(const gp_text_style *style, unsigned int len)
{
	style = assert_style(style);

	if (len == 0)
		return 0;

	return len * (gp_text_style_width(style, style->font->max_glyph_advance) +
	              style->char_xspace);
}

gp_size gp_text_avg_width(const gp_text_style *style, unsigned int len)
{
	style = assert_style(style);

	if (len == 0)
		return 0;

	return len * (gp_text_style_width(style, gp_font_avg_advance_x(style->font)) +
	              style->char_xspace);
}

gp_size gp_text_max_width_chars(const gp_text_style *style, const char *chars,
                              unsigned int len)
{
	style = assert_style(style);

	if (len == 0)
		return 0;

	if (!chars)
		return gp_text_max_width(style, len);

	gp_coord max = 0;
	uint32_t ch;

	while ((ch = gp_utf8_next(&chars)))
		max = GP_MAX(max, pen_advance(style, gp_glyph_get(style->font, ch)));

	return len * max;
}

/* Ascend, Descend, Height -- far easier */

/*
 * A distance of rows font pixel rows, as rendered: every row is multiplied and
 * the spacing goes between them.  Signed, since a position can be below the
 * baseline, and the same expression measures a distance from the baseline to
 * the top of a row as measures the height of that many rows.
 */
static gp_coord multiply_height(const gp_text_style *style, int h)
{
	return h * style->pixel_ymul + (h - 1) * style->pixel_yspace;
}

gp_size gp_text_height(const gp_text_style *style)
{
	style = assert_style(style);

	unsigned int height = gp_font_ascent(style->font) + gp_font_descent(style->font);

	return multiply_height(style, height);
}

gp_size gp_text_ascent(const gp_text_style *style)
{
	style = assert_style(style);

	return multiply_height(style, style->font->ascent);
}

gp_size gp_text_descent(const gp_text_style *style)
{
	style = assert_style(style);

	return multiply_height(style, gp_font_descent(style->font));
}

gp_size gp_text_line_gap(const gp_text_style *style)
{
	style = assert_style(style);

	return gp_font_line_gap(style->font) *
	       (style->pixel_ymul + style->pixel_yspace);
}

gp_coord gp_text_decor_pos(const gp_text_style *style,
                           enum gp_text_decor_type text_decor)
{
	style = assert_style(style);

	switch (text_decor) {
	case GP_TEXT_DECOR_UNDERLINE:
		return multiply_height(style, gp_font_underline_pos(style->font));
	case GP_TEXT_DECOR_STRIKETHROUGH:
		return multiply_height(style, gp_font_strike_pos(style->font));
	case GP_TEXT_DECOR_OVERLINE:
		return multiply_height(style, gp_font_overline_pos(style->font));
	}

	return 0;
}

gp_size gp_text_decor_thickness(const gp_text_style *style,
                                enum gp_text_decor_type text_decor)
{
	style = assert_style(style);

	switch (text_decor) {
	case GP_TEXT_DECOR_UNDERLINE:
		return multiply_height(style, gp_font_underline_thickness(style->font));
	case GP_TEXT_DECOR_STRIKETHROUGH:
		return multiply_height(style, gp_font_strike_thickness(style->font));
	case GP_TEXT_DECOR_OVERLINE:
		return multiply_height(style, gp_font_overline_thickness(style->font));
	}

	return 0;
}

gp_utf8_pos gp_text_fit_width(const gp_text_style *style, const char *str,
                              gp_size width)
{
	gp_coord pen = 0, first_bearing = 0;
	gp_utf8_pos ret = gp_utf8_pos_first();
	const char *next = str;
	uint32_t ch;

	style = assert_style(style);

	while ((ch = gp_utf8_next(&next))) {
		const gp_glyph *glyph = gp_glyph_get(style->font, ch);

		if (!ret.chars)
			first_bearing = multiply_pos(style, glyph->bearing_x);

		if (glyph->width &&
		    glyph_right(style, glyph, pen) - first_bearing > (gp_coord)width)
			break;

		pen += pen_advance(style, glyph);
		ret.bytes = next - str;
		ret.chars++;
	}

	return ret;
}

gp_utf8_pos gp_text_wrap(const gp_text_style *style, const char **str,
                         gp_size width, enum gp_text_wrap_type type)
{
	const char *start = *str, *next = *str;
	/* The last line break opportunity, start of the next row and row length */
	const char *brk = NULL;
	gp_utf8_pos brk_len = gp_utf8_pos_first();
	/* End of the row without the trailing spaces and newlines */
	gp_utf8_pos len = gp_utf8_pos_first();
	/* Start of the last character including its combining marks */
	gp_utf8_pos cut = gp_utf8_pos_first();
	gp_utf8_pos pos = gp_utf8_pos_first();
	gp_coord pen = 0, first_bearing = 0;
	uint32_t ch, prev = 0;

	style = assert_style(style);

	for (;;) {
		const gp_glyph *glyph;
		enum gp_utf_brk brk_type = GP_UTF_BRK_NONE;

		*str = next;
		ch = gp_utf8_next(&next);

		if (!ch) {
			/* Skip a byte of an invalid UTF-8 */
			if (*str == start && **str)
				(*str)++;

			return len;
		}

		if (prev)
			brk_type = gp_utf_break(prev, ch);

		if (brk_type == GP_UTF_BRK_MANDATORY)
			return len;

		/* Spaces at the start of the text are not a row on their own */
		if (brk_type == GP_UTF_BRK_ALLOWED && len.chars &&
		    (prev == ' ' || type == GP_TEXT_WRAP_UNICODE)) {
			brk = *str;
			brk_len = len;
		}

		/* The base character decides breaks for the combining marks */
		if (brk_type != GP_UTF_BRK_NONE || !gp_utf_brk_combining(ch)) {
			cut = pos;
			prev = ch;
		}

		glyph = gp_glyph_get(style->font, ch);

		if (!pos.chars)
			first_bearing = multiply_pos(style, glyph->bearing_x);

		pos.bytes = next - start;
		pos.chars++;

		if (ch != ' ' && !gp_utf_break_mandatory(ch)) {
			if (glyph_right(style, glyph, pen) - first_bearing > (gp_coord)width) {
				if (brk) {
					*str = brk;
					return brk_len;
				}

				if (cut.chars) {
					*str = start + cut.bytes;
					return cut;
				}
			}

			len = pos;
		}

		pen += pen_advance(style, glyph);
	}
}

gp_size gp_text_cur_pos(const gp_text_style *style, const char *str, gp_coord x_off)
{
	gp_coord pen = 0;
	gp_size len = 0;
	uint32_t ch;

	style = assert_style(style);

	while ((ch = gp_utf8_next(&str))) {
		gp_coord advance = pen_advance(style, gp_glyph_get(style->font, ch));

		if (pen + advance/2 > x_off)
			break;

		pen += advance;
		len++;
	}

	return len;
}
