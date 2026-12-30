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
#include "bearing_font.h"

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

static gp_text_style scroll_font = GP_DEFAULT_TEXT_STYLE;

static gp_widget_render_ctx scroll_ctx = {
	.pixel_type = GP_PIXEL_RGB888,
	.font = &scroll_font,
	.font_bold = &scroll_font,
	.font_mono = &scroll_font,
	.font_mono_bold = &scroll_font,
};

static int send_scroll_key(gp_widget *log, int key)
{
	gp_event ev = {
		.type = GP_EV_KEY,
		.code = GP_EV_KEY_DOWN,
		.key = {.key = key},
		.st = &events_state,
	};

	return gp_widget_ops_event(log, &scroll_ctx, &ev);
}

static int send_wheel(gp_widget *log, int val)
{
	gp_event ev = {
		.type = GP_EV_REL,
		.code = GP_EV_REL_WHEEL,
		.val = val,
		.st = &events_state,
	};

	return gp_widget_ops_event(log, &scroll_ctx, &ev);
}

static int check_scroll(gp_widget *log, size_t exp, const char *what)
{
	size_t rows = gp_widget_log_scroll_rows(log);

	if (rows != exp) {
		tst_msg("Scrolled %zu rows after %s expected %zu", rows, what, exp);
		return 1;
	}

	return 0;
}

static void append_lines(gp_widget *log, unsigned int cnt)
{
	unsigned int i;
	char buf[32];

	for (i = 0; i < cnt; i++) {
		snprintf(buf, sizeof(buf), "line %u", i);
		gp_widget_log_append(log, buf);
	}
}

/*
 * A log with 20 short lines in a widget 5 rows high, the lines do not wrap.
 */
static int log_scroll(void)
{
	gp_widget *log;
	gp_pixmap *pixmap;
	gp_offset offset = {};
	int fail = 0;

	pixmap = gp_pixmap_alloc(1000, 1000, GP_PIXEL_RGB888);
	if (!pixmap) {
		tst_msg("Pixmap allocation failure");
		return TST_UNTESTED;
	}

	scroll_ctx.buf = pixmap;

	log = gp_widget_log_new(0, 80, 5, 20);
	if (!log) {
		tst_msg("Allocation failure");
		gp_pixmap_free(pixmap);
		return TST_FAILED;
	}

	log->w = 200;
	log->h = 5 * gp_text_ascent(&scroll_font);

	/* Nothing to scroll */
	send_scroll_key(log, GP_KEY_PAGE_UP);
	fail += check_scroll(log, 0, "page up in an empty log");

	append_lines(log, 20);

	if (!send_scroll_key(log, GP_KEY_PAGE_UP)) {
		tst_msg("Page up not handled");
		fail++;
	}

	/* A page keeps one row of context */
	fail += check_scroll(log, 4, "page up");

	send_scroll_key(log, GP_KEY_UP);
	fail += check_scroll(log, 5, "up");

	send_scroll_key(log, GP_KEY_HOME);
	fail += check_scroll(log, 15, "home");

	send_scroll_key(log, GP_KEY_UP);
	fail += check_scroll(log, 15, "up at the top");

	send_scroll_key(log, GP_KEY_DOWN);
	fail += check_scroll(log, 14, "down");

	send_scroll_key(log, GP_KEY_PAGE_DOWN);
	fail += check_scroll(log, 10, "page down");

	send_scroll_key(log, GP_KEY_END);
	fail += check_scroll(log, 0, "end");

	send_scroll_key(log, GP_KEY_DOWN);
	fail += check_scroll(log, 0, "down at the bottom");

	if (!send_wheel(log, 1)) {
		tst_msg("Wheel not handled");
		fail++;
	}

	fail += check_scroll(log, 3, "wheel up");

	/* The context is valid only during the call, e.g. a frame passes a copy */
	gp_widget_render_ctx ctx = scroll_ctx;

	gp_widget_ops_render(log, &offset, &ctx, 0);
	/* The appended lines would wrap with this */
	ctx.padd = 80;

	/* Appended lines do not move the scrolled view */
	append_lines(log, 2);
	fail += check_scroll(log, 5, "append while scrolled");

	send_wheel(log, -1);
	fail += check_scroll(log, 2, "wheel down");

	send_wheel(log, -5);
	fail += check_scroll(log, 0, "wheel down past the bottom");

	/* Lines appended at the bottom do not scroll a log that follows them */
	append_lines(log, 1);
	fail += check_scroll(log, 0, "append at the bottom");

	/* Keys with modifiers are left to the application */
	state_press(GP_KEY_LEFT_CTRL);
	if (send_scroll_key(log, GP_KEY_UP)) {
		tst_msg("Ctrl+Up handled");
		fail++;
	}
	fail += check_scroll(log, 0, "ctrl+up");
	state_release(GP_KEY_LEFT_CTRL);

	/* Other keys are not handled */
	if (send_scroll_key(log, GP_KEY_A)) {
		tst_msg("Key A handled");
		fail++;
	}

	/*
	 * Scrolled to the top of a full log, appended lines drop the oldest
	 * ones and the view is clamped to the top on the next render.
	 */
	send_scroll_key(log, GP_KEY_HOME);
	fail += check_scroll(log, 15, "home");
	append_lines(log, 10);
	gp_widget_ops_render(log, &offset, &scroll_ctx, 0);
	fail += check_scroll(log, 15, "render after dropped lines");

	gp_widget_free(log);
	gp_pixmap_free(pixmap);

	return fail ? TST_FAILED : TST_PASSED;
}

