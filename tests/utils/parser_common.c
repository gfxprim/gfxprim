// SPDX-License-Identifier: GPL-2.1-or-later
/*

  Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>

 */

#include <sys/types.h>
#include <stdlib.h>
#include <string.h>
#include <core/gp_common.h>
#include <utils/gp_parser_common.h>

#include "tst_test.h"

/* Members share prefixes so that the lookup skips the common parts */
static const char *const names[] = {
	"",
	"a",
	"ab",
	"abc",
	"abd",
	"b",
	"ba",
	"baaa",
	"bab",
	"c",
	"fill",
	"fill-opacity",
	"fill-rule",
	"x",
	"x1",
	"x2",
	"\xff",
	"\xff\xff",
};

/* Keys over the alphabet of the names, up to four characters long */
static const char alphabet[] = "abfilx\xff-";

static size_t linear_lookup(size_t cnt, const char *key)
{
	size_t i;

	for (i = 0; i < cnt; i++) {
		if (!strcmp(names[i], key))
			return i;
	}

	return (size_t)-1;
}

static int check_key(size_t cnt, const char *key)
{
	size_t exp = linear_lookup(cnt, key);
	size_t got = gp_parser_lookup(names, sizeof(*names), cnt, key);

	if (exp == got)
		return 0;

	tst_msg("Array len %zu key '%s' expected %zi got %zi",
	        cnt, key, (ssize_t)exp, (ssize_t)got);
	return 1;
}

static int check_keys(size_t cnt, char *key, size_t len, size_t max)
{
	size_t i;
	int ret;

	key[len] = 0;
	ret = check_key(cnt, key);

	if (len >= max)
		return ret;

	for (i = 0; i < sizeof(alphabet) - 1; i++) {
		key[len] = alphabet[i];
		ret |= check_keys(cnt, key, len + 1, max);
	}

	return ret;
}

static int parser_lookup(void)
{
	char key[8];
	size_t cnt;
	int ret = 0;

	/* All prefixes of the array to get different splits */
	for (cnt = 0; cnt <= GP_ARRAY_SIZE(names); cnt++)
		ret |= check_keys(cnt, key, 0, 4);

	ret |= check_key(GP_ARRAY_SIZE(names), "fill-opacity");
	ret |= check_key(GP_ARRAY_SIZE(names), "fill-opacit");
	ret |= check_key(GP_ARRAY_SIZE(names), "fill-opacityy");

	return ret ? TST_FAILED : TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "parser common testsuite",
	.tests = {
		{.name = "parser lookup", .tst_fn = parser_lookup},
		{.name = NULL},
	}
};
