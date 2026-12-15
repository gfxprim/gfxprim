// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2014 Cyril Hrubis <metan@ucw.cz>
 */

#include "../../config.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <core/gp_debug.h>
#include "core/gp_common.h"
#include <loaders/gp_io_zlib.h>

#ifdef HAVE_ZLIB

#include <zlib.h>

/* The compressed data are read in chunks of this size if not in memory */
#define BUFS 4096u

#define OFF_MAX ((off_t)(((uint64_t)1 << (sizeof(off_t) * 8 - 1)) - 1))

struct priv {
	z_stream strm;

	gp_io *io;
	off_t io_start;
	int eos;
	int err;

	size_t comp_avail;
	size_t comp_size;
	size_t bytes_read;

	gp_io_block blk;
};

static int zlib_close(gp_io *io)
{
	struct priv *priv = GP_IO_PRIV(io);

	GP_DEBUG(1, "Closing IO (%p)", io);

	inflateEnd(&priv->strm);
	gp_io_block_exit(&priv->blk);
	free(io);

	return 0;
}

static int zlib_next_input(struct priv *priv)
{
	size_t size = priv->comp_size ? priv->comp_avail : SIZE_MAX;
	const void *block;
	ssize_t ret;

	ret = gp_io_block_next(&priv->blk, &block, GP_MIN(size, (size_t)INT_MAX));
	if (ret < 0)
		return -1;

	if (priv->comp_size)
		priv->comp_avail -= ret;

	priv->strm.next_in = (void*)block;
	priv->strm.avail_in = ret;

	return ret;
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
			ret = zlib_next_input(priv);

			if (ret < 0) {
				/* Return what was decoded, the error comes with the next read */
				if (priv->strm.avail_out != size) {
					priv->err = errno;
					goto out;
				}

				return -1;
			}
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
				gp_io_seek(priv->io, -(off_t)priv->strm.avail_in, GP_SEEK_CUR);
			}

			goto out;
		break;
		default:
			GP_DEBUG(1, "inflate() failed %i", ret);

			/* The window is allocated by the first inflate() */
			err = ret == Z_MEM_ERROR ? ENOMEM : EBADMSG;

			/* The input ended before the end of the deflate stream */
			if (ret == Z_BUF_ERROR && priv->strm.avail_in == 0) {
				GP_DEBUG(1, "Truncated stream");
				err = EIO;
			}

			/* Return what was decoded, the error comes with the next read */
			if (priv->strm.avail_out != size) {
				priv->err = err;
				goto out;
			}

			errno = err;
			return -1;
		}
	} while (priv->strm.avail_out);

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

/* Inflates and throws away the data up to the offset */
static int zlib_skip(gp_io *io, size_t offset)
{
	struct priv *priv = GP_IO_PRIV(io);
	char buf[BUFS];

	while (priv->bytes_read < offset) {
		ssize_t ret = zlib_read(io, buf, GP_MIN(sizeof(buf), offset - priv->bytes_read));

		if (ret < 0)
			return -1;

		if (ret == 0) {
			GP_DEBUG(1, "Seek past the end of the stream");
			errno = EINVAL;
			return -1;
		}
	}

	return 0;
}

/*
 * There is no random access into a deflate stream, so a seek forward
 * inflates the data in between and a seek back starts over from the start
 * of the stream. The size is not known until all data were inflated, which
 * is why there is no seek to the end.
 */
static off_t zlib_seek(gp_io *io, off_t offset, enum gp_seek_whence whence)
{
	struct priv *priv = GP_IO_PRIV(io);
	off_t pos;

	GP_DEBUG(3, "Seek %lli %u", (long long)offset, whence);

	switch (whence) {
	case GP_SEEK_SET:
		pos = offset;
	break;
	case GP_SEEK_CUR:
		if (offset > 0 && (off_t)priv->bytes_read > OFF_MAX - offset) {
			errno = EINVAL;
			return (off_t)-1;
		}
		pos = (off_t)priv->bytes_read + offset;
	break;
	default:
		errno = ENOSYS;
		return (off_t)-1;
	}

	if (pos < 0 || (uint64_t)pos > SIZE_MAX) {
		errno = EINVAL;
		return (off_t)-1;
	}

	if ((size_t)pos < priv->bytes_read) {
		GP_DEBUG(2, "Seek back to %lli, inflating from the start",
		         (long long)pos);

		if (gp_io_seek(priv->io, priv->io_start, GP_SEEK_SET) == (off_t)-1)
			return (off_t)-1;

		if (zlib_reset(priv))
			return (off_t)-1;
	}

	if (zlib_skip(io, pos))
		return (off_t)-1;

	return pos;
}

int gp_io_zlib_reset(gp_io *io, gp_io *sub_io, size_t comp_size)
{
	struct priv *priv = GP_IO_PRIV(io);

	GP_DEBUG(1, "Resseting I/O (%p) (parent %p) size %zu",
	         io, sub_io, comp_size);

	gp_io_block_exit(&priv->blk);

	priv->io = sub_io;
	priv->comp_size = comp_size;

	if (gp_io_block_init(&priv->blk, sub_io, BUFS))
		return 1;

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

	if (gp_io_block_init(&priv->blk, io, BUFS)) {
		err = errno;
		goto err2;
	}

	new->close = zlib_close;
	new->read  = zlib_read;
	new->write = NULL;
	new->seek = zlib_seek;
	new->next_block = NULL;

	GP_DEBUG(1, "Initialized ZlibIO (%p)", new);

	return new;
err2:
	inflateEnd(&priv->strm);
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
