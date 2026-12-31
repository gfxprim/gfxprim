// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * An SVG renderer.
 *
 * The file is parsed into a tree of nodes by gp_svg_parse.c and rendered here
 * by walking the tree with the current transformation and the computed style.
 * The drawing is done with gp_fill_path() and gp_stroke_path(), i.e. without
 * an anti-aliasing.
 *
 * Everything an SVG file says is attacker controlled, so there are limits on
 * the size of the input, on the size of the output, on the number of points
 * and the number of elements a single rendering may walk. The XML parser
 * never expands entities, which is what keeps the classic XML expansion
 * attacks out, and a <use> that refers to its own ancestor is not rendered.
 */

#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>

#include <core/gp_common.h>
#include <core/gp_debug.h>
#include <core/gp_pixmap.h>
#include <core/gp_convert.h>
#include <core/gp_fill.h>

#include <gfx/gp_path.h>
#include <text/gp_text.h>
#include <text/gp_text_style.h>

#include <loaders/gp_svg.h>

#include "gp_vector_paint.h"
#include "gp_svg_parse.h"

/*
 * Computed style
 */

struct cstyle {
	struct svg_paint fill;
	struct svg_paint stroke;
	float fill_opacity;
	float stroke_opacity;
	/* The product of the opacity of the element and of all its ancestors */
	float opacity;
	/* In user units */
	float stroke_width;
	float font_size;
	uint32_t color;
	uint8_t fill_rule;
	uint8_t linecap;
	uint8_t linejoin;
	uint8_t hidden;
	uint8_t bold;
	uint8_t mono;
	uint8_t anchor;
};

/* A rectangle in pixels, x1 and y1 are the first ones outside of it */
struct clip {
	int x0, y0, x1, y1;
};

struct rstate {
	/* The current transformation, user units to pixels */
	struct svg_matrix ctm;
	/* The viewport in user units, for percentages */
	float vp_w;
	float vp_h;
	/* What may be drawn into, within the pixmap; not used for a bbox */
	struct clip clip;
	struct cstyle cs;
};

static const struct cstyle initial_style = {
	.fill = {.type = SVG_PAINT_COLOR, .color = 0x000000},
	.stroke = {.type = SVG_PAINT_NONE},
	.fill_opacity = 1,
	.stroke_opacity = 1,
	.opacity = 1,
	.stroke_width = 1,
	.font_size = SVG_FONT_SIZE,
	.fill_rule = SVG_FILL_NONZERO,
	.linecap = SVG_CAP_BUTT,
	.linejoin = SVG_JOIN_MITER,
};

enum axis {
	AXIS_X,
	AXIS_Y,
	/* The normalized diagonal, for lengths that are neither */
	AXIS_D,
};

static float len_px(const struct svg_len *len, const struct rstate *st,
                    enum axis axis, float font_size)
{
	switch (len->unit) {
	case SVG_UNIT_PT:
		return len->val / 72 * SVG_DPI;
	case SVG_UNIT_PC:
		return len->val / 6 * SVG_DPI;
	case SVG_UNIT_MM:
		return len->val / 25.4f * SVG_DPI;
	case SVG_UNIT_CM:
		return len->val / 2.54f * SVG_DPI;
	case SVG_UNIT_IN:
		return len->val * SVG_DPI;
	case SVG_UNIT_EM:
		return len->val * font_size;
	case SVG_UNIT_EX:
		/* The x-height of Helvetica */
		return len->val * font_size * 0.52f;
	case SVG_UNIT_PERCENT:
		switch (axis) {
		case AXIS_X:
			return len->val / 100 * st->vp_w;
		case AXIS_Y:
			return len->val / 100 * st->vp_h;
		default:
			return len->val / 100 * sqrtf((st->vp_w * st->vp_w +
			                               st->vp_h * st->vp_h) / 2);
		}
	default:
		return len->val;
	}
}

static float len_x(const struct svg_len *len, const struct rstate *st)
{
	return len_px(len, st, AXIS_X, st->cs.font_size);
}

static float len_y(const struct svg_len *len, const struct rstate *st)
{
	return len_px(len, st, AXIS_Y, st->cs.font_size);
}

static float len_d(const struct svg_len *len, const struct rstate *st)
{
	return len_px(len, st, AXIS_D, st->cs.font_size);
}

static void compute_style(struct rstate *st, const struct svg_node *node)
{
	const struct svg_style *s = &node->style;
	struct cstyle *cs = &st->cs;
	uint32_t set = s->set;

	if (!set)
		return;

	/* First, the other lengths may be relative to it */
	if (set & SVG_P_FONT_SIZE) {
		switch (s->font_size.unit) {
		case SVG_UNIT_EM:
			cs->font_size *= s->font_size.val;
		break;
		case SVG_UNIT_PERCENT:
			cs->font_size *= s->font_size.val / 100;
		break;
		default:
			cs->font_size = len_px(&s->font_size, st, AXIS_D, cs->font_size);
		}
	}

	if (set & SVG_P_FILL)
		cs->fill = s->fill;

	if (set & SVG_P_FILL_OPACITY)
		cs->fill_opacity = s->fill_opacity;

	if (set & SVG_P_FILL_RULE)
		cs->fill_rule = s->fill_rule;

	if (set & SVG_P_STROKE)
		cs->stroke = s->stroke;

	if (set & SVG_P_STROKE_OPACITY)
		cs->stroke_opacity = s->stroke_opacity;

	if (set & SVG_P_STROKE_WIDTH)
		cs->stroke_width = len_d(&s->stroke_width, st);

	if (set & SVG_P_LINECAP)
		cs->linecap = s->linecap;

	if (set & SVG_P_LINEJOIN)
		cs->linejoin = s->linejoin;

	/*
	 * Opacity is not inherited, it applies to the element as a group.
	 * Here it is multiplied into each shape instead, which is right as
	 * long as the shapes in the group do not overlap.
	 */
	if (set & SVG_P_OPACITY)
		cs->opacity *= s->opacity;

	if (set & SVG_P_VISIBILITY)
		cs->hidden = s->hidden;

	if (set & SVG_P_COLOR)
		cs->color = s->color;

	if (set & SVG_P_FONT_WEIGHT)
		cs->bold = s->bold;

	if (set & SVG_P_FONT_FAMILY)
		cs->mono = s->mono;

	if (set & SVG_P_TEXT_ANCHOR)
		cs->anchor = s->anchor;
}