/*
 * Clears a log that wrapped around and a scrolled one, lines appended after
 * the clear are stored from the start and the view follows the newest lines.
 */
static int log_clear(void)
{
	gp_widget *log;
	int ret = TST_FAILED;

	log = gp_widget_log_new(0, 80, 5, 4);
	if (!log) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	log->w = 1000;
	log->h = 2 * gp_text_ascent(&scroll_font);

	gp_widget_log_clear(log);
	if (check_lines(log, 0, 0))
		goto exit;

	/* Wraps around, the slots are reused */
	append_lines(log, 6);

	send_scroll_key(log, GP_KEY_HOME);
	if (!gp_widget_log_scroll_rows(log)) {
		tst_msg("Log not scrolled before the clear");
		goto exit;
	}

	log->redraw = 0;
	gp_widget_log_clear(log);

	if (check_lines(log, 0, 0) || check_scroll(log, 0, "clear"))
		goto exit;

	if (!log->redraw) {
		tst_msg("Redraw not requested");
		goto exit;
	}

	append_lines(log, 2);
	if (check_lines(log, 0, 2))
		goto exit;

	/* Wraps around again after the clear */
	append_lines(log, 6);
	if (check_lines(log, 2, 4))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_widget_free(log);
	return ret;
}

/*
 * A line of entries padded with multibyte no-break spaces in a widget that
 * fits exactly five of them has to wrap into two rows. The fitting used to
 * mix characters and bytes and broke the line too early.
 */
static int log_wrap_multibyte(void)
{
	const char *entry = "[a\xc2\xa0\xc2\xa0\xc2\xa0\xc2\xa0]";
	char line[256] = "", five[256] = "";
	gp_widget *log;
	int i, ret = TST_PASSED;
	size_t rows;

	for (i = 0; i < 10; i++) {
		if (i)
			strcat(line, " ");
		strcat(line, entry);

		if (i == 4)
			strcpy(five, line);
	}

	log = gp_widget_log_new(0, 80, 1, 10);
	if (!log) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	/* One row high, so home scrolls by the number of rows minus one */
	log->w = gp_text_width(&scroll_font, GP_TEXT_BOX, five);
	log->h = gp_text_ascent(&scroll_font);

	gp_widget_log_line_append(log, &(gp_widget_log_line){
		.text = line,
		.wrap = GP_TEXT_WRAP_SPACES,
	});

	send_scroll_key(log, GP_KEY_HOME);
	rows = gp_widget_log_scroll_rows(log) + 1;

	if (rows != 2) {
		tst_msg("Line wrapped into %zu rows expected 2", rows);
		ret = TST_FAILED;
	}

	gp_widget_free(log);

	return ret;
}

/*
 * Lines are always broken after a newline, even when the text fits into the
 * widget. The newline itself is not drawn and does not take any space.
 */
static int log_wrap_newline(void)
{
	static const struct {
		const char *text;
		/* The widget is as wide as this text */
		const char *width;
		size_t rows;
	} tests[] = {
		{"aa bb", "aa bb cc", 1},
		{"aa\nbb", "aa bb cc", 2},
		{"aa\n\nbb", "aa bb cc", 3},
		{"aa\n", "aa bb cc", 1},
		{"aa\r\nbb", "aa bb cc", 2},
		{"aaaa\nbb", "aaaa", 2},
		{"aaaa\n", "aaaa", 1},
		{"aaaa\r\nbb", "aaaa", 2},
	};
	gp_widget *log, *plain;
	gp_pixmap *pixmap, *exp;
	gp_offset offset = {};
	unsigned int i;
	size_t rows;
	int fail = 0;

	pixmap = gp_pixmap_alloc(200, 50, GP_PIXEL_RGB888);
	exp = gp_pixmap_alloc(200, 50, GP_PIXEL_RGB888);
	if (!pixmap || !exp) {
		tst_msg("Pixmap allocation failure");
		gp_pixmap_free(pixmap);
		gp_pixmap_free(exp);
		return TST_UNTESTED;
	}

	scroll_ctx.buf = pixmap;

	for (i = 0; i < GP_ARRAY_SIZE(tests); i++) {
		log = gp_widget_log_new(0, 80, 1, 10);

		/* One row high, so home scrolls by the number of rows minus one */
		log->w = gp_text_width(&scroll_font, GP_TEXT_BOX, tests[i].width);
		log->h = gp_text_ascent(&scroll_font);

		gp_widget_log_append(log, tests[i].text);
		send_scroll_key(log, GP_KEY_HOME);
		rows = gp_widget_log_scroll_rows(log) + 1;

		if (rows != tests[i].rows) {
			tst_msg("Test %u: got %zu rows expected %zu",
			        i, rows, tests[i].rows);
			fail++;
		}

		gp_widget_free(log);
	}

	/* A line with a newline at the end has to look the same as without it */
	log = gp_widget_log_new(0, 80, 2, 10);
	plain = gp_widget_log_new(0, 80, 2, 10);

	log->w = plain->w = 200;
	log->h = plain->h = 50;

	gp_widget_log_append(log, "aa\n");
	gp_widget_log_append(plain, "aa");

	scroll_ctx.text_color = 0xffffff;

	gp_fill(pixmap, 0);
	gp_widget_ops_render(log, &offset, &scroll_ctx, 0);
	scroll_ctx.buf = exp;
	gp_fill(exp, 0);
	gp_widget_ops_render(plain, &offset, &scroll_ctx, 0);

	scroll_ctx.text_color = 0;

	if (memcmp(pixmap->pixels, exp->pixels, exp->bytes_per_row * exp->h)) {
		tst_msg("The newline was drawn");
		fail++;
	}

	gp_widget_free(log);
	gp_widget_free(plain);
	gp_pixmap_free(pixmap);
	gp_pixmap_free(exp);

	return fail ? TST_FAILED : TST_PASSED;
}

