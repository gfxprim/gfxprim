// SPDX-License-Identifier: GPL-2.1-or-later
/*

  Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>

 */

#include <string.h>
#include <utils/gp_buf.h>

#include "tst_test.h"

static int buf_append(void)
{
	gp_buf buf = {};
	size_t i;
	int ret = TST_PASSED;

	/* Grows a few times, the content has to be kept */
	for (i = 0; i < 10000; i++) {
		if (gp_buf_putc(&buf, 'a' + i % 26)) {
			tst_msg("Allocation failed");
			gp_buf_free(&buf);
			return TST_FAILED;
		}
	}

	if (buf.len != 10000 || buf.size <= buf.len) {
		tst_msg("Wrong len %zu size %zu", buf.len, buf.size);
		ret = TST_FAILED;
	}

	for (i = 0; i < buf.len; i++) {
		if (buf.buf[i] != (char)('a' + i % 26)) {
			tst_msg("Wrong data at %zu", i);
			ret = TST_FAILED;
			break;
		}
	}

	gp_buf_free(&buf);

	if (buf.buf || buf.len || buf.size) {
		tst_msg("Buffer not empty after free");
		ret = TST_FAILED;
	}

	return ret;
}

static int buf_append_big(void)
{
	static char data[100000];
	gp_buf buf = {};
	int ret = TST_PASSED;

	memset(data, 'x', sizeof(data));

	if (gp_buf_append(&buf, "ab", 2) ||
	    gp_buf_append(&buf, data, sizeof(data)) ||
	    gp_buf_putc(&buf, 0)) {
		tst_msg("Allocation failed");
		gp_buf_free(&buf);
		return TST_FAILED;
	}

	if (buf.len != sizeof(data) + 3 || memcmp(buf.buf, "ab", 2) ||
	    memcmp(buf.buf + 2, data, sizeof(data)) || buf.buf[buf.len - 1]) {
		tst_msg("Wrong data");
		ret = TST_FAILED;
	}

	gp_buf_free(&buf);

	return ret;
}

static int buf_clear(void)
{
	gp_buf buf = {};
	char *ptr;
	size_t size;
	int ret = TST_PASSED;

	/* A zero length reserve allocates */
	if (gp_buf_reserve(&buf, 0) || !buf.buf) {
		tst_msg("Zero reserve did not allocate");
		gp_buf_free(&buf);
		return TST_FAILED;
	}

	if (gp_buf_append(&buf, "hello", 5)) {
		gp_buf_free(&buf);
		return TST_FAILED;
	}

	ptr = buf.buf;
	size = buf.size;

	gp_buf_clear(&buf);

	if (buf.len || buf.buf != ptr || buf.size != size) {
		tst_msg("Clear released the memory");
		ret = TST_FAILED;
	}

	if (gp_buf_append(&buf, "x", 1) || buf.len != 1 || buf.buf[0] != 'x') {
		tst_msg("Wrong data after clear");
		ret = TST_FAILED;
	}

	gp_buf_free(&buf);

	return ret;
}

static int buf_reserve_overflow(void)
{
	gp_buf buf = {};
	int ret = TST_PASSED;

	if (gp_buf_append(&buf, "abc", 3)) {
		gp_buf_free(&buf);
		return TST_FAILED;
	}

	if (!gp_buf_reserve(&buf, (size_t)-2)) {
		tst_msg("Overflowing reserve succeeded");
		ret = TST_FAILED;
	}

	if (buf.len != 3 || memcmp(buf.buf, "abc", 3)) {
		tst_msg("Buffer changed by a failed reserve");
		ret = TST_FAILED;
	}

	gp_buf_free(&buf);

	return ret;
}

const struct tst_suite tst_suite = {
	.suite_name = "buf testsuite",
	.tests = {
		{.name = "buf append",
		 .tst_fn = buf_append,
		 .flags = TST_CHECK_MALLOC},
		{.name = "buf append big",
		 .tst_fn = buf_append_big,
		 .flags = TST_CHECK_MALLOC},
		{.name = "buf clear",
		 .tst_fn = buf_clear,
		 .flags = TST_CHECK_MALLOC},
		{.name = "buf reserve overflow",
		 .tst_fn = buf_reserve_overflow,
		 .flags = TST_CHECK_MALLOC},
		{},
	}
};
