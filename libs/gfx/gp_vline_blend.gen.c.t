@ include source.t
/*
 * A vertical line blended over the pixmap.
 *
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <core/gp_pixmap.h>
#include <core/gp_debug.h>
#include <core/gp_get_put_pixel.gen.h>
#include <core/gp_blend_pixel.gen.h>
#include <core/gp_pattern_fill.h>

#include <gfx/gp_vline.h>

@ for pt in pixeltypes:
@     if pt.is_alpha():
@         A = pt.chans['A']
@         ps = pt.pixelpack
/*
 * Blends a vertical line of {{ pt.name }} pixels, y0 <= y1 and both of them
 * inside the pixmap as well as x.
 */
static void vline_blend_raw_{{ pt.name }}(gp_pixmap *pixmap, gp_coord x,
                                    gp_coord y0, gp_coord y1, gp_pixel pixel)
{
@         if ps.size <= 4:
	/*
	 * A pattern is drawn as a pattern, its pixels are either written or
	 * skipped, and the alpha bits of the pixel value are not an alpha.
	 */
	if (gp_pixel_is_pattern(pixel)) {
		gp_vline_raw_{{ ps.suffix }}(pixmap, x, y0, y1, pixel);
		return;
	}

@         end
	switch (GP_PIXEL_GET_A_{{ pt.name }}(pixel)) {
	case 0:
		return;
	case {{ A.C_max }}:
		gp_vline_raw_{{ ps.suffix }}(pixmap, x, y0, y1, pixel);
		return;
	}

	for (; y0 <= y1; y0++) {
		gp_pixel dst = gp_getpixel_raw_{{ ps.suffix }}(pixmap, x, y0);

		gp_putpixel_raw_{{ ps.suffix }}(pixmap, x, y0,
		                gp_blend_pixel_{{ pt.name }}(pixel, dst));
	}
}

@ end
void gp_vline_blend_xyy_raw(gp_pixmap *pixmap, gp_coord x, gp_coord y0,
                            gp_coord y1, gp_pixel pixel)
{
	GP_CHECK_PIXMAP(pixmap);

	if (y0 > y1)
		GP_SWAP(y0, y1);

	if (x < 0 || x >= (gp_coord) pixmap->w ||
	    y1 < 0 || y0 >= (gp_coord) pixmap->h)
		return;

	y0 = GP_MAX(y0, 0);
	y1 = GP_MIN(y1, (gp_coord) pixmap->h - 1);

	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if pt.is_alpha():
	case GP_PIXEL_{{ pt.name }}:
		vline_blend_raw_{{ pt.name }}(pixmap, x, y0, y1, pixel);
	break;
@ end
	default:
		/* Without an alpha channel the pixel is opaque. */
		gp_vline_xyy_raw(pixmap, x, y0, y1, pixel);
	}
}

void gp_vline_blend_xyh_raw(gp_pixmap *pixmap, gp_coord x, gp_coord y,
                            gp_size h, gp_pixel pixel)
{
	if (h == 0)
		return;

	gp_vline_blend_xyy_raw(pixmap, x, y, y + h - 1, pixel);
}
