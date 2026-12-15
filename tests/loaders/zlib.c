// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Reads and seeks in the zlib I/O, the data are compressed by zlib when the test
 * runs.
 *
 * Each stream in the read tests is read from a memory I/O, which the zlib I/O
 * inflates in place with gp_io_next_block(), and from an I/O that supports only
 * reads, which the zlib I/O reads into a buffer.
 */

#include "../../config.h"

#include <stdlib.h>
#include <string.h>
#include <errno.h>

#include <core/gp_common.h>
#include <loaders/gp_io.h>
#include <loaders/gp_io_zlib.h>

#include "tst_test.h"

#ifdef HAVE_ZLIB

#include <zlib.h>

#define DATA_LEN 200000u

static uint8_t data_byte(size_t i)
{
	return i * 7 + i / 1000;
}

struct stream {
	gp_io *mem;
	gp_io *io;
	uint8_t *comp;
};

/* An inflate I/O over len bytes of data_byte() or zeros, compressed */
static int stream_init(struct stream *s, size_t len, int zeros)
{
	uLongf comp_len = compressBound(len);
	uint8_t *data = calloc(1, len);
	size_t i;

	memset(s, 0, sizeof(*s));

	s->comp = malloc(comp_len);

	if (!data || !s->comp) {
		tst_msg("Malloc failed");
		goto err;
	}

	if (!zeros) {
		for (i = 0; i < len; i++)
			data[i] = data_byte(i);
	}

	if (compress2(s->comp, &comp_len, data, len, 9) != Z_OK) {
		tst_msg("compress2() failed");
		goto err;
	}

	free(data);
	data = NULL;

	s->mem = gp_io_mem(s->comp, comp_len, NULL);
	if (!s->mem) {
		tst_msg("Failed to create mem I/O");
		goto err;
	}

	s->io = gp_io_inflate(s->mem, 0);
	if (!s->io) {
		tst_msg("Failed to create inflate I/O");
		goto err;
	}

	return 0;
err:
	if (s->mem)
		gp_io_close(s->mem);
	free(s->comp);
	free(data);
	return 1;
}

static void stream_free(struct stream *s)
{
	gp_io_close(s->io);
	gp_io_close(s->mem);
	free(s->comp);
}

static int seek(gp_io *io, off_t off, enum gp_seek_whence whence, off_t exp)
{
	off_t ret = gp_io_seek(io, off, whence);

	if (ret != exp) {
		tst_msg("Seek %lli %i returned %lli expected %lli: %s",
		        (long long)off, whence, (long long)ret,
		        (long long)exp, strerror(errno));
		return 1;
	}

	return 0;
}

static int seek_fail(gp_io *io, off_t off, enum gp_seek_whence whence,
                     int exp_errno)
{
	off_t ret;

	errno = 0;
	ret = gp_io_seek(io, off, whence);

	if (ret != (off_t)-1 || errno != exp_errno) {
		tst_msg("Seek %lli %i returned %lli (%s) expected failure (%s)",
		        (long long)off, whence, (long long)ret,
		        strerror(errno), strerror(exp_errno));
		return 1;
	}

	return 0;
}

/* Reads a few bytes at the current offset and checks them */
static int check_at(gp_io *io, size_t off)
{
	uint8_t buf[16];
	size_t i;

	if (gp_io_fill(io, buf, sizeof(buf))) {
		tst_msg("Failed to read at %zu: %s", off, strerror(errno));
		return 1;
	}

	for (i = 0; i < sizeof(buf); i++) {
		if (buf[i] != data_byte(off + i)) {
			tst_msg("Wrong data at %zu", off + i);
			return 1;
		}
	}

	if (gp_io_tell(io) != (off_t)(off + sizeof(buf))) {
		tst_msg("Wrong offset %lli after a read at %zu",
		        (long long)gp_io_tell(io), off);
		return 1;
	}

	return 0;
}

