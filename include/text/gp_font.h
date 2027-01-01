// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_font.h
 * @brief An in-memory font description.
 *
 * @image html images/fonts/glyph_metrics.png
 */
#ifndef TEXT_GP_FONT_H
#define TEXT_GP_FONT_H

#include <stddef.h>
#include <stdint.h>

#define GP_FONT_NAME_MAX 64

/**
 * @brief A data describing single Glyph.
 *
 * Note that glyph do not necessarily correspond to one character (for example
 * ligature is a glyph but corresponds to at least two characters).
 *
 * The glyphs are rendered to horizontal baseline, vertical rendering is not
 * supported.
 *
 * The structure could contain glyphs of different BPP and information about
 * the bitmap format is stored in the font structure. The bitmap lines are byte
 * aligned.
 */
typedef struct gp_glyph {
	/** @brief Bitmap width in pixels. */
	uint8_t width;

	/** @brief Bitmap heigth in pixels. */
	uint8_t height;

	/** @brief An X offset to be applied before we start drawing. */
	int8_t bearing_x;

	/** @brief An Y offset from baseline to the top of the bitmap. */
	int8_t bearing_y;

	/**
	 * @brief An offset to be applied after drawing.
	 *
	 * This defines a basepoint for next glyph.
	 */
	uint8_t advance_x;

	/**
	 * @brief A character bitmap.
	 *
	 * This is width * height * depth bits rounded up to closest whole
	 * byte.
         */
	uint8_t bitmap[];
} gp_glyph;

/**
 * @brief Glyph bitmap data format.
 *
 * Defines depth for the gp_glyph::bitmap.
 */
typedef enum gp_font_bitmap_format {
	/** @brief 1 bit per pixel. */
	GP_FONT_BITMAP_1BPP,
	/** @brief 8 bit per pixel. */
	GP_FONT_BITMAP_8BPP,
} gp_font_bitmap_format;

/**
 * @brief Font style bitflags.
 *
 * The monospace and regular font flags can be bitwise combined with bold and
 * italic.
 */
typedef enum gp_font_style {
	/** @brief Regular font. */
	GP_FONT_REGULAR = 0x00,
	/** @brief Monospace font. */
	GP_FONT_MONO = 0x01,
	/** @brief Bold font. */
	GP_FONT_BOLD = 0x02,
	/** @brief Italic font. */
	GP_FONT_ITALIC = 0x04,
	/** @brief Font style mask */
	GP_FONT_STYLE_MASK = 0x0f,
	/**
	 * @brief A fallback flag.
	 *
	 * If passed the font lookup functions always return some font possibly
	 * the default compiled-in font
	 */
	GP_FONT_FALLBACK = 0x10,
} gp_font_style;

#define GP_FONT_STYLE(x) ((x) & GP_FONT_STYLE_MASK)

typedef uint32_t gp_glyph_offset;
#define GP_NOGLYPH UINT32_MAX

/**
 * @brief An unicode glyphs block.
 */
typedef struct gp_glyphs {
	/**
	 * @brief Pointer to glyph bitmap buffer.
	 *
	 * This is a buffer with all glyph pixmaps.
	 */
	void *glyphs;

	/**
	 * @brief Offsets to the glyph data.
	 *
	 * If offsets is NULL offset is the same for all glyphs and saved in
	 * gp_glyphs::offset instead.
	 */
	gp_glyph_offset *offsets;
	/**
	 * @brief An offset to the glyph data.
	 *
	 * If all offsets are the same gp_glyphs::offsets is NULL and the
	 * glyphs are stored at multiples of this offset.
	 */
	gp_glyph_offset offset;

	/**
	 * @brief First character in glyphs table.
	 *
	 * For table 0 which is ASCII this is set to 0x20.
	 */
	uint32_t min_glyph;
	/**
	 * @brief Last character in glyphs table.
	 *
	 * For table 0 which is ASCII this is set to 0x7f.
	 */
	uint32_t max_glyph;
} gp_glyphs;

typedef struct gp_font_face gp_font_face;

/**
 * @brief Font loader callback.
 *
 * When TrueType font is loaded the ASCII part is pre-rendered into the memory,
 * any other characters are loaded on-demand when needed.
 */
