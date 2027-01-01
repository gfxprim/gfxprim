// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Text metrics must agree with each other and with what gp_text() paints.
 *
 * The pen advance has to be additive, a word split into two runs placed one
 * after another has to measure the same as the word drawn at once, and the
 * box has to be the room gp_text() needs.
 */

#include <string.h>
#include <core/gp_core.h>
#include <text/gp_text.h>
#include <text/gp_fonts.h>
#include <utils/gp_utf.h>
#include "tst_test.h"

static const char *const strs[] = {
	"Some", "ome", "S", "Hello world", "jig", "Wj", " a ", "a  ", "  ",
	".", "iiii", "MW", "f(x)", "été", "  foo", " j", "j ",
};

#define STR_CNT (sizeof(strs)/sizeof(*strs))

#define STYLE_MAX 16

static gp_text_style styles[STYLE_MAX];
static unsigned int style_cnt;
static gp_font_face *ft_face;

static void add_face(const gp_font_face *face)
{
	if (!face || style_cnt + 2 > STYLE_MAX)
		return;

	styles[style_cnt++] = (gp_text_style) {
		.font = face, .pixel_xmul = 1, .pixel_ymul = 1,
	};

	styles[style_cnt++] = (gp_text_style) {
		.font = face, .pixel_xmul = 2, .pixel_ymul = 2,
		.pixel_xspace = 1, .pixel_yspace = 1, .char_xspace = 1,
	};
}

static void init_styles(void)
{
	const gp_font_family *family = gp_font_family_lookup(NULL);

	style_cnt = 0;

	add_face(gp_font_family_face_lookup(family, 0));
	add_face(gp_font_family_face_lookup(family, GP_FONT_MONO));
	add_face(gp_font_family_face_lookup(family, GP_FONT_BOLD));
	add_face(gp_font_family_face_lookup(family, GP_FONT_MONO | GP_FONT_BOLD));
	add_face(ft_face);
}

static size_t utf8_chars(const char *str)
{
	size_t cnt = 0;

	while (gp_utf8_next(&str))
		cnt++;

	return cnt;
}

static const char *utf8_skip(const char *str, size_t chars)
{
	while (chars--)
		gp_utf8_next(&str);

	return str;
}

static int advance_additive(void)
{
	unsigned int s, i, failed = 0;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (i = 0; i < STR_CNT; i++) {
			const char *str = strs[i];
			size_t k, n = utf8_chars(str);
			gp_size whole = gp_text_width(&styles[s], GP_TEXT_ADVANCE, str);

			for (k = 0; k <= n; k++) {
				gp_size head = gp_text_width_len(&styles[s], GP_TEXT_ADVANCE, str, k);
				gp_size tail = gp_text_width(&styles[s], GP_TEXT_ADVANCE, utf8_skip(str, k));

				if (head + tail != whole) {
					tst_msg("style %u '%s' split at %zu: %u + %u != %u",
					        s, str, k, head, tail, whole);
					failed++;
				}
			}
		}
	}

	return failed ? TST_FAILED : TST_PASSED;
}

static int advance_single_glyph(void)
{
	unsigned int s, failed = 0;
	uint32_t ch;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (ch = 0x20; ch < 0x7f; ch++) {
			char str[2] = {ch, 0};
			gp_size adv = gp_text_width(&styles[s], GP_TEXT_ADVANCE, str);

			if (adv != gp_glyph_advance_x(&styles[s], ch)) {
				tst_msg("style %u '%c': advance %u glyph advance %u",
				        s, ch, adv, gp_glyph_advance_x(&styles[s], ch));
				failed++;
			}
		}
	}

	return failed ? TST_FAILED : TST_PASSED;
}

static int spaces_have_no_box(void)
{
	unsigned int s, failed = 0;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		gp_size w = gp_text_width(&styles[s], GP_TEXT_BOX, "   ");

		if (w) {
			tst_msg("style %u: box of spaces is %u pixels", s, w);
			failed++;
		}
	}

	return failed ? TST_FAILED : TST_PASSED;
}

