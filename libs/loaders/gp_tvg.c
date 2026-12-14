// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * A TinyVG loader, written against the specification 1.0.
 *
 * TinyVG is a list of drawing commands rather than a document tree, which
 * makes the decoder a loop: read a command byte, read its arguments, draw it,
 * repeat until the end of document command. There is nothing to build in
 * between, so the parsed form of a TinyVG file is the file -- gp_tvg_open()
 * keeps the bytes and decodes only the header and the color table, and each
 * render walks the commands again. A file that fits in a kilobyte can afford
 * that many times over.
 *
 * Everything is drawn except for:
 *
 * - gradients, which need a per-pixel paint and are approximated by the
 *   midpoint of their two colors
 * - the text hint command, which is metadata for text selection and carries
 *   no graphics; the specification says a renderer may ignore it
 *
 * The whole file is attacker controlled, so every count is checked against
 * what is left of the input before anything is allocated or drawn.
 */

#include <stdint.h>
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

#include <loaders/gp_tvg.h>

#include "gp_vector_paint.h"

/* The largest file we are willing to parse. */
#define MAX_FILE_SIZE (16u<<20)

/* The largest bitmap we are willing to render into. */
#define MAX_PIXELS (64u<<20)

/* The largest dimension we are willing to render. */
#define MAX_SIZE 32767u

/* The largest number of path points a single rendering may walk. */
#define MAX_POINTS (1u<<21)

/*
 * The color table is indexed by a VarUInt, which is not a promise to store
 * one that big.
 */
#define MAX_COLORS (1u<<20)

enum tvg_color_encoding {
	TVG_RGBA8888 = 0,
	TVG_RGB565 = 1,
	TVG_RGBAF32 = 2,
	TVG_CUSTOM = 3,
};

enum tvg_command {
	TVG_END_OF_DOCUMENT = 0,
	TVG_FILL_POLYGON = 1,
	TVG_FILL_RECTANGLES = 2,
	TVG_FILL_PATH = 3,
	TVG_DRAW_LINES = 4,
	TVG_DRAW_LINE_LOOP = 5,
	TVG_DRAW_LINE_STRIP = 6,
	TVG_DRAW_LINE_PATH = 7,
	TVG_OUTLINE_FILL_POLYGON = 8,
	TVG_OUTLINE_FILL_RECTANGLES = 9,
	TVG_OUTLINE_FILL_PATH = 10,
	TVG_TEXT_HINT = 11,
};

enum tvg_instruction {
	TVG_LINE = 0,
	TVG_HLINE = 1,
	TVG_VLINE = 2,
	TVG_CUBIC = 3,
	TVG_ARC_CIRCLE = 4,
	TVG_ARC_ELLIPSE = 5,
	TVG_CLOSE_PATH = 6,
	TVG_QUAD = 7,
};

struct tvg_color {
	uint8_t r, g, b, a;
};

struct gp_tvg {
	uint8_t *data;
	size_t len;

	/* Where the commands start, i.e. right after the color table. */
	size_t cmds;

	unsigned int scale;
	unsigned int coord_range;

	uint32_t width;
	uint32_t height;

	uint32_t color_count;
	struct tvg_color *colors;
};

/*
 * A cursor into the file. Any read past the end sets err and returns zero, so
 * that a truncated file falls out of the decoding rather than being checked
 * for at every step.
 */
struct reader {
	const uint8_t *data;
	size_t len;
	size_t pos;
	int err;
};

static uint8_t read_u8(struct reader *r)
{
	if (r->pos >= r->len) {
		r->err = 1;
		return 0;
	}

	return r->data[r->pos++];
}

/* An unsigned little endian integer of 1, 2 or 4 bytes. */
static uint32_t read_uint(struct reader *r, unsigned int bytes)
{
	uint32_t val = 0;
	unsigned int i;

	for (i = 0; i < bytes; i++)
		val |= (uint32_t)read_u8(r) << (8 * i);

	return val;
}

