// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Turning a vector shape color into a pixel, shared by the SVG and the TinyVG
 * loader.
 *
 * On anything with more than one bit per pixel this is just a conversion. On a
 * monochrome pixmap there is no shade to convert to, so the middle of the
 * range is filled with a pattern instead, which reads as a gray from a
 * distance while staying a regular grid rather than noise.
 *
 * How big the shape is does NOT decide what shade it comes out: a color has
 * one answer and a bar chart whose short bars are solid black while its tall
 * ones are half gray misreads its own data. What size decides is which
 * patterns the shape can physically show, which is a different question with
 * a different threshold -- see gp_vector_pattern_line().
 */

#ifndef LOADERS_GP_VECTOR_PAINT_H
#define LOADERS_GP_VECTOR_PAINT_H

#include <core/gp_pixmap.h>
#include <core/gp_pixel.h>
#include <core/gp_convert.h>
#include <core/gp_pattern_fill.h>
#include <core/gp_fill.h>

/*
 * The pixel type to draw into for a display of a given pixel type.
 *
 * A drawing has transparent parts, so what we want is the display pixel type
 * with an alpha channel: it keeps them, and it is already as deep as the
 * display, so nothing has to be dithered down afterwards.
 *
 * The RGB pixel types have no counterpart of their own depth, RGBA8888 being
 * the only one of them with an alpha channel, so those keep RGBA8888 and let
 * the blit convert.
 */
static inline gp_pixel_type gp_vector_render_type(gp_pixel_type display)
{
	gp_pixel_type ptype = gp_pixel_type_with_alpha(display);

	if (ptype == GP_PIXEL_UNKNOWN)
		return GP_PIXEL_RGBA8888;

	return ptype;
}

/*
 * True if the shapes have to be filled with a pattern, i.e. if a single bit is
 * all the pixel type has to say how dark a shape is. That is G1 and GA11.
 */
static inline int gp_vector_patterned(const gp_pixmap *pixmap)
{
	const gp_pixel_type_desc *desc = gp_pixel_desc(pixmap->pixel_type);

	return gp_pixel_desc_channel_size(desc, 'V') == 1;
}

static inline unsigned int gp_vector_gray(uint8_t r, uint8_t g, uint8_t b)
{
	return (30 * r + 59 * g + 11 * b) / 100;
}

/*
 * A pixel that draws nothing at all.
 *
 * Both ends of the pattern are transparent, so the pattern drawing skips every
 * pixel of it rather than writing it. That is how a shape with no color to
 * contribute avoids clearing whatever is under it -- painting it as a
 * transparent pixel would punch a hole through the drawing instead.
 *
 * A pixel type with no alpha channel has nothing to skip, so there it comes
 * out as the background painted over the shape, which is all such a type can
 * say.
 */
static inline gp_pixel gp_vector_nothing(const gp_pixmap *pixmap)
{
	gp_pixel white = gp_rgba_to_pixmap_pixel(0xff, 0xff, 0xff, 0x00, pixmap);
	gp_pixel black = gp_rgba_to_pixmap_pixel(0x00, 0x00, 0x00, 0x00, pixmap);

	if (!gp_pixmap_alpha_mask(pixmap))
		return white;

	/*
	 * The two ends have to differ or gp_pixel_pattern() hands back a plain
	 * color, which would be drawn. Both of these are transparent, so which
	 * of them a tile picks does not matter -- neither is written.
	 */
	return gp_pixel_pattern(black, white, GP_PIXEL_PATTERN_50);
}

/**
 * Returns the pixel to paint a GLYPH of this color with.
 *
 * Text is the one thing that must never be patterned. A glyph stroke is a
 * pixel across and its shape carries the meaning; dropping half of its pixels
 * does not make it lighter, it makes it unreadable. So the color is rounded
 * to black ink or to white paper, and biased towards the ink -- being legible
 * matters more than being the right shade, which is the opposite of the trade
 * made everywhere else here.
 *
 * Only a color that is mostly transparent draws nothing. A light one is
 * painted white, since it's drawn over whatever is under it, e.g. a white
 * label on a dark bar or a light stroke over a darker one.
 *
 * @param pixmap A pixmap that is being painted into.
 * @param r, g, b, a A text color.
 */