/*
 * Paint
 */

struct rgba {
	uint8_t c[4];
};

/* The color alpha is multiplied into the opacity */
static void rgb_to_rgba(uint32_t rgb, float alpha, struct rgba *c)
{
	unsigned int transp = SVG_RGB_TRANSP(rgb);

	c->c[0] = (rgb >> 16) & 0xff;
	c->c[1] = (rgb >> 8) & 0xff;
	c->c[2] = rgb & 0xff;

	if (transp)
		alpha *= (255 - transp) / 255.0f;

	/* Truncated, an alpha of 0.5 is 127 */
	c->c[3] = GP_MAX(GP_MIN(255 * alpha, 255.0f), 0.0f);
}

/* The gradient in an href chain that has the stops */
static const struct svg_node *grad_stops(const struct svg_node *grad)
{
	int i;

	for (i = 0; grad && i < SVG_MAX_GRAD_REFS; i++, grad = grad->ref) {
		const struct svg_node *child;

		for (child = grad->child; child; child = child->next) {
			if (child->type == SVG_NODE_STOP)
				return grad;
		}
	}

	return NULL;
}

static void stop_color(const struct svg_node *stop, struct rgba *c)
{
	const struct svg_style *s = &stop->style;
	uint32_t rgb = 0;
	float alpha = 1;

	if (s->set & SVG_P_STOP_COLOR) {
		if (s->stop_color.type == SVG_PAINT_COLOR)
			rgb = s->stop_color.color;
		else if (s->set & SVG_P_COLOR)
			rgb = s->color;
	}

	if (s->set & SVG_P_STOP_OPACITY)
		alpha = s->stop_opacity;

	rgb_to_rgba(rgb, alpha, c);
}

/*
 * A gradient is approximated by the mean of its ramp.
 *
 * Painting a flat color is wrong, but it is wrong in a way that keeps the shape
 * and its rough color, while skipping the shape loses it completely.
 *
 * The mean of the ramp rather than the color at its middle, because of what a
 * drawing program writes. Inkscape shades a shape by drawing its outline again
 * on top of it, filled with a gradient running from a color to the same color
 * at stop-opacity:0 -- both stops at the ends, so both equally far from the
 * middle, and whichever of them is picked is wrong: the opaque end covers what
 * is underneath with a flat slab, the transparent end erases it. car.svg is 417
 * shapes of which 183 are such fades, and picking an end painted 178 of them as
 * slabs, burying the yellow of the car under them.
 *
 * The mean of a fade is its color at half the alpha, which tints what is under
 * it rather than replacing it, and that is much nearer what the fade does.
 *
 * What no single color can keep is the direction of the ramp: a highlight
 * bright at one edge comes out evenly dull. That needs a paint per span instead
 * of one pixel value for the whole shape.
 */
static int gradient_color(const struct svg_node *grad, float opacity, struct rgba *res)
{
	const struct svg_node *stop, *last = NULL;
	struct rgba prev_c, cur_c;
	float prev = 0, sum[4] = {};
	int c;

	grad = grad_stops(grad);
	if (!grad)
		return 0;

	for (stop = grad->child; stop; stop = stop->next) {
		float off;

		if (stop->type != SVG_NODE_STOP)
			continue;

		stop_color(stop, &cur_c);

		/* The ramp is flat before the first stop and after the last one */
		if (!last) {
			prev = stop->stop.offset;
			for (c = 0; c < 4; c++)
				sum[c] += cur_c.c[c] * prev;
		} else {
			/* A hard stop has no width, and offsets are not sorted for us */
			off = GP_MAX(stop->stop.offset, prev);

			for (c = 0; c < 4; c++)
				sum[c] += (off - prev) * (prev_c.c[c] + cur_c.c[c]) / 2;

			prev = off;
		}

		prev_c = cur_c;
		last = stop;
	}

	for (c = 0; c < 4; c++) {
		sum[c] += prev_c.c[c] * (1 - prev);
		sum[c] = GP_MIN(floorf(sum[c] + 0.5f), 255.0f);
	}

	for (c = 0; c < 3; c++)
		res->c[c] = sum[c];

	/* The opacity is applied to the rounded mean, then truncated */
	res->c[3] = sum[3] * GP_MAX(GP_MIN(opacity, 1.0f), 0.0f);

	return 1;
}

/*
 * Resolves a paint to a color, returns zero if there is nothing to paint.
 */
static int paint_color(const struct svg_paint *paint, const struct cstyle *cs,
                       float opacity, struct rgba *c)
{
	uint8_t type = paint->type;
	uint32_t rgb = paint->color;

	if (type == SVG_PAINT_URL) {
		if (paint->ref)
			return gradient_color(paint->ref, opacity, c);

		type = paint->fallback;
	}

	switch (type) {
	case SVG_PAINT_COLOR:
		rgb_to_rgba(rgb, opacity, c);
		return 1;
	case SVG_PAINT_CURRENT:
		rgb_to_rgba(cs->color, opacity, c);
		return 1;
	default:
		return 0;
	}
}

/* The alpha is truncated rather than rounded */
static uint8_t alpha(uint8_t a, float opacity)
{
	return a * GP_MAX(GP_MIN(opacity, 1.0f), 0.0f);
}

/*
 * Rendering
 */