typedef struct gp_font_face_ops {
	/**
	 * @brief Callback to load a glyph.
	 *
	 * @param self A font face.
	 * @param ch An unicode glyph.
	 *
	 * @return A pointer to loaded glyph or NULL if it's not in a font.
	 */
	gp_glyph *(*glyph_load)(const gp_font_face *self, uint32_t ch);
	/**
	 * @brief Callback to free a font.
	 *
	 * @param self A font face.
	 */
	void (*font_free)(gp_font_face *self);
} gp_font_face_ops;

/**
 * @brief A font face.
 *
 * A group of unicode blocks for a given font.
 */
struct gp_font_face {
	/** @brief Font family name - eg. Sans, Serif ... */
	char family_name[GP_FONT_NAME_MAX];

	/** @brief A #gp_font_style flags. */
	uint8_t style;

	/**
	 * @brief A number of glyph tables in this font.
	 *
	 * The size of gp_font_face::glyphs array.
	 */
	uint8_t glyph_tables;

	/** @brief Maximal height of font glyph from baseline to the top. */
	uint16_t ascent;

	/** @brief Maximal length of font glyph from baseline to the bottom. */
	uint16_t descent;

	/**
	 * @brief Maximal width of font glyph.
	 *
	 * Basically maximum of glyph->width + glyph->bearing_x for all font
	 * glyphs.
	 */
	uint16_t max_glyph_width;

	/**
	 * @brief Maximal glyph advance.
	 */
	uint16_t max_glyph_advance;

	/**
	 * @brief An average glyph advance.
	 */
	uint16_t avg_glyph_advance;

	/**
	 * @brief The em size, in pixels.
	 *
	 * Zero if the font does not say.
	 */
	uint16_t em;

	/**
	 * @brief The height of lowercase 'x' above baseline.
	 *
	 * Zero if the font does not say.
	 */
	uint16_t x_height;

	/**
	 * @brief Height of an uppercase 'H' letter above the baseline.
	 *
	 * Zero if the font does not say.
	 */
	uint16_t cap_height;

	/**
	 * @brief Advance of a '0' digit.
	 *
	 * Digits width are usually the same width in a font, which means we
	 * can compute a rendered number width by multiplying this by number of
	 * digits.
	 *
	 * Zero if the font does not say.
	 */
	uint16_t ch_width;

	/**
	 * @brief Extra space between lines, on top of ascent + descent.
	 *
	 * Zero for most fonts.
	 */
	uint16_t line_gap;

	/**
	 * @brief Underline position, in pixels above the baseline.
	 *
	 * Negative, since an underline goes below the baseline.
	 *
	 * Zero if the font does not say.
	 */
	int16_t underline_pos;

	/** @brief Underline thickness in pixels, zero if the font does not say. */
	uint16_t underline_thickness;

	/**
	 * @brief Strikethrough position, in pixels above the baseline.
	 *
	 * Positive, a strikethrough crosses the lowercase letters.
	 *
	 * Zero if the font does not say.
	 */
	int16_t strike_pos;

	/** @brief Strikethrough thickness in pixels, zero if the font does not say. */
	uint16_t strike_thickness;

	/**
	 * @brief Overline position, in pixels above the baseline.
	 *
	 * Positive and above the ascent, since an overline goes over the
	 * letters and the accents reach the ascent.
	 *
	 * Zero if the font does not say.
	 */
	int16_t overline_pos;

	/**
	 * @brief Overline thickness in pixels.
	 *
	 * Zero if the font does not say.
	 */
	uint16_t overline_thickness;

	/**
	 * @brief Bitmap format for all glyphs.
	 */
	gp_font_bitmap_format glyph_bitmap_format;

	/**
	 * @brief On demand loader used for non-ASCII unicode glyphs.
	 */
	const gp_font_face_ops *ops;
	void *priv;

	/**
	 * @brief Glyph tables.
	 *
	 * NULL terminated array of glyph tables sorted by the max_glyph, i.e.
	 * the ASCII which ends at 0x7f should be first.
	 */
	gp_glyphs glyphs[];
};

/**
 * @brief Unicode block ids.
 *
 * All fonts must include the LATIN_BASIC table and it has to be the first
 * table in the font. The table may be empty, e.g. in a symbol font, then the
 * LATIN_BASIC flag is not set.
 */