/*
 * A variable length unsigned integer, 7 bits per byte, at most 5 bytes.
 *
 * The specification asks for two rejections that a naive shift-and-or misses:
 * a sixth byte, and a fifth byte that carries bits above 2^32.
 */
static uint32_t read_varuint(struct reader *r)
{
	uint32_t val = 0;
	unsigned int i;

	for (i = 0; i < 5; i++) {
		uint8_t byte = read_u8(r);

		if (r->err)
			return 0;

		if (i == 4 && (byte & 0xf0)) {
			GP_DEBUG(1, "VarUInt overflows 32 bits");
			r->err = 1;
			return 0;
		}

		val |= (uint32_t)(byte & 0x7f) << (7 * i);

		if (!(byte & 0x80))
			return val;
	}

	GP_DEBUG(1, "VarUInt longer than 5 bytes");
	r->err = 1;

	return 0;
}

/*
 * A coordinate or a size. A signed integer of the width the header picked,
 * with the lower scale bits being the fraction.
 */
static float read_unit(struct reader *r, const gp_tvg *tvg)
{
	int32_t val;

	switch (tvg->coord_range) {
	case 1:
		val = (int8_t)read_u8(r);
	break;
	case 0:
		val = (int16_t)read_uint(r, 2);
	break;
	default:
		val = (int32_t)read_uint(r, 4);
	break;
	}

	return 1.00 * val / (1 << tvg->scale);
}

/* The largest value the width and height fields can hold. */
static uint32_t field_max(unsigned int coord_range)
{
	switch (coord_range) {
	case 1:
		return 0xff;
	case 0:
		return 0xffff;
	default:
		return 0xffffffff;
	}
}

static unsigned int unit_size(unsigned int coord_range)
{
	switch (coord_range) {
	case 1:
		return 1;
	case 0:
		return 2;
	default:
		return 4;
	}
}

/*
 * True if the file cannot possibly hold cnt items of size bytes each.
 *
 * A count is a VarUInt, so a five byte file can ask for four billion points.
 * Checking that against what is left stops the decoding right there instead of
 * inside an allocation.
 */
static int count_too_big(const struct reader *r, uint32_t cnt, size_t size)
{
	return (uint64_t)cnt * size > r->len - GP_MIN(r->pos, r->len);
}

static int read_color_table(gp_tvg *tvg, struct reader *r,
                            unsigned int encoding)
{
	uint32_t i;

	if (encoding == TVG_CUSTOM) {
		GP_DEBUG(1, "Custom color encoding is not defined by the spec");
		return 1;
	}

	tvg->color_count = read_varuint(r);

	if (r->err)
		return 1;

	if (!tvg->color_count || tvg->color_count > MAX_COLORS) {
		GP_DEBUG(1, "Invalid color count %u",
		         (unsigned int)tvg->color_count);
		return 1;
	}

	if (count_too_big(r, tvg->color_count,
	                  encoding == TVG_RGBA8888 ? 4 :
	                  encoding == TVG_RGB565 ? 2 : 16)) {
		GP_DEBUG(1, "Color table larger than the file");
		return 1;
	}

	tvg->colors = malloc(tvg->color_count * sizeof(struct tvg_color));
	if (!tvg->colors)
		return 1;

	for (i = 0; i < tvg->color_count; i++) {
		struct tvg_color *c = &tvg->colors[i];

		switch (encoding) {
		case TVG_RGBA8888:
			c->r = read_u8(r);
			c->g = read_u8(r);
			c->b = read_u8(r);
			c->a = read_u8(r);
		break;
		case TVG_RGB565: {
			uint32_t v = read_uint(r, 2);

			/* Red is in the low bits here, not in the high ones. */
			c->r = (v & 0x1f) * 255 / 31;
			c->g = ((v >> 5) & 0x3f) * 255 / 63;
			c->b = ((v >> 11) & 0x1f) * 255 / 31;
			c->a = 0xff;
		} break;
		default: {
			unsigned int j;
			uint8_t *ch = &c->r;

			/* scRGB, which is allowed to overshoot both ends. */
			for (j = 0; j < 4; j++) {
				uint32_t bits = read_uint(r, 4);
				float f;

				memcpy(&f, &bits, sizeof(f));

				if (!(f > 0))
					f = 0;
				if (f > 1)
					f = 1;

				ch[j] = f * 255 + 0.5;
			}
		} break;
		}
	}

	return r->err;
}

