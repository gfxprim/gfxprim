@ include source.t
/*
 * Text rendering rutines.
 *
 * Copyright (C) 2009-2011 Jiri "BlueBear" Dluhos
 *                         <jiri.bluebear.dluhos@gmail.com>
 * Copyright (C) 2009-2024 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>

#include <core/gp_get_put_pixel.h>
#include <core/gp_mix_pixels.gen.h>
#include <core/gp_transform.h>

#include <gfx/gp_hline.h>

#include <utils/gp_utf.h>

#include <text/gp_text_style.h>
#include <text/gp_font.h>
#include <text/gp_text.h>

#define WIDTH_TO_1BPP_BPP(width) ((width)/8 + ((width)%8 != 0))

static int get_width(const gp_text_style *style, int width)
{
	return width * style->pixel_xmul + (width - 1) * style->pixel_xspace;
}

static uint16_t bit_lookup[] = {
	0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01,
};

/*
 * Loads a glyph row as a bit row, MSB first as the 1bpp glyph bitmaps are, the
 * padding bits after the 1bpp glyph pixels are zero. A pixel of an 8bpp glyph
 * is set if it has a non-zero coverage.
 */
static void halo_glyph_row(const gp_text_style *style, const gp_glyph *glyph,
                           int j, uint8_t *row, int bytes)
{
	int w = glyph->width;
	int i;

	memset(row, 0, bytes);

	if (style->font->glyph_bitmap_format == GP_FONT_BITMAP_1BPP) {
		int gb = WIDTH_TO_1BPP_BPP(w);

		memcpy(row, glyph->bitmap + j * gb, gb);
		return;
	}

	for (i = 0; i < w; i++) {
		if (glyph->bitmap[i + j * w])
			row[i/8] |= bit_lookup[i%8];
	}
}

/*
 * Grows the glyph by style->halo font pixels in every direction.
 *
 * The grown glyph is hw x hh pixels stored as bit rows of hb bytes, MSB
 * first. The pixel o, q is set if any of the glyph pixels at
 * [o - 2r, o] x [q - 2r, q] is set, i.e. it's the glyph pixel o - r, q - r
 * grown. The rows are grown horizontally first, by OR-ing the row shifted
 * by 0 to 2r pixels, then vertically by OR-ing 2r + 1 rows.
 */
static void halo_grow(const gp_text_style *style, const gp_glyph *glyph,
                      int hb, int hh, uint8_t grown[hh][hb])
{
	int r = style->halo;
	int h = glyph->height;
	uint8_t rows[h][hb];
	/* A zero byte before the row, the bits shifted in from the left */
	uint8_t buf[hb + 1], *in = buf + 1;
	int b, i, q, s;

	buf[0] = 0;

	for (q = 0; q < h; q++) {
		halo_glyph_row(style, glyph, q, in, hb);

		for (b = 0; b < hb; b++) {
			uint8_t v = in[b];

			for (s = 1; s <= 2 * r && s / 8 <= b; s++) {
				int bs = s / 8, sh = s % 8;

				v |= in[b - bs] >> sh | in[b - bs - 1] << (8 - sh);
			}

			rows[q][b] = v;
		}
	}

	for (q = 0; q < hh; q++) {
		int i0 = GP_MAX(q - 2 * r, 0), i1 = GP_MIN(q, h - 1);

		for (b = 0; b < hb; b++) {
			uint8_t v = 0;

			for (i = i0; i <= i1; i++)
				v |= rows[i][b];

			grown[q][b] = v;
		}
	}
}

/*
 * Returns the position of the next bit at or after o that is set or clear, or
 * len if there is none. The bits after len are never set.
 */
static inline int halo_next_bit(const uint8_t *line, int o, int len, int set)
{
	uint8_t skip = set ? 0x00 : 0xff;

	while (o < len) {
		/* Skip the whole bytes without the bit we look for */
		if (!(o % 8) && line[o/8] == skip) {
			o += 8;
			continue;
		}

		if (!!(line[o/8] & bit_lookup[o%8]) == set)
			return o;

		o++;
	}

	return len;
}

@ for ps in pixelpacks:

static void halo_rect_{{ ps.suffix }}(gp_pixmap *pixmap, gp_coord x, gp_coord y,
                                      gp_coord w, gp_coord h, gp_pixel bg)
{
	gp_coord k;

	GP_TRANSFORM_RECT(pixmap, x, y, w, h);

	for (k = y; k < y + h; k++)
		gp_hline_raw_{{ ps.suffix }}(pixmap, x, x + w - 1, k, bg);
}

