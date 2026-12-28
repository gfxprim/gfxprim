// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Parsers for SVG attribute and CSS property values.
 *
 * An invalid value is reported by a non-zero return and the caller leaves
 * the property unset, which is what both SVG and CSS ask for.
 */

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>

#include <core/gp_common.h>
#include <utils/gp_parser_common.h>

#include "gp_svg_parse.h"

/* The CSS named colors, sorted for a binary search. */
static const struct svg_named_color {
	const char *name;
	uint32_t rgb;
} svg_colors[] = {
	{"aliceblue", 0xf0f8ff},
	{"antiquewhite", 0xfaebd7},
	{"aqua", 0x00ffff},
	{"aquamarine", 0x7fffd4},
	{"azure", 0xf0ffff},
	{"beige", 0xf5f5dc},
	{"bisque", 0xffe4c4},
	{"black", 0x000000},
	{"blanchedalmond", 0xffebcd},
	{"blue", 0x0000ff},
	{"blueviolet", 0x8a2be2},
	{"brown", 0xa52a2a},
	{"burlywood", 0xdeb887},
	{"cadetblue", 0x5f9ea0},
	{"chartreuse", 0x7fff00},
	{"chocolate", 0xd2691e},
	{"coral", 0xff7f50},
	{"cornflowerblue", 0x6495ed},
	{"cornsilk", 0xfff8dc},
	{"crimson", 0xdc143c},
	{"cyan", 0x00ffff},
	{"darkblue", 0x00008b},
	{"darkcyan", 0x008b8b},
	{"darkgoldenrod", 0xb8860b},
	{"darkgray", 0xa9a9a9},
	{"darkgreen", 0x006400},
	{"darkgrey", 0xa9a9a9},
	{"darkkhaki", 0xbdb76b},
	{"darkmagenta", 0x8b008b},
	{"darkolivegreen", 0x556b2f},
	{"darkorange", 0xff8c00},
	{"darkorchid", 0x9932cc},
	{"darkred", 0x8b0000},
	{"darksalmon", 0xe9967a},
	{"darkseagreen", 0x8fbc8f},
	{"darkslateblue", 0x483d8b},
	{"darkslategray", 0x2f4f4f},
	{"darkslategrey", 0x2f4f4f},
	{"darkturquoise", 0x00ced1},
	{"darkviolet", 0x9400d3},
	{"deeppink", 0xff1493},
	{"deepskyblue", 0x00bfff},
	{"dimgray", 0x696969},
	{"dimgrey", 0x696969},
	{"dodgerblue", 0x1e90ff},
	{"firebrick", 0xb22222},
	{"floralwhite", 0xfffaf0},
	{"forestgreen", 0x228b22},
	{"fuchsia", 0xff00ff},
	{"gainsboro", 0xdcdcdc},
	{"ghostwhite", 0xf8f8ff},
	{"gold", 0xffd700},
	{"goldenrod", 0xdaa520},
	{"gray", 0x808080},
	{"green", 0x008000},
	{"greenyellow", 0xadff2f},
	{"grey", 0x808080},
	{"honeydew", 0xf0fff0},
	{"hotpink", 0xff69b4},
	{"indianred", 0xcd5c5c},
	{"indigo", 0x4b0082},
	{"ivory", 0xfffff0},
	{"khaki", 0xf0e68c},
	{"lavender", 0xe6e6fa},
	{"lavenderblush", 0xfff0f5},
	{"lawngreen", 0x7cfc00},
	{"lemonchiffon", 0xfffacd},
	{"lightblue", 0xadd8e6},
	{"lightcoral", 0xf08080},
	{"lightcyan", 0xe0ffff},
	{"lightgoldenrodyellow", 0xfafad2},
	{"lightgray", 0xd3d3d3},
	{"lightgreen", 0x90ee90},
	{"lightgrey", 0xd3d3d3},
	{"lightpink", 0xffb6c1},
	{"lightsalmon", 0xffa07a},
	{"lightseagreen", 0x20b2aa},
	{"lightskyblue", 0x87cefa},
	{"lightslategray", 0x778899},
	{"lightslategrey", 0x778899},
	{"lightsteelblue", 0xb0c4de},
	{"lightyellow", 0xffffe0},
	{"lime", 0x00ff00},
	{"limegreen", 0x32cd32},
	{"linen", 0xfaf0e6},
	{"magenta", 0xff00ff},
	{"maroon", 0x800000},
	{"mediumaquamarine", 0x66cdaa},
	{"mediumblue", 0x0000cd},
	{"mediumorchid", 0xba55d3},
	{"mediumpurple", 0x9370db},
	{"mediumseagreen", 0x3cb371},
	{"mediumslateblue", 0x7b68ee},
	{"mediumspringgreen", 0x00fa9a},
	{"mediumturquoise", 0x48d1cc},
	{"mediumvioletred", 0xc71585},
	{"midnightblue", 0x191970},
	{"mintcream", 0xf5fffa},
	{"mistyrose", 0xffe4e1},
	{"moccasin", 0xffe4b5},
	{"navajowhite", 0xffdead},
	{"navy", 0x000080},
	{"oldlace", 0xfdf5e6},
	{"olive", 0x808000},
	{"olivedrab", 0x6b8e23},
	{"orange", 0xffa500},
	{"orangered", 0xff4500},
	{"orchid", 0xda70d6},
	{"palegoldenrod", 0xeee8aa},
	{"palegreen", 0x98fb98},
	{"paleturquoise", 0xafeeee},
	{"palevioletred", 0xdb7093},
	{"papayawhip", 0xffefd5},
	{"peachpuff", 0xffdab9},
	{"peru", 0xcd853f},
	{"pink", 0xffc0cb},
	{"plum", 0xdda0dd},
	{"powderblue", 0xb0e0e6},
	{"purple", 0x800080},
	{"red", 0xff0000},
	{"rosybrown", 0xbc8f8f},
	{"royalblue", 0x4169e1},
	{"saddlebrown", 0x8b4513},
	{"salmon", 0xfa8072},
	{"sandybrown", 0xf4a460},
	{"seagreen", 0x2e8b57},
	{"seashell", 0xfff5ee},
	{"sienna", 0xa0522d},
	{"silver", 0xc0c0c0},
	{"skyblue", 0x87ceeb},
	{"slateblue", 0x6a5acd},
	{"slategray", 0x708090},
	{"slategrey", 0x708090},
	{"snow", 0xfffafa},
	{"springgreen", 0x00ff7f},
	{"steelblue", 0x4682b4},
	{"tan", 0xd2b48c},
	{"teal", 0x008080},
	{"thistle", 0xd8bfd8},
	{"tomato", 0xff6347},
	{"turquoise", 0x40e0d0},
	{"violet", 0xee82ee},
	{"wheat", 0xf5deb3},
	{"white", 0xffffff},
	{"whitesmoke", 0xf5f5f5},
	{"yellow", 0xffff00},
	{"yellowgreen", 0x9acd32},
};