gp_tvg *gp_tvg_read(gp_io *io)
{
	gp_tvg *self;
	struct reader r = {};
	unsigned int flags, encoding;
	size_t len;
	char *buf;

	buf = gp_io_read_all(io, MAX_FILE_SIZE, &len);
	if (!buf)
		return NULL;

	self = calloc(1, sizeof(gp_tvg));
	if (!self) {
		free(buf);
		errno = ENOMEM;
		return NULL;
	}

	self->data = (uint8_t *)buf;
	self->len = len;

	r.data = self->data;
	r.len = self->len;

	if (read_u8(&r) != 0x72 || read_u8(&r) != 0x56) {
		GP_DEBUG(1, "Wrong magic");
		goto err;
	}

	if (read_u8(&r) != 1) {
		GP_DEBUG(1, "Unsupported TinyVG version");
		goto err;
	}

	flags = read_u8(&r);

	self->scale = flags & 0x0f;
	encoding = (flags >> 4) & 0x03;
	self->coord_range = (flags >> 6) & 0x03;

	if (self->coord_range == 3) {
		GP_DEBUG(1, "Invalid coordinate range");
		goto err;
	}

	self->width = read_uint(&r, unit_size(self->coord_range));
	self->height = read_uint(&r, unit_size(self->coord_range));

	/*
	 * A zero means the largest value the field could have held, which is
	 * far larger than anything we would render; it gets clamped later.
	 */
	if (!self->width)
		self->width = field_max(self->coord_range);

	if (!self->height)
		self->height = field_max(self->coord_range);

	if (r.err)
		goto err;

	if (read_color_table(self, &r, encoding))
		goto err;

	self->cmds = r.pos;

	GP_DEBUG(1, "Have TinyVG image %ux%u, scale 1/%u, %u colors",
	         (unsigned int)self->width, (unsigned int)self->height,
	         1u << self->scale, (unsigned int)self->color_count);

	return self;
err:
	gp_tvg_free(self);
	errno = EINVAL;
	return NULL;
}

gp_tvg *gp_tvg_load(const char *path)
{
	gp_tvg *self;
	gp_io *io;

	io = gp_io_file(path, GP_IO_RDONLY);
	if (!io)
		return NULL;

	self = gp_tvg_read(io);

	gp_io_close(io);

	return self;
}

void gp_tvg_free(gp_tvg *self)
{
	if (!self)
		return;

	free(self->colors);
	free(self->data);
	free(self);
}

void gp_tvg_size(const gp_tvg *self, gp_size *w, gp_size *h)
{
	if (w)
		*w = GP_MIN(self->width, MAX_SIZE);

	if (h)
		*h = GP_MIN(self->height, MAX_SIZE);
}

struct render_ctx {
	const gp_tvg *tvg;
	struct reader r;
	gp_pixmap *pixmap;
	gp_path *path;
	float scale;
	float off_x;
	float off_y;
	size_t points;
	/* The whole drawing is icon sized; see GP_VECTOR_COARSE_MAX. */
	int coarse;
};

static float pt_x(struct render_ctx *c)
{
	return c->scale * read_unit(&c->r, c->tvg) + c->off_x;
}

static float pt_y(struct render_ctx *c)
{
	return c->scale * read_unit(&c->r, c->tvg) + c->off_y;
}

/* sRGB to linear and back, the specification pins the gamma at 2.2. */
static float to_linear(uint8_t v)
{
	return powf(1.00 * v / 255, 2.2);
}

static uint8_t from_linear(float v)
{
	return 255 * powf(GP_MAX(GP_MIN(v, 1.00f), 0.00f), 1/2.2) + 0.5;
}

static struct tvg_color color_at(struct render_ctx *c, uint32_t idx)
{
	struct tvg_color black = {0, 0, 0, 0xff};