/*
 * Draws the runs of the set pixels in a row of the halo, the spacing between
 * the pixels in a run is covered too.
 */
static void halo_runs_{{ ps.suffix }}(gp_pixmap *pixmap, const gp_text_style *style,
                                      gp_coord x, gp_coord y, gp_size h,
                                      gp_pixel bg, const uint8_t *line, int len)
{
	int x_mul = style->pixel_xmul + style->pixel_xspace;
	int start, end = 0;

	for (;;) {
		start = halo_next_bit(line, end, len, 1);
		if (start >= len)
			return;

		end = halo_next_bit(line, start, len, 0);

		halo_rect_{{ ps.suffix }}(pixmap, x + start * x_mul, y,
		                          (end - 1 - start) * x_mul + style->pixel_xmul,
		                          h, bg);
	}
}

/*
 * Draws the glyph grown by style->halo font pixels, the halo pixels are
 * multiplied as the glyph pixels are and the spacing between two set pixels
 * is covered too.
 */
static void draw_glyph_halo_{{ ps.suffix }}(gp_pixmap *pixmap, const gp_text_style *style,
                                            gp_coord x, gp_coord y, gp_pixel bg,
                                            const gp_glyph *glyph)
{
	int r = style->halo;
	int hw = glyph->width + 2 * r, hh = glyph->height + 2 * r;
	int hb = WIDTH_TO_1BPP_BPP(hw);
	int x_mul = style->pixel_xmul + style->pixel_xspace;
	int y_mul = style->pixel_ymul + style->pixel_yspace;
	int o, q;

	if (r <= 0 || !glyph->width || !glyph->height)
		return;

	uint8_t grown[hh][hb];

	halo_grow(style, glyph, hb, hh, grown);

	x += (glyph->bearing_x - r) * x_mul;
	y -= (glyph->bearing_y - gp_font_ascent(style->font) + r) * y_mul;

	for (q = 0; q < hh; q++) {
		gp_coord py = y + q * y_mul;

		halo_runs_{{ ps.suffix }}(pixmap, style, x, py, style->pixel_ymul,
		                          bg, grown[q], hw);

		if (style->pixel_yspace <= 0 || q + 1 >= hh)
			continue;

		/* The spacing between two set rows */
		uint8_t both[hb];

		for (o = 0; o < hb; o++)
			both[o] = grown[q][o] & grown[q + 1][o];

		halo_runs_{{ ps.suffix }}(pixmap, style, x, py + style->pixel_ymul,
		                          style->pixel_yspace, bg, both, hw);
	}
}

@ end

static void draw_glyph_halo(gp_pixmap *pixmap, const gp_text_style *style,
                            gp_coord x, gp_coord y, gp_pixel bg,
                            const gp_glyph *glyph)
{
	GP_FN_PER_PACK_PIXMAP(draw_glyph_halo, pixmap, pixmap, style, x, y, bg,
	                      glyph);
}

/* Draws the halos of the string glyphs, the glyphs are placed as in text_draw_*() */
static void text_halo(gp_pixmap *pixmap, const gp_text_style *style,
                      uint8_t bearing, gp_coord x, gp_coord y,
                      gp_pixel bg, const char *str, size_t max_chars)
{
	unsigned int x_mul = style->pixel_xmul + style->pixel_xspace;
	uint32_t ch;
	size_t pos;

	for (pos = 0; pos < max_chars && (ch = gp_utf8_next(&str)); pos++) {
		const gp_glyph *glyph = gp_glyph_get(style->font, ch);
		gp_coord gx = x;

		if (!bearing && !pos)
			gx -= glyph->bearing_x * x_mul;

		draw_glyph_halo(pixmap, style, gx, y, bg, glyph);

		x += get_width(style, glyph->advance_x) + style->char_xspace;

		if (!bearing && !pos)
			x -= get_width(style, glyph->bearing_x);
	}
}

@ for pt in pixeltypes:
@     if not pt.is_unknown():

