// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2025 Cyril Hrubis <metan@ucw.cz>
 */

 /**
  * @file gp_io.h
  * @brief I/O abstraction for gfxprim loaders.
  */

#ifndef LOADERS_GP_IO_H
#define LOADERS_GP_IO_H

#include <errno.h>
#include <stdint.h>
#include <sys/types.h>
#include <core/gp_compiler.h>
#include <utils/gp_seek.h>
#include <loaders/gp_types.h>

/**
 * @brief An I/O abstraction.
 */
struct gp_io {
	/**
	 * @brief A read() callback.
	 *
	 * @param self An I/O.
	 * @param buf A buffer to read to.
	 * @param size A size of the buffer.
	 *
	 * @return A number of bytes that were read <= size or -1 on error.
	 */
	ssize_t (*read)(gp_io *self, void *buf, size_t size);
	/**
	 * @brief A write() callback.
	 *
	 * @param self An I/O.
	 * @param buf A buffer to write to.
	 * @param size A size of the buffer.
	 *
	 * @return A number of bytes that were written <= size or -1 on error.
	 */
	ssize_t (*write)(gp_io *self, const void *buf, size_t size);
	/**
	 * @brief A seek() callback.
	 *
	 * @param off An offset in the file.
	 * @param whence Defines to what the offset is relative to.
	 *
	 * @return A new offset in the file or (off_t)-1 on a failure.
	 */
	off_t (*seek)(gp_io *self, off_t off, enum gp_seek_whence whence);
	/**
	 * @brief A close() callback.
	 *
	 * Finalizes writes, frees memory.
	 *
	 * @param self An I/O.
	 *
	 * @return Zero on success -1 on a failure.
         */
	int (*close)(gp_io *self);

	/**
	 * @brief An optional next_block() callback.
	 *
	 * Implemented by I/Os that have the data in memory, NULL otherwise.
	 *
	 * @param self An I/O.
	 * @param block Set to point to the data at the current offset.
	 * @param size A maximal size of the block.
	 *
	 * @return A number of bytes in the block <= size, 0 at the end of the data
	 *         or -1 on a failure.
	 */
	ssize_t (*next_block)(gp_io *self, const void **block, size_t size);

	/**
	 * @brief A mark to store offset to by the gp_io_mark().
	 */
	off_t mark;

	char priv[] GP_ALIGNED;
};

#define GP_IO_PRIV(io) ((void *)(io)->priv)

/**
 * @brief A wrapper for gp_io::read().
 *
 * @param self An I/O.
 * @param buf A buffer to read to.
 * @param size A size of the buffer.
 *
 * @return A number of bytes that were read <= size or -1 on error.
 */
static inline ssize_t gp_io_read(gp_io *self, void *buf, size_t size)
{
	return self->read(self, buf, size);
}

/**
 * @brief A wrapper for gp_io::write().
 *
 * @param self An I/O.
 * @param buf A buffer to write to.
 * @param size A size of the buffer.
 *
 * @return A number of bytes that were written <= size or -1 on error.
 */
static inline ssize_t gp_io_write(gp_io *self, const void *buf, size_t size)
{
	return self->write(self, buf, size);
}

/**
 * @brief A wrapper for gp_io::seek().
 *
 * @param self An I/O.
 * @param off An offset in the file.
 * @param whence Defines to what the offset is relative to.
 *
 * @return A new offset in the file or (off_t)-1 on a failure.
 */
static inline off_t gp_io_seek(gp_io *self, off_t off, enum gp_seek_whence whence)
{
	return self->seek(self, off, whence);
}

/**
 * @brief A wrapper for gp_io::close().
 *
 * Finalizes writes, frees memory.
 *
 * @param self An I/O.
 *
 * @return Zero on success -1 on a failure.
 */
static inline int gp_io_close(gp_io *self)
{
	return self->close(self);
}

/**
 * @brief Returns the data at the current offset without copying them.
 *
 * Works as gp_io_read() but instead of copying the data into a buffer returns
 * a pointer to them. The offset is advanced past the block, data that were not
 * used can be returned back with gp_io_seek(). The block is valid until the
 * next operation on the I/O.
 *
 * Only I/Os that have the data in memory support blocks, i.e. gp_io_mem() and
 * gp_io_sub_io() on the top of an I/O that supports blocks. Use gp_io_read()
 * when this function fails with ENOSYS.
 *
 * @param self An I/O.
 * @param block Set to point to the data at the current offset.
 * @param size A maximal size of the block.
 *
 * @return A number of bytes in the block <= size, 0 at the end of the data or
 *         -1 on a failure, with errno set to ENOSYS if the I/O does not support
 *         blocks.
 */
static inline ssize_t gp_io_next_block(gp_io *self, const void **block, size_t size)
{
	if (!self->next_block) {
		errno = ENOSYS;
		return -1;
	}

	return self->next_block(self, block, size);
}