	if (idx >= c->tvg->color_count) {
		GP_DEBUG(1, "Color index %u out of range", (unsigned int)idx);
		c->r.err = 1;
		return black;
	}

	return c->tvg->colors[idx];
}

/*
 * A gradient is flattened into the color halfway along it.
 *
 * The interpolation itself is what the specification asks for -- linear color
 * space, gamma 2.2 -- it is just evaluated once, at the middle, instead of per
 * pixel. gp_fill_path() paints a single pixel value; a real gradient needs a
 * paint callback that does not exist yet.
 */
static struct tvg_color mix_colors(struct tvg_color a, struct tvg_color b)
{
	struct tvg_color res;

	res.r = from_linear((to_linear(a.r) + to_linear(b.r)) / 2);
	res.g = from_linear((to_linear(a.g) + to_linear(b.g)) / 2);
	res.b = from_linear((to_linear(a.b) + to_linear(b.b)) / 2);
	res.a = (a.a + b.a) / 2;

	return res;
}

static struct tvg_color read_style(struct render_ctx *c, unsigned int kind)
{
	struct tvg_color col = {};

	switch (kind) {
	case 0:
		col = color_at(c, read_varuint(&c->r));
	break;
	case 1:
	case 2: {
		struct tvg_color c0, c1;

		/* The two gradient points, which the flattening ignores. */
		read_unit(&c->r, c->tvg);
		read_unit(&c->r, c->tvg);
		read_unit(&c->r, c->tvg);
		read_unit(&c->r, c->tvg);

		c0 = color_at(c, read_varuint(&c->r));
		c1 = color_at(c, read_varuint(&c->r));

		col = mix_colors(c0, c1);
	} break;
	default:
		GP_DEBUG(1, "Invalid style kind %u", kind);
		c->r.err = 1;
	break;
	}

	return col;
}

/*
 * The pixel to fill the path in the scratch buffer with. Which patterns the
 * shape can show depends on how narrow it came out, which is only known once
 * the geometry has been read -- the style comes before it in the file.
 */
static gp_pixel fill_pixel(struct render_ctx *c, struct tvg_color col)
{
	float x0, y0, x1, y1;
	int thin = 1;

	if (gp_path_bbox(c->path, &x0, &y0, &x1, &y1)) {
		thin = x1 - x0 < GP_PIXEL_PATTERN_W ||
		       y1 - y0 < GP_PIXEL_PATTERN_H;
	}

	return gp_vector_pixel(c->pixmap, col.r, col.g, col.b, col.a, thin,
	                       c->coarse);
}

/* An outline is as wide as its stroke, which is thin far more often than not. */
static gp_pixel line_pixel(struct render_ctx *c, struct tvg_color col)
{
	return gp_vector_pixel(c->pixmap, col.r, col.g, col.b, col.a, 1,
	                       c->coarse);
}

/*
 * A line is line_width units wide in total, gp_stroke_path() takes a radius
 * and draws 2r+1 pixels. A line thinner than a pixel still has to be visible,
 * which r = 0 gives us.
 */
static gp_size line_radius(struct render_ctx *c, float width)
{
	float px = width * c->scale;

	if (!(px > 2))
		return 0;

	/* A line wider than the pixmap covers it all anyway */
	return GP_MIN((px - 1) / 2, (float)(c->pixmap->w + c->pixmap->h));
}

static int budget_ok(struct render_ctx *c, uint32_t points)
{
	c->points += points;

	if (c->points > MAX_POINTS) {
		GP_WARN("TinyVG asks for more than %u points", MAX_POINTS);
		c->r.err = 1;
		return 0;
	}

	return 1;
}

/*
 * Builds a run of points into the scratch path as a single contour.
 */