static void draw_1BPP_glyph_{{ pt.name }}(gp_pixmap *pixmap, const gp_text_style *style,
                                          gp_coord x, gp_coord y, gp_pixel fg, const gp_glyph *glyph)
{
	int i, j, k;

	unsigned int bpp = WIDTH_TO_1BPP_BPP(glyph->width);

	unsigned int x_mul = style->pixel_xmul + style->pixel_xspace;
	unsigned int y_mul = style->pixel_ymul + style->pixel_yspace;

	x += glyph->bearing_x * x_mul;
	y -= (glyph->bearing_y - gp_font_ascent(style->font)) * y_mul;

	for (j = 0; j < glyph->height; j++) {
		for (i = 0; i < glyph->width; i++) {
			uint8_t bit = (glyph->bitmap[i/8 + j * bpp]) & bit_lookup[i%8];

			if (!bit)
				continue;

			gp_coord px = x + i * x_mul;
			gp_coord py = y;
			gp_coord sx = style->pixel_xmul;
			gp_coord sy = style->pixel_ymul;

			GP_TRANSFORM_RECT(pixmap, px, py, sx, sy);

			for (k = py; k < py + sy; k++)
				gp_hline_raw_{{ pt.pixelpack.suffix }}(pixmap, px, px + sx - 1, k, fg);
		}
		y += y_mul;
	}
}

static void draw_1BPP_glyph_nomul_{{ pt.name }}(gp_pixmap *pixmap, const gp_text_style *style,
                                                gp_coord x, gp_coord y, gp_pixel fg, const gp_glyph *glyph)
{
	int i, j;

	unsigned int bpp = WIDTH_TO_1BPP_BPP(glyph->width);

	x += glyph->bearing_x;
	y -= (glyph->bearing_y - gp_font_ascent(style->font));

	for (j = 0; j < glyph->height; j++) {
		for (i = 0; i < glyph->width; i++) {
			uint8_t bit = (glyph->bitmap[i/8 + j * bpp]) & bit_lookup[i%8];

			if (!bit)
				continue;

			gp_coord px = x+i;
			gp_coord py = y;

			GP_TRANSFORM_POINT(pixmap, px, py);

			if (!GP_PIXEL_IS_CLIPPED(pixmap, px, py))
				gp_putpixel_raw_{{ pt.pixelpack.suffix }}(pixmap, px, py, fg);
		}
		y++;
	}
}

static void text_draw_1BPP_{{ pt.name }}(gp_pixmap *pixmap, const gp_text_style *style,
                                         uint8_t bearing, gp_coord x, gp_coord y,
				         gp_pixel fg, const char *str, size_t max_chars)
{
	uint32_t ch;
	size_t pos;

	unsigned int x_mul = style->pixel_xmul + style->pixel_xspace;

	int nomul = style->pixel_xmul == 1 && style->pixel_ymul == 1 &&
                    style->pixel_xspace == 0 && style->pixel_yspace == 0;

	if (gp_pixel_size(pixmap->pixel_type) == 1 && gp_pixel_pattern_get(fg))
		nomul = 0;

	for (pos = 0; pos < max_chars && (ch = gp_utf8_next(&str)); pos++) {
		const gp_glyph *glyph = gp_glyph_get(style->font, ch);

		gp_coord gx = x;

		if (!bearing && !pos)
			gx -= glyph->bearing_x * x_mul;

		if (nomul)
			draw_1BPP_glyph_nomul_{{ pt.name }}(pixmap, style, gx, y, fg, glyph);
		else
			draw_1BPP_glyph_{{ pt.name }}(pixmap, style, gx, y, fg, glyph);

		x += get_width(style, glyph->advance_x) + style->char_xspace;

		if (!bearing && !pos)
			x -= get_width(style, glyph->bearing_x);
	}
}

@ end

static void text_draw_1BPP(gp_pixmap *pixmap, const gp_text_style *style,
                           uint8_t bearing, int x, int y,
                           gp_pixel fg, const char *str, size_t max_chars)
{
	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if not pt.is_unknown():
	case GP_PIXEL_{{ pt.name }}:
		text_draw_1BPP_{{ pt.name }}(pixmap, style, bearing, x, y, fg, str, max_chars);
	break;
@ end
	default:
		GP_ABORT("Invalid pixmap->pixel_type");
	}
}

