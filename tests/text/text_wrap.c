// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*

  Tests for gp_text_wrap().

 */

#include <string.h>
#include <core/gp_common.h>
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
		gp_size width = gp_text_wbbox(&style, tests[i].width);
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

const struct tst_suite tst_suite = {
	.suite_name = "Text wrap testsuite",
	.tests = {
		{.name = "Text wrap",
		 .tst_fn = text_wrap},
		{}
	}
};