/*
 * Returns the columns [*left, *right) that hold any pixel but the background.
 */
static int ink_extent(gp_pixmap *pixmap, gp_coord *left, gp_coord *right)
{
	gp_coord x, y;
	int found = 0;

	for (x = 0; x < (gp_coord)pixmap->w; x++) {
		for (y = 0; y < (gp_coord)pixmap->h; y++) {
			if (!gp_getpixel_raw(pixmap, x, y))
				continue;

			if (!found)
				*left = x;

			*right = x + 1;
			found = 1;
			break;
		}
	}

	return found;
}

/*
 * The text has to end exactly at the end of its box and must not start before
 * it. It may start later because of leading spaces.
 */
static int check_render(gp_pixmap *buf, const gp_text_style *style,
                        const char *str, int flags, gp_coord x,
                        gp_coord box_left, const char *what)
{
	gp_size w = gp_text_width(style, GP_TEXT_BOX, str);
	gp_coord left, right, box_right = box_left + w;

	gp_fill(buf, 0);
	gp_text(buf, style, x, 10, flags | GP_VALIGN_BELOW, 0xffffff, 0, str);

	if (!ink_extent(buf, &left, &right)) {
		if (!w)
			return 0;

		tst_msg("'%s' %s: nothing painted, box %u", str, what, w);
		return 1;
	}

	if (right != box_right || left < box_left ||
	    (*str != ' ' && left != box_left)) {
		tst_msg("'%s' %s: painted [%i, %i) box [%i, %i)",
		        str, what, left, right, box_left, box_right);
		return 1;
	}

	return 0;
}

static int box_fits_text(void)
{
	unsigned int s, i, failed = 0;
	gp_pixmap *buf = gp_pixmap_alloc(1000, 100, GP_PIXEL_RGB888);

	if (!buf)
		return TST_UNTESTED;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (i = 0; i < STR_CNT; i++) {
			const gp_text_style *style = &styles[s];
			const char *str = strs[i], *first = str;
			gp_coord bearing = gp_glyph_bearing_x(style, gp_utf8_next(&first));
			gp_size w = gp_text_width(style, GP_TEXT_BOX, str);

			failed += check_render(buf, style, str, GP_ALIGN_RIGHT,
			                       100, 100, "starting at x");

			failed += check_render(buf, style, str,
			                       GP_ALIGN_RIGHT | GP_TEXT_BEARING,
			                       100, 100 + bearing, "from the pen");

			failed += check_render(buf, style, str, GP_ALIGN_CENTER,
			                       500, 500 - w/2, "centered");

			failed += check_render(buf, style, str, GP_ALIGN_LEFT,
			                       900, 900 - w + 1, "ending at x");

			failed += check_render(buf, style, str,
			                       GP_ALIGN_LEFT | GP_TEXT_BEARING,
			                       900, 900 - w + 1 + bearing,
			                       "ending at x, bearing");
		}
	}

	gp_pixmap_free(buf);

	return failed ? TST_FAILED : TST_PASSED;
}

/*
 * A text drawn with a bearing ends exactly at the end of the box with bearing.
 */
static int box_bearing_fits_text(void)
{
	unsigned int s, i, failed = 0;
	gp_pixmap *buf = gp_pixmap_alloc(600, 100, GP_PIXEL_RGB888);
	int flags = GP_ALIGN_RIGHT | GP_VALIGN_BELOW | GP_TEXT_BEARING;

	if (!buf)
		return TST_UNTESTED;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (i = 0; i < STR_CNT; i++) {
			gp_size w = gp_text_width(&styles[s], GP_TEXT_BOX_BEARING, strs[i]);
			gp_coord left, right = 100;

			gp_fill(buf, 0);
			gp_text(buf, &styles[s], 100, 10, flags, 0xffffff, 0, strs[i]);
			ink_extent(buf, &left, &right);

			if (right != 100 + (gp_coord)w) {
				tst_msg("style %u '%s': painted up to %i width %u",
				        s, strs[i], right - 100, w);
				failed++;
			}
		}
	}

	gp_pixmap_free(buf);

	return failed ? TST_FAILED : TST_PASSED;
}

