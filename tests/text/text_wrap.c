// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*

  Tests for gp_text_wrap().

 */

#include <string.h>
#include <core/gp_common.h>
#include <core/gp_fill.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_pixmap.h>
#include <text/gp_text.h>

#include "tst_test.h"

static const struct {
	const char *str;
	/* Rows are as wide as this text */
	const char *width;
	enum gp_text_wrap_type type;
	/* The text to draw, a '|' after each row */
	const char *rows;
} tests[] = {
	{"", "aaaa", 0, ""},
	{"aa bb", "aa bb", 0, "aa bb|"},
	{"aa bb cc", "aa bb", 0, "aa bb|cc|"},
	/* The last break that fits */
	{"hello big world", "hello big w", 0, "hello big|world|"},
	/* Spaces at the end do not have to fit and are not drawn */
	{"aa   bb", "aa", 0, "aa|bb|"},
	{"aa   ", "aa", 0, "aa|"},
	/* Spaces at the start are not a row */
	{" aaaa", "Aaa", 0, " aa|aa|"},
	{"    ", "a", 0, "|"},
	/* A word that does not fit is cut */
	{"aaaaaa", "aaaa", 0, "aaaa|aa|"},
	{"aaaaaa bb", "aaaa", 0, "aaaa|aa|bb|"},
	/* At least one character per row */
	{"ab", "", 0, "a|b|"},
	/* Newlines */
	{"aa\nbb", "aa bb cc", 0, "aa|bb|"},
	{"aa\n\nbb", "aa bb cc", 0, "aa||bb|"},
	{"aa\r\nbb", "aa bb cc", 0, "aa|bb|"},
	{"aa\n", "aa bb cc", 0, "aa|"},
	{"\naa", "aa bb cc", 0, "|aa|"},
	{"aa\nbb", "aa", 0, "aa|bb|"},
	{"aa\r\nbb", "aa", 0, "aa|bb|"},
	{"aa  \nbb", "aa", 0, "aa|bb|"},
	/* Spaces after a newline are kept and take space */
	{"aa:\n  bb", "aa bb cc", 0, "aa:|  bb|"},
	{"aa:\n  bb bb", "bb bb", 0, "aa:|  bb|bb|"},
	/* Wrap type */
	{"aa-bb", "aa-b", 0, "aa-|bb|"},
	{"aa-bb cc", "aa-bb c", GP_TEXT_WRAP_SPACES, "aa-bb|cc|"},
	{"cc aa-bb", "cc aa-b", GP_TEXT_WRAP_SPACES, "cc|aa-bb|"},
	{"cc aa-bb", "cc aa-b", 0, "cc aa-|bb|"},
	/* No-break space */
	{"cc aa\xc2\xa0" "bb", "cc aa b", 0, "cc|aa\xc2\xa0" "bb|"},
	/* Multibyte characters, U+00E1 */
	{"\xc3\xa1\xc3\xa1\xc3\xa1", "\xc3\xa1\xc3\xa1", 0, "\xc3\xa1\xc3\xa1|\xc3\xa1|"},
	/* Combining acute accent stays with the letter */
	{"aa\xcc\x81" "a", "a", 0, "a|a\xcc\x81|a|"},
	/* Invalid UTF-8 ends a row and is skipped */
	{"aa\xff" "bb", "aa bb cc", 0, "aa||bb|"},
	{"aa\xc3", "aa bb cc", 0, "aa||"},
	{"\xe2\x82", "aa bb cc", 0, "||"},
};

static size_t row_chars(const char *row, size_t bytes)
{
	size_t i, chars = 0;

	for (i = 0; i < bytes; i++) {
		if ((row[i] & 0xc0) != 0x80)
			chars++;
	}

	return chars;
}

