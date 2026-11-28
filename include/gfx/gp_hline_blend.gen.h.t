@ include header.t
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_hline_blend.gen.h
 * @brief A horizontal line blended over the pixmap, one function per pixel type.
 *
 * Unlike gp_hline_raw() the pixel is composited over what is already in the
 * pixmap rather than written into it, see gp_blend_pixel(). Pixels drawn more
 * than once are blended more than once, so a caller has to make sure that a
 * shape covers each of its pixels exactly once.
 *
 * Only pixel types with an alpha channel have a variant here, for the rest the
 * pixel is opaque and gp_hline_blend_raw() falls back to gp_hline_raw().
 */

#include <core/gp_get_put_pixel.gen.h>
#include <core/gp_blend_pixel.gen.h>
#include <core/gp_pattern_fill.h>
#include <gfx/gp_hline.gen.h>

@ for pt in pixeltypes:
@     if pt.is_alpha():
@         A = pt.chans['A']
@         ps = pt.pixelpack
/**
 * @brief Blends a horizontal line of {{ pt.name }} pixels over the pixmap.
 *
 * @param pixmap A pixmap to draw into, of {{ pt.name }} pixel type.
 * @param x0 A starting point x coordinate.
 * @param x1 An ending point x coordinate.
 * @param y A y coordinate.
 * @param pixel A pixel value to be blended over the pixmap.
 */
static inline void gp_hline_blend_raw_{{ pt.name }}(gp_pixmap *pixmap, int x0, int x1,
                                     int y, gp_pixel pixel)
{
@         if ps.size <= 4:
	/*
	 * A pattern is drawn as a pattern, its pixels are either written or
	 * skipped, and the alpha bits of the pixel value are not an alpha.
	 */
	if (gp_pixel_is_pattern(pixel)) {
		gp_hline_raw_{{ ps.suffix }}(pixmap, x0, x1, y, pixel);
		return;
	}

@         end
	switch (GP_PIXEL_GET_A_{{ pt.name }}(pixel)) {
	case 0:
		return;
	case {{ A.C_max }}:
		gp_hline_raw_{{ ps.suffix }}(pixmap, x0, x1, y, pixel);
		return;
	}

	if (x0 > x1)
		GP_SWAP(x0, x1);

	if (y < 0 || y >= (int) pixmap->h || x1 < 0 || x0 >= (int) pixmap->w)
		return;

	x0 = GP_MAX(x0, 0);
	x1 = GP_MIN(x1, (gp_coord) pixmap->w - 1);

	for (; x0 <= x1; x0++) {
		gp_pixel dst = gp_getpixel_raw_{{ ps.suffix }}(pixmap, x0, y);

		gp_putpixel_raw_{{ ps.suffix }}(pixmap, x0, y,
		                gp_blend_pixel_{{ pt.name }}(pixel, dst));
	}
}

@ end