/*
 * Two runs placed by their advances paint exactly what the whole string does.
 */
static int split_runs_match(void)
{
	unsigned int s, i, failed = 0;
	gp_pixmap *whole = gp_pixmap_alloc(600, 100, GP_PIXEL_RGB888);
	gp_pixmap *split = gp_pixmap_alloc(600, 100, GP_PIXEL_RGB888);
	int flags = GP_ALIGN_RIGHT | GP_VALIGN_BELOW | GP_TEXT_BEARING;

	if (!whole || !split) {
		gp_pixmap_free(whole);
		gp_pixmap_free(split);
		return TST_UNTESTED;
	}

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (i = 0; i < STR_CNT; i++) {
			const char *str = strs[i];
			size_t k, n = utf8_chars(str);

			gp_fill(whole, 0);
			gp_text(whole, &styles[s], 50, 10, flags, 0xffffff, 0, str);

			for (k = 1; k < n; k++) {
				gp_size head = gp_text_width_len(&styles[s], GP_TEXT_ADVANCE, str, k);

				gp_fill(split, 0);
				gp_text_ext(split, &styles[s], 50, 10, flags,
				            0xffffff, 0, str, k);
				gp_text(split, &styles[s], 50 + head, 10, flags,
				        0xffffff, 0, utf8_skip(str, k));

				if (memcmp(whole->pixels, split->pixels,
				           whole->bytes_per_row * whole->h)) {
					tst_msg("style %u '%s' split at %zu differs",
					        s, str, k);
					failed++;
				}
			}
		}
	}

	gp_pixmap_free(whole);
	gp_pixmap_free(split);

	return failed ? TST_FAILED : TST_PASSED;
}

static int cur_pos_inverts_advance(void)
{
	unsigned int s, i, failed = 0;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (i = 0; i < STR_CNT; i++) {
			const char *str = strs[i];
			size_t k, n = utf8_chars(str);

			for (k = 0; k <= n; k++) {
				gp_coord x = gp_text_width_len(&styles[s], GP_TEXT_ADVANCE, str, k);
				gp_size pos = gp_text_cur_pos(&styles[s], str, x);

				if (pos != k) {
					tst_msg("style %u '%s' x=%i: cur_pos %u expected %zu",
					        s, str, x, pos, k);
					failed++;
				}
			}
		}
	}

	return failed ? TST_FAILED : TST_PASSED;
}

static int fit_width_is_longest_prefix(void)
{
	unsigned int s, i, failed = 0;
	gp_size width;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (i = 0; i < STR_CNT; i++) {
			const char *str = strs[i];
			size_t n = utf8_chars(str);

			for (width = 0; width < 200; width++) {
				size_t fit = gp_text_fit_width(&styles[s], str, width).chars;

				if (gp_text_width_len(&styles[s], GP_TEXT_BOX, str, fit) > width) {
					tst_msg("style %u '%s' width %u: %zu chars overflow",
					        s, str, width, fit);
					failed++;
				}

				if (fit < n &&
				    gp_text_width_len(&styles[s], GP_TEXT_BOX, str, fit + 1) <= width) {
					tst_msg("style %u '%s' width %u: %zu chars, one more fits",
					        s, str, width, fit);
					failed++;
				}
			}
		}
	}

	return failed ? TST_FAILED : TST_PASSED;
}

/*
 * A text drawn after another one, that was drawn without a bearing, starts at
 * the box advance and both paint exactly what the whole string does.
 */