struct render_ctx {
	gp_pixmap *pixmap;
	gp_path *path;
	size_t points;
	size_t visits;
	int limit_warned;
	/* The whole drawing is icon sized; see GP_VECTOR_COARSE_MAX. */
	int coarse;
	/* Computes the bounding box instead of drawing */
	int bbox;
	/* Starts inverted at infinities, it stays so if nothing is drawn */
	float bbox_x0, bbox_y0, bbox_x1, bbox_y1;
};

static gp_pixel svg_pixel(const struct render_ctx *ctx, const struct rgba *c,
                          float opacity, int thin)
{
	return gp_vector_pixel(ctx->pixmap, c->c[0], c->c[1],
	                       c->c[2], alpha(c->c[3], opacity),
	                       thin, ctx->coarse);
}

/* The same unpacking, for a glyph: rounded to ink rather than dithered. */
static gp_pixel svg_ink(const gp_pixmap *pixmap, const struct rgba *c,
                        float opacity)
{
	return gp_vector_ink(pixmap, c->c[0], c->c[1],
	                     c->c[2], alpha(c->c[3], opacity));
}

/*
 * Whether the shape is too narrow to show one whole cell of a pattern.
 *
 * Not a question about how big it is -- a color comes out the same shade at
 * any size -- but about which patterns it can carry: a shape thinner than a
 * tile may fall entirely into the empty rows of one.
 */
static int shape_is_thin(const gp_path *path)
{
	float x0, y0, x1, y1;

	if (!gp_path_bbox(path, &x0, &y0, &x1, &y1))
		return 1;

	return x1 - x0 < GP_PIXEL_PATTERN_W ||
	       y1 - y0 < GP_PIXEL_PATTERN_H;
}

static int over_limit(struct render_ctx *ctx, size_t points)
{
	if (ctx->points + points <= SVG_MAX_RENDER_POINTS) {
		ctx->points += points;
		return 0;
	}

	if (!ctx->limit_warned) {
		GP_WARN("SVG asks for more than %u points", SVG_MAX_RENDER_POINTS);
		ctx->limit_warned = 1;
	}

	return 1;
}

/* Path building, the points are transformed into pixels on the way */

struct emit {
	gp_path *path;
	const struct svg_matrix *m;
	int err;
};

static void emit_move(struct emit *e, float x, float y)
{
	svg_matrix_apply(e->m, x, y, &x, &y);
	e->err |= gp_path_move_to(e->path, x, y);
}

static void emit_line(struct emit *e, float x, float y)
{
	svg_matrix_apply(e->m, x, y, &x, &y);
	e->err |= gp_path_line_to(e->path, x, y);
}

static void emit_cubic(struct emit *e, float x1, float y1, float x2, float y2,
                       float x, float y)
{
	svg_matrix_apply(e->m, x1, y1, &x1, &y1);
	svg_matrix_apply(e->m, x2, y2, &x2, &y2);
	svg_matrix_apply(e->m, x, y, &x, &y);
	e->err |= gp_path_curve_to(e->path, x1, y1, x2, y2, x, y);
}

static void emit_quad(struct emit *e, float x1, float y1, float x, float y)
{
	svg_matrix_apply(e->m, x1, y1, &x1, &y1);
	svg_matrix_apply(e->m, x, y, &x, &y);
	e->err |= gp_path_quad_to(e->path, x1, y1, x, y);
}

static void emit_close(struct emit *e)
{
	gp_path_close(e->path);
}

/* The length of the control handle of a quarter of a circle */
#define KAPPA 0.5522847498f

static void emit_ellipse(struct emit *e, float cx, float cy, float rx, float ry)
{
	float kx = KAPPA * rx, ky = KAPPA * ry;

	emit_move(e, cx + rx, cy);
	emit_cubic(e, cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry);
	emit_cubic(e, cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy);
	emit_cubic(e, cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry);
	emit_cubic(e, cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy);
	emit_close(e);
}

static void emit_rect(struct emit *e, float x, float y, float w, float h,
                      float rx, float ry)
{
	float kx = KAPPA * rx, ky = KAPPA * ry;

	if (rx <= 0 || ry <= 0) {
		emit_move(e, x, y);
		emit_line(e, x + w, y);
		emit_line(e, x + w, y + h);
		emit_line(e, x, y + h);
		emit_close(e);
		return;
	}

	emit_move(e, x + rx, y);
	emit_line(e, x + w - rx, y);
	emit_cubic(e, x + w - rx + kx, y, x + w, y + ry - ky, x + w, y + ry);
	emit_line(e, x + w, y + h - ry);
	emit_cubic(e, x + w, y + h - ry + ky, x + w - rx + kx, y + h, x + w - rx, y + h);
	emit_line(e, x + rx, y + h);
	emit_cubic(e, x + rx - kx, y + h, x, y + h - ry + ky, x, y + h - ry);
	emit_line(e, x, y + ry);
	emit_cubic(e, x, y + ry - ky, x + rx - kx, y, x + rx, y);
	emit_close(e);
}

static void emit_path(struct emit *e, const struct svg_path *path)
{
	const float *p = path->pts;
	uint32_t i;

	for (i = 0; i < path->cmd_cnt; i++) {
		switch (path->cmds[i]) {
		case SVG_CMD_MOVE:
			emit_move(e, p[0], p[1]);
			p += 2;
		break;
		case SVG_CMD_LINE:
			emit_line(e, p[0], p[1]);
			p += 2;
		break;
		case SVG_CMD_CUBIC:
			emit_cubic(e, p[0], p[1], p[2], p[3], p[4], p[5]);
			p += 6;
		break;
		case SVG_CMD_QUAD:
			emit_quad(e, p[0], p[1], p[2], p[3]);
			p += 4;
		break;
		case SVG_CMD_CLOSE:
			emit_close(e);
		break;
		}
	}
}

/*
 * Turns a shape into ctx->path in pixels.
 *
 * Returns zero if there is something to draw.
 */
