// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <errno.h>
#include <string.h>

#include "../../config.h"

#ifdef HAVE_LIBARCHIVE
# include <archive.h>
# include <archive_entry.h>
#endif /* HAVE_LIBARCHIVE */

#include <utils/gp_vec.h>
#include <core/gp_common.h>
#include <core/gp_debug.h>

#include <loaders/gp_loader.h>
#include <loaders/gp_rar.h>

#ifdef HAVE_LIBARCHIVE

/*
 * How much of the start of an entry is kept in memory.
 *
 * Has to be large enough for the image headers, so that we can seek back to the
 * start of an image after its header has been parsed. JPEG headers may include
 * a few 64kB segments with Exif and ICC profile.
 */
#define ENTRY_HEAD_SIZE (256 * 1024)

struct rar_priv {
	gp_io *io;
	struct archive *a;
	/* Current position in the container, counts only images */
	size_t pos;
	/*
	 * Indexes of the archive entries to start looking for an image at for
	 * each known position. Entries that can't be loaded are skipped.
	 */
	size_t *entries;

	/* Index of the entry that is being loaded */
	size_t cur_entry;
	/* Number of entry headers read from the archive */
	size_t a_pos;
	/* Set once there are no more entries in the archive */
	int a_eof;
	/* Set if data of the entry a_pos - 1 can be read from the archive */
	int entry_open;
	/* Offset in the entry data the archive is at */
	size_t entry_off;
	/* Entry size, SIZE_MAX if not known */
	size_t entry_size;
	/* Number of bytes stored in the head buffer */
	size_t head_len;

	char buf[1024];
	char head[ENTRY_HEAD_SIZE];
};

static ssize_t a_read(struct archive GP_UNUSED(*a),
                      void *ptr, const void **buf)
{
	struct rar_priv *priv = ptr;

        *buf = priv->buf;

	return gp_io_read(priv->io, priv->buf, sizeof(priv->buf));
}

static off_t a_seek(struct archive GP_UNUSED(*a),
                    void *ptr, off_t offset, int whence)
{
	struct rar_priv *priv = ptr;

	return gp_io_seek(priv->io, offset, whence);
}

static struct archive *new_archive(struct rar_priv *priv)
{
	struct archive *a;

	a = archive_read_new();
	if (!a) {
		GP_DEBUG(1, "archive_read_new() failed");
		return NULL;
	}

	archive_read_support_format_rar(a);
	archive_read_support_format_rar5(a);
	archive_read_set_read_callback(a, a_read);
	archive_read_set_seek_callback(a, a_seek);
	archive_read_set_callback_data(a, priv);

	archive_read_open1(a);

	return a;
}

gp_container *gp_init_rar(gp_io *io)
{
	struct rar_priv *priv;
	gp_container *ret;

	ret = malloc(sizeof(gp_container) + sizeof(struct rar_priv));
	if (!ret) {
		errno = ENOMEM;
		return NULL;
	}

	priv = GP_CONTAINER_PRIV(ret);

	priv->pos = 0;
	priv->a_pos = 0;
	priv->a_eof = 0;
	priv->entry_open = 0;
	priv->io = io;
	priv->entries = gp_vec_new(1, sizeof(size_t));

	if (!priv->entries) {
		free(ret);
		errno = ENOMEM;
		return NULL;
	}

	priv->a = new_archive(priv);

	if (!priv->a) {
		gp_vec_free(priv->entries);
		free(ret);
		errno = ENOMEM;
		return NULL;
	}

	ret->ops = &gp_rar_ops;
	ret->cur_img = 0;

	return ret;
}

gp_container *gp_open_rar(const char *path)
{
	gp_container *ret;
	gp_io *io;

	io = gp_io_file(path, GP_IO_RDONLY);
	if (!io)
		return NULL;

	ret = gp_init_rar(io);
	if (!ret) {
		int err = errno;
		gp_io_close(io);
		errno = err;
		return NULL;
	}

	return ret;
}

static int rar_reopen(struct rar_priv *priv)
{
	struct archive *a;

	GP_DEBUG(1, "Reopening RAR archive");

	if (gp_io_rewind(priv->io))
		return errno;

	a = new_archive(priv);
	if (!a)
		return ENOMEM;

	archive_read_free(priv->a);

	priv->a = a;
	priv->a_pos = 0;
	priv->a_eof = 0;
	priv->entry_open = 0;

	return 0;
}