static int box_advance_continues(void)
{
	unsigned int s, i, failed = 0;
	gp_pixmap *whole = gp_pixmap_alloc(600, 100, GP_PIXEL_RGB888);
	gp_pixmap *split = gp_pixmap_alloc(600, 100, GP_PIXEL_RGB888);
	int flags = GP_ALIGN_RIGHT | GP_VALIGN_BELOW;

	if (!whole || !split) {
		gp_pixmap_free(whole);
		gp_pixmap_free(split);
		return TST_UNTESTED;
	}

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		for (i = 0; i < STR_CNT; i++) {
			const char *str = strs[i];
			size_t k, n = utf8_chars(str);

			gp_fill(whole, 0);
			gp_text(whole, &styles[s], 20, 10, flags, 0xffffff, 0, str);

			for (k = 1; k < n; k++) {
				gp_size w = gp_text_width_len(&styles[s], GP_TEXT_BOX_ADVANCE, str, k);

				gp_fill(split, 0);
				gp_text_ext(split, &styles[s], 20, 10, flags,
				            0xffffff, 0, str, k);
				gp_text(split, &styles[s], 20 + w, 10,
				        flags | GP_TEXT_BEARING | GP_TEXT_NOBG,
				        0xffffff, 0, utf8_skip(str, k));

				if (memcmp(whole->pixels, split->pixels,
				           whole->bytes_per_row * whole->h)) {
					tst_msg("style %u '%s' split at %zu differs", s, str, k);
					failed++;
				}
			}
		}
	}

	gp_pixmap_free(whole);
	gp_pixmap_free(split);

	return failed ? TST_FAILED : TST_PASSED;
}

/*
 * A font where all characters are the same 4x4 rectangle, only the '^' has no
 * pixels and zero advance.
 */
static uint8_t mark_glyphs[] = {
	/* width, height, bearing_x, bearing_y, advance_x, bitmap */
	4, 4, 0, 4, 6, 0xf0, 0xf0, 0xf0, 0xf0,
	/* '^' */
	0, 0, 0, 0, 0,
};

static gp_glyph_offset mark_offsets[0x60] = {
	['^' - 0x20] = 9,
};

static gp_font_face mark_face = {
	.family_name = "mark",
	.ascent = 4,
	.descent = 1,
	.max_glyph_width = 4,
	.max_glyph_advance = 6,
	.glyph_bitmap_format = GP_FONT_BITMAP_1BPP,
	.glyph_tables = 1,
	.glyphs = {
		{
			.glyphs = mark_glyphs,
			.offsets = mark_offsets,
			.min_glyph = 0x20,
			.max_glyph = 0x7f,
		},
	},
};

/*
 * A glyph with zero advance must not move the text after it, not even in a
 * style with spaces between pixels.
 */