/* A number is clamped to this, an infinity in a geometry is no use to anyone */
#define NUM_MAX 1e30

static inline int is_digit(char c)
{
	return c >= '0' && c <= '9';
}

/* The powers of ten a double holds exactly */
static const double pow10_tbl[] = {
	1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11,
	1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22,
};

/* The digits beyond what an uint64_t holds are not significant for a float */
#define MANT_MAX 100000000000000000ull

const char *svg_parse_number(const char *str, float *val)
{
	const char *p = str;
	uint64_t mant = 0;
	int neg = 0, digits = 0, exp10 = 0;
	double v;

	if (*p == '+' || *p == '-') {
		neg = *p == '-';
		p++;
	}

	for (; is_digit(*p); p++, digits++) {
		if (mant < MANT_MAX)
			mant = mant * 10 + (*p - '0');
		else
			exp10++;
	}

	if (*p == '.' && (digits || is_digit(p[1]))) {
		for (p++; is_digit(*p); p++, digits++) {
			if (mant < MANT_MAX) {
				mant = mant * 10 + (*p - '0');
				exp10--;
			}
		}
	}

	if (!digits)
		return NULL;

	/* An exponent, but not the 'e' of an em or an ex unit */
	if (*p == 'e' || *p == 'E') {
		const char *e = p + 1;
		int eneg = 0, exp = 0;

		if (*e == '+' || *e == '-') {
			eneg = *e == '-';
			e++;
		}

		if (is_digit(*e)) {
			while (is_digit(*e)) {
				if (exp < 1000)
					exp = exp * 10 + (*e - '0');
				e++;
			}

			exp10 += eneg ? -exp : exp;
			p = e;
		}
	}

	/* A single rounding, rather than one per digit */
	v = mant;

	if (mant && exp10) {
		if (exp10 < 0 && exp10 >= -22)
			v /= pow10_tbl[-exp10];
		else if (exp10 > 0 && exp10 <= 22)
			v *= pow10_tbl[exp10];
		else
			v *= pow(10, exp10);
	}

	if (!(v <= NUM_MAX))
		v = NUM_MAX;

	*val = neg ? -v : v;

	return p;
}

/* Skips whitespaces and at most one comma */
static const char *svg_skip_sep(const char *str)
{
	while (svg_is_ws(*str))
		str++;

	if (*str == ',') {
		str++;
		while (svg_is_ws(*str))
			str++;
	}

	return str;
}

static const char *skip_ws(const char *str)
{
	while (svg_is_ws(*str))
		str++;

	return str;
}

/* Returns non-zero if only whitespaces are left */
static int at_end(const char *str)
{
	return !*skip_ws(str);
}

/* Case insensitive match of a keyword followed by the end or a whitespace */
static int is_keyword(const char *str, const char *kw)
{
	size_t len = strlen(kw);

	str = skip_ws(str);

	if (strncasecmp(str, kw, len))
		return 0;

	return at_end(str + len);
}

int svg_parse_len(const char *str, struct svg_len *len)
{
	static const struct {
		const char *name;
		enum svg_unit unit;
	} units[] = {
		{"px", SVG_UNIT_PX},
		{"pt", SVG_UNIT_PT},
		{"pc", SVG_UNIT_PC},
		{"mm", SVG_UNIT_MM},
		{"cm", SVG_UNIT_CM},
		{"in", SVG_UNIT_IN},
		{"em", SVG_UNIT_EM},
		{"ex", SVG_UNIT_EX},
	};
	const char *p;
	size_t i, l;

	p = svg_parse_number(skip_ws(str), &len->val);
	if (!p)
		return 1;

	len->unit = SVG_UNIT_USER;

	if (*p == '%') {
		len->unit = SVG_UNIT_PERCENT;
		return 0;
	}

	for (l = 0; isalpha((unsigned char)p[l]); l++);

	/* Most lengths have no unit */
	if (!l)
		return 0;

	/* Units are case insensitive */
	for (i = 0; i < GP_ARRAY_SIZE(units); i++) {
		if (strlen(units[i].name) == l && !strncasecmp(p, units[i].name, l)) {
			len->unit = units[i].unit;
			return 0;
		}
	}

	/* The quarter millimeter */
	if (l == 1 && (*p | 0x20) == 'q') {
		len->val /= 4;
		len->unit = SVG_UNIT_MM;
		return 0;
	}

	/* The root element font size, which is always the initial one */
	if (l == 3 && !strncasecmp(p, "rem", 3)) {
		len->val *= SVG_FONT_SIZE;
		len->unit = SVG_UNIT_PX;
		return 0;
	}

	/* An unknown unit, viewport units included, invalidates the length */
	return 1;
}