@ def glyph_8BPP(pt, bg):
static void draw_8BPP_glyph{{ bg }}_{{ pt.name }}(gp_pixmap *pixmap, const gp_text_style *style,
                                          gp_coord x, gp_coord y,
					  gp_pixel fg, gp_pixel bg,
					  const gp_glyph *glyph)
{
	gp_coord i, j, k;

@     if bg != '_bg':
	(void) bg;
@     end

	unsigned int x_mul = style->pixel_xmul + style->pixel_xspace;
	unsigned int y_mul = style->pixel_ymul + style->pixel_yspace;

	x += glyph->bearing_x * x_mul;
	y -= (glyph->bearing_y - gp_font_ascent(style->font)) * y_mul;

	gp_coord x0 = x;

	for (j = 0; j < glyph->height; j++) {
		for (i = 0; i < glyph->width; i++) {
			uint8_t gray = glyph->bitmap[i + j * glyph->width];

			if (!gray) {
				x += x_mul;
				continue;
			}

			for (k = 0; k < style->pixel_ymul; k++) {
@     if bg == '_bg':
					gp_hline(pixmap, x, x + style->pixel_xmul - 1, y + k,
					GP_MIX_PIXELS_{{ pt.name }}(fg, bg, gray));
@     else:
					gp_coord l;

					for (l = x; l < x + style->pixel_xmul; l++) {
						unsigned int px = l;
						unsigned int py = y + k;
						//TODO: optimize this
						GP_TRANSFORM_POINT(pixmap, px, py);
						gp_mix_pixel_raw_clipped_{{ pt.name }}(pixmap, px, py, fg, gray);
					}
@     end
			}
			x += x_mul;
		}

		x = x0;
		y += style->pixel_ymul + style->pixel_yspace;
	}
}
@ end

@ def text_8BPP(pt, bg):
	uint32_t ch;
	size_t pos;

	unsigned int x_mul = style->pixel_xmul + style->pixel_xspace;

	for (pos = 0; pos < max_chars && (ch = gp_utf8_next(&str)); pos++) {
		const gp_glyph *glyph = gp_glyph_get(style->font, ch);
		gp_coord gx = x;

		if (!bearing && !pos)
			gx -= glyph->bearing_x * x_mul;

		draw_8BPP_glyph{{ bg }}_{{ pt.name }}(pixmap, style, gx, y, fg, bg, glyph);

		x += get_width(style, glyph->advance_x) + style->char_xspace;

		if (!bearing && !pos)
			x -= get_width(style, glyph->bearing_x);
	}
@ end
@
@ for pt in pixeltypes:
@     if not pt.is_unknown():

@         glyph_8BPP(pt, "_bg")

@         glyph_8BPP(pt, "")

static void text_8BPP_bg_{{ pt.name }}(gp_pixmap *pixmap, const gp_text_style *style,
                                       uint8_t bearing, gp_coord x, gp_coord y,
				       gp_pixel fg, gp_pixel bg,
                                       const char *str, size_t max_chars)
{
@         text_8BPP(pt, "_bg")
}

static void text_8BPP_{{ pt.name }}(gp_pixmap *pixmap, const gp_text_style *style,
                                    uint8_t bearing, gp_coord x, gp_coord y,
				    gp_pixel fg, gp_pixel bg,
				    const char *str, size_t max_chars)
{
@         text_8BPP(pt, "")
}

@ end

static void text_8BPP_bg(gp_pixmap *pixmap, const gp_text_style *style,
                         uint8_t bearing, gp_coord x, gp_coord y,
                         gp_pixel fg, gp_pixel bg,
                         const char *str, size_t max_chars)
{
	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if not pt.is_unknown():
	case GP_PIXEL_{{ pt.name }}:
		text_8BPP_bg_{{ pt.name }}(pixmap, style, bearing, x, y, fg, bg, str, max_chars);
	break;
@ end
	default:
		GP_ABORT("Invalid pixmap->pixel_type");
	}
}

static void text_8BPP(gp_pixmap *pixmap, const gp_text_style *style,
                      uint8_t bearing, gp_coord x, gp_coord y,
                      gp_pixel fg, gp_pixel bg, const char *str, size_t max_chars)
{
	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if not pt.is_unknown():
	case GP_PIXEL_{{ pt.name }}:
		text_8BPP_{{ pt.name }}(pixmap, style, bearing, x, y, fg, bg, str, max_chars);
	break;
@ end
	default:
		GP_ABORT("Invalid pixmap->pixel_type");
	}
}

gp_size gp_text_raw(gp_pixmap *pixmap, const gp_text_style *style,
                    gp_coord x, gp_coord y, gp_text_flags flags,
                    gp_pixel fg, gp_pixel bg,
                    const char *str, size_t max_chars)
{
	uint8_t bearing = flags & GP_TEXT_BEARING;

	if (flags & GP_TEXT_HALO)
		text_halo(pixmap, style, bearing, x, y, bg, str, max_chars);

	if ((flags & GP_TEXT_HALO_ONLY) == GP_TEXT_HALO_ONLY)
		goto ret;

	switch (style->font->glyph_bitmap_format) {
	case GP_FONT_BITMAP_1BPP:
		text_draw_1BPP(pixmap, style, bearing, x, y, fg, str, max_chars);
	break;
	case GP_FONT_BITMAP_8BPP:
		if (flags & GP_TEXT_NOBG)
			text_8BPP(pixmap, style, bearing, x, y, fg, bg, str, max_chars);
		else
			text_8BPP_bg(pixmap, style, bearing, x, y, fg, bg, str, max_chars);
	break;
	default:
		GP_ABORT("Invalid font glyph bitmap format");
	}

ret:
	return gp_text_width_len(style, GP_TEXT_LEN_BBOX, str, max_chars);
}

