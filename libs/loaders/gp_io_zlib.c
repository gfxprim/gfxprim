// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2014 Cyril Hrubis <metan@ucw.cz>
 */

#include "../../config.h"

#include <errno.h>
#include <stdint.h>
#include <core/gp_debug.h>
#include "core/gp_common.h"
#include <loaders/gp_io_zlib.h>

#ifdef HAVE_ZLIB

#include <zlib.h>

#define BUFS 512u

struct priv {
	z_stream strm;

	gp_io *io;
	off_t io_start;
	int eos;
	int err;

	size_t comp_avail;
	size_t comp_size;
	size_t bytes_read;

	char inbuf[BUFS];
};

static int zlib_close(gp_io *io)
{
	struct priv *priv = GP_IO_PRIV(io);

	GP_DEBUG(1, "Closing IO (%p)", io);

	inflateEnd(&priv->strm);
	free(io);

	return 0;
}

static ssize_t zlib_read(gp_io *io, void *buf, size_t size)
{
	struct priv *priv = GP_IO_PRIV(io);
	size_t bread;
	int ret, err;

	GP_DEBUG(6, "Read %p %zu", buf, size);

	if (priv->err) {
		errno = priv->err;
		return -1;
	}

	if (priv->eos)
		return 0;

	priv->strm.avail_out = size;
	priv->strm.next_out = buf;

	do {
		if (priv->strm.avail_in == 0) {
			size_t to_read = BUFS;

			if (priv->comp_size)
				to_read = GP_MIN(BUFS, priv->comp_avail);

			ret = gp_io_read(priv->io, priv->inbuf, to_read);
			if (ret < 0)
				return ret;

			/* The input ended before the end of the deflate stream */
			if (ret == 0) {
				GP_DEBUG(1, "Truncated stream");
				errno = EIO;
				return -1;
			}

			if (priv->comp_size)
				priv->comp_avail -= ret;

			priv->strm.avail_in = ret;
			priv->strm.next_in = (void*)priv->inbuf;
		}

		//priv->strm.next_out = buf + (size - priv->strm.avail_out);
		ret = inflate(&priv->strm, Z_NO_FLUSH);

		switch (ret) {
		case Z_OK:
		break;
		case Z_STREAM_END:
			GP_DEBUG(1, "End of stream");

			priv->eos = 1;

			/* Attempt to seek back in the parent I/O stream */
			if (priv->strm.avail_in) {
				GP_DEBUG(1, "Seeking back by %zu", (size_t)priv->strm.avail_in);
				gp_io_seek(priv->io, -(int)priv->strm.avail_in, GP_SEEK_CUR);
			}

			goto out;
		break;
		default:
			GP_DEBUG(1, "inflate() failed %i", ret);

			/* The window is allocated by the first inflate() */
			err = ret == Z_MEM_ERROR ? ENOMEM : EBADMSG;

			/* Return what was decoded, the error comes with the next read */
			if (priv->strm.avail_out != size) {
				priv->err = err;
				goto out;
			}

			errno = err;
			return -1;
		}
	} while (priv->strm.avail_out == size);

out:
	bread = size - priv->strm.avail_out;
	priv->bytes_read += bread;

	return bread;
}

static int zlib_reset(struct priv *priv)
{
	inflateReset(&priv->strm);

	priv->strm.avail_in = 0;
	priv->strm.next_in = Z_NULL;

	priv->strm.avail_out = 0;
	priv->strm.next_out = Z_NULL;

	priv->bytes_read = 0;
	priv->comp_avail = priv->comp_size;
	priv->eos = 0;
	priv->err = 0;

	return 0;
}

static off_t zlib_seek_end(gp_io *io)
{
	struct priv *priv = GP_IO_PRIV(io);
	char buf[BUFS];
	int ret;

	while ((ret = zlib_read(io, buf, sizeof(buf))) > 0);

	if (ret < 0)
		return (off_t)-1;

	return priv->bytes_read;
}

