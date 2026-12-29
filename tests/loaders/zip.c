// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2009-2013 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <errno.h>
#include <sys/stat.h>

#include <core/gp_pixmap.h>
#include <loaders/gp_loaders.h>

#include "tst_test.h"

struct test {
	gp_size w, h;
	const char *path;
};

static int test_load(struct test *test)
{
	gp_container *zip = gp_open_zip(test->path);
	gp_pixmap *img;
	int ret = TST_PASSED;

	if (!zip) {
		if (errno == ENOSYS) {
			tst_msg("Zlib support not compiled in?");
			return TST_UNTESTED;
		}

		tst_msg("Failed to open zip");
		return TST_FAILED;
	}

	img = gp_container_load(zip, NULL);

	if (!img) {
		if (!errno) {
			tst_msg("No images found, support not compiled in?");
			return TST_UNTESTED;
		}

		tst_msg("Failed to load image: %s", strerror(errno));
		return TST_FAILED;
	}

	if (img->w != test->w || img->h != test->h) {
		tst_msg("Image has wrong size, expected %ux%u have %ux%u",
		        test->w, test->h, img->w, img->h);
		ret = TST_FAILED;
	}

	gp_pixmap_free(img);
	gp_container_close(zip);

	return ret;
}

struct test jpeg_deflated = {
	.w = 100,
	.h = 100,
	.path = "jpeg_deflated.zip"
};

struct test jpeg_stored = {
	.w = 100,
	.h = 100,
	.path = "jpeg_stored.zip"
};

struct test mixed_content = {
	.w = 100,
	.h = 100,
	.path = "mixed_content.zip"
};

/*
 * Loads only the image info, then the image with a size hint and then checks
 * that the position in the container is right.
 */
static int test_load_info(struct test *test)
{
	gp_container *zip = gp_open_zip(test->path);
	gp_image_info image_info = {};
	gp_pixmap *img = NULL;
	int i, ret = TST_FAILED;

	if (!zip) {
		if (errno == ENOSYS) {
			tst_msg("Zlib support not compiled in?");
			return TST_UNTESTED;
		}

		tst_msg("Failed to open zip");
		return TST_FAILED;
	}

	for (i = 0; i < 2; i++) {
		if (gp_container_load_ex(zip, NULL, &image_info, NULL)) {
			if (!errno) {
				tst_msg("No images found, support not compiled in?");
				ret = TST_UNTESTED;
			} else {
				tst_msg("Failed to load image info: %s", strerror(errno));
			}
			goto end;
		}

		if (image_info.w != test->w || image_info.h != test->h) {
			tst_msg("Wrong image info size %ux%u expected %ux%u",
			        image_info.w, image_info.h, test->w, test->h);
			goto end;
		}
	}

	image_info.hint_w = test->w/2;
	image_info.hint_h = test->h/2;

	if (gp_container_load_ex(zip, &img, &image_info, NULL)) {
		tst_msg("Failed to load image: %s", strerror(errno));
		goto end;
	}

	if (img->w != test->w/2 || img->h != test->h/2) {
		tst_msg("Wrong image size %ux%u expected %ux%u",
		        img->w, img->h, test->w/2, test->h/2);
		goto end;
	}

	gp_pixmap_free(img);

	img = gp_container_load_next(zip, NULL);
	if (!img) {
		tst_msg("Failed to load next image: %s", strerror(errno));
		goto end;
	}

	if (img->w != test->w || img->h != test->h) {
		tst_msg("Wrong next image size %ux%u expected %ux%u",
		        img->w, img->h, test->w, test->h);
		goto end;
	}

	gp_pixmap_free(img);

	/* There is only one image in the container */
	img = gp_container_load_next(zip, NULL);
	if (img) {
		tst_msg("Loaded image after the last one");
		goto end;
	}

	ret = TST_PASSED;
end:
	gp_pixmap_free(img);
	gp_container_close(zip);
	return ret;
}

/*
 * The header of the first image in the ZIP is valid, but the image fails to
 * load. The image after that must not be loaded twice.
 */
