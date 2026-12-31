// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2027 Cyril Hrubis <metan@ucw.cz>
 */

#include <stdio.h>
#include <sys/stat.h>
#include <utils/gp_block_alloc.h>
#include <widgets/gp_dir_cache.h>
#include "tst_test.h"

#define ENTRIES 10

static int add_entries(gp_dir_cache *cache)
{
	char name[32];
	int i;

	for (i = 0; i < ENTRIES; i++) {
		snprintf(name, sizeof(name), "file%i", i);

		if (!gp_dir_cache_add_entry(cache, 0, name, S_IFREG, 0)) {
			tst_msg("Allocation failure");
			return 1;
		}
	}

	return 0;
}

/*
 * New entries must not be filtered.
 *
 * The allocator does not clear the memory, so make sure that it's reused from
 * entries that were filtered.
 */
static int new_entry_filtered(void)
{
	gp_dir_cache cache = {};
	int i, ret = TST_FAILED;

	if (add_entries(&cache))
		goto exit;

	for (i = 0; i < ENTRIES; i++)
		gp_dir_cache_set_filter(&cache, i, 1);

	gp_bclear(&cache.allocator);
	cache.used = 0;
	cache.filtered = 0;

	if (add_entries(&cache))
		goto exit;

	for (i = 0; i < ENTRIES; i++) {
		if (gp_dir_cache_get(&cache, i)->filtered) {
			tst_msg("New entry %i is filtered", i);
			goto exit;
		}

		gp_dir_cache_set_filter(&cache, i, 0);
	}

	if (gp_dir_cache_entries_filter(&cache) != ENTRIES) {
		tst_msg("Wrong number of not-filtered entries %zu expected %i",
		        gp_dir_cache_entries_filter(&cache), ENTRIES);
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_dir_cache_free_entries(&cache);
	return ret;
}

static int check_entries_filter(gp_dir_cache *cache, size_t expected)
{
	size_t entries = gp_dir_cache_entries_filter(cache);

	if (entries == expected)
		return 0;

	tst_msg("Wrong number of not-filtered entries %zu expected %zu",
	        entries, expected);

	return 1;
}

/* Setting the filter to the same value again must not change the counter. */
static int set_filter_twice(void)
{
	gp_dir_cache cache = {};
	int ret = TST_FAILED;

	if (add_entries(&cache))
		goto exit;

	gp_dir_cache_set_filter(&cache, 0, 1);
	gp_dir_cache_set_filter(&cache, 0, 1);

	if (check_entries_filter(&cache, ENTRIES - 1))
		goto exit;

	gp_dir_cache_set_filter(&cache, 0, 0);
	gp_dir_cache_set_filter(&cache, 0, 0);

	if (check_entries_filter(&cache, ENTRIES))
		goto exit;

	ret = TST_PASSED;
exit:
	gp_dir_cache_free_entries(&cache);
	return ret;
}

const struct tst_suite tst_suite = {
	.suite_name = "Dir cache testsuite",
	.tests = {
		{.name = "New entry is not filtered",
		 .tst_fn = new_entry_filtered,
		 .flags = TST_CHECK_MALLOC},
		{.name = "Set filter twice",
		 .tst_fn = set_filter_twice,
		 .flags = TST_CHECK_MALLOC},
		{},
	}
};