static int hex_val(char c)
{
	if (c >= '0' && c <= '9')
		return c - '0';

	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;

	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;

	return -1;
}

static int parse_hex_color(const char *str, uint32_t *rgb)
{
	int v[8], n = 0;

	while (n < 8 && hex_val(str[n]) >= 0) {
		v[n] = hex_val(str[n]);
		n++;
	}

	if (!at_end(str + n))
		return 1;

	switch (n) {
	/* #rgb and #rgba */
	case 3:
	case 4:
		*rgb = (v[0] * 17) << 16 | (v[1] * 17) << 8 | v[2] * 17;
		if (n == 4)
			*rgb |= (uint32_t)(255 - v[3] * 17) << 24;
		return 0;
	/* #rrggbb and #rrggbbaa */
	case 6:
	case 8:
		*rgb = (v[0] << 20) | (v[1] << 16) | (v[2] << 12) |
		       (v[3] << 8) | (v[4] << 4) | v[5];
		if (n == 8)
			*rgb |= (uint32_t)(255 - (v[6] << 4 | v[7])) << 24;
		return 0;
	default:
		return 1;
	}
}

/*
 * The rgb() and rgba() with numbers or percentages, separated by commas or
 * by whitespaces, with an optional alpha after a comma or a slash.
 */
static int parse_rgb_color(const char *str, uint32_t *rgb)
{
	uint32_t c = 0;
	float a = 1;
	int i;

	for (i = 0; i < 3; i++) {
		float v;

		str = svg_parse_number(i ? svg_skip_sep(str) : skip_ws(str), &v);
		if (!str)
			return 1;

		if (*str == '%') {
			v *= 2.55f;
			str++;
		}

		v = GP_MAX(GP_MIN(v, 255.0f), 0.0f);

		c = (c << 8) | (uint32_t)(v + 0.5f);
	}

	str = skip_ws(str);

	if (*str == ',' || *str == '/') {
		str = svg_parse_number(skip_ws(str + 1), &a);
		if (!str)
			return 1;

		if (*str == '%') {
			a /= 100;
			str++;
		}

		a = GP_MAX(GP_MIN(a, 1.0f), 0.0f);
		str = skip_ws(str);
	}

	if (*str != ')' || !at_end(str + 1))
		return 1;

	*rgb = c | (uint32_t)(255 - (int)(255 * a + 0.5f)) << 24;

	return 0;
}

/*
 * Parses a color, sets *current for currentColor.
 *
 * Returns zero on success.
 */
static int svg_parse_color(const char *str, uint32_t *rgb, int *current)
{
	char name[32];
	size_t i, idx;

	*current = 0;

	str = skip_ws(str);

	if (*str == '#')
		return parse_hex_color(str + 1, rgb);

	if (!strncasecmp(str, "rgb(", 4))
		return parse_rgb_color(str + 4, rgb);

	if (!strncasecmp(str, "rgba(", 5))
		return parse_rgb_color(str + 5, rgb);

	for (i = 0; i < sizeof(name) - 1 && isalpha((unsigned char)str[i]); i++)
		name[i] = tolower((unsigned char)str[i]);

	name[i] = 0;

	if (!i || !at_end(str + i))
		return 1;

	if (!strcmp(name, "currentcolor")) {
		*current = 1;
		return 0;
	}

	idx = gp_parser_lookup(svg_colors, sizeof(*svg_colors),
	                       GP_ARRAY_SIZE(svg_colors), name);
	if (idx == (size_t)-1)
		return 1;

	*rgb = svg_colors[idx].rgb;

	return 0;
}

static char *pool_strndup(gp_balloc_pool **pool, const char *str, size_t len)
{
	char *ret = gp_balloc(pool, len + 1);

	if (!ret)
		return NULL;

	memcpy(ret, str, len);
	ret[len] = 0;

	return ret;
}

/* A color or none, for the fallback after an url() and for a paint itself */
static int parse_simple_paint(const char *str, uint8_t *type, uint32_t *rgb)
{
	int current;

	if (is_keyword(str, "none") || is_keyword(str, "transparent")) {
		*type = SVG_PAINT_NONE;
		return 0;
	}

	if (svg_parse_color(str, rgb, &current))
		return 1;

	*type = current ? SVG_PAINT_CURRENT : SVG_PAINT_COLOR;

	return 0;
}

const char *svg_parse_url(const char *str, const char **id, size_t *id_len)
{
	const char *start = NULL;

	str = skip_ws(str);

	if (strncmp(str, "url(", 4))
		return NULL;

	str = skip_ws(str + 4);

	if (*str == '"' || *str == '\'')
		str++;

	/* Only same document references are supported */
	if (*str == '#')
		start = ++str;

	while (*str && *str != ')' && *str != '"' && *str != '\'' && !svg_is_ws(*str))
		str++;

	*id = start;
	*id_len = start ? (size_t)(str - start) : 0;

	while (*str && *str != ')')
		str++;

	if (*str != ')')
		return NULL;

	return str + 1;
}

