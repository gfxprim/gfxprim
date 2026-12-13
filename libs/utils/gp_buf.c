//SPDX-License-Identifier: LGPL-2.0-or-later
/*

  Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>

 */

#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
#include <utils/gp_buf.h>

#define MIN_SIZE 64

int gp_buf_grow_(gp_buf *self, size_t len)
{
	size_t size = self->size ? self->size : MIN_SIZE;
	char *buf;

	if (len >= SIZE_MAX - self->len) {
		errno = ENOMEM;
		return 1;
	}

	while (size <= self->len + len) {
		if (size > SIZE_MAX / 2) {
			size = self->len + len + 1;
			break;
		}
		size *= 2;
	}

	if (!self->len) {
		buf = malloc(size);
		if (!buf)
			return 1;
		free(self->buf);
	} else {
		buf = realloc(self->buf, size);
		if (!buf)
			return 1;
	}

	self->buf = buf;
	self->size = size;

	return 0;
}

void gp_buf_free(gp_buf *self)
{
	free(self->buf);

	self->buf = NULL;
	self->len = 0;
	self->size = 0;
}