static int test_truncated(const char *path)
{
	gp_container *zip = gp_open_zip(path);
	gp_image_info image_info = {};
	gp_pixmap *img = NULL;
	int ret = TST_FAILED;

	if (!zip) {
		if (errno == ENOSYS) {
			tst_msg("Zlib support not compiled in?");
			return TST_UNTESTED;
		}

		tst_msg("Failed to open zip");
		return TST_FAILED;
	}

	if (gp_container_load_ex(zip, NULL, &image_info, NULL)) {
		tst_msg("Failed to load image info: %s", strerror(errno));
		goto end;
	}

	if (image_info.w != 50 || image_info.h != 50) {
		tst_msg("Wrong image info size %ux%u expected 50x50",
		        image_info.w, image_info.h);
		goto end;
	}

	img = gp_container_load(zip, NULL);
	if (!img) {
		tst_msg("Failed to load image: %s", strerror(errno));
		goto end;
	}

	if (img->w != 60 || img->h != 40) {
		tst_msg("Wrong image size %ux%u expected 60x40", img->w, img->h);
		goto end;
	}

	gp_pixmap_free(img);
	img = NULL;

	if (gp_container_seek(zip, 1, GP_SEEK_CUR)) {
		tst_msg("Failed to seek forward: %s", strerror(errno));
		goto end;
	}

	img = gp_container_load(zip, NULL);
	if (img) {
		tst_msg("The last image was loaded twice");
		goto end;
	}

	ret = TST_PASSED;
end:
	gp_pixmap_free(img);
	gp_container_close(zip);
	return ret;
}

/*
 * Test ZIP with no images, we expect to get NULL with errno set to zero
 */
static int no_images(const char *path)
{
	gp_container *zip = gp_open_zip(path);
	gp_pixmap *img;
	int ret = TST_PASSED;

	if (!zip) {
		if (errno == ENOSYS) {
			tst_msg("Zlib support not compiled in?");
			return TST_UNTESTED;
		}

		tst_msg("Failed to open zip");
		return TST_FAILED;
	}

	img = gp_container_load(zip, NULL);
	if (img) {
		tst_msg("Loaded image from zip without images");
		ret = TST_FAILED;
	}

	if (errno) {
		tst_msg("Get errno %d (%s)", errno, strerror(errno));
		ret = TST_FAILED;
	}

	gp_container_close(zip);

	return ret;
}

const struct tst_suite tst_suite = {
	.suite_name = "ZIP",
	.tests = {
		{.name = "Load JPEG deflated in ZIP",
		 .tst_fn = test_load,
		 .res_path = "data/zip/valid/jpeg_deflated.zip",
		 .data = &jpeg_deflated,
		 .flags = TST_TMPDIR | TST_MALLOC_CANARIES},

		{.name = "Load JPEG stored in ZIP",
		 .tst_fn = test_load,
		 .res_path = "data/zip/valid/jpeg_stored.zip",
		 .data = &jpeg_stored,
		 .flags = TST_TMPDIR | TST_MALLOC_CANARIES},

		{.name = "Load JPEG is second file in ZIP",
		 .tst_fn = test_load,
		 .res_path = "data/zip/valid/mixed_content.zip",
		 .data = &mixed_content,
		 .flags = TST_TMPDIR | TST_MALLOC_CANARIES},

		{.name = "Load JPEG info deflated in ZIP",
		 .tst_fn = test_load_info,
		 .res_path = "data/zip/valid/jpeg_deflated.zip",
		 .data = &jpeg_deflated,
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "Load JPEG info stored in ZIP",
		 .tst_fn = test_load_info,
		 .res_path = "data/zip/valid/jpeg_stored.zip",
		 .data = &jpeg_stored,
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "Load JPEG info second file in ZIP",
		 .tst_fn = test_load_info,
		 .res_path = "data/zip/valid/mixed_content.zip",
		 .data = &mixed_content,
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "Load ZIP with truncated image",
		 .tst_fn = test_truncated,
		 .res_path = "data/zip/valid/truncated_image.zip",
		 .data = "truncated_image.zip",
		 .flags = TST_TMPDIR | TST_CHECK_MALLOC},

		{.name = "Load ZIP with no images",
		 .tst_fn = no_images,
		 .res_path = "data/zip/valid/no_images.zip",
		 .data = "no_images.zip",
		 .flags = TST_TMPDIR | TST_MALLOC_CANARIES},

		{.name = NULL},
	}
};