static int rar_next_header(struct rar_priv *priv)
{
	struct archive_entry *a_entry;
	int ret;

	priv->entry_open = 0;

	if (priv->a_eof)
		return ENOENT;

	ret = archive_read_next_header(priv->a, &a_entry);
	if (ret == ARCHIVE_EOF) {
		GP_DEBUG(1, "No more entries in the archive");
		priv->a_eof = 1;
		return ENOENT;
	}

	if (ret != ARCHIVE_OK) {
		GP_DEBUG(1, "libarchive: %s", archive_error_string(priv->a));
		return EIO;
	}

	GP_DEBUG(1, "Entry %zu '%s'", priv->a_pos, archive_entry_pathname(a_entry));

	priv->a_pos++;
	priv->entry_open = 1;
	priv->entry_off = 0;
	priv->head_len = 0;

	if (archive_entry_size_is_set(a_entry))
		priv->entry_size = archive_entry_size(a_entry);
	else
		priv->entry_size = SIZE_MAX;

	return 0;
}

static int rar_move_forward(struct rar_priv *priv, size_t where)
{
	int ret;

	while (priv->a_pos < where) {
		ret = rar_next_header(priv);
		if (ret)
			return ret;
	}

	return 0;
}

/*
 * Makes sure that the current entry is open.
 *
 * If it's already open, e.g. because only the image header was loaded, there is
 * nothing to do.
 */
static int rar_open_entry(struct rar_priv *priv)
{
	int ret;

	if (priv->entry_open && priv->a_pos == priv->cur_entry + 1)
		return 0;

	if (priv->a_pos > priv->cur_entry) {
		ret = rar_reopen(priv);
		if (ret)
			return ret;
	}

	return rar_move_forward(priv, priv->cur_entry + 1);
}

struct entry_io {
	gp_io io;
	struct rar_priv *priv;
	size_t pos;
};

/*
 * Reads entry data from the archive, the start of the entry is stored into the
 * head buffer as well.
 */
static ssize_t entry_read_data(struct rar_priv *priv, void *buf, size_t size)
{
	ssize_t ret;
	int in_head = priv->entry_off == priv->head_len &&
	              priv->head_len < ENTRY_HEAD_SIZE;

	/* Do not read past the head so that we don't have to reopen the archive */
	if (in_head)
		size = GP_MIN(size, ENTRY_HEAD_SIZE - priv->head_len);

	ret = archive_read_data(priv->a, buf, size);
	if (ret < 0) {
		GP_DEBUG(1, "libarchive read: %s", archive_error_string(priv->a));
		/* The archive can't be used after a fatal error */
		priv->entry_open = 0;
		errno = EIO;
		return -1;
	}

	if (in_head) {
		memcpy(priv->head + priv->head_len, buf, ret);
		priv->head_len += ret;
	}

	priv->entry_off += ret;

	return ret;
}

/*
 * Moves the archive to an offset in the current entry.
 *
 * Returns 0 on success, 1 if the offset is after the end of the entry and -1 on
 * a failure.
 */
static int entry_move_to(struct rar_priv *priv, size_t off)
{
	char buf[1024];
	ssize_t ret;

	if (priv->entry_open && off == priv->entry_off)
		return 0;

	if (!priv->entry_open || off < priv->entry_off) {
		/* Implemented only for stored entries in the older format */
		if (priv->entry_open &&
		    archive_seek_data(priv->a, off, SEEK_SET) == (la_int64_t)off) {
			priv->entry_off = off;
			return 0;
		}

		priv->entry_open = 0;

		ret = rar_open_entry(priv);
		if (ret) {
			errno = ret;
			return -1;
		}
	}

	while (priv->entry_off < off) {
		ret = entry_read_data(priv, buf, GP_MIN(sizeof(buf), off - priv->entry_off));
		if (ret < 0)
			return -1;

		if (!ret)
			return 1;
	}

	return 0;
}

static ssize_t entry_read(gp_io *self, void *buf, size_t size)
{
	struct entry_io *eio = GP_CONTAINER_OF(self, struct entry_io, io);
	struct rar_priv *priv = eio->priv;
	ssize_t ret;

	if (eio->pos < priv->head_len) {
		ret = GP_MIN(size, priv->head_len - eio->pos);
		memcpy(buf, priv->head + eio->pos, ret);
		eio->pos += ret;
		return ret;
	}

	ret = entry_move_to(priv, eio->pos);
	if (ret)
		return ret < 0 ? -1 : 0;

	ret = entry_read_data(priv, buf, size);
	if (ret > 0)
		eio->pos += ret;

	return ret;
}

/*
 * Only sets the position, the archive is moved once the data are needed.
 */
static off_t entry_seek(gp_io *self, off_t off, enum gp_seek_whence whence)
{
	struct entry_io *eio = GP_CONTAINER_OF(self, struct entry_io, io);

	if (whence == GP_SEEK_END && eio->priv->entry_size == SIZE_MAX) {
		GP_DEBUG(1, "Entry size not known");
		errno = ENOSYS;
		return (off_t)-1;
	}

	if (gp_seek_off(off, whence, &eio->pos, eio->priv->entry_size)) {
		GP_DEBUG(1, "Attempt to seek outside of entry");
		errno = EINVAL;
		return (off_t)-1;
	}

	return eio->pos;
}

