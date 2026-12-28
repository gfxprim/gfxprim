// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * The SVG loader interface.
 *
 * A file is read whole, parsed into a tree by gp_svg_parse.c and prepared for
 * rendering by gp_svg_render.c, which computes the mask approximations and
 * the intrinsic size. The document is then rendered by gp_svg_render.c as
 * many times as needed.
 */

#include <stdlib.h>
#include <errno.h>
#include <math.h>

#include <core/gp_debug.h>

#include <loaders/gp_io_zlib.h>
#include <loaders/gp_svg.h>

#include "gp_svg_parse.h"

static int is_gzip(gp_io *io)
{
	uint8_t magic[2];

	if (gp_io_peek(io, magic, sizeof(magic)) == (off_t)-1)
		return 0;

	return magic[0] == 0x1f && magic[1] == 0x8b;
}

gp_svg *gp_svg_read(gp_io *io)
{
	gp_svg *self;
	gp_io *gzip = NULL;
	size_t len;
	char *buf;
	int err;

	if (is_gzip(io)) {
		GP_DEBUG(1, "SVG is gzip compressed");

		gzip = gp_io_gzip(io, 0);
		if (!gzip)
			return NULL;
	}

	buf = gp_io_read_all(gzip ? gzip : io, SVG_MAX_FILE_SIZE, &len);

	if (gzip)
		gp_io_close(gzip);

	if (!buf)
		return NULL;

	err = svg_parse(buf, len, &self);

	free(buf);

	if (err) {
		errno = err;
		return NULL;
	}

	err = svg_render_prepare(self);
	if (err) {
		gp_svg_free(self);
		errno = err;
		return NULL;
	}

	GP_DEBUG(1, "Have SVG image %fx%f", self->width, self->height);

	return self;
}

gp_svg *gp_svg_load(const char *path)
{
	gp_svg *self;
	gp_io *io;

	io = gp_io_file(path, GP_IO_RDONLY);
	if (!io)
		return NULL;

	self = gp_svg_read(io);

	gp_io_close(io);

	return self;
}

void gp_svg_free(gp_svg *self)
{
	free(self);
}

/* The intrinsic size, rounded up, a half covered pixel is still a pixel. */
static gp_size svg_size(float v)
{
	float s = ceilf(v);

	if (!(s >= 1))
		return 1;

	if (s > SVG_MAX_SIZE)
		return SVG_MAX_SIZE;

	return s;
}

void gp_svg_size(const gp_svg *self, gp_size *w, gp_size *h)
{
	if (w)
		*w = svg_size(self->width);

	if (h)
		*h = svg_size(self->height);
}

int gp_svg_size_stated(const gp_svg *self)
{
	return self->size_stated;
}
