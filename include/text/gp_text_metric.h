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

enum gp_text_len_type {
	/*
	 * Return bounding box, i.e. for the last letter return the greater of
	 * advance and letter width. This makes sure that the resulting size
	 * will fit the text.
	 */
	GP_TEXT_LEN_BBOX,
	/*
	 * Returns advance, i.e. where next letter would start after a string
	 * would have been printed. This may return slightly less than the
	 * GP_TEXT_LEN_BBOX.
	 */
	GP_TEXT_LEN_ADVANCE,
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
 * @param type Select if we want a bounding box or advance.
 * @param str A string.
 * @param len Maximal lenght of the string.
 *
 * @return Width in pixels.
 */
gp_size gp_text_width_len(const gp_text_style *style, enum gp_text_len_type type,
                          const char *str, size_t len);

/**
 * @brief Calculates bounding box width of the string drawn in the given style.
 *
 * @param style A text style + font formatting.
 * @param str A string.
 * @param len Maximal lenght of the string.
 *
 * @return Width in pixels.
 */
static inline gp_size gp_text_wbbox_len(const gp_text_style *style, const char *str, size_t len)
{
	return gp_text_width_len(style, GP_TEXT_LEN_BBOX, str, len);
}

/**
 * @brief Calculates the width of the string drawn in the given style.
 *
 * @param style A text style + font formatting.
 * @param type Select if we want a bounding box or advance.
 * @param str A string.
 *
 * @return Width in pixels.
 */
gp_size gp_text_width(const gp_text_style *style, enum gp_text_len_type type, const char *str);

/**
 * @brief Calculates bounding box width of the string drawn in the given style.
 *
 * @param style A text style + font formatting.
 * @param str A string.
 *
 * @return Width in pixels.
 */
static inline gp_size gp_text_wbbox(const gp_text_style *style, const char *str)
{
	return gp_text_width(style, GP_TEXT_LEN_BBOX, str);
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
 * First we find maximal width of an character from the given string, then we
 * use that to compute maximal width. Note that first and last character needs
 * special handling due to bearing and advance.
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
 *        from the start of the rendered string. The return value is between
 *        [0, strlen(str)], where 0 means cursor before string and strlen(str)
 *        cursor after string.
 *
 * @param style A text style.
 * @param str An UTF8 string.
 * @param x_off Horizontal offset in the rendered string in pixel.
 *
 * @return A cursor position in the string.
 */
gp_size gp_text_cur_pos(const gp_text_style *style, const char *str, gp_coord x_off);

#endif /* TEXT_GP_TEXT_METRIC_H */