static int svg_parse_paint(gp_balloc_pool **pool, const char *str, struct svg_paint *paint)
{
	const char *id, *end;
	size_t id_len;

	str = skip_ws(str);

	if (strncmp(str, "url(", 4)) {
		paint->url = NULL;
		paint->ref = NULL;
		return parse_simple_paint(str, &paint->type, &paint->color);
	}

	end = svg_parse_url(str, &id, &id_len);
	if (!end)
		return 1;

	str = end;

	paint->type = SVG_PAINT_URL;
	paint->ref = NULL;
	paint->url = NULL;

	if (id_len) {
		paint->url = pool_strndup(pool, id, id_len);
		if (!paint->url)
			return 1;
	}

	paint->fallback = SVG_PAINT_NONE;

	if (!at_end(str)) {
		if (parse_simple_paint(str, &paint->fallback, &paint->color))
			paint->fallback = SVG_PAINT_NONE;
	}

	return 0;
}

#define DEG2RAD(a) ((a) * (float)M_PI / 180)

static inline int name_is(const char *name, size_t len, const char *str)
{
	return len == strlen(str) && !memcmp(name, str, len);
}

int svg_parse_transform(const char *str, struct svg_matrix *m)
{
	*m = SVG_MATRIX_IDENTITY;

	for (;;) {
		struct svg_matrix t;
		const char *name;
		size_t name_len;
		float args[6];
		int cnt = 0;

		str = svg_skip_sep(str);
		if (!*str)
			return 0;

		name = str;
		while (isalpha((unsigned char)*str))
			str++;
		name_len = str - name;

		str = skip_ws(str);
		if (*str++ != '(')
			return 1;

		for (;;) {
			str = svg_skip_sep(str);

			if (*str == ')') {
				str++;
				break;
			}

			if (cnt >= 6)
				return 1;

			str = svg_parse_number(str, &args[cnt++]);
			if (!str)
				return 1;
		}

		if (name_is(name, name_len, "matrix") && cnt == 6) {
			t = (struct svg_matrix){args[0], args[1], args[2],
			                        args[3], args[4], args[5]};
		} else if (name_is(name, name_len, "translate") && (cnt == 1 || cnt == 2)) {
			t = svg_matrix_translate(args[0], cnt == 2 ? args[1] : 0);
		} else if (name_is(name, name_len, "scale") && (cnt == 1 || cnt == 2)) {
			t = svg_matrix_scale(args[0], cnt == 2 ? args[1] : args[0]);
		} else if (name_is(name, name_len, "rotate") && (cnt == 1 || cnt == 3)) {
			float s = sinf(DEG2RAD(args[0]));
			float c = cosf(DEG2RAD(args[0]));

			t = (struct svg_matrix){c, s, -s, c, 0, 0};

			if (cnt == 3) {
				struct svg_matrix tr = svg_matrix_translate(args[1], args[2]);
				struct svg_matrix tb = svg_matrix_translate(-args[1], -args[2]);

				t = svg_matrix_mul(&tr, &t);
				t = svg_matrix_mul(&t, &tb);
			}
		} else if (name_is(name, name_len, "skewX") && cnt == 1) {
			t = (struct svg_matrix){1, 0, tanf(DEG2RAD(args[0])), 1, 0, 0};
		} else if (name_is(name, name_len, "skewY") && cnt == 1) {
			t = (struct svg_matrix){1, tanf(DEG2RAD(args[0])), 0, 1, 0, 0};
		} else {
			return 1;
		}

		*m = svg_matrix_mul(m, &t);
	}
}

int svg_parse_view_box(const char *str, struct svg_view_box *vb)
{
	float v[4];
	int i;

	for (i = 0; i < 4; i++) {
		str = svg_skip_sep(str);
		str = svg_parse_number(str, &v[i]);
		if (!str)
			return 1;
	}

	if (!(v[2] > 0) || !(v[3] > 0))
		return 1;

	vb->x = v[0];
	vb->y = v[1];
	vb->w = v[2];
	vb->h = v[3];
	vb->set = 1;

	return 0;
}

static int parse_align(const char *str, uint8_t *align)
{
	if (!strncmp(str, "Min", 3))
		*align = SVG_ALIGN_MIN;
	else if (!strncmp(str, "Mid", 3))
		*align = SVG_ALIGN_MID;
	else if (!strncmp(str, "Max", 3))
		*align = SVG_ALIGN_MAX;
	else
		return 1;

	return 0;
}

void svg_parse_aspect(const char *str, struct svg_view_box *vb)
{
	uint8_t ax, ay;

	str = skip_ws(str);

	if (!strncmp(str, "defer", 5))
		str = skip_ws(str + 5);

	if (!strncmp(str, "none", 4)) {
		vb->align_type = SVG_ALIGN_NONE;
		return;
	}

	if (str[0] != 'x' || parse_align(str + 1, &ax) ||
	    str[4] != 'Y' || parse_align(str + 5, &ay))
		return;

	vb->align_x = ax;
	vb->align_y = ay;
	vb->align_type = SVG_ALIGN_MEET;

	if (!strncmp(skip_ws(str + 8), "slice", 5))
		vb->align_type = SVG_ALIGN_SLICE;
}

static int parse_opacity(const char *str, float *val)
{
	const char *p = svg_parse_number(skip_ws(str), val);

	if (!p)
		return 1;

	if (*p == '%')
		*val /= 100;

	*val = GP_MAX(GP_MIN(*val, 1.0f), 0.0f);

	return 0;
}

/* Returns index of a keyword in a NULL terminated list or -1 */
static int keyword(const char *str, const char *const kws[])
{
	int i;

	for (i = 0; kws[i]; i++) {
		if (is_keyword(str, kws[i]))
			return i;
	}

	return -1;
}

static int parse_font_size(const char *str, struct svg_len *len)
{
	static const char *const kws[] = {
		"xx-small", "x-small", "small", "medium",
		"large", "x-large", "xx-large", NULL
	};
	static const float sizes[] = {9, 10, 13, 16, 18, 24, 32};
	int i = keyword(str, kws);

	if (i >= 0) {
		len->val = sizes[i];
		len->unit = SVG_UNIT_PX;
		return 0;
	}

	if (svg_parse_len(str, len) || len->val < 0)
		return 1;

	return 0;
}