typedef enum gp_font_ucode_block {
	/** @brief ASCII block 0x20 - 0x7f */
	GP_UCODE_LATIN_BASIC = 0x0001,
	/** @brief Latin suplement 0xa0 - 0xff */
	GP_UCODE_LATIN_SUP = 0x0002,
	/** @brief Latin extended A 0x100 - 0x17e */
	GP_UCODE_LATIN_EXT_A = 0x0004,
	/** @brief Greek 0x384 - 0x3ce */
	GP_UCODE_GREEK = 0x0008,
	/** @brief Cyrilic 0x340 - 0x45f */
	GP_UCODE_CYRILIC = 0x0010,
	/** @brief Punctuation 0x20xx */
	GP_UCODE_PUNCTUATION = 0x0020,
	/** @brief Subscript and superscript 0x2070 - 0x208e */
	GP_UCODE_SUB_SUPER = 0x0040,
	/** @brief Arrows 0x2190 - 0x21ff */
	GP_UCODE_ARROWS = 0x0080,
	/** @brief Box drawing 0x2500 - 0x257f */
	GP_UCODE_BOX = 0x0100,
	/** @brief Hiragan 0x3041 - 0x3096 */
	GP_UCODE_HIRAGANA= 0x0200,
	/** @brief Katakana 0x30a0 - 0x30aff */
	GP_UCODE_KATAKANA = 0x0400,
	/** @brief Geometric shapes 0x25a0 - 0x25ff */
	GP_UCODE_GEOMETRIC = 0x0800,
	/** @brief Miscellaneous symbols 0x2600 - 0x26ff */
	GP_UCODE_MISC_SYMBOLS = 0x1000,
	/** @brief Dingbats 0x2700 - 0x27bf */
	GP_UCODE_DINGBATS = 0x2000,
	/** @brief Enclosed alphanumeric supplement 0x1f100 - 0x1f1ff */
	GP_UCODE_ENCLOSED_ALNUM = 0x4000,
	/** @brief Miscellaneous symbols and pictographs 0x1f300 - 0x1f5ff */
	GP_UCODE_PICTOGRAPHS = 0x8000,
	/** @brief Emoticons 0x1f600 - 0x1f64f */
	GP_UCODE_EMOTICONS = 0x10000,
	/** @brief Ornamental dingbats 0x1f650 - 0x1f67f */
	GP_UCODE_ORNAMENTAL_DINGBATS = 0x20000,
	/** @brief Transport and map symbols 0x1f680 - 0x1f6ff */
	GP_UCODE_TRANSPORT = 0x40000,
	/** @brief Supplemental symbols and pictographs 0x1f900 - 0x1f9ff */
	GP_UCODE_SUP_PICTOGRAPHS = 0x80000,
	/** @brief Currency symbols 0x20a0 - 0x20cf */
	GP_UCODE_CURRENCY = 0x100000,
	/**
	 * @brief Icons unicode has no character for 0xf0000 - 0xf003f
	 *
	 * This is a private use range, the codepoints are meaningful only in
	 * the fonts that set this flag:
	 *
	 * | codepoint |   icon    |
	 * |-----------|-----------|
	 * |  0xf0000  | terminal  |
	 * |  0xf0001  | code      |
	 * |  0xf0002  | rss       |
	 * |  0xf0003  | code fork |
	 * |  0xf0004  | power off |
	 * |  0xf0005  | eye slash |
	 * |  0xf0006  | server    |
	 * |  0xf0007  | database  |
	 * |  0xf0008  | twitter   |
	 * |  0xf0009  | github    |
	 */
	GP_UCODE_PRIVATE_ICONS = 0x200000,
} gp_font_ucode_block;

/**
 * @brief A font family.
 *
 * Font family is a group of font faces of the same family and size but
 * different style i.e. monospace, bold, italic...
 *
 * The fonts array is NULL terminated.
 */
typedef struct gp_font_family {
	/** @brief A font family name. */
	const char *family_name;
	/** @brief A bitmask of unicode blocks included in the font faces. */
	uint32_t ucode_blocks;
	/** Array of font faces in the font family. */
	const gp_font_face *const fonts[];
} gp_font_family;

