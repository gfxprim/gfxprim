// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <widgets/gp_widgets.h>
#include "tst_test.h"
#include "common.h"

static int check_lines(gp_widget *log, size_t first, size_t cnt)
{
	char buf[32];
	size_t i;

	if (gp_widget_log_lines(log) != cnt) {
		tst_msg("Wrong number of lines %zu expected %zu",
		        gp_widget_log_lines(log), cnt);
		return 1;
	}

	for (i = 0; i < cnt; i++) {
		const gp_widget_log_line *line = gp_widget_log_line_get(log, i);

		snprintf(buf, sizeof(buf), "line %zu", first + i);

		if (!line || strcmp(line->text, buf)) {
			tst_msg("Wrong line %zu '%s' expected '%s'", i,
			        line ? line->text : "(null)", buf);
			return 1;
		}

		if (line->stamp || line->prefix) {
			tst_msg("Line %zu has a stamp or a prefix", i);
			return 1;
		}
	}

	if (gp_widget_log_line_get(log, cnt)) {
		tst_msg("Line past the end is not NULL");
		return 1;
	}

	return 0;
}

static int log_lines(void)
{
	gp_widget *log;
	char buf[32];
	size_t i;

	log = gp_widget_log_new(0, 10, 2, 4);
	if (!log) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	if (check_lines(log, 0, 0))
		return TST_FAILED;

	for (i = 0; i < 3; i++) {
		snprintf(buf, sizeof(buf), "line %zu", i);
		gp_widget_log_append(log, buf);
	}

	if (check_lines(log, 0, 3))
		return TST_FAILED;

	/* Wraps around, oldest lines are dropped */
	for (i = 3; i < 10; i++) {
		snprintf(buf, sizeof(buf), "line %zu", i);
		gp_widget_log_append(log, buf);
	}

	if (check_lines(log, 6, 4))
		return TST_FAILED;

	gp_widget_free(log);

	return TST_PASSED;
}

static int check_fmt(gp_widget *log, size_t idx, const char *exp)
{
	char buf[128];
	size_t len = gp_widget_log_line_fmt(log, idx, buf, sizeof(buf));

	if (strcmp(buf, exp)) {
		tst_msg("Line %zu formatted as '%s' expected '%s'", idx, buf, exp);
		return 1;
	}

	if (len != strlen(exp)) {
		tst_msg("Line %zu length %zu expected %zu", idx, len, strlen(exp));
		return 1;
	}

	return 0;
}

static int log_structured_lines(void)
{
	char prefix[] = "<alice>";
	char text[] = "hello";
	gp_widget_log_line line = {
		.stamp = 42,
		.prefix = prefix,
		.text = text,
		.prefix_style = {.tattr = GP_TATTR_BOLD, .color = GP_WIDGETS_COL_RED},
		.text_style = {.color = GP_WIDGETS_COL_GRAY},
		.wrap = GP_TEXT_WRAP_SPACES,
	};
	const gp_widget_log_line *ret;
	gp_widget *log;
	char buf[8];

	log = gp_widget_log_new(0, 10, 2, 4);
	if (!log) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_log_line_append(log, &line);

	/* The strings are copied */
	strcpy(prefix, "<bob>");
	strcpy(text, "bye");

	ret = gp_widget_log_line_get(log, 0);
	if (!ret) {
		tst_msg("No line stored");
		return TST_FAILED;
	}

	if (ret->stamp != 42 || strcmp(ret->prefix, "<alice>") || strcmp(ret->text, "hello")) {
		tst_msg("Wrong line %llu '%s' '%s'", (unsigned long long)ret->stamp,
		        ret->prefix, ret->text);
		return TST_FAILED;
	}

	if (ret->prefix_style.tattr != GP_TATTR_BOLD || ret->prefix_style.color != GP_WIDGETS_COL_RED ||
	    ret->text_style.tattr || ret->text_style.color != GP_WIDGETS_COL_GRAY) {
		tst_msg("Wrong line styles");
		return TST_FAILED;
	}

	if (ret->wrap != GP_TEXT_WRAP_SPACES) {
		tst_msg("Wrong line wrap %u", ret->wrap);
		return TST_FAILED;
	}

	gp_widget_log_append(log, "plain");

	/* Plain lines wrap at the Unicode line break opportunities */
	ret = gp_widget_log_line_get(log, 1);
	if (!ret || ret->wrap != GP_TEXT_WRAP_UNICODE) {
		tst_msg("Wrong plain line wrap");
		return TST_FAILED;
	}

	/* Stamps are not shown by default */
	if (check_fmt(log, 0, "<alice> hello") || check_fmt(log, 1, "plain"))
		return TST_FAILED;

	gp_widget_log_stamp_set(log, GP_WIDGET_LOG_STAMP_UINT, NULL);

	/* Zero stamps leave the stamp column empty */
	if (check_fmt(log, 0, "42 <alice> hello") || check_fmt(log, 1, "   plain"))
		return TST_FAILED;

	if (check_fmt(log, 2, ""))
		return TST_FAILED;

	/* Truncated like snprintf() */
	if (gp_widget_log_line_fmt(log, 0, buf, sizeof(buf)) != 16 || strcmp(buf, "42 <ali")) {
		tst_msg("Wrong truncated line '%s'", buf);
		return TST_FAILED;
	}

	gp_widget_free(log);

	return TST_PASSED;
}