static int build_shape(struct render_ctx *ctx, const struct svg_node *node,
                       const struct rstate *st)
{
	struct emit e = {.path = ctx->path, .m = &st->ctm};
	float x, y, w, h, rx, ry;

	gp_path_reset(ctx->path);

	switch (node->type) {
	case SVG_NODE_PATH:
		if (!node->path.cmd_cnt || over_limit(ctx, node->path.pt_cnt))
			return 1;

		emit_path(&e, &node->path);
	break;
	case SVG_NODE_RECT:
		w = len_x(&node->rect.w, st);
		h = len_y(&node->rect.h, st);

		if (w <= 0 || h <= 0 || over_limit(ctx, 13))
			return 1;

		rx = len_x(&node->rect.rx, st);
		ry = len_y(&node->rect.ry, st);

		/* A missing or invalid radius is the same as the other one */
		if (!(node->flags & SVG_F_RX) || rx < 0)
			rx = (node->flags & SVG_F_RY) ? ry : 0;

		if (!(node->flags & SVG_F_RY) || ry < 0)
			ry = rx;

		rx = GP_MIN(rx, w / 2);
		ry = GP_MIN(ry, h / 2);

		emit_rect(&e, len_x(&node->rect.x, st), len_y(&node->rect.y, st),
		          w, h, rx, ry);
	break;
	case SVG_NODE_CIRCLE:
		rx = len_d(&node->circle.r, st);

		if (rx <= 0 || over_limit(ctx, 13))
			return 1;

		emit_ellipse(&e, len_x(&node->circle.cx, st),
		             len_y(&node->circle.cy, st), rx, rx);
	break;
	case SVG_NODE_ELLIPSE:
		rx = len_x(&node->ellipse.rx, st);
		ry = len_y(&node->ellipse.ry, st);

		if (!(node->flags & SVG_F_RX))
			rx = ry;

		if (!(node->flags & SVG_F_RY))
			ry = rx;

		if (rx <= 0 || ry <= 0 || over_limit(ctx, 13))
			return 1;

		emit_ellipse(&e, len_x(&node->ellipse.cx, st),
		             len_y(&node->ellipse.cy, st), rx, ry);
	break;
	case SVG_NODE_LINE:
		if (over_limit(ctx, 2))
			return 1;

		x = len_x(&node->line.x1, st);
		y = len_y(&node->line.y1, st);
		emit_move(&e, x, y);

		x = len_x(&node->line.x2, st);
		y = len_y(&node->line.y2, st);
		emit_line(&e, x, y);
	break;
	default:
		return 1;
	}

	return e.err;
}

static void bbox_add(struct render_ctx *ctx, float x0, float y0, float x1, float y1)
{
	ctx->bbox_x0 = GP_MIN(ctx->bbox_x0, x0);
	ctx->bbox_y0 = GP_MIN(ctx->bbox_y0, y0);
	ctx->bbox_x1 = GP_MAX(ctx->bbox_x1, x1);
	ctx->bbox_y1 = GP_MAX(ctx->bbox_y1, y1);
}

static enum gp_line_cap line_cap(uint8_t cap)
{
	switch (cap) {
	case SVG_CAP_ROUND:
		return GP_LINE_CAP_ROUND;
	case SVG_CAP_SQUARE:
		return GP_LINE_CAP_SQUARE;
	default:
		return GP_LINE_CAP_BUTT;
	}
}

static enum gp_line_join line_join(uint8_t join)
{
	switch (join) {
	case SVG_JOIN_ROUND:
		return GP_LINE_JOIN_ROUND;
	case SVG_JOIN_BEVEL:
		return GP_LINE_JOIN_BEVEL;
	default:
		return GP_LINE_JOIN_MITER;
	}
}

/*
 * The part of the pixmap inside of the clip, the drawing has to be moved by
 * minus clip x0 and y0.
 */
static gp_pixmap *clip_pixmap(const struct render_ctx *ctx, const struct clip *clip,
                              gp_pixmap *sub)
{
	return gp_sub_pixmap(ctx->pixmap, sub, clip->x0, clip->y0,
	                     clip->x1 - clip->x0, clip->y1 - clip->y0);
}

static void draw_shape(struct render_ctx *ctx, const struct svg_node *node,
                       const struct rstate *st)
{
	const struct cstyle *cs = &st->cs;
	const struct clip *clip = &st->clip;
	struct rgba color;
	gp_pixmap sub;

	if (build_shape(ctx, node, st))
		return;

	if (ctx->bbox) {
		float x0, y0, x1, y1;

		if (gp_path_bbox(ctx->path, &x0, &y0, &x1, &y1))
			bbox_add(ctx, x0, y0, x1, y1);

		return;
	}

	clip_pixmap(ctx, clip, &sub);

	if (node->type != SVG_NODE_LINE &&
	    paint_color(&cs->fill, cs, cs->fill_opacity, &color)) {
		enum gp_fill_rule rule = GP_FILL_NONZERO;
		int thin = shape_is_thin(ctx->path);

		if (cs->fill_rule == SVG_FILL_EVENODD)
			rule = GP_FILL_EVENODD;

		gp_fill_path_raw(&sub, -clip->x0, -clip->y0, ctx->path, rule,
		                 svg_pixel(ctx, &color, cs->opacity, thin));
	}

	if (paint_color(&cs->stroke, cs, cs->stroke_opacity, &color)) {
		float width = cs->stroke_width * svg_matrix_avg_scale(&st->ctm);
		gp_size r = 0;

		/* A stroke wider than the pixmap covers it all anyway */
		if (width > 2)
			r = GP_MIN((width - 1) / 2 + 0.5f,
			           (float)(ctx->pixmap->w + ctx->pixmap->h));

		/*
		 * A stroke thinner than a pixel is drawn one pixel wide.
		 * Dropping it would lose the lines of a drawing scaled down
		 * to a thumbnail. It cannot be drawn lighter instead, the
		 * strokes are not blended, a translucent one would replace
		 * what is under it rather than shade it.
		 */
		if (width > 0) {
			/*
			 * Only a hairline is dashed.
			 *
			 * A stroke r rounds to nothing is drawn as a single
			 * pixel line, and a line one pixel wide has no
			 * thickness to be light with -- dashing it is the
			 * only way to say a grid line is fainter than the
			 * curve crossing it.
			 *
			 * Any thicker stroke is drawn solid.  It has the room
			 * to carry a pattern, but breaking a line that has
			 * real width reads as damage rather than as shade: a
			 * temperature curve with half of it missing looks
			 * wrong in a way that one drawn too dark does not.
			 * Continuity is what a stroke is for.
			 */
			gp_pixel px = r ?
				svg_ink(ctx->pixmap, &color, cs->opacity) :
				svg_pixel(ctx, &color, cs->opacity, 1);

			gp_stroke_path_raw(&sub, -clip->x0, -clip->y0, ctx->path, r,
			                   line_cap(cs->linecap),
			                   line_join(cs->linejoin), px);
		}
	}
}