static int parse_font_weight(const char *str, uint8_t *bold)
{
	const char *end;
	float w;

	str = skip_ws(str);

	/*
	 * One bold level is all a bitmap face has, so the nine CSS weights
	 * collapse to the threshold bold is drawn at. The bolder and lighter
	 * are read as the plain keywords, anything else is invalid.
	 */
	if (is_keyword(str, "bold") || is_keyword(str, "bolder")) {
		*bold = 1;
		return 0;
	}

	if (is_keyword(str, "normal") || is_keyword(str, "lighter")) {
		*bold = 0;
		return 0;
	}

	end = svg_parse_number(str, &w);
	if (!end || !at_end(end) || w < 1 || w > 1000)
		return 1;

	*bold = w >= 600;

	return 0;
}

/* Matches a word in a font name, words are separated by spaces, - and _ */
static int has_word(const char *name, size_t len, const char *word)
{
	size_t wlen = strlen(word), i = 0;

	while (i + wlen <= len) {
		if (!strncasecmp(name + i, word, wlen) &&
		    (i + wlen == len || strchr(" -_", name[i + wlen])))
			return 1;

		while (i < len && !strchr(" -_", name[i]))
			i++;

		while (i < len && strchr(" -_", name[i]))
			i++;
	}

	return 0;
}

/*
 * The one choice the default family offers is a monospace or a proportional
 * face, so the font-family is reduced to that. A family is a list of fonts
 * to try in order, the first one is what was meant, so that is the one that
 * decides: the monospace generic family, a font whose name says Mono or one
 * of the well known monospace fonts asks for a monospace face, anything else
 * is proportional.
 */
static int parse_font_family(const char *str, uint8_t *mono)
{
	static const char *const fonts[] = {
		"consolas", "courier", "courier new", "cousine", "fira code",
		"hack", "inconsolata", "lucida console", "menlo", "monaco",
		"source code pro", NULL
	};
	const char *end;
	size_t len;
	int i;

	str = skip_ws(str);

	if (*str == '"' || *str == '\'') {
		end = strchr(str + 1, *str);
		if (!end)
			return 1;
		str++;
	} else {
		end = str + strcspn(str, ",");
		while (end > str && svg_is_ws(end[-1]))
			end--;
	}

	len = end - str;
	if (!len)
		return 1;

	*mono = has_word(str, len, "mono") || has_word(str, len, "monospace");

	for (i = 0; fonts[i] && !*mono; i++)
		*mono = strlen(fonts[i]) == len && !strncasecmp(str, fonts[i], len);

	return 0;
}

enum svg_prop_id {
	PROP_COLOR,
	PROP_DISPLAY,
	PROP_FILL,
	PROP_FILL_OPACITY,
	PROP_FILL_RULE,
	PROP_FONT_FAMILY,
	PROP_FONT_SIZE,
	PROP_FONT_WEIGHT,
	PROP_OPACITY,
	PROP_STOP_COLOR,
	PROP_STOP_OPACITY,
	PROP_STROKE,
	PROP_STROKE_LINECAP,
	PROP_STROKE_LINEJOIN,
	PROP_STROKE_OPACITY,
	PROP_STROKE_WIDTH,
	PROP_TEXT_ANCHOR,
	PROP_VISIBILITY,
};

/* Sorted for a binary search */
static const char *const prop_names[] = {
	[PROP_COLOR] = "color",
	[PROP_DISPLAY] = "display",
	[PROP_FILL] = "fill",
	[PROP_FILL_OPACITY] = "fill-opacity",
	[PROP_FILL_RULE] = "fill-rule",
	[PROP_FONT_FAMILY] = "font-family",
	[PROP_FONT_SIZE] = "font-size",
	[PROP_FONT_WEIGHT] = "font-weight",
	[PROP_OPACITY] = "opacity",
	[PROP_STOP_COLOR] = "stop-color",
	[PROP_STOP_OPACITY] = "stop-opacity",
	[PROP_STROKE] = "stroke",
	[PROP_STROKE_LINECAP] = "stroke-linecap",
	[PROP_STROKE_LINEJOIN] = "stroke-linejoin",
	[PROP_STROKE_OPACITY] = "stroke-opacity",
	[PROP_STROKE_WIDTH] = "stroke-width",
	[PROP_TEXT_ANCHOR] = "text-anchor",
	[PROP_VISIBILITY] = "visibility",
};

static int set_prop(gp_balloc_pool **pool, struct svg_style *s,
                    enum svg_prop_id id, const char *val)
{
	static const char *const fill_rules[] = {"nonzero", "evenodd", NULL};
	static const char *const caps[] = {"butt", "round", "square", NULL};
	static const char *const joins[] = {"miter", "round", "bevel", "miter-clip", "arcs", NULL};
	static const char *const anchors[] = {"start", "middle", "end", NULL};
	static const char *const visibility[] = {"visible", "hidden", "collapse", NULL};
	struct svg_paint paint = {};
	struct svg_len len;
	int i, current;

