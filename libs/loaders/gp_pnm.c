// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2026 Cyril Hrubis <metan@ucw.cz>
 */

/*

  PNM portable bitmap header
  --------------------------

  Format:

  a magic number value of 'P' and one of
   '1' - PBM Bitmap ASCII
   '2' - PGM Gray   ASCII
   '3' - PPM RGB    ASCII
   '4' - PBM Bitmap Binary
   '5' - PGM Gray   Binary
   '6' - PPM RGB    Binary
  whitespace (blanks, TABs, CRs, LFs).
  ascii width
  whitespace
  ascii height
  whitespace
  maximal value (interval is 0 ... max) (not applicable for PBM)
  width * height ascii or binary values

  lines starting with '#' are comments to the end of line

 */

#include <stdio.h>
#include <stdint.h>
#include <inttypes.h>
#include <errno.h>
#include <ctype.h>

#include <string.h>

#include <core/gp_debug.h>
#include "core/gp_pixmap.h"
#include <core/gp_get_put_pixel.h>

#include <loaders/gp_line_convert.h>
#include <loaders/gp_loaders.gen.h>

struct pnm_header {
	char magic;
	uint32_t w;
	uint32_t h;
	uint32_t depth;
};

static char *pnm_names[] = {
	"ASCII encoded PBM",
	"ASCII encoded PGM",
	"ASCII encoded PPM",
	"Binary encoded PBM",
	"Binary encoded PGM",
	"Binary encoded PPM",
};

static const char *pnm_magic_name(char magic)
{
	return pnm_names[magic - '1'];
}

/*
 * P1 == ascii
 * P4 == rawbits
 */
static int is_bitmap(char magic)
{
	return magic == '1' || magic == '4';
}

int gp_match_pbm(const void *buf)
{
	const char *b = buf;

	return b[0] == 'P' && is_bitmap(b[1]);
}

/*
 * P2 == ascii
 * P5 == rawbits
 */
static int is_graymap(char magic)
{
	return magic == '2' || magic == '5';
}

int gp_match_pgm(const void *buf)
{
	const char *b = buf;

	return b[0] == 'P' && is_graymap(b[1]);
}

/*
 * P3 == ascii
 * P6 == rawbits
 */
static int is_pixmap(char magic)
{
	return magic == '3' || magic == '6';
}

int gp_match_ppm(const void *buf)
{
	const char *b = buf;

	return b[0] == 'P' && is_pixmap(b[1]);
}

static int magic_is_valid(char magic)
{
	switch (magic) {
	case '1' ... '9':
		return 1;
	default:
		return 0;
	}
}

int gp_match_pnm(const void *buf)
{
	const char *b = buf;

	return b[0] == 'P' && magic_is_valid(b[1]);
}

/*
 * Header parser
 */
enum state {
	S_START,
	S_COMMENT,
	S_INT,
};

#define PNM_BUF_SIZE 16384

/*
 * Simple buffer implementation on the top of the gp_io_block reader, the data
 * are parsed in place for I/Os that have blocks.
 */
struct buf {
	const uint8_t *pos;
	const uint8_t *end;
	gp_io_block blk;
	unsigned int skipped;
	unsigned int clamped;
};

static int buf_init(struct buf *buf, gp_io *io)
{
	*buf = (struct buf) {};

	return gp_io_block_init(&buf->blk, io, PNM_BUF_SIZE);
}

static int getb(struct buf *buf)
{
	const void *block;
	ssize_t ret;

	if (buf->pos < buf->end)
		return *buf->pos++;

	ret = gp_io_block_next(&buf->blk, &block, SIZE_MAX);

	if (ret <= 0)
		return EOF;

	buf->pos = block;
	buf->end = buf->pos + ret;

	return *buf->pos++;
}

/* Returns the last byte returned by getb() back to the buffer */
static void ungetb(struct buf *buf)
{
	buf->pos--;
}