static int text_wrap(void)
{
	gp_text_style style = GP_DEFAULT_TEXT_STYLE;
	unsigned int i, fail = 0;

	for (i = 0; i < GP_ARRAY_SIZE(tests); i++) {
		gp_size width = gp_text_width(&style, GP_TEXT_BOX, tests[i].width);
		const char *str = tests[i].str;
		char rows[128] = "";

		while (*str) {
			const char *row = str;
			gp_utf8_pos len = gp_text_wrap(&style, &str, width, tests[i].type);

			if (str == row || len.bytes > (size_t)(str - row)) {
				tst_msg("Test %u: invalid row len %zu next %zu",
				        i, len.bytes, (size_t)(str - row));
				return TST_FAILED;
			}

			strncat(rows, row, len.bytes);
			strcat(rows, "|");

			if (row_chars(row, len.bytes) != len.chars) {
				tst_msg("Test %u: row '%.*s' has wrong %zu characters",
				        i, (int)len.bytes, row, len.chars);
				fail++;
			}
		}

		if (strcmp(rows, tests[i].rows)) {
			tst_msg("Test %u: got '%s' expected '%s'", i, rows, tests[i].rows);
			fail++;
		}
	}

	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * Draws a row aligned in a column and checks that nothing is drawn outside.
 */
static int row_fits(gp_pixmap *pixmap, const gp_text_style *style,
                    const char *row, size_t chars, gp_size width, int align)
{
	gp_coord col = 50, x = col, y;

	if (align == GP_ALIGN_CENTER)
		x = col + width/2;

	if (align == GP_ALIGN_LEFT)
		x = col + width - 1;

	gp_fill(pixmap, 0);
	gp_text_ext(pixmap, style, x, 0, align | GP_VALIGN_BELOW | GP_TEXT_NOBG,
	            0xff, 0, row, chars);

	for (y = 0; y < (gp_coord)pixmap->h; y++) {
		for (x = 0; x < (gp_coord)pixmap->w; x++) {
			if (x >= col && x < col + (gp_coord)width)
				continue;

			if (gp_getpixel(pixmap, x, y))
				return 0;
		}
	}

	return 1;
}

/*
 * No matter the width, style and alignment a row has to fit, unless it is a
 * single character, and all but the spaces and newlines have to be drawn.
 */
static int text_wrap_fits(void)
{
	const char *str = "  The quick (brown) fox-jumps\n   over the "
	                  "lazyyyyyyyyyyyyyyyyyyyy dog,  then sleeps. ";
	gp_text_style styles[] = {
		GP_DEFAULT_TEXT_STYLE,
		GP_DEFAULT_TEXT_STYLE,
	};
	static const int aligns[] = {
		GP_ALIGN_LEFT, GP_ALIGN_CENTER, GP_ALIGN_RIGHT
	};
	unsigned int s, a, fail = 0;
	gp_pixmap *pixmap;
	gp_size width;

	styles[1].pixel_xmul = 2;
	styles[1].pixel_xspace = 1;
	styles[1].char_xspace = 3;

	pixmap = gp_pixmap_alloc(500, gp_text_height(&styles[1]), GP_PIXEL_G8);
	if (!pixmap)
		return TST_UNTESTED;

	for (s = 0; s < GP_ARRAY_SIZE(styles); s++) {
		for (width = 0; width < 400; width++) {
			const char *pos = str;

			while (*pos) {
				const char *row = pos;
				gp_utf8_pos len = gp_text_wrap(&styles[s], &pos, width, 0);

				for (a = 0; a < GP_ARRAY_SIZE(aligns) && len.chars > 1; a++) {
					if (row_fits(pixmap, &styles[s], row, len.chars,
					             width, aligns[a]))
						continue;

					tst_msg("Style %u width %u align %i: row '%.*s' does not fit",
					        s, width, aligns[a], (int)len.bytes, row);
					fail++;
				}

				if (pos == row) {
					gp_pixmap_free(pixmap);
					return TST_FAILED;
				}

				for (row += len.bytes; row < pos; row++) {
					if (*row != ' ' && *row != '\n') {
						tst_msg("Style %u width %u: lost '%c'",
						        s, width, *row);
						fail++;
					}
				}
			}
		}
	}

	gp_pixmap_free(pixmap);

	return fail ? TST_FAILED : TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "Text wrap testsuite",
	.tests = {
		{.name = "Text wrap",
		 .tst_fn = text_wrap},
		{.name = "Text wrap rows fit",
		 .tst_fn = text_wrap_fits},
		{}
	}
};