/**
 * @brief Returns font height.
 *
 * @attention This call returns font height, the rendered text height may be
 *            different due to #gp_text_style. In most cases you should use
 *            gp_text_height() instead.
 *
 * @param font A font face.
 *
 * @return A font height, eg. ascent + descent.
 */
static inline unsigned int gp_font_height(const gp_font_face *font)
{
	return font->ascent + font->descent;
}

/**
 * @brief Returns font ascent.
 *
 * @attention This call returns font ascent, the rendered text height may be
 *            different due to #gp_text_style. In most cases you should use
 *            gp_text_ascent() instead.
 *
 * @param font A font face.
 *
 * @return A font ascent.
 */
static inline unsigned int gp_font_ascent(const gp_font_face *font)
{
	return font->ascent;
}

/**
 * @brief Returns font ascent.
 *
 * @attention This call returns font descent, the rendered text height may be
 *            different due to #gp_text_style. In most cases you should use
 *            gp_text_descent() instead.
 *
 * @param font A font face.
 *
 * @return A font ascent.
 */
static inline unsigned int gp_font_descent(const gp_font_face *font)
{
	return font->descent;
}

/**
 * @brief Returns maximal glyph width.
 *
 * For monospace fonts all letter widths are the same.
 *
 * @param font A font face.
 *
 * @return A maximal glyph width.
 */
static inline unsigned int gp_font_max_width(const gp_font_face *font)
{
	return font->max_glyph_width;
}

/**
 * @brief Returns maximal glyph advance.
 *
 * For monospace fonts all advances are the same.
 *
 * @param font A font face.
 *
 * @return A maximal glyph width.
 */
static inline unsigned int gp_font_max_advance_x(const gp_font_face *font)
{
	return font->max_glyph_advance;
}

/**
 * @brief Returns average glyph advance.
 *
 * For monospace fonts all advances are the same.
 *
 * @param font A font face.
 *
 * @return A maximal glyph width.
 */
static inline unsigned int gp_font_avg_advance_x(const gp_font_face *font)
{
	if (font->avg_glyph_advance)
		return font->avg_glyph_advance;

	/* For monospace bitmap fonts the avg == max */
	return font->max_glyph_advance;
}

/**
 * @brief Returns the em size, i.e. the font size this face stands for.
 *
 * Falls back to font height if not defined.
 *
 * @param font A font face.
 * @return An em size in pixels.
 */
static inline unsigned int gp_font_em(const gp_font_face *font)
{
	if (font->em)
		return font->em;

	return gp_font_height(font);
}

/**
 * @brief Returns the height of a lowercase letter with no ascender.
 *
 * Falls back to two thirds of the ascent if not defined.
 *
 * @param font A font face.
 * @return An x-height in pixels, above the baseline.
 */
static inline unsigned int gp_font_x_height(const gp_font_face *font)
{
	if (font->x_height)
		return font->x_height;

	return (2 * font->ascent) / 3;
}

/**
 * @brief Returns the height of an uppercase 'H' letter.
 *
 * Falls back to ascent if not defined.
 *
 * @param font A font face.
 * @return A cap height in pixels, above the baseline.
 */
static inline unsigned int gp_font_cap_height(const gp_font_face *font)
{
	if (font->cap_height)
		return font->cap_height;

	return font->ascent;
}

/**
 * @brief Returns the advance of a '0' digit.
 *
 * Falls back to average advance if not set.
 *
 * @param font A font face.
 * @return A digit advance in pixels.
 */
static inline unsigned int gp_font_ch_width(const gp_font_face *font)
{
	if (font->ch_width)
		return font->ch_width;

	return gp_font_avg_advance_x(font);
}

/**
 * @brief Returns extra space between lines, on top of the font height.
 *
 * @param font A font face.
 * @return A line gap in pixels, usually zero.
 */
static inline unsigned int gp_font_line_gap(const gp_font_face *font)
{
	return font->line_gap;
}

/**
 * @brief Returns where an underline goes.
 *
 * Falls back to half of the descent rounded up if not set.
 *
 * @param font A font face.
 * @return An underline position in pixels above the baseline, i.e. negative.
 */
static inline int gp_font_underline_pos(const gp_font_face *font)
{
	if (font->underline_pos)
		return font->underline_pos;

	return - (int)(font->descent + 1)/2;
}