static int read_points(struct render_ctx *c, uint32_t cnt, int close)
{
	uint32_t i;

	if (count_too_big(&c->r, cnt, 2 * unit_size(c->tvg->coord_range))) {
		GP_DEBUG(1, "Point count larger than the file");
		c->r.err = 1;
		return 1;
	}

	if (!budget_ok(c, cnt))
		return 1;

	gp_path_reset(c->path);

	for (i = 0; i < cnt; i++) {
		float x = pt_x(c);
		float y = pt_y(c);

		if (c->r.err)
			return 1;

		if (i ? gp_path_line_to(c->path, x, y)
		      : gp_path_move_to(c->path, x, y))
			return 1;
	}

	if (close)
		gp_path_close(c->path);

	return 0;
}

/*
 * Walks a path.
 *
 * The path is always built into the scratch path. With stroke set, each run of
 * instructions sharing a line width is stroked as soon as the width changes,
 * which is the only way to honour the per instruction line width with a stroke
 * that takes one width for the whole path. Without it the complete geometry is
 * left in the scratch path for the caller to fill.
 *
 * A command that both fills and strokes walks the same bytes twice, once each
 * way, which keeps both passes simple and costs a second parse of a few dozen
 * bytes.
 */
static int walk_path(struct render_ctx *c, uint32_t segments,
                     int stroke, float width, gp_pixel pixel)
{
	uint32_t *lengths;
	uint32_t i, j;
	gp_size r = line_radius(c, width);
	float x = 0, y = 0;

	if (count_too_big(&c->r, segments, 1)) {
		GP_DEBUG(1, "Segment count larger than the file");
		c->r.err = 1;
		return 1;
	}

	lengths = malloc(segments * sizeof(uint32_t));
	if (!lengths) {
		c->r.err = 1;
		return 1;
	}

	/* All the segment lengths come first, then the segments themselves. */
	for (i = 0; i < segments; i++) {
		lengths[i] = read_varuint(&c->r) + 1;

		if (c->r.err || count_too_big(&c->r, lengths[i], 1)) {
			c->r.err = 1;
			goto err;
		}

		if (!budget_ok(c, lengths[i]))
			goto err;
	}

	gp_path_reset(c->path);

	for (i = 0; i < segments; i++) {
		x = pt_x(c);
		y = pt_y(c);

		if (c->r.err)
			goto err;

		if (gp_path_move_to(c->path, x, y))
			goto err;

		for (j = 0; j < lengths[i]; j++) {
			uint8_t tag = read_u8(&c->r);
			unsigned int instr = tag & 0x07;

			if (c->r.err)
				goto err;

			if (tag & 0x10) {
				float new_width = read_unit(&c->r, c->tvg);

				if (stroke) {
					/*
					 * Flush what has the old width and
					 * carry on from where we are.
					 */
					gp_stroke_path_raw(c->pixmap, 0, 0,
					                   c->path, r,
					                   GP_LINE_CAP_ROUND, GP_LINE_JOIN_ROUND, pixel);
					r = line_radius(c, new_width);
					gp_path_reset(c->path);

					if (gp_path_move_to(c->path, x, y))
						goto err;
				}
			}

			switch (instr) {
			case TVG_LINE:
				x = pt_x(c);
				y = pt_y(c);
				if (gp_path_line_to(c->path, x, y))
					goto err;
			break;
			case TVG_HLINE:
				x = pt_x(c);
				if (gp_path_line_to(c->path, x, y))
					goto err;
			break;
			case TVG_VLINE:
				y = pt_y(c);
				if (gp_path_line_to(c->path, x, y))
					goto err;
			break;
			case TVG_CUBIC: {
				float x0 = pt_x(c), y0 = pt_y(c);
				float x1 = pt_x(c), y1 = pt_y(c);

				x = pt_x(c);
				y = pt_y(c);

				if (gp_path_curve_to(c->path, x0, y0,
				                     x1, y1, x, y))
					goto err;
			} break;
			case TVG_ARC_CIRCLE: {
				uint8_t f = read_u8(&c->r);
				float rad = read_unit(&c->r, c->tvg);
				float x0 = x, y0 = y;
				float dist;

				x = pt_x(c);
				y = pt_y(c);

				dist = sqrtf((x - x0) * (x - x0) +
				             (y - y0) * (y - y0));

				rad *= c->scale;

				/*
				 * "If the distance between the current point
				 * and target is larger than radius, the
				 * distance is used as the radius."
				 */
				if (dist > rad)
					rad = dist;

				if (gp_path_arc_to(c->path, rad, rad, 0,
				                   f & 0x01, f & 0x02, x, y))
					goto err;
			} break;
			case TVG_ARC_ELLIPSE: {
				uint8_t f = read_u8(&c->r);
				float rx = read_unit(&c->r, c->tvg) * c->scale;
				float ry = read_unit(&c->r, c->tvg) * c->scale;
				float rot = read_unit(&c->r, c->tvg);

				x = pt_x(c);
				y = pt_y(c);

				if (gp_path_arc_to(c->path, rx, ry, rot,
				                   f & 0x01, f & 0x02, x, y))
					goto err;
			} break;
			case TVG_CLOSE_PATH:
				gp_path_close(c->path);

				/*
				 * The pen returns to where the segment
				 * started, and a further instruction carries
				 * on from a new contour there.
				 */
				if (j + 1 < lengths[i]) {
					if (gp_path_move_to(c->path, x, y))
						goto err;
				}
			break;
			case TVG_QUAD: {
				float x0 = pt_x(c), y0 = pt_y(c);

				x = pt_x(c);
				y = pt_y(c);

				if (gp_path_quad_to(c->path, x0, y0, x, y))
					goto err;
			} break;
			}

			if (c->r.err)
				goto err;
		}
	}

	free(lengths);

	if (stroke)
		gp_stroke_path_raw(c->pixmap, 0, 0, c->path, r,
		                   GP_LINE_CAP_ROUND, GP_LINE_JOIN_ROUND, pixel);

	return 0;
err:
	free(lengths);
	return 1;
}