/* Text is placed at integer coordinates, anything further away is not visible */
#define TEXT_COORD_MAX 1e6f

/*
 * A <text> is painted with a compiled-in bitmap face, scaled by whole pixels.
 *
 * The alternative was gp_font_face_fc_load(), which would give properly
 * scalable glyphs -- and would make an image loader depend on fontconfig and
 * on whatever fonts the machine happens to have, so that the same file would
 * render differently on two boxes.  A loader has to be deterministic, so the
 * face ships with the library.
 *
 * The cost is that size is quantised: everything from about 6px to 16px comes
 * out at the face's own 11, and only past that does the multiplier move.  A
 * drawing whose meaning rests on relative text sizes flattens; a chart's
 * labels, which is what text in an SVG nearly always is, do not care.
 *
 * Nor can a bitmap glyph be rotated or skewed.  A transformed <text> is drawn
 * upright at its transformed origin, which is right for the translations and
 * scales that charts use and merely wrong for the rest.
 */

static void draw_text(struct render_ctx *ctx, const struct svg_node *node,
                      const struct rstate *st)
{
	gp_text_style style = GP_DEFAULT_TEXT_STYLE;
	const struct cstyle *cs = &st->cs;
	const gp_font_face *font;
	struct rgba color;
	gp_text_flags align;
	gp_pixmap sub;
	float x, y, size, m, left;
	int mul;

	if (!node->text.str)
		return;

	svg_matrix_apply(&st->ctm, len_x(&node->text.x, st),
	                 len_y(&node->text.y, st), &x, &y);

	size = cs->font_size * svg_matrix_avg_scale(&st->ctm);

	/*
	 * The two vocabularies are mirror images: text-anchor says which end
	 * of the string sits on the point, GP_ALIGN_* says which side of the
	 * point the string is drawn on.  So "start" -- the string begins here
	 * and runs right -- is GP_ALIGN_RIGHT.
	 *
	 * The left is the part of the string width left of the point.
	 */
	switch (cs->anchor) {
	case SVG_ANCHOR_MIDDLE:
		align = GP_ALIGN_CENTER;
		left = 0.5f;
	break;
	case SVG_ANCHOR_END:
		align = GP_ALIGN_LEFT;
		left = 1;
	break;
	default:
		align = GP_ALIGN_RIGHT;
		left = 0;
	break;
	}

	/*
	 * A box the string roughly occupies, a drawing with no viewBox is
	 * sized from the bounds of everything in it.
	 */
	if (ctx->bbox) {
		float w = size * strlen(node->text.str) * 0.6f;
		float x0 = x - left * w;

		bbox_add(ctx, x0, y - size, x0 + w, y + 0.25f * size);
		return;
	}

	if (!paint_color(&cs->fill, cs, cs->fill_opacity, &color))
		return;

	/* Far outside of the pixmap, this also catches infinities and NaNs */
	if (!(fabsf(x) < TEXT_COORD_MAX && fabsf(y) < TEXT_COORD_MAX))
		return;

	font = gp_font_family_face_lookup(gp_font_family_default,
	                                  (cs->mono ? GP_FONT_MONO : GP_FONT_REGULAR) |
	                                  (cs->bold ? GP_FONT_BOLD : 0) |
	                                  GP_FONT_FALLBACK);
	if (!font)
		return;

	/*
	 * A glyph pixel larger than the pixmap shows no more of the glyph,
	 * a NaN size ends up as 1.
	 */
	m = size / gp_font_height(font) + 0.5f;
	if (m >= 1)
		mul = GP_MIN(m, (float)GP_MAX(ctx->pixmap->w, ctx->pixmap->h));
	else
		mul = 1;

	gp_text_style_normal(&style, font, mul);

	/*
	 * Solid, never patterned: half a glyph is not a lighter glyph.  This
	 * is the one place that rounds a color rather than dithering it.
	 */
	gp_text(clip_pixmap(ctx, &st->clip, &sub), &style,
	        (gp_coord)x - st->clip.x0, (gp_coord)y - st->clip.y0,
	        align | GP_VALIGN_BASELINE | GP_TEXT_NOBG,
	        svg_ink(ctx->pixmap, &color, cs->opacity), 0, node->text.str);
}

/*
 * A mask is approximated by a single opacity.
 *
 * A mask shows what it masks as much as the mask content is opaque and light
 * at that place. A drawing program writes a mask mostly to fade what it
 * masks, as a shape filled with a single translucent color, often run
 * through a filter that turns it white. So the strongest the mask content
 * gets anywhere is taken for the whole mask and an element under a filter is
 * taken for white, since the filter is not applied.
 *
 * The opacity depends only on the mask, it is computed once for each mask
 * that is used when the document is opened, see masks_resolve().
 */
struct mask_ctx {
	/* The strongest the mask content gets so far */
	float res;
	/* Elements left to walk, shared by all masks of a document */
	size_t budget;
};