static int load_entry(struct rar_priv *priv, gp_pixmap **img,
                      gp_image_info *image_info, gp_progress_cb *callback)
{
	struct entry_io eio = {
		.io = {
			.read = entry_read,
			.seek = entry_seek
		},
		.priv = priv,
	};

	return gp_read_image_ex(&eio.io, img, image_info, callback);
}

/*
 * Called when image at the current position was loaded from the current entry.
 */
static int record_entry(struct rar_priv *priv)
{
	size_t next = priv->pos + 1;

	priv->entries[priv->pos] = priv->cur_entry;

	if (next < gp_vec_len(priv->entries)) {
		if (priv->entries[next] > priv->cur_entry)
			return 0;

		/* We had to skip more entries than expected */
		gp_vec_truncate(priv->entries, next);
	}

	return !GP_VEC_APPEND(priv->entries, priv->cur_entry + 1);
}

/*
 * Loads image at the current position, entries that are not images or fail to
 * load are skipped.
 *
 * If there are no more images in the archive errno is set to 0.
 */
static int load_cur(gp_container *self, gp_pixmap **img,
                    gp_image_info *image_info, gp_progress_cb *callback)
{
	struct rar_priv *priv = GP_CONTAINER_PRIV(self);
	int ret;

	if (img)
		*img = NULL;

	for (priv->cur_entry = priv->entries[priv->pos];; priv->cur_entry++) {
		ret = rar_open_entry(priv);
		if (ret) {
			errno = ret == ENOENT ? 0 : ret;
			return 1;
		}

		if (!load_entry(priv, img, image_info, callback))
			break;

		if (errno == ECANCELED)
			return 1;

		GP_DEBUG(1, "Skipping entry %zu", priv->cur_entry);
	}

	if (record_entry(priv))
		GP_WARN("Failed to grow entries vector");

	return 0;
}

/*
 * If the position is before the entry the archive is at the archive is reopened
 * only if the entry data are needed.
 */
static int rar_seek_to(gp_container *self, size_t where)
{
	struct rar_priv *priv = GP_CONTAINER_PRIV(self);
	size_t next;
	int ret;

	/* We do not know which entries are images until we load them */
	while (gp_vec_len(priv->entries) <= where) {
		next = *GP_VEC_LAST(priv->entries) + 1;

		ret = rar_move_forward(priv, next);
		if (ret)
			return ret;

		if (!GP_VEC_APPEND(priv->entries, next))
			return ENOMEM;
	}

	priv->pos = where;
	self->cur_img = where;

	return 0;
}

static int rar_seek(gp_container *self, ssize_t offset,
                    enum gp_seek_whence whence)
{
	struct rar_priv *priv = GP_CONTAINER_PRIV(self);

	switch (whence) {
	case GP_SEEK_CUR:
		if (offset < 0 && priv->pos < (size_t)-offset) {
			GP_WARN("Attempt to seek before archive beginning!");
			return EINVAL;
		}

		return rar_seek_to(self, priv->pos + offset);
	break;
	case GP_SEEK_SET:
		if (offset < 0) {
			GP_WARN("Attempt to seek before archive beginning!");
			return EINVAL;
		}

		return rar_seek_to(self, offset);
	break;
	default:
		return ENOSYS;
	}
}

static gp_pixmap *rar_load_next(gp_container *self, gp_progress_cb *callback)
{
	struct rar_priv *priv = GP_CONTAINER_PRIV(self);
	gp_pixmap *img = NULL;

	if (load_cur(self, &img, NULL, callback))
		return NULL;

	self->cur_img = ++priv->pos;

	return img;
}

static void rar_close(gp_container *self)
{
	struct rar_priv *priv = GP_CONTAINER_PRIV(self);

	archive_read_free(priv->a);
	gp_vec_free(priv->entries);
	gp_io_close(priv->io);
	free(self);
}

#else

gp_container *gp_open_rar(const char GP_UNUSED(*path))
{
	GP_FATAL("libarchive support not compiled in");
	errno = ENOSYS;
	return NULL;
}

gp_container *gp_init_rar(gp_io GP_UNUSED(*io))
{
	GP_FATAL("libarchive support not compiled in");
	errno = ENOSYS;
	return NULL;
}

#endif /* HAVE_LIBARCHIVE */

int gp_match_rar(const void *buf)
{
	return !memcmp("Rar!\x1a\x07\x00", buf, 7) |
	       !memcmp("Rar!\x1a\x07\x01\x00", buf, 8);
}

const gp_container_ops gp_rar_ops = {
#ifdef HAVE_LIBARCHIVE
	.load_next = rar_load_next,
	.load_ex = load_cur,
	.close = rar_close,
	.seek = rar_seek,
#endif /* HAVE_LIBARCHIVE */
	.init = gp_init_rar,
	.match = gp_match_rar,
	.fmt_name = "RAR",
	.extensions = {"rar", "cbr", NULL}
};