/**
 * @brief A block reader with a fallback for I/Os without blocks.
 *
 * Reads the I/O by gp_io_next_block() when the I/O supports blocks and by
 * gp_io_read() into a buffer, which is allocated only in this case, when it
 * does not.
 */
typedef struct gp_io_block {
	/** @brief The I/O to read from. */
	gp_io *io;
	/** @brief A buffer for I/Os without blocks, NULL otherwise. */
	void *buf;
	/** @brief The buffer size. */
	size_t buf_size;
} gp_io_block;

/**
 * @brief Initializes a block reader.
 *
 * @param self A block reader.
 * @param io An I/O to read from.
 * @param buf_size A size of the buffer, which is allocated if the I/O does not
 *                 support blocks, it limits the block size in this case.
 *
 * @return Zero on success, non-zero on a failure and errno is set.
 */
int gp_io_block_init(gp_io_block *self, gp_io *io, size_t buf_size);

/**
 * @brief Returns the next block of data.
 *
 * Works as gp_io_next_block(), for an I/O without blocks the data are read
 * into the block reader buffer.
 *
 * @param self A block reader.
 * @param block Set to point to the data.
 * @param size A maximal size of the block.
 *
 * @return A number of bytes in the block <= size, 0 at the end of the data or
 *         -1 on a failure.
 */
ssize_t gp_io_block_next(gp_io_block *self, const void **block, size_t size);

/**
 * @brief Frees the block reader buffer.
 *
 * The I/O is not closed.
 *
 * @param self A block reader.
 */
void gp_io_block_exit(gp_io_block *self);

/**
 * @brief A wrapper around gp_io::write() for a single byte.
 *
 * @param self An I/O.
 * @param b A byte to write into the I/O.
 *
 * @return Zero on success, non-zero on failure.
 */
static inline int gp_io_putb(gp_io *self, char b)
{
	return self->write(self, &b, 1) != 1;
}

/**
 * @brief A wrapper around gp_io::read() for a single byte.
 * @param self An I/O.
 *
 * @return A byte read from I/O or -1 on a failure.
 */
static inline int gp_io_getb(gp_io *self)
{
	unsigned char c;

	if (self->read(self, &c, 1) != 1)
		return -1;

	return c;
}

/**
 * @brief Returns current offset.
 *
 * @param self An I/O.
 *
 * @return Current offset in I/O.
 */
static inline off_t gp_io_tell(gp_io *self)
{
	return self->seek(self, 0, GP_SEEK_CUR);
}

/**
 * @brief Rewinds to start of the I/O stream.
 *
 * @param self An I/O.
 *
 * @return The new offset (i.e. zero) or (off_t)-1 on a failure.
 */
static inline off_t gp_io_rewind(gp_io *self)
{
	return self->seek(self, 0, GP_SEEK_SET);
}

/**
 * @brief Reads bytes but does not remove then from I/O.
 *
 * @param self An I/O.
 * @param buf A buffer to read to.
 * @param size A size of the buffer.
 *
 * //TODO: fix up the semantics
 *
 * @return -1 on a failure.
 */
static inline off_t gp_io_peek(gp_io *self, void *buf, size_t size)
{
	off_t cur_off = gp_io_tell(self);

	if (gp_io_read(self, buf, size) != (ssize_t)size)
		return -1;

	return gp_io_seek(self, cur_off, GP_SEEK_SET);
}

/**
 * @brief Returns I/O stream size.
 *
 * @param self An I/O.
 *
 * @return A I/O size or (off_t)-1 in case that gp_io_seek(io, 0, SEEK_END) is
 *         not possible.
 */
off_t gp_io_size(gp_io *self);

/**
 * @brief Returns the size of the data from the current offset to the end.
 *
 * @param self An I/O.
 *
 * @return The size of the data that are left to be read or (off_t)-1 when
 *         the I/O cannot seek, i.e. the size is not known.
 */
off_t gp_io_size_rem(gp_io *self);

/**
 * @brief Fills whole buffer or returns error.
 *
 * This is a gp_io_read() call with retries that attempts to fill the buffer as
 * long as the underlying read returns any data. It will fail for example if we
 * request more data than there is in a file.
 *
 * @param self An I/O.
 * @param buf A buffer to read to.
 * @param size A size of the buffer.
 *
 * @return zero on success non-zero on failure.
 */
int gp_io_fill(gp_io *self, void *buf, size_t size);

/**
 * @brief Reads the whole I/O into a newly allocated buffer.
 *
 * Reads until the end of the I/O. The buffer is always terminated with a
 * zero byte, which is not counted in the length, so that a text can be
 * parsed as a string directly.
 *
 * If the I/O is seekable gp_io_size_rem() is used to allocate the buffer
 * once and to fail early when the input is longer than max_len.
 *
 * @param self An I/O.
 * @param max_len The largest length accepted, a longer input fails with
 *                EFBIG.
 * @param len Set to the length of the data on success.
 *
 * @return A buffer to be freed with free() or NULL on a failure with errno
 *         set.
 */