static int read_rect(struct render_ctx *c)
{
	float x = pt_x(c);
	float y = pt_y(c);
	float w = c->scale * read_unit(&c->r, c->tvg);
	float h = c->scale * read_unit(&c->r, c->tvg);

	if (c->r.err)
		return 1;

	gp_path_reset(c->path);

	if (gp_path_move_to(c->path, x, y) ||
	    gp_path_line_to(c->path, x + w, y) ||
	    gp_path_line_to(c->path, x + w, y + h) ||
	    gp_path_line_to(c->path, x, y + h))
		return 1;

	gp_path_close(c->path);

	return 0;
}

/*
 * The text hint carries no graphics, but it has to be walked to find the
 * command that comes after it.
 */
static int skip_text_hint(struct render_ctx *c)
{
	uint32_t text_len, glyphs;
	unsigned int usize = unit_size(c->tvg->coord_range);

	/* center, rotation, height */
	read_unit(&c->r, c->tvg);
	read_unit(&c->r, c->tvg);
	read_unit(&c->r, c->tvg);
	read_unit(&c->r, c->tvg);

	text_len = read_varuint(&c->r);

	if (c->r.err || count_too_big(&c->r, text_len, 1)) {
		c->r.err = 1;
		return 1;
	}

	c->r.pos += text_len;

	glyphs = read_varuint(&c->r);

	if (c->r.err || count_too_big(&c->r, glyphs, 2 * usize)) {
		c->r.err = 1;
		return 1;
	}

	c->r.pos += (size_t)glyphs * 2 * usize;

	return c->r.err;
}

