// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2010 Jiri "BlueBear" Dluhos
 *                         <jiri.bluebear.dluhos@gmail.com>
 *
 * Copyright (C) 2009-2024 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_text_metric.h
 * @brief A text metric.
 *
 * @image html images/fonts/glyph_metrics.png
 */
#ifndef TEXT_GP_TEXT_METRIC_H
#define TEXT_GP_TEXT_METRIC_H

#include <core/gp_types.h>
#include <utils/gp_utf_pos.h>
#include <text/gp_text_style.h>

/**
 * @brief What a text width measures.
 *
 * A string is laid out along a pen, each glyph bitmap is drawn at the pen plus
 * the glyph bearing_x and the pen then moves by the glyph advance plus the
 * style char_xspace.
 */
enum gp_text_width_type {
	/**
	 * @brief A distance the pen moves, i.e. where the next text starts.
	 *
	 * The advance of a string is a sum of the advances of its parts. Use
	 * it for text runs, cursors and spacing along with text drawn with
	 * GP_TEXT_BEARING.
	 */
	GP_TEXT_ADVANCE,
	/**
	 * @brief A room needed to draw the text.
	 *
	 * A distance from x to the last pixel gp_text() draws without
	 * GP_TEXT_BEARING, i.e. when the first glyph bitmap starts at x.
	 * Spaces at the start are included, spaces at the end are not. Use it
	 * for a size of a standalone text, e.g. a label.
	 */
	GP_TEXT_BOX,
	/**
	 * @brief A room needed to draw the text with GP_TEXT_BEARING.
	 *
	 * The GP_TEXT_BOX including the bearing of the first glyph, i.e. a
	 * distance from x to the last pixel gp_text() draws with
	 * GP_TEXT_BEARING. If the bearing is negative the text starts before x.
	 */
	GP_TEXT_BOX_BEARING,
	/**
	 * @brief A distance from the start of the box to the end of the advance.
	 *
	 * The GP_TEXT_ADVANCE without the bearing of the first glyph, i.e.
	 * where the next text starts after a text drawn at x without
	 * GP_TEXT_BEARING. Unlike the GP_TEXT_ADVANCE it's not a sum of its
	 * parts.
	 */
	GP_TEXT_BOX_ADVANCE,
};

/**
 * @brief Returns a width of font pixels as rendered.
 *
 * Each font pixel is pixel_xmul wide and there is pixel_xspace between them,
 * i.e. one less space than pixels. Zero pixels, e.g. an advance of a combining
 * mark, have zero width.
 *
 * @param style A text style + font formatting.
 * @param width A width in font pixels.
 *
 * @return Width in pixels.
 */
static inline gp_size gp_text_style_width(const gp_text_style *style, gp_size width)
{
	if (!width)
		return 0;

	return width * style->pixel_xmul + (width - 1) * style->pixel_xspace;
}

/**
 * @brief Returns a letter advance in horizontal direction.
 *
 * @param style A text style + font formatting
 * @param ch An unicode glyph.
 *
 * @return Horizontal advance in pixels.
 */
gp_size gp_glyph_advance_x(const gp_text_style *style, uint32_t ch);

/**
 * @brief Returns horizontal bearing.
 *
 * Bearing is a distance to be added to the x coordinate before we start
 * drawing a glyph bitmap. Bearing may be negative in some cases, typically for
 * letter 'J' and 'j'.
 *
 * @param style A text style + font formatting
 * @param ch An unicode glyph.
 *
 * @return Horizontal bearing in pixels.
 */
gp_ssize gp_glyph_bearing_x(const gp_text_style *style, uint32_t ch);

/**
 * @brief Calculates the width of the string drawn in the given style.
 *
 * @param style A text style + font formatting.
 * @param type Selects what is measured, see gp_text_width_type.
 * @param str A string.
 * @param len Maximal length of the string in characters.
 *
 * @return Width in pixels.
 */
gp_size gp_text_width_len(const gp_text_style *style, enum gp_text_width_type type,
                          const char *str, size_t len);

/**
 * @brief Calculates the width of the string drawn in the given style.
 *
 * @param style A text style + font formatting.
 * @param type Selects what is measured, see gp_text_width_type.
 * @param str A string.
 *
 * @return Width in pixels.
 */
gp_size gp_text_width(const gp_text_style *style, enum gp_text_width_type type, const char *str);

/**
 * @brief Calculates the GP_TEXT_BOX width, see gp_text_width_len().
 */
static inline gp_size gp_text_wbbox_len(const gp_text_style *style, const char *str, size_t len)
{
	return gp_text_width_len(style, GP_TEXT_BOX, str, len);
}

/**
 * @brief Calculates the GP_TEXT_BOX width, see gp_text_width().
 */
static inline gp_size gp_text_wbbox(const gp_text_style *style, const char *str)
{
	return gp_text_width(style, GP_TEXT_BOX, str);
}

/**
 * @brief Counts maximal width for len characters.
 *
 * @param style A text style + font formatting.
 * @param len A number of glyphs to draw.
 *
 * @return Width in pixels.
 */
gp_size gp_text_max_width(const gp_text_style *style, unsigned int len);

/**
 * @brief Counts average width for len characters.
 *
 * @param style A text style + font formatting.
 * @param len A number of glyphs to draw.
 *
 * @return Width in pixels.
 */
gp_size gp_text_avg_width(const gp_text_style *style, unsigned int len);

/**
 * @brief Returns maximal width for text written with len characters from str.
 *
 * First we find maximal advance of a character from the given string, then we
 * use that to compute maximal pen advance of len characters.
 *
 * @param style A text style + font formatting.
 * @param chars An UTF8 string.
 * @param len A number of glyphs to draw.
 *
 * @return Width in pixels.
 */