static void mask_walk(struct mask_ctx *ctx, const struct svg_node *node,
                      const struct rstate *parent, int filter,
                      unsigned int depth);

static void mask_walk_children(struct mask_ctx *ctx, const struct svg_node *node,
                               const struct rstate *st, int filter,
                               unsigned int depth)
{
	for (node = node->child; node; node = node->next)
		mask_walk(ctx, node, st, filter, depth);
}

static void mask_walk(struct mask_ctx *ctx, const struct svg_node *node,
                      const struct rstate *parent, int filter,
                      unsigned int depth)
{
	struct rstate st;
	struct rgba c;
	float lum;

	if (depth > SVG_MAX_MASK_DEPTH)
		return;

	/* A <use> may expand a mask exponentially */
	if (!ctx->budget)
		return;

	ctx->budget--;

	if ((node->style.set & SVG_P_DISPLAY) && node->style.display_none)
		return;

	st = *parent;
	compute_style(&st, node);

	filter = filter || (node->flags & SVG_F_FILTER);

	switch (node->type) {
	case SVG_NODE_G:
	case SVG_NODE_SVG:
		mask_walk_children(ctx, node, &st, filter, depth + 1);
	break;
	case SVG_NODE_USE:
		if (node->ref && node->ref->type != SVG_NODE_MASK)
			mask_walk(ctx, node->ref, &st, filter, depth + 1);
	break;
	case SVG_NODE_PATH:
	case SVG_NODE_RECT:
	case SVG_NODE_CIRCLE:
	case SVG_NODE_ELLIPSE:
	case SVG_NODE_TEXT:
		if (st.cs.hidden)
			break;

		if (!paint_color(&st.cs.fill, &st.cs, st.cs.fill_opacity, &c))
			break;

		if (filter)
			lum = 1;
		else
			lum = (0.2126f * c.c[0] + 0.7152f * c.c[1] + 0.0722f * c.c[2]) / 255;

		ctx->res = GP_MAX(ctx->res, c.c[3] / 255.0f * st.cs.opacity * lum);
	break;
	default:
	break;
	}
}

static float mask_opacity(struct mask_ctx *ctx, const struct svg_node *mask)
{
	struct rstate st = {.cs = initial_style};

	ctx->res = 0;

	/* A mask may set e.g. fill for its children */
	compute_style(&st, mask);

	mask_walk_children(ctx, mask, &st, 0, 0);

	return GP_MIN(ctx->res, 1.0f);
}

/*
 * Computes the opacity of each mask an element in the tree uses. The content
 * a <use> shows is in the tree as well, so it is not followed.
 */
static void masks_resolve(struct mask_ctx *ctx, struct svg_node *node)
{
	for (; node; node = node->next) {
		struct svg_node *mask = node->mask;

		if (mask && !(mask->flags & SVG_F_MASK_DONE)) {
			mask->mask_opacity = mask_opacity(ctx, mask);
			mask->flags |= SVG_F_MASK_DONE;
		}

		masks_resolve(ctx, node->child);
	}
}

static float view_align(float content, float container, uint8_t align)
{
	switch (align) {
	case SVG_ALIGN_MIN:
		return 0;
	case SVG_ALIGN_MAX:
		return container - content;
	default:
		return (container - content) / 2;
	}
}

/* Maps a viewBox into a w x h viewport */
static struct svg_matrix view_box_matrix(const struct svg_view_box *vb,
                                         float w, float h)
{
	float sx = w / vb->w, sy = h / vb->h, tx = 0, ty = 0;
	struct svg_matrix m, t;

	if (vb->align_type != SVG_ALIGN_NONE) {
		if (vb->align_type == SVG_ALIGN_SLICE)
			sx = sy = GP_MAX(sx, sy);
		else
			sx = sy = GP_MIN(sx, sy);

		tx = view_align(vb->w * sx, w, vb->align_x);
		ty = view_align(vb->h * sy, h, vb->align_y);
	}

	m = svg_matrix_translate(tx, ty);
	t = svg_matrix_scale(sx, sy);
	m = svg_matrix_mul(&m, &t);
	t = svg_matrix_translate(-vb->x, -vb->y);

	return svg_matrix_mul(&m, &t);
}

/*
 * Establishes a new viewport of a nested <svg> or of a <symbol>.
 */
static int enter_viewport(struct rstate *st, const struct svg_node *node,
                          float x, float y, float w, float h)
{
	const struct svg_view_box *vb = &node->svg.vb;
	struct svg_matrix t = svg_matrix_translate(x, y);

	if (w <= 0 || h <= 0)
		return 1;

	st->ctm = svg_matrix_mul(&st->ctm, &t);

	if (vb->set) {
		t = view_box_matrix(vb, w, h);
		st->ctm = svg_matrix_mul(&st->ctm, &t);
		st->vp_w = vb->w;
		st->vp_h = vb->h;
	} else {
		st->vp_w = w;
		st->vp_h = h;
	}

	return 0;
}

static void render_node(struct render_ctx *ctx, struct svg_node *node,
                        const struct rstate *parent, unsigned int depth);

static void render_children(struct render_ctx *ctx, struct svg_node *node,
                            const struct rstate *st, unsigned int depth)
{
	struct svg_node *child;

	for (child = node->child; child; child = child->next)
		render_node(ctx, child, st, depth + 1);
}

/*
 * A pixel is inside when its center is, and a NaN ends up as min. A half goes
 * the same way for both edges, so two clips that share an edge neither overlap
 * nor leave a gap.
 */
static int clip_edge(float val, int min, int max)
{
	if (!(val > min))
		return min;

	if (val >= max)
		return max;

	return floorf(val + 0.5f);
}

/*
 * Clips to a <clipPath> referenced by an element, st is the state of the
 * element.
 *
 * A clip path is approximated by its bounding box. That is right for a
 * rectangle that is not rotated, which is what most of them are, e.g. a chart
 * that draws a line in two colors and clips each to its side of an axis. For
 * any other shape too much is shown, but nothing is lost.
 *
 * The objectBoundingBox units would need a bounding box of what is clipped,
 * such a clip path is ignored.
 *
 * Returns non-zero if there is nothing left to draw.
 */