void *gp_io_read_all(gp_io *self, size_t max_len, size_t *len);

/**
 * @brief Writes whole buffer or retuns error.
 *
 * This is a gp_io_write() call with retries that attempts to write whole
 * buffer as long as the underlying write writes any data. It will fail for
 * example if we attempt to write any data into a file on a full filesystem.
 *
 * @param self An I/O.
 * @param buf A buffer to write to.
 * @param size A size of the buffer.
 *
 * @return Zero on succes non-zero on a failure.
 */
int gp_io_flush(gp_io *self, const void *buf, size_t size);

/**
 * @brief Mark operation.
 */
enum gp_io_mark_op {
	/** @brief Puts a mark into an I/O. */
	GP_IO_MARK,
	/** @brief Rewinds the I/O to a mark. */
	GP_IO_REWIND,
};

/**
 * @brief Marks a current position or returns to mark in I/O stream.
 *
 * Only one mark can be placed on an I/O, subsequent calls to gp_io_mark() with
 * GP_IO_MARK rewrite previous mark.
 *
 * @param self An I/O.
 * @param op An operation either GP_IO_MARK or GP_IO_REWIND.
 *
 * @return Zero on success, -1 on a failure.
 */
int gp_io_mark(gp_io *self, enum gp_io_mark_op op);

/**
 * @brief Printf like function.
 *
 * @param self An I/O.
 * @param fmt A printf()-like format.
 * @param ... A printf()-like parameters.
 *
 * @return Zero on success, non-zero on failure.
 */
int gp_io_printf(gp_io *self, const char *fmt, ...)
    GP_FMT_PRINTF(2, 3);

/**
 * @brief A file mode for gp_io_file().
 */
enum gp_io_file_mode {
	/** @brief Opens file read only. */
	GP_IO_RDONLY = 0x00,
	/** @brief Opens file write only and truncates it if it exists. */
	GP_IO_WRONLY = 0x01,
	/** @brief Opens a file read/write. */
	GP_IO_RDWR = 0x02,
};

/**
 * @brief Creates I/O from a file.
 *
 * The I/O is not buffered, calls to gp_io_read() and gp_io_write() are
 * directly translated into read() and write() calls.
 *
 * @param path A filesystem path.
 * @param mode Open the I/O read-only, write-only or read-write. Write-only I/O
 *             files are truncated.
 *
 * @return A newly allocated I/O or NULL on error and errno is set.
 */
gp_io *gp_io_file(const char *path, enum gp_io_file_mode mode);

/**
 * @brief Creates I/O from an open file descriptor.
 *
 * The I/O takes ownership of @p fd and gp_io_close() closes it, pass a dup()
 * to keep it. Unlike gp_io_file() a write-only I/O does not truncate.
 *
 * @param fd An open file descriptor.
 * @param mode Open the I/O read-only, write-only or read-write. Can only
 *             narrow what @p fd is already open for, asking for more fails
 *             with EACCES.
 *
 * @return A newly allocated I/O or NULL on error and errno is set.
 */
gp_io *gp_io_fd(int fd, enum gp_io_file_mode mode);

/**
 * @brief Creates a readable I/O from a memory buffer.
 *
 * @param buf A buffer with data.
 * @param size A size of the data buffer.
 * @param free A callback that is called with the buf pointer as a parameter on
 *             gp_io_close(). If no callback is needed NULL should be passed.
 *
 * @return A newly allocated and initialized I/O or NULL in a case of a allocation failure.
 */
gp_io *gp_io_mem(void *buf, size_t size, void (*free)(void *));

/**
 * @brief Create a read-only sub I/O from a readable I/O.
 *
 * The sub I/O starts at current offset in the parent I/O (which is also point
 * where gp_io_tell() for the new I/O will return zero) and continues for
 * up to size bytes in the parent I/O.
 *
 * WARNING: If you combine reading/writing in the Sub I/O and parent I/O the
 *          result is undefined.
 *
 * @param self A parent I/O.
 * @param size A size limit of the sub I/O.
 *
 * @return A newly allocated and initialized sub I/O or a NULL in a case of
 *         allocation failure.
 */
gp_io *gp_io_sub_io(gp_io *self, size_t size);

/**
 * @brief Creates a writeable buffered I/O on the top of the existing I/O.
 *
 * @param self A writeable I/O.
 * @param bsize A buffer size. Passing zero as bsize select default buffer
 *              size.
 *
 * @return A newly allocated I/O or NULL in a case of an allocation failure.
 */
gp_io *gp_io_wbuffer(gp_io *self, size_t bsize);

#endif /* LOADERS_GP_IO_H */