/**
 * @brief Returns how thick an underline is.
 *
 * Falls back to 1px if not set.
 *
 * @param font A font face.
 * @return An underline thickness in pixels, at least one.
 */
static inline unsigned int gp_font_underline_thickness(const gp_font_face *font)
{
	if (font->underline_thickness)
		return font->underline_thickness;

	return 1;
}

/**
 * @brief Returns where a strikethrough goes.
 *
 * Falls back to half of the lowercase letter 'x' height if not set.
 *
 * @param font A font face.
 * @return A strikethrough position in pixels above the baseline.
 */
static inline int gp_font_strike_pos(const gp_font_face *font)
{
	if (font->strike_pos)
		return font->strike_pos;

	return gp_font_x_height(font) / 2;
}

/**
 * @brief Returns how thick a strikethrough is.
 *
 * Falls back to 1px if not set.
 *
 * @param font A font face.
 * @return A strikethrough thickness in pixels, at least one.
 */
static inline unsigned int gp_font_strike_thickness(const gp_font_face *font)
{
	if (font->strike_thickness)
		return font->strike_thickness;

	return 1;
}

/**
 * @brief Returns where an overline goes.
 *
 * Falls back to ascent + 1 if not set.
 *
 * @param font A font face.
 * @return An overline position in pixels above the baseline, i.e. positive.
 */
static inline int gp_font_overline_pos(const gp_font_face *font)
{
	if (font->overline_pos)
		return font->overline_pos;

	return font->ascent + 1;
}

/**
 * @brief Returns how thick an overline is.
 *
 * Falls back to 1px if not set.
 *
 * @param font A font face.
 * @return An overline thickness in pixels, at least one.
 */
static inline unsigned int gp_font_overline_thickness(const gp_font_face *font)
{
	if (font->overline_thickness)
		return font->overline_thickness;

	return 1;
}

/**
 * @brief Returns font family name.
 *
 * @param font A font face.
 *
 * @return A font family name.
 */
static inline const char *gp_font_family_name(const gp_font_face *font)
{
	return font->family_name;
}

/**
 * @brief Returns font style name.
 *
 * Returns font style name for a bitwise combination of the GP_FONT_STYLE_MASK
 * bits.
 *
 * @param style A font style.
 *
 * @return A font style name.
 */
const char *gp_font_style_name(gp_font_style style);

/**
 * @brief Special no glyph found value.
 *
 * Returned when lookup fails, has all metrics set to zero. Which means that
 * this pointer is safe to be passed to drawing functions but does not render
 * anything.
 */
extern gp_glyph *gp_no_glyph;

/**
 * @brief Looks up a glyph in a font.
 *
 * If the glyph is not in the font a fallback glyph is returned, then the '?'
 * and if the font does not have it either an empty glyph with zero size and
 * advance.
 *
 * An invisible character that only affects the characters around it, e.g. a
 * zero width joiner or a variation selector, is the empty glyph as well.
 *
 * @param font A font face.
 * @param ch An unicode glyph.
 *
 * @return A glyph structure, gp_no_glyph if lookup and fallback fails.
 */
gp_glyph *gp_glyph_get(const gp_font_face *font, uint32_t ch);

/**
 * @brief Load a font face from a file.
 *
 * Loads a font using FreeType library. Only one of the width and height should
 * be non-zero, to keep the correct aspect ratio for the glyph.
 *
 * @param path A path to a font file.
 * @param width A requested width.
 * @param height A requested height.
 *
 * @return A font or NULL in a case of a failure.
 */
gp_font_face *gp_font_face_load(const char *path, uint32_t width, uint32_t height);

/**
 * @brief Uses fontconfig to lookup font file.
 *
 * Looks up a font path given a font name and loads it with gp_font_face_load().
 *
 * @param name A font name such as "Arial".
 * @param width A width passed to the gp_font_face_load().
 * @param height A height passed to the gp_font_face_load().
 *
 * @return A font or NULL in a case of a failure.
 */
gp_font_face *gp_font_face_fc_load(const char *name, uint32_t width, uint32_t height);

/**
 * @brief Frees the font face memory.
 *
 * Frees the font face memory, closes FreeType hanles, etc.
 *
 * @param self A font face.
 */
void gp_font_face_free(gp_font_face *self);

#endif /* TEXT_GP_FONT_H */