static int draw_command(struct render_ctx *c, unsigned int cmd,
                        unsigned int prim_kind)
{
	uint32_t cnt;
	struct tvg_color fill_col, line_col;
	float width;
	size_t path_start;
	unsigned int sec_kind;
	uint8_t byte;
	uint32_t i;

	switch (cmd) {
	case TVG_FILL_POLYGON:
		cnt = read_varuint(&c->r) + 1;
		fill_col = read_style(c, prim_kind);

		if (c->r.err)
			return 1;

		if (cnt < 2) {
			GP_DEBUG(1, "Polygon with %u points", cnt);
			return 1;
		}

		if (read_points(c, cnt, 1))
			return 1;

		gp_fill_path_raw(c->pixmap, 0, 0, c->path,
		                 GP_FILL_EVENODD, fill_pixel(c, fill_col));
	break;
	case TVG_FILL_RECTANGLES:
		cnt = read_varuint(&c->r) + 1;
		fill_col = read_style(c, prim_kind);

		if (c->r.err)
			return 1;

		if (count_too_big(&c->r, cnt, 4 * unit_size(c->tvg->coord_range)))
			return 1;

		if (!budget_ok(c, 4 * cnt))
			return 1;

		/*
		 * One at a time: the rectangles are painted in order and two
		 * that overlap must not carve each other out.
		 */
		for (i = 0; i < cnt; i++) {
			if (read_rect(c))
				return 1;

			gp_fill_path_raw(c->pixmap, 0, 0, c->path,
			                 GP_FILL_EVENODD, fill_pixel(c, fill_col));
		}
	break;
	case TVG_FILL_PATH:
		cnt = read_varuint(&c->r) + 1;
		fill_col = read_style(c, prim_kind);

		if (c->r.err)
			return 1;

		if (walk_path(c, cnt, 0, 0, 0))
			return 1;

		gp_fill_path_raw(c->pixmap, 0, 0, c->path,
		                 GP_FILL_EVENODD, fill_pixel(c, fill_col));
	break;
	case TVG_DRAW_LINES:
		cnt = read_varuint(&c->r) + 1;
		line_col = read_style(c, prim_kind);
		width = read_unit(&c->r, c->tvg);

		if (c->r.err)
			return 1;

		if (count_too_big(&c->r, cnt, 4 * unit_size(c->tvg->coord_range)))
			return 1;

		if (!budget_ok(c, 2 * cnt))
			return 1;

		for (i = 0; i < cnt; i++) {
			float x0 = pt_x(c), y0 = pt_y(c);
			float x1 = pt_x(c), y1 = pt_y(c);

			if (c->r.err)
				return 1;

			gp_path_reset(c->path);

			if (gp_path_move_to(c->path, x0, y0) ||
			    gp_path_line_to(c->path, x1, y1))
				return 1;

			gp_stroke_path_raw(c->pixmap, 0, 0, c->path,
			                   line_radius(c, width),
			                   GP_LINE_CAP_ROUND, GP_LINE_JOIN_ROUND,
			                   line_pixel(c, line_col));
		}
	break;
	case TVG_DRAW_LINE_LOOP:
	case TVG_DRAW_LINE_STRIP:
		cnt = read_varuint(&c->r) + 1;
		line_col = read_style(c, prim_kind);
		width = read_unit(&c->r, c->tvg);

		if (c->r.err)
			return 1;

		if (read_points(c, cnt, cmd == TVG_DRAW_LINE_LOOP))
			return 1;

		gp_stroke_path_raw(c->pixmap, 0, 0, c->path,
		                   line_radius(c, width),
		                   GP_LINE_CAP_ROUND, GP_LINE_JOIN_ROUND,
		                   line_pixel(c, line_col));
	break;
	case TVG_DRAW_LINE_PATH:
		cnt = read_varuint(&c->r) + 1;
		line_col = read_style(c, prim_kind);
		width = read_unit(&c->r, c->tvg);

		if (c->r.err)
			return 1;

		if (walk_path(c, cnt, 1, width, line_pixel(c, line_col)))
			return 1;
	break;
	case TVG_OUTLINE_FILL_POLYGON:
	case TVG_OUTLINE_FILL_RECTANGLES:
	case TVG_OUTLINE_FILL_PATH:
		/* Here the count shares a byte with the secondary style. */
		byte = read_u8(&c->r);
		cnt = (byte & 0x3f) + 1;
		sec_kind = byte >> 6;

		fill_col = read_style(c, prim_kind);
		line_col = read_style(c, sec_kind);
		width = read_unit(&c->r, c->tvg);

		if (c->r.err)
			return 1;

		if (cmd == TVG_OUTLINE_FILL_POLYGON) {
			if (cnt < 2)
				return 1;

			if (read_points(c, cnt, 1))
				return 1;

			gp_fill_path_raw(c->pixmap, 0, 0, c->path,
			                 GP_FILL_EVENODD, fill_pixel(c, fill_col));
			gp_stroke_path_raw(c->pixmap, 0, 0, c->path,
			                   line_radius(c, width),
			                   GP_LINE_CAP_ROUND, GP_LINE_JOIN_ROUND,
			                   line_pixel(c, line_col));
			break;
		}

		if (cmd == TVG_OUTLINE_FILL_RECTANGLES) {
			if (!budget_ok(c, 4 * cnt))
				return 1;

			/* Each one is filled, then outlined, then the next. */
			for (i = 0; i < cnt; i++) {
				if (read_rect(c))
					return 1;

				gp_fill_path_raw(c->pixmap, 0, 0, c->path,
				                 GP_FILL_EVENODD,
				                 fill_pixel(c, fill_col));
				gp_stroke_path_raw(c->pixmap, 0, 0, c->path,
				                   line_radius(c, width),
				                   GP_LINE_CAP_ROUND, GP_LINE_JOIN_ROUND,
				                   line_pixel(c, line_col));
			}
			break;
		}

		/* The fill needs the whole path, the stroke needs it in runs. */
		path_start = c->r.pos;

		if (walk_path(c, cnt, 0, 0, 0))
			return 1;

		gp_fill_path_raw(c->pixmap, 0, 0, c->path,
		                 GP_FILL_EVENODD, fill_pixel(c, fill_col));

		c->r.pos = path_start;
		c->points -= GP_MIN(c->points, (size_t)cnt);

		if (walk_path(c, cnt, 1, width, line_pixel(c, line_col)))
			return 1;
	break;
	case TVG_TEXT_HINT:
		return skip_text_hint(c);
	default:
		GP_DEBUG(1, "Invalid command %u", cmd);
		return 1;
	}

	return c->r.err;
}

