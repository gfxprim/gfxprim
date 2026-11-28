@ include source.t
/*
 * A horizontal line blended over the pixmap.
 *
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <core/gp_pixmap.h>
#include <core/gp_debug.h>

#include <gfx/gp_hline.h>

void gp_hline_blend_xxy_raw(gp_pixmap *pixmap, gp_coord x0, gp_coord x1,
                            gp_coord y, gp_pixel pixel)
{
	GP_CHECK_PIXMAP(pixmap);

	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if pt.is_alpha():
	case GP_PIXEL_{{ pt.name }}:
		gp_hline_blend_raw_{{ pt.name }}(pixmap, x0, x1, y, pixel);
	break;
@ end
	default:
		/* Without an alpha channel the pixel is opaque. */
		gp_hline_xxy_raw(pixmap, x0, x1, y, pixel);
	}
}

void gp_hline_blend_xyw_raw(gp_pixmap *pixmap, gp_coord x, gp_coord y,
                            gp_size w, gp_pixel pixel)
{
	if (w == 0)
		return;

	gp_hline_blend_xxy_raw(pixmap, x, x + w - 1, y, pixel);
}