static int zero_advance(void)
{
	gp_text_style style = {
		.font = &mark_face,
		.pixel_xmul = 2,
		.pixel_ymul = 2,
		.pixel_xspace = 3,
		.pixel_yspace = 1,
	};
	int flags = GP_ALIGN_RIGHT | GP_VALIGN_BELOW;
	gp_pixmap *exp = gp_pixmap_alloc(100, 30, GP_PIXEL_RGB888);
	gp_pixmap *res = gp_pixmap_alloc(100, 30, GP_PIXEL_RGB888);
	int ret = TST_FAILED;

	if (!exp || !res) {
		tst_msg("Allocation failure");
		goto exit;
	}

	if (gp_glyph_advance_x(&style, '^')) {
		tst_msg("Zero advance is %i", (int)gp_glyph_advance_x(&style, '^'));
		goto exit;
	}

	gp_fill(exp, 0);
	gp_text(exp, &style, 10, 5, flags, 0xffffff, 0, "aa");

	gp_fill(res, 0);
	gp_text(res, &style, 10, 5, flags, 0xffffff, 0, "a^a");

	if (memcmp(exp->pixels, res->pixels, exp->bytes_per_row * exp->h)) {
		tst_msg("Zero advance glyph moved the text");
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_pixmap_free(exp);
	gp_pixmap_free(res);
	return ret;
}

static int with_ft_face(int (*fn)(void))
{
	int ret;

	ft_face = gp_font_face_fc_load("dejavu sans", 24, 0);
	if (!ft_face)
		return TST_UNTESTED;

	ret = fn();

	gp_font_face_free(ft_face);
	ft_face = NULL;

	return ret;
}

static int ft_box_fits_text(void)
{
	return with_ft_face(box_fits_text);
}

static int ft_box_bearing_fits_text(void)
{
	return with_ft_face(box_bearing_fits_text);
}

static int ft_split_runs_match(void)
{
	return with_ft_face(split_runs_match);
}

static int ft_advance_additive(void)
{
	return with_ft_face(advance_additive);
}

/*
 * The line gap is whole extra rows: zero for a font that declares none at any
 * style, and every row of it multiplied and spaced like any other.
 */
static int line_gap_scales(void)
{
	unsigned int s, failed = 0;

	init_styles();

	for (s = 0; s < style_cnt; s++) {
		gp_font_face gapped = *styles[s].font;
		gp_text_style st = styles[s];
		gp_size exp;

		if (gp_text_line_gap(&styles[s]) != gp_font_line_gap(styles[s].font) *
		    (styles[s].pixel_ymul + styles[s].pixel_yspace)) {
			tst_msg("style %u: line gap %u", s,
			        gp_text_line_gap(&styles[s]));
			failed++;
		}

		gapped.line_gap = 3;
		st.font = &gapped;
		exp = 3 * (st.pixel_ymul + st.pixel_yspace);

		if (gp_text_line_gap(&st) != exp) {
			tst_msg("style %u: gap 3 gives %u expected %u", s,
			        gp_text_line_gap(&st), exp);
			failed++;
		}
	}

	return failed ? TST_FAILED : TST_PASSED;
}

/* An emoji made of several characters is drawn as its visible parts */
static int invisible_characters(void)
{
	static const uint32_t chars[] = {
		0x200b, 0x200d, 0x2060, 0xfe0f, 0xfeff, 0x1f3fb, 0xe0020,
	};
	const gp_font_face *font = gp_font_family_face_lookup(gp_font_family_lookup(NULL), 0);
	unsigned int i;

	for (i = 0; i < GP_ARRAY_SIZE(chars); i++) {
		if (gp_glyph_get(font, chars[i]) != gp_no_glyph) {
			tst_msg("Character U+%04X has a glyph", chars[i]);
			return TST_FAILED;
		}
	}

	/* What is only missing is still marked */
	if (gp_glyph_get(font, 0x4e00) != gp_glyph_get(font, '?')) {
		tst_msg("A missing glyph is not a question mark");
		return TST_FAILED;
	}

	return TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "Text metric testsuite",
	.tests = {
		{.name = "advance is additive",
		 .tst_fn = advance_additive},

		{.name = "advance of one glyph",
		 .tst_fn = advance_single_glyph},

		{.name = "invisible characters",
		 .tst_fn = invisible_characters},

		{.name = "spaces have no box",
		 .tst_fn = spaces_have_no_box},

		{.name = "box fits the text",
		 .tst_fn = box_fits_text,
		 .flags = TST_CHECK_MALLOC},

		{.name = "box with bearing fits the text",
		 .tst_fn = box_bearing_fits_text,
		 .flags = TST_CHECK_MALLOC},

		{.name = "split runs paint as one",
		 .tst_fn = split_runs_match,
		 .flags = TST_CHECK_MALLOC},

		{.name = "box advance continues the text",
		 .tst_fn = box_advance_continues,
		 .flags = TST_CHECK_MALLOC},

		{.name = "cur_pos inverts advance",
		 .tst_fn = cur_pos_inverts_advance},

		{.name = "fit_width is the longest prefix",
		 .tst_fn = fit_width_is_longest_prefix},

		{.name = "zero advance",
		 .tst_fn = zero_advance,
		 .flags = TST_CHECK_MALLOC},

		{.name = "line gap scales with the style",
		 .tst_fn = line_gap_scales},

		{.name = "FreeType advance is additive",
		 .tst_fn = ft_advance_additive},

		{.name = "FreeType box fits the text",
		 .tst_fn = ft_box_fits_text},

		{.name = "FreeType box with bearing fits the text",
		 .tst_fn = ft_box_bearing_fits_text},

		{.name = "FreeType split runs paint as one",
		 .tst_fn = ft_split_runs_match},

		{.name = NULL},
	}
};