gp_pixmap *gp_tvg_render_ex(gp_tvg *self, gp_size w, gp_size h,
                            gp_pixel_type ptype)
{
	struct render_ctx ctx = {};
	float sx, sy;

	if (!w || !h || w > MAX_SIZE || h > MAX_SIZE) {
		errno = EINVAL;
		return NULL;
	}

	if ((uint64_t)w * h > MAX_PIXELS) {
		GP_WARN("Refusing to render TinyVG into %ux%u", w, h);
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

	ctx.tvg = self;
	ctx.r.data = self->data;
	ctx.r.len = self->len;
	ctx.r.pos = self->cmds;

	sx = 1.00 * w / self->width;
	sy = 1.00 * h / self->height;

	/* Asked of the whole drawing; see GP_VECTOR_COARSE_MAX. */
	ctx.coarse = w <= GP_VECTOR_COARSE_MAX && h <= GP_VECTOR_COARSE_MAX;

	ctx.scale = GP_MIN(sx, sy);
	ctx.off_x = (w - self->width * ctx.scale) / 2;
	ctx.off_y = (h - self->height * ctx.scale) / 2;

	for (;;) {
		uint8_t byte = read_u8(&ctx.r);
		unsigned int cmd = byte & 0x3f;

		if (ctx.r.err) {
			GP_DEBUG(1, "TinyVG ended without an end of document");
			break;
		}

		if (cmd == TVG_END_OF_DOCUMENT)
			break;

		if (draw_command(&ctx, cmd, byte >> 6)) {
			GP_DEBUG(1, "Stopped at command %u, offset %zu",
			         cmd, ctx.r.pos);
			break;
		}
	}

	gp_path_free(ctx.path);

	return ctx.pixmap;
}

gp_pixmap *gp_tvg_render(gp_tvg *self, gp_size w, gp_size h)
{
	return gp_tvg_render_ex(self, w, h, GP_PIXEL_RGBA8888);
}

bool gp_tvg_match(const void *buf)
{
	return !memcmp(buf, "rV\x01", 3);
}
