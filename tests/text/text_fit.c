// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*

  Tests for gp_text_fit_width().

 */

#include <core/gp_common.h>
#include <text/gp_text.h>

#include "tst_test.h"

struct fit_test {
	const char *str;
	/* The width is measured on this prefix of the string */
	const char *fits;
	gp_utf8_pos exp;
};

static const struct fit_test fit_tests[] = {
	{"abcdef", "abc", {3, 3}},
	{"abcdef", "abcdef", {6, 6}},
	/* Two bytes per character */
	{"\xc3\xa1\xc3\xa1\xc3\xa1\xc3\xa1", "\xc3\xa1\xc3\xa1", {4, 2}},
	{"\xc3\xa1\xc3\xa1\xc3\xa1\xc3\xa1", "\xc3\xa1\xc3\xa1\xc3\xa1\xc3\xa1", {8, 4}},
	/* Mixed widths */
	{"a\xe2\x82\xac" "b\xe2\x82\xac", "a\xe2\x82\xac" "b", {5, 3}},
	/* Stops before a truncated character */
	{"ab\xc3", "abcdef", {2, 2}},
	{"ab\xe2\x82", "abcdef", {2, 2}},
};

static int text_fit_width(void)
{
	gp_text_style style = GP_DEFAULT_TEXT_STYLE;
	unsigned int i;
	int fail = 0;

	for (i = 0; i < GP_ARRAY_SIZE(fit_tests); i++) {
		const struct fit_test *t = &fit_tests[i];
		gp_size width = gp_text_width(&style, GP_TEXT_BOX, t->fits);
		gp_utf8_pos ret = gp_text_fit_width(&style, t->str, width);

		if (ret.bytes != t->exp.bytes || ret.chars != t->exp.chars) {
			tst_msg("Test %u: fit %zu bytes %zu characters expected %zu bytes %zu characters",
			        i, ret.bytes, ret.chars, t->exp.bytes, t->exp.chars);
			fail++;
		}
	}

	/* Nothing fits into zero width */
	if (gp_text_fit_width(&style, "abc", 0).bytes) {
		tst_msg("Characters fit into zero width");
		fail++;
	}

	return fail ? TST_FAILED : TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "Text fit testsuite",
	.tests = {
		{.name = "Text fit width",
		 .tst_fn = text_fit_width},
		{}
	}
};
