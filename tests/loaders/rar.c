// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <errno.h>
#include <sys/stat.h>

#include <core/gp_pixmap.h>
#include <core/gp_get_put_pixel.h>
#include <loaders/gp_loaders.h>

#include "tst_test.h"

struct img_size {
	gp_size w, h;
	/* Expected size when loaded with a hint of the half of the size */
	gp_size hint_w, hint_h;
};

struct test {
	const char *path;
	const struct img_size *imgs;
};

static const struct img_size jpegs[] = {
	{100, 100, 50, 50},
	{60, 40, 30, 20},
	{}
};

/* The PPM is larger than what the container keeps in memory */
static const struct img_size jpegs_ppm[] = {
	{100, 100, 50, 50},
	{400, 300, 400, 300},
	{60, 40, 30, 20},
	{}
};

static gp_container *open_rar(const char *path, int *ret)
{
	gp_container *rar = gp_container_open(path);

	if (rar)
		return rar;

	if (errno == ENOSYS) {
		tst_msg("Libarchive support not compiled in?");
		*ret = TST_UNTESTED;
	} else {
		tst_msg("Failed to open rar: %s", strerror(errno));
		*ret = TST_FAILED;
	}

	return NULL;
}

static int check_size(const char *desc, gp_size w, gp_size h, gp_size exp_w, gp_size exp_h)
{
	if (w == exp_w && h == exp_h)
		return 0;

	tst_msg("Wrong %s size %ux%u expected %ux%u", desc, w, h, exp_w, exp_h);
	return 1;
}

static int check_info(gp_container *rar, const struct img_size *size)
{
	gp_image_info info = {};

	if (gp_container_load_ex(rar, NULL, &info, NULL)) {
		tst_msg("Failed to load image info: %s", strerror(errno));
		return 1;
	}

	return check_size("info", info.w, info.h, size->w, size->h);
}

static int check_hint(gp_container *rar, const struct img_size *size)
{
	gp_image_info info = {.hint_w = size->w/2, .hint_h = size->h/2};
	gp_pixmap *img = NULL;
	int ret;

	if (gp_container_load_ex(rar, &img, &info, NULL)) {
		tst_msg("Failed to load image with a hint: %s", strerror(errno));
		return 1;
	}

	ret = check_size("hint", img->w, img->h, size->hint_w, size->hint_h);
	gp_pixmap_free(img);

	return ret;
}

static int check_same(gp_pixmap *a, gp_pixmap *b)
{
	gp_coord x, y;

	for (y = 0; y < (gp_coord)a->h; y++) {
		for (x = 0; x < (gp_coord)a->w; x++) {
			if (gp_getpixel(a, x, y) != gp_getpixel(b, x, y)) {
				tst_msg("Image loaded again differs at %ix%i", x, y);
				return 1;
			}
		}
	}

	return 0;
}

/*
 * Loads the image twice, that has to seek back to the start of the image.
 */
static int check_load(gp_container *rar, const struct img_size *size)
{
	gp_pixmap *a, *b = NULL;
	int ret = 1;

	a = gp_container_load(rar, NULL);
	if (!a) {
		tst_msg("Failed to load image: %s", strerror(errno));
		return 1;
	}

	if (check_size("image", a->w, a->h, size->w, size->h))
		goto end;

	b = gp_container_load(rar, NULL);
	if (!b) {
		tst_msg("Failed to load image again: %s", strerror(errno));
		goto end;
	}

	if (check_size("image", b->w, b->h, size->w, size->h))
		goto end;

	ret = check_same(a, b);
end:
	gp_pixmap_free(a);
	gp_pixmap_free(b);
	return ret;
}

static int test_load(struct test *test)
{
	const struct img_size *i;
	int ret = TST_FAILED;
	gp_container *rar;

	rar = open_rar(test->path, &ret);
	if (!rar)
		return ret;

	for (i = test->imgs; i->w; i++) {
		if (rar->cur_img != (unsigned int)(i - test->imgs)) {
			tst_msg("Wrong position %u", rar->cur_img);
			goto end;
		}

		if (check_info(rar, i) || check_info(rar, i) ||
		    check_hint(rar, i) || check_load(rar, i))
			goto end;

		if (gp_container_seek(rar, 1, GP_SEEK_CUR)) {
			tst_msg("Failed to seek forward: %s", strerror(errno));
			goto end;
		}
	}

	if (!gp_container_load_ex(rar, NULL, NULL, NULL)) {
		tst_msg("Loaded image after the last one");
		goto end;
	}

	while (i-- != test->imgs) {
		if (gp_container_seek(rar, -1, GP_SEEK_CUR)) {
			tst_msg("Failed to seek back: %s", strerror(errno));
			goto end;
		}

		if (check_info(rar, i) || check_load(rar, i))
			goto end;
	}

	ret = TST_PASSED;
end:
	gp_container_close(rar);
	return ret;
}