static void bearing_stamp(gp_widget *self, uint64_t stamp, char *buf, size_t buf_size)
{
	(void) self;

	snprintf(buf, buf_size, "%ca", (char)stamp);
}

/*
 * Returns the number of empty columns before the last letter in a log.
 */
static int last_gap(gp_widget *log, gp_pixmap *pixmap)
{
	gp_widget_render_ctx ctx = {
		.buf = pixmap,
		.font = &bearing_font,
		.font_bold = &bearing_font,
		.font_mono = &bearing_font,
		.font_mono_bold = &bearing_font,
		.pixel_type = GP_PIXEL_RGB888,
		.padd = 4,
		.text_color = 0xffffff,
	};
	gp_offset offset = {};
	/* The middle of the first row */
	gp_coord x = pixmap->w - 2, y = ctx.padd + 2;
	int gap = 0;

	log->w = pixmap->w;
	log->h = pixmap->h;

	gp_fill(pixmap, 0);
	gp_widget_ops_render(log, &offset, &ctx, 0);

	while (x > 0 && !gp_getpixel(pixmap, x, y))
		x--;

	while (x > 0 && gp_getpixel(pixmap, x, y))
		x--;

	while (x > 0 && !gp_getpixel(pixmap, x, y)) {
		x--;
		gap++;
	}

	return gap;
}

/*
 * The space after a stamp and a prefix must not depend on the bearing of their
 * first letter.
 */
static int log_column_gap(void)
{
	static const gp_widget_tattr aligns[] = {0, GP_TATTR_LEFT, GP_TATTR_RIGHT};
	static const char *const prefixes[] = {"aa", "ba", "ja"};
	/* Space after the letter and the width of a space */
	const int exp = 2 + 6;
	gp_pixmap *pixmap = gp_pixmap_alloc(200, 40, GP_PIXEL_RGB888);
	unsigned int i, j;
	int gap, fail = 0;

	if (!pixmap) {
		tst_msg("Allocation failure");
		return TST_FAILED;
	}

	for (i = 0; i < GP_ARRAY_SIZE(prefixes); i++) {
		gp_widget_log_line line = {.stamp = prefixes[i][0], .text = "a"};
		gp_widget *log = gp_widget_log_new(0, 10, 2, 4);

		gp_widget_log_stamp_fmt_set(log, bearing_stamp);
		gp_widget_log_line_append(log, &line);

		gap = last_gap(log, pixmap);
		if (gap != exp) {
			tst_msg("Stamp '%s' gap %i expected %i", prefixes[i], gap, exp);
			fail++;
		}

		gp_widget_free(log);

		for (j = 0; j < GP_ARRAY_SIZE(aligns); j++) {
			/* Longer than the column if it's aligned to the left */
			unsigned int width = aligns[j] == GP_TATTR_LEFT ? 1 : 8;

			line.stamp = 0;
			line.prefix = prefixes[i];

			log = gp_widget_log_new(0, 10, 2, 4);
			gp_widget_log_prefix_set(log, aligns[j], width);
			gp_widget_log_line_append(log, &line);

			gap = last_gap(log, pixmap);
			if (gap != exp) {
				tst_msg("Prefix '%s' align %u gap %i expected %i",
				        prefixes[i], j, gap, exp);
				fail++;
			}

			gp_widget_free(log);
		}
	}

	gp_pixmap_free(pixmap);

	return fail ? TST_FAILED : TST_PASSED;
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

		{.name = "log scroll",
		 .tst_fn = log_scroll},

		{.name = "log clear",
		 .tst_fn = log_clear,
		 .flags = TST_CHECK_MALLOC},

		{.name = "log wrap multibyte",
		 .tst_fn = log_wrap_multibyte},

		{.name = "log wrap newline",
		 .tst_fn = log_wrap_newline},

		{.name = "log column gap",
		 .tst_fn = log_column_gap,
		 .flags = TST_CHECK_MALLOC},

		{},
	}
};