gp_size gp_text_max_width_chars(const gp_text_style *style, const char *chars,
                                unsigned int len);

/**
 * @brief Returns maximal text height.
 *
 * @param style A text style + font formatting.
 *
 * @return Height in pixels.
 */
gp_size gp_text_height(const gp_text_style *style);

/**
 * @brief Returns an ascent.
 *
 * Returns an ascent, the height from the baseline to the top of characters,
 * for the given text style.
 *
 * @param style A text style + font formatting.
 *
 * @return An ascent in pixels.
 */
gp_size gp_text_ascent(const gp_text_style *style);

/**
 * @brief Returns a descent.
 *
 * Returns a descend, the height from the baseline to the bottom of characters,
 * for the given text style.
 *
 * @param style A text style + font formatting.
 *
 * @return A descent in pixels.
 */
gp_size gp_text_descent(const gp_text_style *style);

/**
 * @brief Returns a line gap.
 *
 * Returns the extra space the font puts between lines on top of the
 * gp_text_height(), for the given text style. The distance between baselines
 * of two consecutive lines is gp_text_height() + gp_text_line_gap().
 *
 * @param style A text style + font formatting.
 *
 * @return A line gap in pixels, may be zero.
 */
gp_size gp_text_line_gap(const gp_text_style *style);

/**
 * @brief A text decoration type.
 */
enum gp_text_decor_type {
	/** @brief Underlined text. */
	GP_TEXT_DECOR_UNDERLINE,
	/** @brief Strikethrough the text. */
	GP_TEXT_DECOR_STRIKETHROUGH,
	/** @brief Line over the text. */
	GP_TEXT_DECOR_OVERLINE,
};

/**
 * @brief Returns where a text decoration goes for a text style.
 *
 * @param style A text style + font formatting.
 * @return A text decoration position in pixels above the baseline.
 */
gp_coord gp_text_decor_pos(const gp_text_style *style,
                           enum gp_text_decor_type decor_type);

/**
 * @brief Returns how thick a text decoration is for a text style.
 *
 * @param style A text style + font formatting.
 * @return A text decoration thickness in pixels, at least one.
 */
gp_size gp_text_decor_thickness(const gp_text_style *style,
                                enum gp_text_decor_type decor_type);

/**
 * @brief Counts how many characters will fit into a width pixels.
 *
 * The longest prefix whose GP_TEXT_BOX is at most width pixels wide.
 *
 * @param style A text style.
 * @param str An UTF-8 string.
 * @param width Width in pixels.
 *
 * @return A position in the string after the last character that fits, i.e. how
 *         many bytes and characters from the string will fit the space.
 */
gp_utf8_pos gp_text_fit_width(const gp_text_style *style, const char *str,
                              gp_size width);

/**
 * @brief Where a text can be wrapped, see gp_text_wrap().
 */
enum gp_text_wrap_type {
	/**
	 * @brief Wrap at the Unicode line break opportunities.
	 *
	 * Lines are wrapped after spaces and hyphens, between CJK ideographs,
	 * but not before closing punctuation or around no-break spaces.
	 */
	GP_TEXT_WRAP_UNICODE = 0,
	/**
	 * @brief Wrap only at spaces.
	 *
	 * Lines are wrapped only after the spaces where the Unicode line
	 * breaking allows it, words with hyphens or CJK text are kept together.
	 */
	GP_TEXT_WRAP_SPACES,
};

/**
 * @brief Finds the first row of a text wrapped to a width.
 *
 * The row ends at the last line break opportunity that fits into the width,
 * or after a newline, whichever comes first. If there is no line break
 * opportunity the word is cut, combining marks are kept with their base
 * character.
 *
 * Spaces and newlines at the end of the row do not have to fit and are not
 * part of the returned length. Spaces that follow a newline are kept at the
 * start of the next row.
 *
 * The rows fit the width with any horizontal alignment. Spaces at the start
 * of a row are counted into the width.
 *
 * The string pointer is moved to the start of the next row. It always moves
 * unless the string is empty, a character that does not fit is a row on its
 * own, so that all rows of a text can be drawn with:
 *
 * @code
 * while (*str) {
 *	const char *row = str;
 *	gp_utf8_pos len = gp_text_wrap(style, &str, width, GP_TEXT_WRAP_UNICODE);
 *
 *	gp_text_ext(pixmap, style, x, y, flags, fg, bg, row, len.chars);
 *
 *	y += row_h;
 * }
 * @endcode
 *
 * @param style A text style.
 * @param str A pointer to an UTF-8 string, moved to the start of the next row.
 * @param width Width in pixels.
 * @param type Where the text can be wrapped.
 *
 * @return The length of the row to draw, zero for an empty row.
 */
gp_utf8_pos gp_text_wrap(const gp_text_style *style, const char **str,
                         gp_size width, enum gp_text_wrap_type type);

/**
 * @brief Returns position between string characters given an x pixel coordinate
 *        from the pen origin of the rendered string. The return value is
 *        between [0, number of characters], where 0 means cursor before string
 *        and the number of characters cursor after string.
 *
 * The character boundaries are where the pen is between glyphs, i.e. the
 * string has to be drawn with GP_TEXT_BEARING for the boundaries to match
 * what is on the screen.
 *
 * @param style A text style.
 * @param str An UTF8 string.
 * @param x_off Horizontal offset from the pen origin in pixels.
 *
 * @return A cursor position in the string.
 */
gp_size gp_text_cur_pos(const gp_text_style *style, const char *str, gp_coord x_off);

#endif /* TEXT_GP_TEXT_METRIC_H */