static inline gp_pixel gp_vector_ink(const gp_pixmap *pixmap,
                                     uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
	unsigned int gray, ink;

	if (!gp_vector_patterned(pixmap))
		return gp_rgba_to_pixmap_pixel(r, g, b, a, pixmap);

	gray = gp_vector_gray(r, g, b);

	if (!gp_pixmap_alpha_mask(pixmap)) {
		gray = (a * gray + (255 - a) * 255) / 255;
		a = 0xff;
	}

	ink = 255 - gray;

	if (a < 64)
		return gp_vector_nothing(pixmap);

	if (ink < 64)
		return gp_rgba_to_pixmap_pixel(0xff, 0xff, 0xff, 0xff, pixmap);

	return gp_rgba_to_pixmap_pixel(0x00, 0x00, 0x00, 0xff, pixmap);
}

/*
 * The largest a whole drawing can be and still be rendered without patterns.
 *
 * A pattern says how dark something is by how much of it is ink, which needs
 * enough of it to average. A drawing this size is an icon: every shape in it
 * is a few pixels across, and there is nothing to average.
 *
 * The judgement is about the DRAWING, not the shape, and that is the whole
 * point of it. Deciding per shape means one picture rendered two ways -- the
 * short bars of a chart solid beside its tall ones half gray -- which is the
 * thing a size threshold on a shape was deleted for. Every shape in one icon
 * is treated alike, and a chart is simply not an icon.
 *
 * Above this a pattern still reads: 32 was tried and takes in drawings that
 * have room to average, translucent.svg among them.
 */
#define GP_VECTOR_COARSE_MAX 24

/*
 * A drawing that small is not patterned at all: its color is rounded to black
 * ink or to white paper and its alpha to opaque or to nothing.
 *
 * No step of the ladder survives being looked at a few pixels at a time. The
 * sparse ones say nothing -- 6.25% of a ten pixel shape is a pixel or two --
 * and even the half step leaves a ring or an arrow as a cloud of dots with no
 * silhouette in it. What an icon has to do is be recognisable, and one bit
 * can only do that by committing.
 *
 * The cutoff is low, biased towards drawing, and it is the same one
 * gp_vector_ink() rounds text at -- for the same reason. At this size a shape
 * is closer to a glyph than to an area: being legible matters more than being
 * the right shade. Rounding at the middle instead loses everything lighter
 * than a mid gray, which is a lot of icons.
 */
static inline enum gp_pixel_pattern gp_vector_pattern_coarse(uint8_t density)
{
	return density < 64 ? GP_PIXEL_PATTERN_BG : GP_PIXEL_PATTERN_FG;
}

/*
 * The pattern for a shape thinner than a pattern tile.
 *
 * Every step of the gp_pixel_pattern_by_shade() ladder that is built from
 * dots has empty rows in its tile, and a hairline covers exactly one row of
 * one tile. So a one pixel grid line drawn with DOTS_6_25 is a dotted line or
 * nothing at all depending on which y it happens to sit at -- which is not a
 * shade, it is a coin toss.
 *
 * The patterns built from 45 degree lines have ink in every row AND every
 * column, so a horizontal or a vertical hairline drawn with one is dashed
 * wherever it sits. That is the whole ladder here: the same shades, minus the
 * steps a thin shape cannot show.
 *
 * A light line therefore comes out sparsely dashed rather than solid or
 * missing, which is the only way one bit can say "light" about a shape with
 * no room to say it by area.
 */
static inline enum gp_pixel_pattern gp_vector_pattern_line(uint8_t density)
{
	if (density < 16)
		return GP_PIXEL_PATTERN_BG;

	if (density < 96)
		return GP_PIXEL_PATTERN_ASC_25;

	if (density < 176)
		return GP_PIXEL_PATTERN_50;

	if (density < 240)
		return GP_PIXEL_PATTERN_ASC_75;

	return GP_PIXEL_PATTERN_FG;
}

