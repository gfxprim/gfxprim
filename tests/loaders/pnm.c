// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2009-2014 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <errno.h>
#include <sys/stat.h>

#include <core/gp_common.h>
#include <core/gp_pixmap.h>
#include <core/gp_get_put_pixel.h>
#include <loaders/gp_loaders.h>

#include "tst_test.h"

#define READ gp_read_pnm
#include "loader.h"
#include "pbm.h"
#include "pgm.h"
#include "ppm.h"

/* An I/O that passes reads and seeks to the parent and does not have blocks */
struct read_io {
	gp_io io;
	gp_io *parent;
};

static ssize_t read_io_read(gp_io *io, void *buf, size_t size)
{
	struct read_io *rio = GP_CONTAINER_OF(io, struct read_io, io);

	return gp_io_read(rio->parent, buf, size);
}

static off_t read_io_seek(gp_io *io, off_t off, enum gp_seek_whence whence)
{
	struct read_io *rio = GP_CONTAINER_OF(io, struct read_io, io);

	return gp_io_seek(rio->parent, off, whence);
}

#define TRAILER_SIZE 20000

struct trailer_tc {
	const char *img;
	size_t img_size;
	int mem_io;
};

/*
 * Loads an image followed by other data, the data after the image have to
 * stay in the I/O. The image is read from a memory I/O or from an I/O that
 * supports only reads and seeks.
 */
static int test_read_trailer(struct trailer_tc *tc)
{
	static uint8_t buf[TRAILER_SIZE + 100];
	struct read_io rio;
	gp_pixmap *img;
	gp_io *mem, *io;
	off_t off;

	memcpy(buf, tc->img, tc->img_size);
	memset(buf + tc->img_size, 0xaa, TRAILER_SIZE);

	mem = gp_io_mem(buf, tc->img_size + TRAILER_SIZE, NULL);
	if (!mem)
		return TST_UNTESTED;

	io = mem;

	if (!tc->mem_io) {
		rio = (struct read_io) {
			.io = {.read = read_io_read, .seek = read_io_seek},
			.parent = mem,
		};
		io = &rio.io;
	}

	img = gp_read_pnm(io, NULL);
	off = gp_io_tell(mem);
	gp_io_close(mem);

	if (!img) {
		tst_msg("Failed to load image: %s", strerror(errno));
		return TST_FAILED;
	}

	gp_pixmap_free(img);

	if (off != (off_t)tc->img_size) {
		tst_msg("I/O at %li after the image, expected %zu",
		        (long)off, tc->img_size);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/* The whitespace after the last value is part of the image */
#define ASCII_IMG "P3\n2 1\n255\n255 0 0 0 0 255\n"
#define RAW_IMG "P6\n2 1\n255\n\xff\x00\x00\x00\x00\xff"

static struct trailer_tc ascii_mem = {ASCII_IMG, sizeof(ASCII_IMG) - 1, 1};
static struct trailer_tc ascii_read = {ASCII_IMG, sizeof(ASCII_IMG) - 1, 0};
static struct trailer_tc raw_mem = {RAW_IMG, sizeof(RAW_IMG) - 1, 1};
static struct trailer_tc raw_read = {RAW_IMG, sizeof(RAW_IMG) - 1, 0};

const struct tst_suite tst_suite = {
	.suite_name = "PNM",
	.tests = {
		/* PBM tests */
		{.name = "PBM Read 1x1 (black)",
		 .tst_fn = test_read,
		 .data = &PBM_ascii_1x1_black,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PBM Read 1x1 (white)",
		 .tst_fn = test_read,
		 .data = &PBM_ascii_1x1_white,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PBM Read 1x1 (black) Raw",
		 .tst_fn = test_read,
		 .data = &PBM_bin_1x1_black,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PBM Read 1x1 (white) Raw",
		 .tst_fn = test_read,
		 .data = &PBM_bin_1x1_white,
		 .flags = TST_CHECK_MALLOC},

		/* PGM tests */
		 {.name = "PGM Read 1x1 1bpp (black)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_1bpp_black,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 2bpp (black)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_2bpp_black,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 4bpp (black)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_4bpp_black,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 8bpp (black)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_8bpp_black,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 1bpp (white)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_1bpp_white,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 2bpp (white)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_2bpp_white,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 4bpp (white)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_4bpp_white,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 8bpp (white)",
		  .tst_fn = test_read,
		  .data = &PGM_ascii_1x1_8bpp_white,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 1bpp (white) Raw",
		  .tst_fn = test_read,
		  .data = &PGM_bin_1x1_1bpp_white,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 2bpp (white) Raw",
		  .tst_fn = test_read,
		  .data = &PGM_bin_1x1_2bpp_white,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 4bpp (white) Raw",
		  .tst_fn = test_read,
		  .data = &PGM_bin_1x1_4bpp_white,
		  .flags = TST_CHECK_MALLOC},

		 {.name = "PGM Read 1x1 8bpp (white) Raw",
		  .tst_fn = test_read,
		  .data = &PGM_bin_1x1_8bpp_white,
		  .flags = TST_CHECK_MALLOC},

		/* PPM tests */
		{.name = "PPM Read 1x1 4bpp (black)",
		 .tst_fn = test_read,
		 .data = &PPM_ascii_1x1_4bpp_black,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PPM Read 1x1 8bpp (black)",
		 .tst_fn = test_read,
		 .data = &PPM_ascii_1x1_8bpp_black,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PPM Read 1x1 8bpp (white)",
		 .tst_fn = test_read,
		 .data = &PPM_ascii_1x1_8bpp_white,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PPM Read 1x1 8bpp (white) Raw",
		 .tst_fn = test_read,
		 .data = &PPM_bin_1x1_8bpp_white,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PPM Read with trailing data (memory)",
		 .tst_fn = test_read_trailer,
		 .data = &ascii_mem,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PPM Read with trailing data (read)",
		 .tst_fn = test_read_trailer,
		 .data = &ascii_read,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PPM Read Raw with trailing data (memory)",
		 .tst_fn = test_read_trailer,
		 .data = &raw_mem,
		 .flags = TST_CHECK_MALLOC},

		{.name = "PPM Read Raw with trailing data (read)",
		 .tst_fn = test_read_trailer,
		 .data = &raw_read,
		 .flags = TST_CHECK_MALLOC},

		{.name = NULL},
	}
};