static int fillb(struct buf *buf, void *ptr, size_t size)
{
	size_t buffered = buf->end - buf->pos;

	if (buffered) {
		size_t to_copy = GP_MIN(buffered, size);
		memcpy(ptr, buf->pos, to_copy);
		buf->pos += to_copy;
	}

	if (size > buffered) {
		return gp_io_fill(buf->blk.io, (char*)ptr + buffered,
		                 size - buffered);
	}

	return 0;
}

/*
 * Returns the data that were read into the buffer but not consumed to the I/O
 * so that the I/O ends up right after the image.
 */
static void buf_exit(struct buf *buf)
{
	size_t buffered = buf->end - buf->pos;
	int err = errno;

	if (buffered && gp_io_seek(buf->blk.io, -(off_t)buffered, GP_SEEK_CUR) == (off_t)-1)
		GP_DEBUG(1, "Failed to seek back by %zu", buffered);

	gp_io_block_exit(&buf->blk);

	errno = err;
}

static void skip_invalid(struct buf *buf, int c)
{
	if (buf->skipped++ < 10) {
		GP_WARN("Ignoring unexpected character 0x%02x (%c)",
		        c, isprint(c) ? c : ' ');
	}
}

static int clamp_value(struct buf *buf, int val, int max, const char *what)
{
	if (val <= max)
		return val;

	if (buf->clamped++ < 10) {
		GP_WARN("%s value %i too large, clamping it and any further ones to %i",
		        what, val, max);
	}

	return max;
}

static int load_header(struct buf *buf, struct pnm_header *header)
{
	int h1, h2, c, state = S_START, val = 0, i = 0, err;

	h1 = getb(buf);
	h2 = getb(buf);

	if (h1 == EOF || h2 == EOF) {
		GP_DEBUG(1, "Failed to read header");
		return EIO;
	}

	if (h1 != 'P' || !magic_is_valid(h2)) {
		GP_DEBUG(1, "Invalid magic 0x%02x 0x%02x (%c %c)",
		         h1, h2, isprint(h1) ? h1 : ' ', isprint(h2) ? h2 : ' ');
		return EINVAL;
	}

	header->magic = h2;
	header->depth = 1;
	header->h = 0;
	header->w = 0;

	for (;;) {
		c = getb(buf);

		if (c == EOF) {
			err = EIO;
			goto err;
		}

		switch (state) {
		case S_START:
			switch (c) {
			case '#':
				state = S_COMMENT;
			break;
			case '0' ... '9':
				val = c - '0';
				state = S_INT;
			break;
			case '\n':
			case '\t':
			case ' ':
			case '\r':
			break;
			default:
				skip_invalid(buf, c);
			}
		break;
		case S_COMMENT:
			if (c == '\n')
				state = S_START;
		break;
		case S_INT:
			switch (c) {
			case '0' ... '9':
				val *= 10;
				val += c - '0';
			break;
			default:
				switch (i++) {
				case 0:
					header->w = val;
				break;
				case 1:
					header->h = val;
					if (is_bitmap(header->magic))
						goto out;
				break;
				case 2:
					header->depth = val;
					goto out;
				}
				ungetb(buf);
				state = S_START;
			break;
			}
		break;
		}
	}

out:
	GP_DEBUG(1, "Have header P%c (%s) %"PRIu32"x%"PRIu32" depth=%"PRIu32,
	         header->magic, pnm_magic_name(header->magic),
		 header->w, header->h, header->depth);

	if (!header->w || !header->h) {
		GP_DEBUG(1, "Invalid image size");
		return EINVAL;
	}

	return 0;
err:
	GP_DEBUG(1, "Unexpected end of file when reading header");
	return err;
}

/*
 * ASCII data parser
 */
static int get_ascii_int(struct buf *buf, int *val)
{
	int c, in_number = 0;
	*val = 0;

	for (;;) {
		c = getb(buf);

		switch (c) {
		case EOF:
			if (!in_number) {
				GP_DEBUG(1, "Unexpected end of file");
				return EIO;
			}

			return 0;
		case '0' ... '9':
			*val *= 10;
			*val += c - '0';
			in_number = 1;
		break;
		case '\n':
		case '\t':
		case ' ':
		case '\r':
			if (in_number)
				return 0;
		break;
		default:
			if (in_number)
				return 0;
			else
				skip_invalid(buf, c);
		}
	}
}