static void glyph_1BPP(gp_pixmap *pixmap, const gp_text_style *style,
                       gp_coord x, gp_coord y,
                       gp_pixel fg, const gp_glyph *glyph)
{
	int nomul = style->pixel_xmul == 1 && style->pixel_ymul == 1 &&
                    style->pixel_xspace == 0 && style->pixel_yspace == 0;

	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if not pt.is_unknown():
	case GP_PIXEL_{{ pt.name }}:
		if (nomul)
			draw_1BPP_glyph_nomul_{{ pt.name }}(pixmap, style, x, y, fg, glyph);
		else
			draw_1BPP_glyph_{{ pt.name }}(pixmap, style, x, y, fg, glyph);
	break;
@ end
	default:
		GP_ABORT("Invalid pixmap->pixel_type");
	}
}

static void glyph_8BPP(gp_pixmap *pixmap, const gp_text_style *style,
                       gp_coord x, gp_coord y,
                       gp_pixel fg, gp_pixel bg, const gp_glyph *glyph)
{
	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if not pt.is_unknown():
	case GP_PIXEL_{{ pt.name }}:
		draw_8BPP_glyph_{{ pt.name }}(pixmap, style, x, y, fg, bg, glyph);
	break;
@ end
	default:
		GP_ABORT("Invalid pixmap->pixel_type");
	}
}

static void glyph_8BPP_bg(gp_pixmap *pixmap, const gp_text_style *style,
                          gp_coord x, gp_coord y,
                          gp_pixel fg, gp_pixel bg, const gp_glyph *glyph)
{
	switch (pixmap->pixel_type) {
@ for pt in pixeltypes:
@     if not pt.is_unknown():
	case GP_PIXEL_{{ pt.name }}:
		draw_8BPP_glyph_bg_{{ pt.name }}(pixmap, style, x, y, fg, bg, glyph);
	break;
@ end
	default:
		GP_ABORT("Invalid pixmap->pixel_type");
	}
}

gp_size gp_glyph_draw(gp_pixmap *pixmap, const gp_text_style *style,
                      gp_coord x, gp_coord y, int flags,
                      gp_pixel fg_color, gp_pixel bg_color,
                      uint32_t glyph)
{
	uint8_t bearing = flags & GP_TEXT_BEARING;

	const gp_glyph *g = gp_glyph_get(style->font, glyph);

	gp_coord gx = x;
	gp_coord bearing_x = 0;

	switch (flags & 0x70) {
	case GP_VALIGN_ABOVE:
		y = y - gp_text_height(style) + 1;
	break;
	case GP_VALIGN_CENTER:
		y = y - gp_text_height(style)/2;
	break;
	case GP_VALIGN_BASELINE:
		y = y - gp_text_ascent(style) + 1;
	break;
	case GP_VALIGN_BELOW:
	break;
	}

	if (!bearing) {
		unsigned int x_mul = style->pixel_xmul + style->pixel_xspace;
		bearing_x = g->bearing_x * x_mul;
		gx -= bearing_x;
	}

	if (flags & GP_TEXT_HALO)
		draw_glyph_halo(pixmap, style, gx, y, bg_color, g);

	if ((flags & GP_TEXT_HALO_ONLY) == GP_TEXT_HALO_ONLY)
		goto ret;

	switch (style->font->glyph_bitmap_format) {
	case GP_FONT_BITMAP_1BPP:
		glyph_1BPP(pixmap, style, gx, y, fg_color, g);
	break;
	case GP_FONT_BITMAP_8BPP:
		if (flags & GP_TEXT_NOBG)
			glyph_8BPP(pixmap, style, gx, y, fg_color, bg_color, g);
		else
			glyph_8BPP_bg(pixmap, style, gx, y, fg_color, bg_color, g);
	break;
	default:
		GP_ABORT("Invalid font glyph bitmap format");
	}

ret:
	return gp_glyph_advance_x(style, glyph) + style->char_xspace - (!bearing ? bearing_x : 0);
}