static int test_seek(void)
{
	struct stream s;
	int fail = 0;

	if (stream_init(&s, DATA_LEN, 0))
		return TST_UNTESTED;

	/* Forward from the start, from the current offset and back */
	fail += seek(s.io, 1000, GP_SEEK_SET, 1000);
	fail += check_at(s.io, 1000);
	fail += seek(s.io, 5000, GP_SEEK_CUR, 6016);
	fail += check_at(s.io, 6016);
	fail += seek(s.io, 10, GP_SEEK_SET, 10);
	fail += check_at(s.io, 10);
	fail += seek(s.io, -26, GP_SEEK_CUR, 0);
	fail += check_at(s.io, 0);
	fail += seek(s.io, 0, GP_SEEK_CUR, 16);
	fail += seek(s.io, 150000, GP_SEEK_SET, 150000);
	fail += seek(s.io, 150000, GP_SEEK_SET, 150000);
	fail += check_at(s.io, 150000);
	fail += seek(s.io, DATA_LEN - 16, GP_SEEK_SET, DATA_LEN - 16);
	fail += check_at(s.io, DATA_LEN - 16);
	fail += seek(s.io, 0, GP_SEEK_SET, 0);
	fail += check_at(s.io, 0);

	stream_free(&s);

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

static int test_seek_fail(void)
{
	struct stream s;
	uint8_t b;
	int fail = 0;

	if (stream_init(&s, DATA_LEN, 0))
		return TST_UNTESTED;

	/* There is no seek to the end, the size is not known */
	fail += seek(s.io, 100, GP_SEEK_SET, 100);
	fail += seek_fail(s.io, 0, GP_SEEK_END, ENOSYS);

	if (gp_io_size(s.io) != (off_t)-1) {
		tst_msg("gp_io_size() succeeded");
		fail++;
	}

	if (gp_io_size_rem(s.io) != (off_t)-1) {
		tst_msg("gp_io_size_rem() succeeded");
		fail++;
	}

	fail += check_at(s.io, 100);

	fail += seek_fail(s.io, -1, GP_SEEK_SET, EINVAL);
	fail += seek_fail(s.io, -117, GP_SEEK_CUR, EINVAL);
	fail += check_at(s.io, 116);

	/* The end is a valid offset, past it is not */
	fail += seek(s.io, DATA_LEN, GP_SEEK_SET, DATA_LEN);

	if (gp_io_read(s.io, &b, 1) != 0) {
		tst_msg("Read at the end did not return 0");
		fail++;
	}

	fail += seek_fail(s.io, DATA_LEN + 1, GP_SEEK_SET, EINVAL);
	fail += seek(s.io, 0, GP_SEEK_SET, 0);
	fail += seek_fail(s.io, DATA_LEN + 1, GP_SEEK_CUR, EINVAL);

	/* The stream is usable after a failed seek */
	fail += seek(s.io, 42, GP_SEEK_SET, 42);
	fail += check_at(s.io, 42);

	stream_free(&s);

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

/*
 * Reads a raw deflate stream of a known size, returns the number of bytes read
 * and stores errno, or zero if the end of the stream was reached.
 */
static size_t read_raw(uint8_t *raw, size_t raw_len, size_t read_size, int *err)
{
	uint8_t buf[4096];
	size_t len = 0;
	gp_io *mem, *io;
	ssize_t ret;

	*err = ENOMEM;

	mem = gp_io_mem(raw, raw_len, NULL);
	if (!mem)
		return 0;

	io = gp_io_zlib(mem, raw_len);
	if (!io) {
		gp_io_close(mem);
		return 0;
	}

	while ((ret = gp_io_read(io, buf, read_size)) > 0)
		len += ret;

	*err = ret ? errno : 0;

	gp_io_close(io);
	gp_io_close(mem);

	return len;
}

static int check_read_raw(size_t data_len, size_t read_size)
{
	struct stream s;
	size_t raw_len, len;
	int err, fail = 0;

	if (stream_init(&s, data_len, 1))
		return 1;

	/* Strip the two bytes of zlib header and four bytes of checksum */
	raw_len = gp_io_size(s.mem) - 6;

	len = read_raw(s.comp + 2, raw_len, read_size, &err);

	if (err || len != data_len) {
		tst_msg("Reads of %zu returned %zu bytes expected %zu: %s",
		        read_size, len, data_len, strerror(err));
		fail++;
	}

	/* A truncated stream still has to fail */
	len = read_raw(s.comp + 2, raw_len / 2, read_size, &err);

	if (err != EIO || !len || len >= data_len) {
		tst_msg("Reads of %zu from a truncated stream returned %zu bytes: %s",
		        read_size, len, strerror(err));
		fail++;
	}

	stream_free(&s);

	return fail;
}

/*
 * The last bytes of the input decode to a long run of data. With small reads
 * inflate() may consume all input before all data are read, that depends on how
 * the end of the stream is aligned, so a few different lengths are checked.
 */
static int test_read_raw(void)
{
	static const size_t read_sizes[] = {1, 7, 100, 511, 4096};
	size_t data_len;
	unsigned int i;
	int fail = 0;

	for (data_len = 20000; data_len < 20300; data_len += 37) {
		for (i = 0; i < sizeof(read_sizes)/sizeof(*read_sizes); i++)
			fail += check_read_raw(data_len, read_sizes[i]);
	}

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

/* A skip far larger than the stack, inflated through a fixed buffer */
#define BIG_LEN (64u<<20)

static int test_seek_big(void)
{
	struct stream s;
	uint8_t b = 0xff;
	int fail = 0;

	if (stream_init(&s, BIG_LEN, 1))
		return TST_UNTESTED;

	fail += seek(s.io, BIG_LEN - 1, GP_SEEK_CUR, BIG_LEN - 1);

	if (gp_io_read(s.io, &b, 1) != 1 || b) {
		tst_msg("Wrong last byte");
		fail++;
	}

	fail += seek(s.io, 0, GP_SEEK_CUR, BIG_LEN);

	stream_free(&s);

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

#define DATA_SIZE 100000

static uint8_t data[DATA_SIZE];
static uint8_t comp[2 * DATA_SIZE];
static uint8_t out[2 * DATA_SIZE];

/* Data after the end of the compressed stream */
static const char trailer[] = "Not a part of the stream";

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

static void read_io_init(struct read_io *rio, gp_io *parent)
{
	*rio = (struct read_io) {
		.io = {
			.read = read_io_read,
			.seek = read_io_seek,
		},
		.parent = parent,
	};
}

struct tc {
	/* Window bits as for deflateInit2() */
	int window_bits;
	gp_io *(*open)(gp_io *io, size_t comp_size);
	/* Read the stream through a memory I/O that supports blocks */
	int blocks;
};

/* Compressible data that do not repeat exactly */
static void gen_data(void)
{
	static const char *words[] = {"lorem ", "ipsum ", "dolor ", "sit ", "amet\n"};
	unsigned int seed = 1;
	size_t i = 0;

	while (i < DATA_SIZE) {
		const char *w;

		seed = seed * 1103515245 + 12345;
		w = words[(seed >> 16) % 5];

		while (*w && i < DATA_SIZE)
			data[i++] = *w++;
	}
}

/* Window bits as for deflateInit2(), 15 zlib, 15 + 16 gzip, -15 raw */
static size_t compress_data(int window_bits)
{
	z_stream strm = {};

	gen_data();

	if (deflateInit2(&strm, 9, Z_DEFLATED, window_bits, 8, Z_DEFAULT_STRATEGY) != Z_OK)
		return 0;

	strm.next_in = data;
	strm.avail_in = DATA_SIZE;
	strm.next_out = comp;
	strm.avail_out = sizeof(comp);

	if (deflate(&strm, Z_FINISH) != Z_STREAM_END) {
		deflateEnd(&strm);
		return 0;
	}

	deflateEnd(&strm);

	return strm.total_out;
}

/*
 * Reads until the end or an error with reads of read_size, returns the result
 * of the last read and stores the number of bytes read into len.
 */
static ssize_t read_all(gp_io *io, size_t read_size, size_t *len)
{
	ssize_t ret;

	*len = 0;

	for (;;) {
		size_t size = GP_MIN(read_size, sizeof(out) - *len);

		ret = gp_io_read(io, out + *len, size);
		if (ret <= 0)
			return ret;

		*len += ret;
	}
}

/*
 * Opens the stream from the memory I/O, through the read_io if the test reads
 * without blocks.
 */
static gp_io *open_stream(const struct tc *tc, gp_io *mem, struct read_io *rio)
{
	gp_io *io = mem;
	gp_io *ret;

	if (!tc->blocks) {
		read_io_init(rio, mem);
		io = &rio->io;
	}

	ret = tc->open(io, 0);
	if (!ret)
		tst_msg("Failed to open the stream: %s", strerror(errno));

	return ret;
}

/*
 * The data after the stream are left in the parent I/O, it has to be at the
 * end of the stream after the stream was read.
 */
static int test_stream(const struct tc *tc)
{
	size_t comp_len = compress_data(tc->window_bits), len;
	struct read_io rio;
	gp_io *mem, *io;
	off_t off;
	ssize_t ret;

	if (!comp_len) {
		tst_msg("Failed to compress data");
		return TST_UNTESTED;
	}

	memcpy(comp + comp_len, trailer, sizeof(trailer));

	mem = gp_io_mem(comp, comp_len + sizeof(trailer), NULL);
	if (!mem)
		return TST_UNTESTED;

	io = open_stream(tc, mem, &rio);
	if (!io) {
		gp_io_close(mem);
		return TST_FAILED;
	}

	ret = read_all(io, 1000, &len);

	gp_io_close(io);
	off = gp_io_tell(mem);
	gp_io_close(mem);

	if (ret) {
		tst_msg("Read failed: %s", strerror(errno));
		return TST_FAILED;
	}

	if (len != DATA_SIZE || memcmp(out, data, DATA_SIZE)) {
		tst_msg("Decompressed data differ, have %zu bytes", len);
		return TST_FAILED;
	}

	if (off != (off_t)comp_len) {
		tst_msg("Parent I/O at %li after the stream, expected %zu",
		        (long)off, comp_len);
		return TST_FAILED;
	}

	return TST_PASSED;
}

/*
 * Decodes damaged data with reads of read_size, everything decoded before
 * the damage has to be returned and then the read has to fail with exp_errno.
 */
static int check_damaged(const struct tc *tc, size_t comp_len, size_t read_size,
                         int exp_errno, size_t min_len)
{
	struct read_io rio;
	gp_io *mem, *io;
	ssize_t ret;
	size_t len;

	mem = gp_io_mem(comp, comp_len, NULL);
	if (!mem)
		return TST_UNTESTED;

	io = open_stream(tc, mem, &rio);
	if (!io) {
		gp_io_close(mem);
		return TST_FAILED;
	}

	errno = 0;
	ret = read_all(io, read_size, &len);

	if (ret != -1 || errno != exp_errno) {
		tst_msg("Read returned %zi (%s), expected -1 (%s)", ret,
		        strerror(errno), strerror(exp_errno));
		gp_io_close(io);
		gp_io_close(mem);
		return TST_FAILED;
	}

	/* The error stays */
	errno = 0;
	ret = gp_io_read(io, out, 1);

	gp_io_close(io);
	gp_io_close(mem);

	if (ret != -1 || errno != exp_errno) {
		tst_msg("Read after the error returned %zi (%s)", ret,
		        strerror(errno));
		return TST_FAILED;
	}

	if (len < min_len || memcmp(out, data, min_len)) {
		tst_msg("Have %zu bytes decoded before the error, expected %zu",
		        len, min_len);
		return TST_FAILED;
	}

	tst_msg("Decoded %zu bytes before the error", len);

	return TST_PASSED;
}

static int test_truncated(const struct tc *tc)
{
	size_t comp_len = compress_data(tc->window_bits);

	if (!comp_len)
		return TST_UNTESTED;

	return check_damaged(tc, comp_len / 2, 1000, EIO, DATA_SIZE / 4);
}

/*
 * The whole data are read by a single read, the bytes decoded before the
 * error are decoded by the same inflate() call that fails.
 */
static int test_corrupted(const struct tc *tc)
{
	size_t comp_len = compress_data(tc->window_bits);

	if (!comp_len)
		return TST_UNTESTED;

	memset(comp + 3 * comp_len / 4, 0xff, 64);

	return check_damaged(tc, comp_len, sizeof(out), EBADMSG, DATA_SIZE / 2);
}

#define TCS(name, wbits, open_fn) \
	static const struct tc name##_blocks = {wbits, open_fn, 1}; \
	static const struct tc name##_read = {wbits, open_fn, 0};

TCS(inflate_zlib, 15, gp_io_inflate)
TCS(inflate_gzip, 15 + 16, gp_io_inflate)
TCS(gzip, 15 + 16, gp_io_gzip)
TCS(raw, -15, gp_io_zlib)

#define TEST(desc, fn, tc) \
	{.name = desc " (blocks)", .tst_fn = fn, .data = (void *)&tc##_blocks, \
	 .flags = TST_CHECK_MALLOC}, \
	{.name = desc " (read)", .tst_fn = fn, .data = (void *)&tc##_read, \
	 .flags = TST_CHECK_MALLOC}

#else

static int test_read_raw(void)
{
	return TST_SKIPPED;
}

static int test_seek(void)
{
	return TST_SKIPPED;
}

static int test_seek_fail(void)
{
	return TST_SKIPPED;
}

static int test_seek_big(void)
{
	return TST_SKIPPED;
}

#endif /* HAVE_ZLIB */

const struct tst_suite tst_suite = {
	.suite_name = "zlib",
	.tests = {
		{.name = "zlib raw deflate small reads",
		 .tst_fn = test_read_raw,
		 .flags = TST_CHECK_MALLOC},

		{.name = "zlib seek",
		 .tst_fn = test_seek,
		 .flags = TST_CHECK_MALLOC},

		{.name = "zlib seek failures",
		 .tst_fn = test_seek_fail,
		 .flags = TST_CHECK_MALLOC},

		{.name = "zlib seek over 64MB",
		 .tst_fn = test_seek_big},

#ifdef HAVE_ZLIB
		TEST("inflate zlib stream", test_stream, inflate_zlib),
		TEST("inflate gzip stream", test_stream, inflate_gzip),
		TEST("gzip stream", test_stream, gzip),
		TEST("zlib raw deflate", test_stream, raw),
		TEST("inflate truncated stream", test_truncated, inflate_zlib),
		TEST("inflate corrupted stream", test_corrupted, inflate_zlib),
#endif /* HAVE_ZLIB */

		{.name = NULL},
	}
};