static int enter_clip(struct render_ctx *ctx, struct rstate *st,
                      struct svg_node *clip, unsigned int depth)
{
	struct render_ctx cctx = {
		.path = ctx->path,
		.points = ctx->points,
		.visits = ctx->visits,
		.limit_warned = ctx->limit_warned,
		.bbox = 1,
		.bbox_x0 = INFINITY, .bbox_y0 = INFINITY,
		.bbox_x1 = -INFINITY, .bbox_y1 = -INFINITY,
	};
	struct rstate cst = *st;
	struct clip *c = &st->clip;

	if (clip->flags & SVG_F_CLIP_BBOX)
		return 0;

	/* A clip path does not inherit the style of what it clips */
	cst.cs = initial_style;
	compute_style(&cst, clip);

	if (clip->transform)
		cst.ctm = svg_matrix_mul(&cst.ctm, clip->transform);

	render_children(&cctx, clip, &cst, depth);

	ctx->points = cctx.points;
	ctx->visits = cctx.visits;
	ctx->limit_warned = cctx.limit_warned;

	/* A clip path with nothing in it hides everything */
	if (!(cctx.bbox_x0 <= cctx.bbox_x1))
		return 1;

	c->x0 = clip_edge(cctx.bbox_x0, c->x0, c->x1);
	c->y0 = clip_edge(cctx.bbox_y0, c->y0, c->y1);
	c->x1 = clip_edge(cctx.bbox_x1, c->x0, c->x1);
	c->y1 = clip_edge(cctx.bbox_y1, c->y0, c->y1);

	return c->x0 >= c->x1 || c->y0 >= c->y1;
}

/* The width or height of a viewport, a missing one is 100% */
static float vp_len(const struct svg_len *len, int set, const struct rstate *st,
                    enum axis axis)
{
	static const struct svg_len full = {100, SVG_UNIT_PERCENT};

	return len_px(set ? len : &full, st, axis, st->cs.font_size);
}

static void render_use(struct render_ctx *ctx, struct svg_node *node,
                       struct rstate *st, unsigned int depth)
{
	struct svg_node *ref = node->ref;
	struct svg_matrix t;
	struct rstate rst;
	float w, h;
	int set;

	/* A reference to an element we are inside of would never end */
	if (!ref || ref->rendering)
		return;

	t = svg_matrix_translate(len_x(&node->use.x, st), len_y(&node->use.y, st));
	st->ctm = svg_matrix_mul(&st->ctm, &t);

	if (ref->type != SVG_NODE_SYMBOL && ref->type != SVG_NODE_SVG) {
		render_node(ctx, ref, st, depth + 1);
		return;
	}

	/* A <symbol> or an <svg> gets the size of the <use>, if it has one */
	rst = *st;
	compute_style(&rst, ref);

	if (ref->transform)
		rst.ctm = svg_matrix_mul(&rst.ctm, ref->transform);

	set = node->flags & SVG_F_W;
	w = vp_len(set ? &node->use.w : &ref->svg.w,
	           set || (ref->flags & SVG_F_W), st, AXIS_X);

	set = node->flags & SVG_F_H;
	h = vp_len(set ? &node->use.h : &ref->svg.h,
	           set || (ref->flags & SVG_F_H), st, AXIS_Y);

	if (enter_viewport(&rst, ref, len_x(&ref->svg.x, st),
	                   len_y(&ref->svg.y, st), w, h))
		return;

	ref->rendering = 1;
	render_children(ctx, ref, &rst, depth);
	ref->rendering = 0;
}

static void render_node(struct render_ctx *ctx, struct svg_node *node,
                        const struct rstate *parent, unsigned int depth)
{
	struct rstate st;

	if (depth > SVG_MAX_DEPTH)
		return;

	if (ctx->visits++ > SVG_MAX_VISITS) {
		if (!ctx->limit_warned) {
			GP_WARN("SVG asks for more than %u elements", SVG_MAX_VISITS);
			ctx->limit_warned = 1;
		}
		return;
	}

	if ((node->style.set & SVG_P_DISPLAY) && node->style.display_none)
		return;

	switch (node->type) {
	case SVG_NODE_DEFS:
	case SVG_NODE_SYMBOL:
	case SVG_NODE_MASK:
	case SVG_NODE_CLIP:
	case SVG_NODE_FILTER:
	case SVG_NODE_LGRAD:
	case SVG_NODE_RGRAD:
	case SVG_NODE_STOP:
		return;
	default:
	break;
	}

	/* Shadows are not drawn */
	if (node->flags & SVG_F_SHADOW)
		return;

	st = *parent;
	compute_style(&st, node);

	if (node->mask) {
		st.cs.opacity *= node->mask->mask_opacity;

		if (st.cs.opacity <= 0)
			return;
	}

	if (node->transform)
		st.ctm = svg_matrix_mul(&st.ctm, node->transform);

	/* A document is measured, and so is a clip path, without clipping */
	if (node->clip && !ctx->bbox && enter_clip(ctx, &st, node->clip, depth))
		return;

	node->rendering = 1;

	switch (node->type) {
	case SVG_NODE_SVG:
		/*
		 * The root, the only node at depth 0, has its viewport set
		 * up by the caller.
		 */
		if (depth &&
		    enter_viewport(&st, node, len_x(&node->svg.x, &st),
		                   len_y(&node->svg.y, &st),
		                   vp_len(&node->svg.w, node->flags & SVG_F_W, &st, AXIS_X),
		                   vp_len(&node->svg.h, node->flags & SVG_F_H, &st, AXIS_Y)))
			break;
		/* fallthrough */
	case SVG_NODE_G:
		render_children(ctx, node, &st, depth);
	break;
	case SVG_NODE_USE:
		render_use(ctx, node, &st, depth);
	break;
	case SVG_NODE_TEXT:
		if (!st.cs.hidden)
			draw_text(ctx, node, &st);
	break;
	default:
		if (!st.cs.hidden)
			draw_shape(ctx, node, &st);
	break;
	}

	node->rendering = 0;
}