	switch (id) {
	case PROP_COLOR:
		if (svg_parse_color(val, &s->color, &current) || current)
			return 0;
		return SVG_P_COLOR;
	case PROP_DISPLAY:
		s->display_none = is_keyword(val, "none");
		return SVG_P_DISPLAY;
	case PROP_FILL:
		if (svg_parse_paint(pool, val, &paint))
			return 0;
		s->fill = paint;
		return SVG_P_FILL;
	case PROP_FILL_OPACITY:
		if (parse_opacity(val, &s->fill_opacity))
			return 0;
		return SVG_P_FILL_OPACITY;
	case PROP_FILL_RULE:
		if ((i = keyword(val, fill_rules)) < 0)
			return 0;
		s->fill_rule = i;
		return SVG_P_FILL_RULE;
	case PROP_FONT_FAMILY:
		if (parse_font_family(val, &s->mono))
			return 0;
		return SVG_P_FONT_FAMILY;
	case PROP_FONT_SIZE:
		if (parse_font_size(val, &s->font_size))
			return 0;
		return SVG_P_FONT_SIZE;
	case PROP_FONT_WEIGHT:
		if (parse_font_weight(val, &s->bold))
			return 0;
		return SVG_P_FONT_WEIGHT;
	case PROP_OPACITY:
		if (parse_opacity(val, &s->opacity))
			return 0;
		return SVG_P_OPACITY;
	case PROP_STOP_COLOR:
		if (parse_simple_paint(val, &paint.type, &paint.color) ||
		    paint.type == SVG_PAINT_NONE)
			return 0;
		s->stop_color = paint;
		return SVG_P_STOP_COLOR;
	case PROP_STOP_OPACITY:
		if (parse_opacity(val, &s->stop_opacity))
			return 0;
		return SVG_P_STOP_OPACITY;
	case PROP_STROKE:
		if (svg_parse_paint(pool, val, &paint))
			return 0;
		s->stroke = paint;
		return SVG_P_STROKE;
	case PROP_STROKE_LINECAP:
		if ((i = keyword(val, caps)) < 0)
			return 0;
		s->linecap = i;
		return SVG_P_LINECAP;
	case PROP_STROKE_LINEJOIN:
		if ((i = keyword(val, joins)) < 0)
			return 0;
		s->linejoin = i > 2 ? SVG_JOIN_MITER : i;
		return SVG_P_LINEJOIN;
	case PROP_STROKE_OPACITY:
		if (parse_opacity(val, &s->stroke_opacity))
			return 0;
		return SVG_P_STROKE_OPACITY;
	case PROP_STROKE_WIDTH:
		if (svg_parse_len(val, &len) || len.val < 0)
			return 0;
		s->stroke_width = len;
		return SVG_P_STROKE_WIDTH;
	case PROP_TEXT_ANCHOR:
		if ((i = keyword(val, anchors)) < 0)
			return 0;
		s->anchor = i;
		return SVG_P_TEXT_ANCHOR;
	case PROP_VISIBILITY:
		if ((i = keyword(val, visibility)) < 0)
			return 0;
		s->hidden = !!i;
		return SVG_P_VISIBILITY;
	}

	return 0;
}

int svg_style_set(gp_balloc_pool **pool, struct svg_style *style,
                  const char *name, const char *val)
{
	size_t id = gp_parser_lookup(prop_names, sizeof(*prop_names),
	                             GP_ARRAY_SIZE(prop_names), name);

	if (id == (size_t)-1)
		return 0;

	val = skip_ws(val);

	/* An inherited value is the same as an unset one for our properties */
	if ((*val | 0x20) != 'i' || !is_keyword(val, "inherit"))
		style->set |= set_prop(pool, style, id, val);

	return 1;
}

/*
 * Paths
 */

static int pb_grow(struct svg_path_builder *pb, size_t cmds, size_t pts)
{
	if (pb->err)
		return 1;

	if (pb->budget < pts) {
		pb->err = E2BIG;
		return 1;
	}

	pb->budget -= pts;

	if (pb->cmd_cnt + cmds > pb->cmd_size) {
		size_t size = GP_MAX(2 * pb->cmd_size, (size_t)16);
		uint8_t *new = realloc(pb->cmds, size);

		if (!new) {
			pb->err = ENOMEM;
			return 1;
		}

		pb->cmds = new;
		pb->cmd_size = size;
	}

	if (pb->pt_cnt + 2 * pts > pb->pt_size) {
		size_t size = GP_MAX(2 * pb->pt_size, (size_t)32);
		float *new = realloc(pb->pts, size * sizeof(float));

		if (!new) {
			pb->err = ENOMEM;
			return 1;
		}

		pb->pts = new;
		pb->pt_size = size;
	}

	return 0;
}

static void pb_pt(struct svg_path_builder *pb, float x, float y)
{
	pb->pts[pb->pt_cnt++] = x;
	pb->pts[pb->pt_cnt++] = y;
}

static void svg_path_move(struct svg_path_builder *pb, float x, float y)
{
	pb->sx = x;
	pb->sy = y;
	pb->closed = 0;

	if (pb_grow(pb, 1, 1))
		return;

	pb->cmds[pb->cmd_cnt++] = SVG_CMD_MOVE;
	pb_pt(pb, x, y);
}

/* A segment after a close starts a new subpath at the start of the last one */
static void pb_reopen(struct svg_path_builder *pb)
{
	if (pb->closed)
		svg_path_move(pb, pb->sx, pb->sy);
}

static void svg_path_line(struct svg_path_builder *pb, float x, float y)
{
	pb_reopen(pb);

	if (pb_grow(pb, 1, 1))
		return;

	pb->cmds[pb->cmd_cnt++] = SVG_CMD_LINE;
	pb_pt(pb, x, y);
}

static void svg_path_cubic(struct svg_path_builder *pb, float x1, float y1,
                           float x2, float y2, float x, float y)
{
	pb_reopen(pb);

	if (pb_grow(pb, 1, 3))
		return;

	pb->cmds[pb->cmd_cnt++] = SVG_CMD_CUBIC;
	pb_pt(pb, x1, y1);
	pb_pt(pb, x2, y2);
	pb_pt(pb, x, y);
}