/**
 * Returns the pixel to paint a shape of this color with.
 *
 * @param pixmap A pixmap that is being painted into.
 * @param r, g, b, a A shape color.
 * @param thin Non-zero if the shape is narrower than a pattern tile, i.e. if
 *        it cannot show one whole 4x4 cell of a pattern. A hairline and a
 *        broad area of the same color still come out the same shade; this
 *        only picks which patterns are used to say it.
 * @param coarse Non-zero if the whole DRAWING is small enough that no pattern
 *        reads at all; see GP_VECTOR_COARSE_MAX.
 */
static inline gp_pixel gp_vector_pixel(const gp_pixmap *pixmap,
                                       uint8_t r, uint8_t g, uint8_t b,
                                       uint8_t a, int thin, int coarse)
{
	gp_pixel amask, fg, bg;
	enum gp_pixel_pattern color_pat, alpha_pat;
	unsigned int gray, ink;

	if (!gp_vector_patterned(pixmap))
		return gp_rgba_to_pixmap_pixel(r, g, b, a, pixmap);

	amask = gp_pixmap_alpha_mask(pixmap);
	gray = gp_vector_gray(r, g, b);

	/*
	 * With no alpha channel to draw into, a translucent color is
	 * composited over a white background here -- that is what the canvas
	 * underneath it is.
	 */
	if (!amask) {
		gray = (a * gray + (255 - a) * 255) / 255;
		a = 0xff;
	}

	/* One bit of gray, so how much ink a color asks for is its shade. */
	ink = 255 - gray;

	/*
	 * The two ends both patterns pick between: an opaque black and a
	 * transparent white. The color pattern takes the gray bits of whichever
	 * end its own tile says, the alpha pattern the alpha bits of whichever
	 * end its tile says, so a single pixel can carry both.
	 */
	fg = gp_rgba_to_pixmap_pixel(0x00, 0x00, 0x00, 0xff, pixmap);
	bg = gp_rgba_to_pixmap_pixel(0xff, 0xff, 0xff, 0x00, pixmap);

	/*
	 * A channel with no tile takes the foreground everywhere, so the
	 * background end of the ladder is drawn by handing that channel of the
	 * foreground the background value.
	 */
	color_pat = coarse ? gp_vector_pattern_coarse(ink) :
	            thin   ? gp_vector_pattern_line(ink)
	                   : gp_pixel_pattern_by_shade(ink);
	if (color_pat == GP_PIXEL_PATTERN_BG) {
		fg = (fg & amask) | (bg & ~amask);
		color_pat = GP_PIXEL_PATTERN_FG;
	}

	alpha_pat = coarse ? gp_vector_pattern_coarse(a) :
	            thin   ? gp_vector_pattern_line(a)
	                   : gp_pixel_pattern_by_shade(a);
	if (alpha_pat == GP_PIXEL_PATTERN_BG) {
		fg = (fg & ~amask) | (bg & amask);
		alpha_pat = GP_PIXEL_PATTERN_FG;
	}

	/*
	 * With no tile on either channel there is no pattern, and the pixel
	 * has to say so by being an ordinary one.  gp_pixel_pattern_alpha()
	 * packs the background into the spare bits whatever the tiles are,
	 * and a consumer that meets those bits without a pattern to explain
	 * them does not always agree with itself: gp_hline_raw() left a stray
	 * pixel two places to the left of a span whose first pixel was not on
	 * a byte boundary, which is a bitten edge on every solid shape a
	 * drawing has.
	 */
	if (color_pat == GP_PIXEL_PATTERN_FG &&
	    alpha_pat == GP_PIXEL_PATTERN_FG)
		return fg;

	return gp_pixel_pattern_alpha(fg, bg, color_pat, alpha_pat);
}

#endif /* LOADERS_GP_VECTOR_PAINT_H */