/*
 * Five times faster than printf("%u", byte)
 */
static inline int write_ascii_byte(gp_io *io, uint8_t byte)
{
	if (byte >= 100)
		gp_io_putb(io, '0' + byte/100);

	if (byte >= 10)
		gp_io_putb(io, '0' + (byte%100)/10);

	gp_io_putb(io, '0' + (byte%10));

	return gp_io_putb(io, ' ');
}

/*
 * The PBM ASCII has the values inverted
 */
static int load_ascii_g1_inv(struct buf *buf, gp_pixmap *pixmap,
                             gp_progress_cb *cb)
{
	uint32_t x, y;
	int val, err;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x++) {

			if ((err = get_ascii_int(buf, &val)))
				return err;

			gp_putpixel_raw_1BPP(pixmap, x, y, !val);
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_raw_g1_inv(struct buf *buf, gp_pixmap *pixmap,
                           gp_progress_cb *cb)
{
	uint32_t x, y;
	uint8_t *addr;
	int val;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x+=8) {

			if ((val = getb(buf)) == EOF)
				return EIO;

			addr = GP_PIXEL_ADDR(pixmap, x, y);
			*addr = ~val;
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_ascii_g1(struct buf *buf, gp_pixmap *pixmap,
                         gp_progress_cb *cb)
{
	uint32_t x, y;
	int val, err;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x++) {

			if ((err = get_ascii_int(buf, &val)))
				return err;

			val = clamp_value(buf, val, 1, "1BPP");

			gp_putpixel_raw_1BPP(pixmap, x, y, val);
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_ascii_g2(struct buf *buf, gp_pixmap *pixmap,
                         gp_progress_cb *cb)
{
	uint32_t x, y;
	int val, err;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x++) {

			if ((err = get_ascii_int(buf, &val)))
				return err;

			val = clamp_value(buf, val, 3, "2BPP");

			gp_putpixel_raw_2BPP(pixmap, x, y, val);
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_ascii_g4(struct buf *buf, gp_pixmap *pixmap,
                         gp_progress_cb *cb)
{
	uint32_t x, y;
	int val, err;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x++) {

			if ((err = get_ascii_int(buf, &val)))
				return err;

			val = clamp_value(buf, val, 15, "4BPP");

			gp_putpixel_raw_4BPP(pixmap, x, y, val);
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_ascii_g8(struct buf *buf, gp_pixmap *pixmap,
                         gp_progress_cb *cb)
{
	uint32_t x, y;
	int val, err;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x++) {

			if ((err = get_ascii_int(buf, &val)))
				return err;

			val = clamp_value(buf, val, 255, "8BPP");

			gp_putpixel_raw_8BPP(pixmap, x, y, val);
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_bin_g8(struct buf *buf, gp_pixmap *pixmap,
                       gp_progress_cb *cb)
{
	uint32_t y;

	for (y = 0; y < pixmap->h; y++) {
		uint8_t *addr = GP_PIXEL_ADDR(pixmap, 0, y);

		if (fillb(buf, addr, pixmap->w))
			return errno;

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_ascii_rgb888(struct buf *buf, gp_pixmap *pixmap,
                             gp_progress_cb *cb)
{
	uint32_t x, y;
	int r, g, b, err;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x++) {

			if ((err = get_ascii_int(buf, &r)))
				return err;

			r = clamp_value(buf, r, 255, "R");

			if ((err = get_ascii_int(buf, &g)))
				return err;

			g = clamp_value(buf, g, 255, "G");

			if ((err = get_ascii_int(buf, &b)))
				return err;

			b = clamp_value(buf, b, 255, "B");

			gp_putpixel_raw_24BPP(pixmap, x, y,
			                      GP_PIXEL_CREATE_RGB888(r, g, b));
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int load_bin_rgb888(struct buf *buf, gp_pixmap *pixmap,
                           gp_progress_cb *cb)
{
	uint32_t y, x;

	for (y = 0; y < pixmap->h; y++) {
		uint8_t *addr = GP_PIXEL_ADDR(pixmap, 0, y);

		if (fillb(buf, addr, pixmap->w * 3))
			return errno;

		for (x = 0; x < pixmap->w; x++)
			GP_SWAP(addr[3*x], addr[3*x + 2]);

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int save_ascii(gp_io *io, const gp_pixmap *pixmap,
                      gp_progress_cb *cb, int inv)
{
	uint32_t x, y;
	int err;

	for (y = 0; y < pixmap->h; y++) {
		for (x = 0; x < pixmap->w; x++) {
			int val = gp_getpixel_raw(pixmap, x, y);

			if (inv)
				val = !val;

			if (write_ascii_byte(io, val)) {
				err = errno;
				GP_DEBUG(1, "Failed to write data");
				return err;
			}

		}
		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}

		if (gp_io_putb(io, '\n'))
			return errno;
	}

	gp_progress_cb_done(cb);
	return 0;
}

static int read_bitmap(struct buf *buf, struct pnm_header *header,
                       gp_pixmap **img, gp_progress_cb *callback)
{
	gp_pixmap *ret;
	int err;

	if (!is_bitmap(header->magic)) {
		GP_DEBUG(1, "Invalid Bitmap magic P%c", header->magic);
		err = EINVAL;
		goto err0;
	}

	ret = gp_pixmap_alloc(header->w, header->h, GP_PIXEL_G1);

	if (!ret) {
		err = ENOMEM;
		goto err1;
	}

	if (header->magic == '1')
		err = load_ascii_g1_inv(buf, ret, callback);
	else
		err = load_raw_g1_inv(buf, ret, callback);

	if (err)
		goto err1;

	*img = ret;
	return 0;
err1:
	gp_pixmap_free(ret);
err0:
	errno = err;
	return 1;
}

static void fill_meta_data(struct pnm_header *header, gp_image_info *image_info)
{
	gp_storage *storage = gp_image_info_meta_data(image_info);

	gp_storage_add_int(storage, NULL, "Depth", header->depth);
	gp_storage_add_string(storage, NULL, "Format", pnm_magic_name(header->magic));
}

static gp_pixel depth_to_pixel(int depth)
{
	switch (depth) {
	case 1:
		return GP_PIXEL_G1;
	case 3:
		return GP_PIXEL_G2;
	case 15:
		return GP_PIXEL_G4;
	case 255:
		return GP_PIXEL_G8;
	default:
		return GP_PIXEL_UNKNOWN;
	}
}

static gp_pixel_type pnm_header_ptype(struct pnm_header *header)
{
	if (is_bitmap(header->magic))
		return GP_PIXEL_G1;
	if (is_graymap(header->magic))
		return depth_to_pixel(header->depth);
	if (is_pixmap(header->magic))
		return GP_PIXEL_RGB888;
	return GP_PIXEL_UNKNOWN;
}

typedef int (*read_data_fn)(struct buf *buf, struct pnm_header *header,
                            gp_pixmap **img, gp_progress_cb *callback);

static int read_pnm(gp_io *io, gp_pixmap **img, gp_image_info *image_info,
                    gp_progress_cb *callback, read_data_fn read_data)
{
	struct pnm_header header;
	struct buf buf;
	int err, ret = 0;

	if (buf_init(&buf, io))
		return 1;

	gp_image_info_clear(image_info);

	err = load_header(&buf, &header);
	if (err) {
		errno = err;
		ret = 1;
		goto exit;
	}

	gp_image_info_fill(image_info, header.w, header.h, pnm_header_ptype(&header));
	fill_meta_data(&header, image_info);

	if (img)
		ret = read_data(&buf, &header, img, callback);
exit:
	buf_exit(&buf);
	return ret;
}

int gp_read_pbm_ex(gp_io *io, gp_pixmap **img, gp_image_info *image_info,
                 gp_progress_cb *callback)
{
	return read_pnm(io, img, image_info, callback, read_bitmap);
}

static gp_pixel_type pbm_save_pixels[] = {
	GP_PIXEL_G1,
	GP_PIXEL_UNKNOWN,
};

int gp_write_pbm(const gp_pixmap *src, gp_io *io,
                gp_progress_cb *callback)
{
	gp_io *bio;
	int err;

	GP_DEBUG(1, "Writing PBM into I/O (%p)", io);

	if (src->pixel_type != GP_PIXEL_G1 &&
	    !gp_line_convertible(src->pixel_type, pbm_save_pixels)) {
		GP_DEBUG(1, "Invalid pixel type '%s'",
		         gp_pixel_type_name(src->pixel_type));
		errno = EINVAL;
		return 1;
	}

	bio = gp_io_wbuffer(io, 0);
	if (!bio)
		return 1;

	if (gp_io_printf(io, "P1\n%u %u\n",
	            (unsigned int) src->w, (unsigned int) src->h)) {
		err = errno;
		goto err;
	}

	if ((err = save_ascii(bio, src, callback, 1)))
		goto err;

	return gp_io_close(bio);
err:
	gp_io_close(bio);
	errno = err;
	return 1;
}

static int load_ascii_graymap(struct buf *buf, struct pnm_header *header,
                              gp_pixmap *ret, gp_progress_cb *callback)
{
	int err = ENOSYS;

	switch (header->depth) {
	case 1:
		err = load_ascii_g1(buf, ret, callback);
	break;
	case 3:
		err = load_ascii_g2(buf, ret, callback);
	break;
	case 15:
		err = load_ascii_g4(buf, ret, callback);
	break;
	case 255:
		err = load_ascii_g8(buf, ret, callback);
	break;
	}

	return err;
}

static int load_bin_graymap(struct buf *buf, struct pnm_header *header,
                            gp_pixmap *ret, gp_progress_cb *callback)
{
	int err = ENOSYS;

	switch (header->depth) {
	case 255:
		err = load_bin_g8(buf, ret, callback);
	break;
	}

	return err;
}

static int read_graymap(struct buf *buf, struct pnm_header *header,
                        gp_pixmap **img, gp_progress_cb *callback)
{
	gp_pixmap *ret;
	gp_pixel_type pixel_type;
	int err;

	if (!is_graymap(header->magic)) {
		GP_DEBUG(1, "Invalid graymap magic P%c", header->magic);
		err = EINVAL;
		goto err0;
	}

	if ((pixel_type = depth_to_pixel(header->depth)) == GP_PIXEL_UNKNOWN) {
		GP_DEBUG(1, "Invalid number of grays %u", header->depth);
		err = EINVAL;
		goto err0;
	}

	ret = gp_pixmap_alloc(header->w, header->h, pixel_type);

	if (ret == NULL) {
		err = ENOMEM;
		goto err1;
	}

	if (pixel_type != GP_PIXEL_G1)
		gp_pixmap_srgb_set(ret);

	if (header->magic == '5')
		err = load_bin_graymap(buf, header, ret, callback);
	else
		err = load_ascii_graymap(buf, header, ret, callback);

	if (err)
		goto err1;

	*img = ret;
	return 0;
err1:
	gp_pixmap_free(ret);
err0:
	errno = err;
	return 1;
}

int gp_read_pgm_ex(gp_io *io, gp_pixmap **img, gp_image_info *image_info,
                 gp_progress_cb *callback)
{
	return read_pnm(io, img, image_info, callback, read_graymap);
}

static int pixel_to_depth(gp_pixel pixel)
{
	switch (pixel) {
	case GP_PIXEL_G1:
		return 1;
	case GP_PIXEL_G2:
		return 3;
	case GP_PIXEL_G4:
		return 15;
	case GP_PIXEL_G8:
		return 255;
	default:
		return -1;
	}
}

static gp_pixel_type pgm_save_pixels[] = {
	GP_PIXEL_G1,
	GP_PIXEL_G2,
	GP_PIXEL_G4,
	GP_PIXEL_G8,
	GP_PIXEL_UNKNOWN,
};

int gp_write_pgm(const gp_pixmap *src, gp_io *io,
                gp_progress_cb *callback)
{
	int err, depth;
	gp_io *bio;

	GP_DEBUG(1, "Writing PGM to I/O (%p)", io);
	depth = pixel_to_depth(src->pixel_type);

	if (depth == -1 && gp_line_convertible(src->pixel_type, pgm_save_pixels)) {
		depth = (1<<gp_pixel_size(src->pixel_type)) - 1;
	}

	if (depth == -1) {
		GP_DEBUG(1, "Invalid pixel type '%s'",
		         gp_pixel_type_name(src->pixel_type));
		errno = EINVAL;
		return 1;
	}

	bio = gp_io_wbuffer(io, 0);
	if (!bio)
		return 1;

	if (gp_io_printf(io, "P2\n%u %u\n%u\n",
	            (unsigned int) src->w, (unsigned int) src->h, depth)) {
		err = errno;
		goto err;
	}

	if ((err = save_ascii(bio, src, callback, 0)))
		goto err;

	return gp_io_close(bio);
err:
	gp_io_close(bio);
	errno = err;
	return 1;
}

static int read_pixmap(struct buf *buf, struct pnm_header *header,
                       gp_pixmap **img, gp_progress_cb *callback)
{
	gp_pixmap *ret;
	int err = 0;

	if (!is_pixmap(header->magic)) {
		GP_DEBUG(1, "Invalid Pixmap magic P%c", header->magic);
		err = EINVAL;
		goto err0;
	}

	if (header->depth != 255) {
		GP_DEBUG(1, "Unsupported depth %"PRIu32, header->depth);
		err = ENOSYS;
		goto err0;
	}

	ret = gp_pixmap_alloc(header->w, header->h, GP_PIXEL_RGB888);

	if (ret == NULL) {
		err = ENOMEM;
		goto err0;
	}

	gp_pixmap_srgb_set(ret);

	switch (header->magic) {
	case '3':
		err = load_ascii_rgb888(buf, ret, callback);
	break;
	case '6':
		err = load_bin_rgb888(buf, ret, callback);
	break;
	}

	if (err)
		goto err1;

	*img = ret;
	return 0;
err1:
	gp_pixmap_free(ret);
err0:
	errno = err;
	return 1;
}

int gp_read_ppm_ex(gp_io *io, gp_pixmap **img, gp_image_info *image_info,
                 gp_progress_cb *callback)
{
	return read_pnm(io, img, image_info, callback, read_pixmap);
}

static int write_binary_ppm(FILE *f, gp_pixmap *src)
{
	uint32_t x, y;

	for (y = 0; y < src->h; y++)
		for (x = 0; x < src->w; x++) {
			gp_pixel pix = gp_getpixel_raw_24BPP(src, x, y);

			uint8_t buf[3] = {GP_PIXEL_GET_R_RGB888(pix),
			                  GP_PIXEL_GET_G_RGB888(pix),
			                  GP_PIXEL_GET_B_RGB888(pix)};

			if (fwrite(buf, 3, 1, f) < 1)
				return 1;
		}

	return 0;
}

static int save_ascii_rgb888(gp_io *io, const gp_pixmap *pixmap,
                             gp_line_convert convert, gp_progress_cb *cb)
{
	uint32_t x, y;
	int ret = 0;
	uint8_t buf[3 * pixmap->w], *addr;

	for (y = 0; y < pixmap->h; y++) {

		addr = GP_PIXEL_ADDR(pixmap, 0, y);

		if (convert) {
			convert(addr, buf, pixmap->w);
			addr = buf;
		}

		for (x = 0; x < pixmap->w; x++) {
			ret |= write_ascii_byte(io, addr[2]);
			ret |= write_ascii_byte(io, addr[1]);
			ret |= write_ascii_byte(io, addr[0]);

			if (ret)
				return errno;

			addr+=3;
		}

		if (gp_progress_cb_report(cb, y, pixmap->h, pixmap->w)) {
			GP_DEBUG(1, "Operation aborted");
			return ECANCELED;
		}

		if (gp_io_putb(io, '\n'))
			return errno;
	}

	gp_progress_cb_done(cb);
	return 0;
}

static gp_pixel_type ppm_save_pixels[] = {
	GP_PIXEL_RGB888,
	GP_PIXEL_UNKNOWN,
};

int gp_write_ppm(const gp_pixmap *src, gp_io *io,
                gp_progress_cb *callback)
{
	gp_pixel out_pix;
	gp_line_convert convert;
	gp_io *bio;
	int err = 0;

	GP_DEBUG(1, "Writing PPM into I/O (%p)", io);

	out_pix = gp_line_convertible(src->pixel_type, ppm_save_pixels);
	if (out_pix == GP_PIXEL_UNKNOWN) {
		GP_DEBUG(1, "Invalid pixel type '%s'",
		         gp_pixel_type_name(src->pixel_type));
		errno = EINVAL;
		return 1;
	}

	bio = gp_io_wbuffer(io, 0);
	if (!bio)
		return 1;

	if (gp_io_printf(io, "P3\n%u %u\n255\n",
	            (unsigned int) src->w, (unsigned int) src->h)) {
		err = errno;
		goto err;
	}

	convert = gp_line_convert_get(src->pixel_type, out_pix);

	if ((err = save_ascii_rgb888(bio, src, convert, callback)))
		goto err;

	return gp_io_close(bio);
err:
	gp_io_close(bio);
	errno = err;
	return 1;
}

static int read_any(struct buf *buf, struct pnm_header *header,
                    gp_pixmap **img, gp_progress_cb *callback)
{
	if (is_bitmap(header->magic))
		return read_bitmap(buf, header, img, callback);

	if (is_graymap(header->magic))
		return read_graymap(buf, header, img, callback);

	return read_pixmap(buf, header, img, callback);
}

int gp_read_pnm_ex(gp_io *io, gp_pixmap **img, gp_image_info *image_info,
                 gp_progress_cb *callback)
{
	return read_pnm(io, img, image_info, callback, read_any);
}

static gp_pixel_type pnm_save_pixels[] = {
	GP_PIXEL_G1,
	GP_PIXEL_G2,
	GP_PIXEL_G4,
	GP_PIXEL_G8,
	GP_PIXEL_RGB888,
	GP_PIXEL_UNKNOWN,
};

int gp_write_pnm(const gp_pixmap *src, gp_io *io,
                gp_progress_cb *callback)
{
	switch (src->pixel_type) {
	case GP_PIXEL_G1:
	case GP_PIXEL_G2:
	case GP_PIXEL_G4:
	case GP_PIXEL_G8:
		return gp_write_pgm(src, io, callback);
	case GP_PIXEL_RGB888:
		return gp_write_ppm(src, io, callback);
	default:
		if (gp_line_convertible(src->pixel_type, ppm_save_pixels))
			return gp_write_ppm(src, io, callback);

		errno = EINVAL;
		return 1;
	}
}

const gp_loader gp_pbm = {
	.read = gp_read_pbm_ex,
	.write = gp_write_pbm,
	.save_ptypes = pbm_save_pixels,
	.match = gp_match_pbm,

	.fmt_name = "Netpbm portable Bitmap",
	.extensions = {"pbm", NULL},
};

const gp_loader gp_pgm = {
	.read = gp_read_pgm_ex,
	.write = gp_write_pgm,
	.save_ptypes = pgm_save_pixels,
	.match = gp_match_pgm,

	.fmt_name = "Netpbm portable Graymap",
	.extensions = {"pgm", NULL},
};

const gp_loader gp_ppm = {
	.read = gp_read_ppm_ex,
	.write = gp_write_ppm,
	.save_ptypes = ppm_save_pixels,
	.match = gp_match_ppm,

	.fmt_name = "Netpbm portable Pixmap",
	.extensions = {"ppm", NULL},
};

const gp_loader gp_pnm = {
	.read = gp_read_pnm_ex,
	.write = gp_write_pnm,
	.save_ptypes = pnm_save_pixels,
	/*
	 * Avoid double Match
	 * This format is covered by PBM, PGM and PPM
	 */
	.match = NULL,

	.fmt_name = "Netpbm portable Anymap",
	.extensions = {"pnm", NULL},
};