static void render(struct render_ctx *ctx, gp_svg *self,
                   const struct svg_matrix *ctm)
{
	struct rstate st = {
		.ctm = *ctm,
		.vp_w = self->vp_w,
		.vp_h = self->vp_h,
		.cs = initial_style,
	};

	if (ctx->pixmap) {
		st.clip.x1 = ctx->pixmap->w;
		st.clip.y1 = ctx->pixmap->h;
	}

	render_node(ctx, self->root, &st, 0);
}

/*
 * The intrinsic size and the mapping of the root user space onto it.
 */
static int doc_size(gp_svg *self)
{
	const struct svg_node *root = self->root;
	struct svg_view_box vb = root->svg.vb;
	struct rstate st = {.cs = initial_style};
	float w = 0, h = 0;

	/* A width of 100% is a size relative to a box the file does not know */
	if ((root->flags & SVG_F_W) && root->svg.w.unit != SVG_UNIT_PERCENT)
		w = len_x(&root->svg.w, &st);

	if ((root->flags & SVG_F_H) && root->svg.h.unit != SVG_UNIT_PERCENT)
		h = len_y(&root->svg.h, &st);

	self->size_stated = (w > 0 ? GP_SVG_WIDTH : 0) |
	                    (h > 0 ? GP_SVG_HEIGHT : 0);

	if (!vb.set) {
		/*
		 * An empty drawing leaves the box inverted, the width and the
		 * height come out as -inf and are refused below.
		 */
		struct render_ctx ctx = {
			.bbox = 1,
			.bbox_x0 = INFINITY, .bbox_y0 = INFINITY,
			.bbox_x1 = -INFINITY, .bbox_y1 = -INFINITY,
		};

		/* What is not stated is measured by what is drawn */
		if (!(w > 0) || !(h > 0)) {
			ctx.path = gp_path_new();
			if (!ctx.path)
				return ENOMEM;

			self->vp_w = w;
			self->vp_h = h;

			render(&ctx, self, &SVG_MATRIX_IDENTITY);

			gp_path_free(ctx.path);
		}

		vb.align_type = SVG_ALIGN_NONE;

		if (w > 0) {
			vb.x = 0;
			vb.w = w;
		} else {
			vb.x = ctx.bbox_x0;
			vb.w = ctx.bbox_x1 - ctx.bbox_x0;
		}

		if (h > 0) {
			vb.y = 0;
			vb.h = h;
		} else {
			vb.y = ctx.bbox_y0;
			vb.h = ctx.bbox_y1 - ctx.bbox_y0;
		}
	}

	self->width = w > 0 ? w : vb.w;
	self->height = h > 0 ? h : vb.h;

	if (!(self->width >= 1) || !(self->height >= 1) ||
	    !(vb.w > 0) || !(vb.h > 0)) {
		GP_DEBUG(1, "SVG has no usable size (%fx%f)",
		         self->width, self->height);
		return EINVAL;
	}

	self->vp_w = vb.w;
	self->vp_h = vb.h;
	self->view = view_box_matrix(&vb, self->width, self->height);

	return 0;
}

int svg_render_prepare(gp_svg *self)
{
	struct mask_ctx mctx = {.budget = SVG_MAX_VISITS};

	/* Before the size, which may be measured by what is drawn */
	masks_resolve(&mctx, self->root);
	if (!mctx.budget)
		GP_WARN("SVG masks ask for more than %u elements", SVG_MAX_VISITS);

	return doc_size(self);
}

gp_pixmap *gp_svg_render_ex(gp_svg *self, gp_size w, gp_size h,
                            gp_pixel_type ptype)
{
	struct render_ctx ctx = {};
	struct svg_matrix ctm, t;
	float scale;

	if (!w || !h || w > SVG_MAX_SIZE || h > SVG_MAX_SIZE) {
		errno = EINVAL;
		return NULL;
	}

	if ((uint64_t)w * h > SVG_MAX_PIXELS) {
		GP_WARN("Refusing to render SVG into %ux%u", w, h);
		errno = ENOMEM;
		return NULL;
	}

	ctx.pixmap = gp_pixmap_alloc(w, h, gp_vector_render_type(ptype));
	if (!ctx.pixmap)
		return NULL;

	gp_fill(ctx.pixmap, gp_rgba_to_pixmap_pixel(0xff, 0xff, 0xff, 0x00, ctx.pixmap));

	ctx.path = gp_path_new();
	if (!ctx.path) {
		gp_pixmap_free(ctx.pixmap);
		errno = ENOMEM;
		return NULL;
	}

	/*
	 * Whether the drawing is an icon.  Asked once, of the whole image,
	 * so every shape in it is rendered alike -- see GP_VECTOR_COARSE_MAX.
	 */
	ctx.coarse = w <= GP_VECTOR_COARSE_MAX && h <= GP_VECTOR_COARSE_MAX;

	/* Scale uniformly and center, i.e. the preserveAspectRatio default. */
	scale = GP_MIN(1.00f * w / self->width, 1.00f * h / self->height);

	ctm = svg_matrix_translate((w - self->width * scale) / 2,
	                           (h - self->height * scale) / 2);
	t = svg_matrix_scale(scale, scale);
	ctm = svg_matrix_mul(&ctm, &t);
	ctm = svg_matrix_mul(&ctm, &self->view);

	render(&ctx, self, &ctm);

	gp_path_free(ctx.path);

	return ctx.pixmap;
}

gp_pixmap *gp_svg_render(gp_svg *self, gp_size w, gp_size h)
{
	return gp_svg_render_ex(self, w, h, GP_PIXEL_RGBA8888);
}