static int test_load_next(struct test *test)
{
	const struct img_size *i;
	int ret = TST_FAILED;
	gp_container *rar;
	gp_pixmap *img;

	rar = open_rar(test->path, &ret);
	if (!rar)
		return ret;

	for (i = test->imgs; i->w; i++) {
		img = gp_container_load_next(rar, NULL);
		if (!img) {
			tst_msg("Failed to load next image: %s", strerror(errno));
			goto end;
		}

		if (check_size("next image", img->w, img->h, i->w, i->h)) {
			gp_pixmap_free(img);
			goto end;
		}

		gp_pixmap_free(img);
	}

	img = gp_container_load_next(rar, NULL);
	if (img) {
		tst_msg("Loaded image after the last one");
		gp_pixmap_free(img);
		goto end;
	}

	ret = TST_PASSED;
end:
	gp_container_close(rar);
	return ret;
}

/*
 * The timezone data glibc allocates once libarchive converts timestamps in the
 * older format would be reported as a leak.
 */
#define RAR4_FLAGS TST_TMPDIR
#define RAR5_FLAGS (TST_TMPDIR | TST_MALLOC_CANARIES)

static int check_no_more(gp_container *rar)
{
	gp_pixmap *img;

	errno = EINVAL;

	img = gp_container_load(rar, NULL);
	if (img) {
		tst_msg("Loaded image after the last one");
		gp_pixmap_free(img);
		return 1;
	}

	if (errno) {
		tst_msg("Wrong errno %d (%s) expected 0", errno, strerror(errno));
		return 1;
	}

	return 0;
}

/*
 * The archive consists of:
 *
 * text.txt, first.jpg, truncated.ppm, note.txt, last.jpg, end.txt
 *
 * The header of the truncated.ppm is valid, but the image fails to load.
 */
static int test_skip(const char *path)
{
	static const struct img_size trunc = {50, 50};
	int ret = TST_FAILED;
	gp_container *rar;

	rar = open_rar(path, &ret);
	if (!rar)
		return ret;

	if (check_info(rar, &jpegs[0]) || check_load(rar, &jpegs[0]))
		goto end;

	if (gp_container_seek(rar, 1, GP_SEEK_CUR)) {
		tst_msg("Failed to seek forward: %s", strerror(errno));
		goto end;
	}

	if (check_info(rar, &trunc) || check_load(rar, &jpegs[1]) ||
	    check_info(rar, &jpegs[1]))
		goto end;

	if (rar->cur_img != 1) {
		tst_msg("Wrong position %u expected 1", rar->cur_img);
		goto end;
	}

	if (gp_container_seek(rar, 1, GP_SEEK_CUR)) {
		tst_msg("Failed to seek after the last image: %s", strerror(errno));
		goto end;
	}

	if (check_no_more(rar) || check_no_more(rar))
		goto end;

	if (!gp_container_seek(rar, 100, GP_SEEK_CUR)) {
		tst_msg("Seek after the archive end succeeded");
		goto end;
	}

	if (gp_container_seek(rar, 1, GP_SEEK_SET) || check_load(rar, &jpegs[1]))
		goto end;

	if (gp_container_seek(rar, 0, GP_SEEK_SET) || check_load(rar, &jpegs[0]))
		goto end;

	ret = TST_PASSED;
end:
	gp_container_close(rar);
	return ret;
}

static int test_no_images(const char *path)
{
	int ret = TST_FAILED;
	gp_container *rar;

	rar = open_rar(path, &ret);
	if (!rar)
		return ret;

	if (!check_no_more(rar))
		ret = TST_PASSED;

	gp_container_close(rar);
	return ret;
}

#define RAR_FILE_TEST(desc, file, fn, test_flags) \
	{.name = desc, \
	 .tst_fn = fn, \
	 .res_path = "data/rar/valid/" file, \
	 .data = file, \
	 .flags = test_flags}

#define RAR_TEST(desc, file, sizes, test_flags) \
	{.name = "Load " desc, \
	 .tst_fn = test_load, \
	 .res_path = "data/rar/valid/" file, \
	 .data = &(struct test){file, sizes}, \
	 .flags = test_flags}, \
	{.name = "Load next " desc, \
	 .tst_fn = test_load_next, \
	 .res_path = "data/rar/valid/" file, \
	 .data = &(struct test){file, sizes}, \
	 .flags = test_flags}

const struct tst_suite tst_suite = {
	.suite_name = "RAR",
	.tests = {
		RAR_TEST("RAR4 stored", "rar4-stored.rar", jpegs, RAR4_FLAGS),
		RAR_TEST("RAR4 compressed", "rar4-compressed.rar", jpegs_ppm, RAR4_FLAGS),
		RAR_TEST("RAR5 stored", "rar5-stored.rar", jpegs, RAR5_FLAGS),
		RAR_TEST("RAR5 compressed", "rar5-compressed.rar", jpegs_ppm, RAR5_FLAGS),
		RAR_TEST("RAR5 solid", "rar5-solid.rar", jpegs_ppm, RAR5_FLAGS),
		RAR_FILE_TEST("Skip non-images RAR4", "rar4-mixed.rar", test_skip, RAR4_FLAGS),
		RAR_FILE_TEST("Skip non-images RAR5", "rar5-mixed.rar", test_skip, RAR5_FLAGS),
		RAR_FILE_TEST("Skip non-images RAR5 solid", "rar5-mixed-solid.rar", test_skip, RAR5_FLAGS),
		RAR_FILE_TEST("Load RAR with no images", "rar5-no-images.rar", test_no_images, RAR5_FLAGS),
		{.name = NULL},
	}
};
