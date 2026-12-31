//SPDX-License-Identifier: LGPL-2.0-or-later

/*

   Copyright (c) 2014-2023 Cyril Hrubis <metan@ucw.cz>

 */

#include <string.h>
#include <widgets/gp_widget_gfx.h>
#include <widgets/gp_widget_render.h>
#include "gp_widgets_internal.h"

void gp_rrect_xywh(gp_pixmap *pix, gp_coord x, gp_coord y,
                   gp_size w, gp_size h, gp_pixel color)
{
	unsigned int rs = ctx.fr_round;
	unsigned int th = ctx.fr_thick - 1;

	gp_coord lx = x + rs;
	gp_coord rx = x + w - rs - 1;
	gp_coord uy = y + rs;
	gp_coord dy = y + h - rs - 1;

	gp_fill_ring_seg(pix, lx, uy, rs-th, rs, GP_CIRCLE_SEG2, color);
	gp_fill_ring_seg(pix, rx, uy, rs-th, rs, GP_CIRCLE_SEG1, color);
	gp_fill_ring_seg(pix, lx, dy, rs-th, rs, GP_CIRCLE_SEG3, color);
	gp_fill_ring_seg(pix, rx, dy, rs-th, rs, GP_CIRCLE_SEG4, color);

	gp_fill_rect_xyxy(pix, lx, y, rx, y+th, color);
	gp_fill_rect_xyxy(pix, lx, y+h-1-th, rx, y+h-1, color);
	gp_fill_rect_xyxy(pix, x, uy, x+th, dy, color);
	gp_fill_rect_xyxy(pix, x+w-1, uy, x+w-1-th, dy, color);
}

static void gp_fill_rrect_xywh_(gp_pixmap *pix, gp_coord x, gp_coord y, gp_size w, gp_size h,
                                gp_pixel bg_color, gp_pixel fg_color, gp_pixel fr_color,
                                unsigned int th)
{
	unsigned int rs = ctx.fr_round;

	gp_coord lx = x + rs;
	gp_coord rx = x + w - rs - 1;
	gp_coord uy = y + rs;
	gp_coord dy = y + h - rs - 1;

	gp_fill_rect_xyxy(pix, x, y, lx, uy, bg_color);
	gp_fill_rect_xyxy(pix, rx, y, x+w-1, uy, bg_color);
	gp_fill_rect_xyxy(pix, x, dy, lx, y+h-1, bg_color);
	gp_fill_rect_xyxy(pix, rx, dy, x+w-1, y+h-1, bg_color);

	gp_fill_circle_seg(pix, lx, uy, rs, GP_CIRCLE_SEG2, fg_color);
	gp_fill_circle_seg(pix, rx, uy, rs, GP_CIRCLE_SEG1, fg_color);
	gp_fill_circle_seg(pix, lx, dy, rs, GP_CIRCLE_SEG3, fg_color);
	gp_fill_circle_seg(pix, rx, dy, rs, GP_CIRCLE_SEG4, fg_color);

	gp_fill_rect_xyxy(pix, lx, y+1, rx, y+h-2, fg_color);
	gp_fill_rect_xyxy(pix, x+1, uy, lx-1, dy, fg_color);
	gp_fill_rect_xyxy(pix, rx+1, uy, x+w-2, dy, fg_color);

	gp_fill_ring_seg(pix, lx, uy, rs-th, rs, GP_CIRCLE_SEG2, fr_color);
	gp_fill_ring_seg(pix, rx, uy, rs-th, rs, GP_CIRCLE_SEG1, fr_color);
	gp_fill_ring_seg(pix, lx, dy, rs-th, rs, GP_CIRCLE_SEG3, fr_color);
	gp_fill_ring_seg(pix, rx, dy, rs-th, rs, GP_CIRCLE_SEG4, fr_color);

	gp_fill_rect_xyxy(pix, lx, y, rx, y+th, fr_color);
	gp_fill_rect_xyxy(pix, lx, y+h-1-th, rx, y+h-1, fr_color);
	gp_fill_rect_xyxy(pix, x, uy, x+th, dy, fr_color);
	gp_fill_rect_xyxy(pix, x+w-1, uy, x+w-1-th, dy, fr_color);
}

void gp_fill_rrect_xywh(gp_pixmap *pix, gp_coord x, gp_coord y, gp_size w, gp_size h,
                        gp_pixel bg_color, gp_pixel fg_color, gp_pixel fr_color)
{
	gp_fill_rrect_xywh_(pix, x, y, w, h, bg_color, fg_color, fr_color, ctx.fr_thick - 1);
}

void gp_fill_rrect_xywh_focused(gp_pixmap *pix, gp_coord x, gp_coord y, gp_size w, gp_size h,
                                gp_pixel bg_color, gp_pixel fg_color, gp_pixel fr_color, int focused)
{
	unsigned int th = ctx.fr_thick-1;

	if (focused && gp_pixel_size(ctx.pixel_type) == 1)
		th++;

	gp_fill_rrect_xywh_(pix, x, y, w, h, bg_color, fg_color, fr_color, th);
}