static void svg_path_quad(struct svg_path_builder *pb, float x1, float y1,
                          float x, float y)
{
	pb_reopen(pb);

	if (pb_grow(pb, 1, 2))
		return;

	pb->cmds[pb->cmd_cnt++] = SVG_CMD_QUAD;
	pb_pt(pb, x1, y1);
	pb_pt(pb, x, y);
}

static void svg_path_close(struct svg_path_builder *pb)
{
	pb->closed = 1;

	if (pb_grow(pb, 1, 0))
		return;

	pb->cmds[pb->cmd_cnt++] = SVG_CMD_CLOSE;
}

int svg_path_finish(struct svg_path_builder *pb, gp_balloc_pool **pool,
                    struct svg_path *path)
{
	/* Running out of the point budget is not an error */
	int ret = pb->err == ENOMEM ? ENOMEM : 0;

	path->cmd_cnt = 0;
	path->pt_cnt = 0;
	path->cmds = NULL;
	path->pts = NULL;

	/*
	 * An error in the middle of a path still renders what was parsed up
	 * to the error, as SVG asks for.
	 */
	if (pb->cmd_cnt) {
		path->cmds = gp_balloc(pool, pb->cmd_cnt);
		path->pts = gp_balloc(pool, pb->pt_cnt * sizeof(float));

		if (path->cmds && path->pts) {
			memcpy(path->cmds, pb->cmds, pb->cmd_cnt);
			memcpy(path->pts, pb->pts, pb->pt_cnt * sizeof(float));
			path->cmd_cnt = pb->cmd_cnt;
			path->pt_cnt = pb->pt_cnt / 2;
		} else {
			ret = ENOMEM;
		}
	}

	pb->cmd_cnt = 0;
	pb->pt_cnt = 0;
	pb->closed = 0;
	pb->err = 0;

	return ret;
}

void svg_path_builder_free(struct svg_path_builder *pb)
{
	free(pb->cmds);
	free(pb->pts);
	pb->cmds = NULL;
	pb->pts = NULL;
	pb->cmd_size = 0;
	pb->pt_size = 0;
}

static float vec_angle(float ux, float uy, float vx, float vy)
{
	return atan2f(ux * vy - uy * vx, ux * vx + uy * vy);
}

/*
 * An elliptical arc as cubic curves, see the SVG implementation notes, the
 * endpoint to center parametrization.
 */
static void arc_to(struct svg_path_builder *pb, float x1, float y1,
                   float rx, float ry, float rot, int large, int sweep,
                   float x2, float y2)
{
	float s, c, dx, dy, x1p, y1p, lambda, num, den, coef;
	float cxp, cyp, cx, cy, theta, dtheta, delta, t;
	int i, n;

	if (x1 == x2 && y1 == y2)
		return;

	rx = fabsf(rx);
	ry = fabsf(ry);

	if (rx == 0 || ry == 0) {
		svg_path_line(pb, x2, y2);
		return;
	}

	s = sinf(DEG2RAD(rot));
	c = cosf(DEG2RAD(rot));

	dx = (x1 - x2) / 2;
	dy = (y1 - y2) / 2;

	x1p = c * dx + s * dy;
	y1p = -s * dx + c * dy;

	/* Scale up radii that are too small to reach the end point */
	lambda = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
	if (lambda > 1) {
		rx *= sqrtf(lambda);
		ry *= sqrtf(lambda);
	}

	num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p;
	den = rx * rx * y1p * y1p + ry * ry * x1p * x1p;

	coef = den > 0 ? sqrtf(GP_MAX(num / den, 0.0f)) : 0;
	if (large == sweep)
		coef = -coef;

	cxp = coef * rx * y1p / ry;
	cyp = -coef * ry * x1p / rx;

	cx = c * cxp - s * cyp + (x1 + x2) / 2;
	cy = s * cxp + c * cyp + (y1 + y2) / 2;

	theta = vec_angle(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry);
	dtheta = vec_angle((x1p - cxp) / rx, (y1p - cyp) / ry,
	                   (-x1p - cxp) / rx, (-y1p - cyp) / ry);

	/* Radii and points so large that the math overflowed */
	if (!isfinite(theta) || !isfinite(dtheta)) {
		svg_path_line(pb, x2, y2);
		return;
	}

	if (!sweep && dtheta > 0)
		dtheta -= 2 * M_PI;
	else if (sweep && dtheta < 0)
		dtheta += 2 * M_PI;

	n = ceilf(fabsf(dtheta) / (M_PI / 2) - 0.001f);
	if (n < 1)
		n = 1;

	delta = dtheta / n;
	t = 4.0f / 3 * tanf(delta / 4);

	for (i = 0; i < n; i++) {
		float a1 = theta + i * delta;
		float a2 = a1 + delta;
		float c1 = cosf(a1), s1 = sinf(a1);
		float c2 = cosf(a2), s2 = sinf(a2);
		float p[6] = {
			c1 - t * s1, s1 + t * c1,
			c2 + t * s2, s2 - t * c2,
			c2, s2,
		};
		int j;

		/* From the unit circle onto the ellipse */
		for (j = 0; j < 6; j += 2) {
			float ux = p[j] * rx, uy = p[j + 1] * ry;

			p[j] = c * ux - s * uy + cx;
			p[j + 1] = s * ux + c * uy + cy;
		}

		if (i == n - 1) {
			p[4] = x2;
			p[5] = y2;
		}

		svg_path_cubic(pb, p[0], p[1], p[2], p[3], p[4], p[5]);
	}
}

