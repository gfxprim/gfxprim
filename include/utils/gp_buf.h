//SPDX-License-Identifier: LGPL-2.0-or-later
/*

  Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>

 */

/**
 * @file gp_buf.h
 * @brief A growable byte buffer.
 *
 * A buffer for building strings and other byte sequences. The functions that
 * add data are inline and only check the free space, the buffer is grown by
 * an out of line call when the data does not fit. The buffer never shrinks,
 * clearing it keeps the memory allocated for a reuse.
 *
 * @code
 * gp_buf buf = {};
 *
 * if (gp_buf_append(&buf, "foo", 3) || gp_buf_putc(&buf, 0))
 *	goto err;
 *
 * printf("%s\n", buf.buf);
 *
 * gp_buf_free(&buf);
 * @endcode
 */

#ifndef GP_BUF_H
#define GP_BUF_H

#include <stddef.h>
#include <string.h>
#include <core/gp_compiler.h>

/** @brief A growable byte buffer. */
typedef struct gp_buf {
	/** @brief The data, NULL until the first allocation. */
	char *buf;
	/** @brief Number of bytes used. */
	size_t len;
	/** @brief Size of the allocated memory. */
	size_t size;
} gp_buf;

/**
 * @brief Grows the buffer so that len more bytes fit in.
 *
 * Internal, use gp_buf_reserve() instead.
 *
 * @param self A buffer.
 * @param len A number of bytes to fit in after the used ones.
 *
 * @return Zero on success, non-zero on allocation failure, the buffer is left
 *         as it was then.
 */
GP_WUR int gp_buf_grow_(gp_buf *self, size_t len);

/**
 * @brief Makes sure that len more bytes fit into the buffer.
 *
 * The used bytes are kept. After a successful call the buf is never NULL,
 * even for zero len.
 *
 * @param self A buffer.
 * @param len A number of bytes to fit in after the used ones.
 *
 * @return Zero on success, non-zero on allocation failure.
 */
static inline GP_WUR int gp_buf_reserve(gp_buf *self, size_t len)
{
	if (len < self->size - self->len)
		return 0;

	return gp_buf_grow_(self, len);
}

/**
 * @brief Appends bytes to the buffer.
 *
 * @param self A buffer.
 * @param data The bytes to append.
 * @param len A number of bytes to append.
 *
 * @return Zero on success, non-zero on allocation failure.
 */
static inline GP_WUR int gp_buf_append(gp_buf *self, const void *data, size_t len)
{
	if (gp_buf_reserve(self, len))
		return 1;

	memcpy(self->buf + self->len, data, len);
	self->len += len;

	return 0;
}

/**
 * @brief Appends a byte to the buffer.
 *
 * @param self A buffer.
 * @param c A byte to append.
 *
 * @return Zero on success, non-zero on allocation failure.
 */
static inline GP_WUR int gp_buf_putc(gp_buf *self, char c)
{
	if (gp_buf_reserve(self, 1))
		return 1;

	self->buf[self->len++] = c;

	return 0;
}

/**
 * @brief Clears the buffer, the memory stays allocated.
 *
 * @param self A buffer.
 */
static inline void gp_buf_clear(gp_buf *self)
{
	self->len = 0;
}

/**
 * @brief Frees the buffer memory, the buffer is empty afterwards.
 *
 * @param self A buffer.
 */
void gp_buf_free(gp_buf *self);

#endif /* GP_BUF_H */