static off_t zlib_seek(gp_io *io, off_t offset, enum gp_seek_whence whence)
{
	struct priv *priv = GP_IO_PRIV(io);
	off_t ret;

	GP_DEBUG(3, "Seek %li %u", (long)offset, whence);

	if (whence == GP_SEEK_CUR) {
		if (offset == 0)
			return priv->bytes_read;
		if (offset < 0)
			goto out;
		char b[offset];
		priv->bytes_read += offset;
		gp_io_fill(io, b, offset);
		return priv->bytes_read;
	}

	if (whence == GP_SEEK_SET && offset == 0) {
		ret = gp_io_seek(priv->io, priv->io_start, GP_SEEK_SET);

		if (ret == (off_t)-1)
			return ret;

		if (zlib_reset(priv))
			return (off_t)-1;

		return 0;
	}

	if (whence == GP_SEEK_END && offset == 0)
		return zlib_seek_end(io);

out:
	errno = ENOSYS;
	return (off_t)-1;
}

int gp_io_zlib_reset(gp_io *io, gp_io *sub_io, size_t comp_size)
{
	struct priv *priv = GP_IO_PRIV(io);

	GP_DEBUG(1, "Resseting I/O (%p) (parent %p) size %zu",
	         io, sub_io, comp_size);

	priv->io = sub_io;
	priv->comp_size = comp_size;

	return zlib_reset(priv);
}

static gp_io *zlib_io_init(gp_io *io, size_t comp_size, int window_bits)
{
	gp_io *new = malloc(sizeof(gp_io) + sizeof(struct priv));
	struct priv *priv;
	int err, ret;

	if (!new) {
		GP_DEBUG(1, "Malloc failed :(");
		errno = ENOMEM;
		return NULL;
	}

	priv = GP_IO_PRIV(new);

	priv->io = io;
	priv->comp_avail = comp_size;
	priv->comp_size  = comp_size;
	priv->bytes_read = 0;
	priv->io_start = gp_io_tell(io);
	priv->eos = 0;
	priv->err = 0;

	priv->strm.zalloc = Z_NULL;
	priv->strm.zfree = Z_NULL;
	priv->strm.opaque = Z_NULL;
	priv->strm.avail_in = 0;
	priv->strm.next_in = Z_NULL;

	ret = inflateInit2(&priv->strm, window_bits);
	if (ret != Z_OK) {
		//TODO better err and message
		GP_DEBUG(1, "inflateInit() failed: %i", ret);
		err = ret == Z_MEM_ERROR ? ENOMEM : EIO;
		goto err1;
	}

	new->close = zlib_close;
	new->read  = zlib_read;
	new->write = NULL;
	new->seek = zlib_seek;

	GP_DEBUG(1, "Initialized ZlibIO (%p)", new);

	return new;
err1:
	free(new);
	errno = err;
	return NULL;
}

gp_io *gp_io_zlib(gp_io *io, size_t comp_size)
{
	return zlib_io_init(io, comp_size, -15);
}

gp_io *gp_io_gzip(gp_io *io, size_t comp_size)
{
	return zlib_io_init(io, comp_size, 31);
}

gp_io *gp_io_inflate(gp_io *io, size_t comp_size)
{
	return zlib_io_init(io, comp_size, 47);
}

#else

gp_io *gp_io_zlib(gp_io *io, size_t comp_size)
{
	errno = ENOSYS;
	return NULL;
}

gp_io *gp_io_gzip(gp_io *io, size_t comp_size)
{
	errno = ENOSYS;
	return NULL;
}

gp_io *gp_io_inflate(gp_io *io, size_t comp_size)
{
	errno = ENOSYS;
	return NULL;
}

int gp_io_zlib_reset(gp_io *io, gp_io *sub_io, size_t comp_size)
{
	errno = ENOSYS;
	return 1;
}

#endif /* HAVE_ZLIB */