static const char *parse_nums(const char *str, float *v, int cnt)
{
	int i;

	for (i = 0; i < cnt; i++) {
		if (i)
			str = svg_skip_sep(str);

		str = svg_parse_number(str, &v[i]);
		if (!str)
			return NULL;
	}

	return str;
}

/* Pairs of coordinates, moved by the offset of a relative command */
static const char *parse_pts(const char *str, float *v, int pairs,
                             float ox, float oy)
{
	int i;

	str = parse_nums(str, v, 2 * pairs);
	if (!str)
		return NULL;

	for (i = 0; i < 2 * pairs; i += 2) {
		v[i] += ox;
		v[i + 1] += oy;
	}

	return str;
}

/* An arc flag, may be written without any separator */
static const char *parse_flag(const char *str, float *v)
{
	str = svg_skip_sep(str);

	if (*str != '0' && *str != '1')
		return NULL;

	*v = *str - '0';

	return str + 1;
}

static const char *parse_arc_args(const char *str, float *v)
{
	str = parse_nums(str, v, 3);
	if (!str)
		return NULL;

	str = parse_flag(str, &v[3]);
	if (!str)
		return NULL;

	str = parse_flag(str, &v[4]);
	if (!str)
		return NULL;

	str = svg_skip_sep(str);

	return parse_nums(str, &v[5], 2);
}

void svg_parse_path_data(struct svg_path_builder *pb, const char *str)
{
	float cx = 0, cy = 0, sx = 0, sy = 0, rx = 0, ry = 0;
	char cmd = 0, last = 0;

	for (;;) {
		float v[7], ox, oy;
		char ucmd;
		int rel;

		str = skip_ws(str);
		if (!*str)
			return;

		if (isalpha((unsigned char)*str)) {
			cmd = *str++;
		} else {
			/* An implicit repeat of the last command */
			if (!cmd || cmd == 'z' || cmd == 'Z')
				return;
			str = svg_skip_sep(str);
		}

		ucmd = toupper((unsigned char)cmd);
		rel = cmd != ucmd;

		/* A path has to start with a move */
		if (!pb->cmd_cnt && ucmd != 'M')
			return;

		ox = rel ? cx : 0;
		oy = rel ? cy : 0;

		str = skip_ws(str);

		/*
		 * Each command parses its own arguments, a command that fails
		 * to parse ends the path with what was drawn before it.
		 */
		switch (ucmd) {
		case 'M':
			str = parse_pts(str, v, 1, ox, oy);
			if (!str)
				return;
			cx = sx = v[0];
			cy = sy = v[1];
			svg_path_move(pb, cx, cy);
			/* The pairs after a move are lines */
			cmd = rel ? 'l' : 'L';
		break;
		case 'L':
			str = parse_pts(str, v, 1, ox, oy);
			if (!str)
				return;
			cx = v[0];
			cy = v[1];
			svg_path_line(pb, cx, cy);
		break;
		case 'H':
			str = parse_nums(str, v, 1);
			if (!str)
				return;
			cx = v[0] + ox;
			svg_path_line(pb, cx, cy);
		break;
		case 'V':
			str = parse_nums(str, v, 1);
			if (!str)
				return;
			cy = v[0] + oy;
			svg_path_line(pb, cx, cy);
		break;
		case 'C':
			str = parse_pts(str, v, 3, ox, oy);
			if (!str)
				return;
			svg_path_cubic(pb, v[0], v[1], v[2], v[3], v[4], v[5]);
			rx = v[2];
			ry = v[3];
			cx = v[4];
			cy = v[5];
		break;
		case 'S':
			str = parse_pts(str, v, 2, ox, oy);
			if (!str)
				return;
			/* Reflection of the last control point */
			if (last == 'C' || last == 'S') {
				rx = 2 * cx - rx;
				ry = 2 * cy - ry;
			} else {
				rx = cx;
				ry = cy;
			}
			svg_path_cubic(pb, rx, ry, v[0], v[1], v[2], v[3]);
			rx = v[0];
			ry = v[1];
			cx = v[2];
			cy = v[3];
		break;
		case 'Q':
			str = parse_pts(str, v, 2, ox, oy);
			if (!str)
				return;
			svg_path_quad(pb, v[0], v[1], v[2], v[3]);
			rx = v[0];
			ry = v[1];
			cx = v[2];
			cy = v[3];
		break;
		case 'T':
			str = parse_pts(str, v, 1, ox, oy);
			if (!str)
				return;
			if (last == 'Q' || last == 'T') {
				rx = 2 * cx - rx;
				ry = 2 * cy - ry;
			} else {
				rx = cx;
				ry = cy;
			}
			cx = v[0];
			cy = v[1];
			svg_path_quad(pb, rx, ry, cx, cy);
		break;
		case 'A':
			str = parse_arc_args(svg_skip_sep(str), v);
			if (!str)
				return;
			arc_to(pb, cx, cy, v[0], v[1], v[2], v[3], v[4],
			       v[5] + ox, v[6] + oy);
			cx = v[5] + ox;
			cy = v[6] + oy;
		break;
		case 'Z':
			svg_path_close(pb);
			cx = sx;
			cy = sy;
		break;
		default:
			return;
		}

		last = ucmd;

		if (pb->err)
			return;
	}
}

void svg_parse_points(struct svg_path_builder *pb, const char *str, int close)
{
	int first = 1;

	for (;;) {
		float v[2];

		str = svg_skip_sep(str);
		if (!*str)
			break;

		str = parse_nums(str, v, 2);
		if (!str)
			break;

		if (first)
			svg_path_move(pb, v[0], v[1]);
		else
			svg_path_line(pb, v[0], v[1]);

		first = 0;
	}

	if (close && !first)
		svg_path_close(pb);
}