static int log_prefix_align(void)
{
	gp_widget_log_line lines[] = {
		{.stamp = 9, .prefix = "<ab>", .text = "a"},
		{.stamp = 10, .prefix = "<a_long_nick>", .text = "b"},
		{.stamp = 11, .text = "c"},
		/* Characters, not bytes */
		{.stamp = 12, .prefix = "<\u010d>", .text = "d"},
	};
	static const char *const exp[][4] = {
		{"9  <ab> a", "10 <a_long_nick> b", "11 c", "12 <\u010d> d"},
		{"9  <ab>   a", "10 <a_long_nick> b", "11        c", "12 <\u010d>    d"},
		{"9   <ab>  a", "10 <a_long_nick> b", "11        c", "12  <\u010d>   d"},
		{"9    <ab> a", "10 <a_long_nick> b", "11        c", "12    <\u010d> d"},
	};
	static const gp_widget_tattr aligns[] = {
		0, GP_TATTR_LEFT, GP_TATTR_CENTER, GP_TATTR_RIGHT,
	};
	gp_widget *log;
	size_t i, j;

	log = gp_widget_log_new(0, 10, 2, 4);
	if (!log) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	for (i = 0; i < GP_ARRAY_SIZE(lines); i++)
		gp_widget_log_line_append(log, &lines[i]);

	gp_widget_log_stamp_set(log, GP_WIDGET_LOG_STAMP_UINT, NULL);

	for (i = 0; i < GP_ARRAY_SIZE(aligns); i++) {
		/* Only the alignment bits are used */
		gp_widget_log_prefix_set(log, aligns[i] | GP_TATTR_BOLD, 6);

		for (j = 0; j < GP_ARRAY_SIZE(lines); j++) {
			if (check_fmt(log, j, exp[i][j]))
				return TST_FAILED;
		}
	}

	gp_widget_free(log);

	return TST_PASSED;
}

static int log_time_stamps(void)
{
	gp_widget_log_line line = {.text = "text"};
	gp_widget *log;

	setenv("TZ", "UTC", 1);
	tzset();

	log = gp_widget_log_new(0, 10, 2, 4);
	if (!log) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	line.stamp = 1700000000;
	gp_widget_log_line_append(log, &line);

	gp_widget_log_stamp_set(log, GP_WIDGET_LOG_STAMP_TIME, NULL);
	if (check_fmt(log, 0, "22:13 text"))
		return TST_FAILED;

	gp_widget_log_stamp_set(log, GP_WIDGET_LOG_STAMP_TIME, "%Y-%m-%d %H:%M:%S");
	if (check_fmt(log, 0, "2023-11-14 22:13:20 text"))
		return TST_FAILED;

	line.stamp = 1700000000123;
	gp_widget_log_line_append(log, &line);

	gp_widget_log_stamp_set(log, GP_WIDGET_LOG_STAMP_TIME_MS, "%H:%M:%S");
	if (check_fmt(log, 1, "22:13:20.123 text"))
		return TST_FAILED;

	gp_widget_free(log);

	return TST_PASSED;
}

static void custom_stamp(gp_widget *self, uint64_t stamp, char *buf, size_t buf_size)
{
	(void) self;

	snprintf(buf, buf_size, "#%04x", (unsigned int)stamp);
}

static int log_custom_stamps(void)
{
	gp_widget_log_line line = {.stamp = 0xbeef, .text = "text"};
	gp_widget *log;

	log = gp_widget_log_new(0, 10, 2, 4);
	if (!log) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	gp_widget_log_line_append(log, &line);
	gp_widget_log_stamp_fmt_set(log, custom_stamp);

	if (check_fmt(log, 0, "#beef text"))
		return TST_FAILED;

	gp_widget_free(log);

	return TST_PASSED;
}

static int log_json(void)
{
	gp_widget_log_line line = {.stamp = 7, .prefix = "<x>", .text = "text"};
	gp_widget *log;

	log = gp_widget_from_json_str(
		"{\"info\": {\"version\": 1, \"license\": \"GPL-2.1-or-later\"},\n"
		" \"layout\": {\"type\": \"log\", \"stamp\": \"uint\",\n"
		"             \"prefix_align\": \"right\", \"prefix_width\": 12}}",
		NULL, NULL);

	if (!log) {
		tst_msg("Failed to load JSON");
		return TST_FAILED;
	}

	if (log->type != GP_WIDGET_LOG) {
		tst_msg("Wrong widget type");
		return TST_FAILED;
	}

	gp_widget_log_line_append(log, &line);

	if (check_fmt(log, 0, "7          <x> text"))
		return TST_FAILED;

	gp_widget_free(log);

	return TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "log testsuite",
	.tests = {
		{.name = "log lines",
		 .tst_fn = log_lines,
		 .flags = TST_CHECK_MALLOC},

		{.name = "log structured lines",
		 .tst_fn = log_structured_lines,
		 .flags = TST_CHECK_MALLOC},

		{.name = "log prefix align",
		 .tst_fn = log_prefix_align,
		 .flags = TST_CHECK_MALLOC},

		/* No malloc check, setenv() and tzset() allocate memory */
		{.name = "log time stamps",
		 .tst_fn = log_time_stamps},

		{.name = "log custom stamps",
		 .tst_fn = log_custom_stamps,
		 .flags = TST_CHECK_MALLOC},

		{.name = "log json",
		 .tst_fn = log_json,
		 .flags = TST_CHECK_MALLOC},

		{.name = NULL},
	}
};
