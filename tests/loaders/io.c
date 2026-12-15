// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2009-2014 Cyril Hrubis <metan@ucw.cz>
 */

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#include <core/gp_common.h>
#include <loaders/gp_io.h>
#include <loaders/gp_io_parser.h>

#include "tst_test.h"

static const char *whence_name(int whence)
{
	switch (whence) {
	case GP_SEEK_SET:
		return "SEEK_SET";
	case GP_SEEK_CUR:
		return "SEEK_CUR";
	case GP_SEEK_END:
		return "SEEK_END";
	}

	return "INVALID";
}

static int seek_and_tell(gp_io *io, off_t off, int whence, off_t exp_off)
{
	if (gp_io_seek(io, off, whence) == -1) {
		tst_msg("Failed to seek %zi %s",
			(ssize_t)off, whence_name(whence));
		return 1;
	}

	off = gp_io_tell(io);

	if (off != exp_off) {
		tst_msg("Wrong offset %zi expected %zi",
		        (ssize_t)off, (ssize_t)exp_off);
		return 1;
	}

	return 0;
}

static int seek_fail(gp_io *io, off_t off, int whence)
{
	off_t ret, start, end;

	start = gp_io_tell(io);

	ret = gp_io_seek(io, off, whence);

	if (ret != -1) {
		tst_msg("Seek succeded unexpectedly %zi %s",
		        (ssize_t)off, whence_name(whence));
		return 1;
	}

	end = gp_io_tell(io);

	if (start != end) {
		tst_msg("Seek %zi %s failed but offset changed %zi -> %zi",
		        (ssize_t)off, whence_name(whence),
		        (ssize_t)start, (ssize_t)end);
		return 1;
	}

	return 0;
}

/*
 * Expects IO buffer filled with monotonically increasing bytes, i.e.
 * 0x00 0x01 0x02 ...
 */
static int do_test(gp_io *io, off_t io_size, int is_file)
{
	int ret;
	uint8_t buf[10];
	unsigned int i;
	off_t off;
	int failed = 0;

	off = gp_io_tell(io);

	if (off != 0) {
		tst_msg("Wrong offset before first read %zu", (ssize_t)off);
		return TST_FAILED;
	}

	ret = gp_io_read(io, buf, 10);

	if (ret != 10) {
		tst_msg("First I/O read failed");
		return TST_FAILED;
	}

	for (i = 0; i < 10; i++) {
		if (i != buf[i]) {
			tst_msg("Read wrong data at %u", i);
			return TST_FAILED;
		}
	}

	off = gp_io_tell(io);

	if (off != 10) {
		tst_msg("Have wrong offset %zu, after read 10", (ssize_t)off);
		return TST_FAILED;
	}


	ret = gp_io_read(io, buf, 10);

	if (ret != 10) {
		tst_msg("Second I/O read failed");
		return TST_FAILED;
	}

	for (i = 0; i < 10; i++) {
		if (i + 10 != buf[i]) {
			tst_msg("Read wrong data at %u", i + 10);
			return TST_FAILED;
		}
	}

	if (gp_io_rewind(io)) {
		tst_msg("Failed to rewind to start");
		return TST_FAILED;
	}

	ret = gp_io_tell(io);

	if (ret != 0) {
		tst_msg("Have wrong offset %u, after rewind", ret);
		return TST_FAILED;
	}

	uint16_t header[] = {
		0x00,
		0x01,
		GP_IO_BYTE,
		GP_IO_IGN | 7,
		GP_IO_L2,
		GP_IO_END
	};

	uint8_t byte;
	uint16_t val;

	if (gp_io_readf(io, header, &byte, &val) != 5) {
		tst_msg("Failed to gp_io_readf() from I/O");
		return TST_FAILED;
	}

	if (byte != 2) {
		tst_msg("Read wrong value byte = %u (expected 2)", byte);
		return TST_FAILED;
	}

	if (val != 0x0b0a) {
		tst_msg("Read wrong value = %04x (expected 0x0b0a)", val);
		return TST_FAILED;
	}

	/* Seek tests */
	if (seek_and_tell(io, 0, GP_SEEK_END, io_size))
		failed++;

	if (seek_and_tell(io, -io_size, GP_SEEK_END, 0))
		failed++;

	if (seek_and_tell(io, io_size, GP_SEEK_SET, io_size))
		failed++;

	if (seek_and_tell(io, 0, GP_SEEK_SET, 0))
		failed++;

	if (seek_and_tell(io, io_size, GP_SEEK_CUR, io_size))
		failed++;

	if (seek_and_tell(io, -io_size, GP_SEEK_CUR, 0))
		failed++;

	if (seek_fail(io, -1, GP_SEEK_CUR))
		failed++;

	if (!is_file && seek_fail(io, io_size+1, GP_SEEK_CUR))
		failed++;

	if (seek_fail(io, -1, GP_SEEK_SET))
		failed++;

	if (!is_file && seek_fail(io, io_size + 1, GP_SEEK_SET))
		failed++;

	if (!is_file && seek_fail(io, 1, GP_SEEK_END))
		failed++;

	if (seek_fail(io, -io_size - 1, GP_SEEK_END))
		failed++;

	if (seek_fail(io, 0, 100))
		failed++;

	if (failed)
		return TST_FAILED;

	return TST_PASSED;
}

static int test_io_mem(void)
{
	uint8_t buffer[128];
	unsigned int i;
	gp_io *io;
	int ret;

	for (i = 0; i < sizeof(buffer); i++)
		buffer[i] = i;

	io = gp_io_mem(buffer, sizeof(buffer), NULL);

	if (!io) {
		tst_msg("Failed to initialize memory I/O");
		return TST_FAILED;
	}

	ret = do_test(io, sizeof(buffer), 0);
	if (ret) {
		gp_io_close(io);
		return ret;
	}

	if (gp_io_close(io)) {
		tst_msg("Failed to close memory I/O");
		return TST_FAILED;
	}

	return TST_PASSED;
}

#define TFILE "test.io"

static int test_io_file(void)
{
	uint8_t buffer[128];
	unsigned int i;
	int ret;
	gp_io *io;

	for (i = 0; i < sizeof(buffer); i++)
		buffer[i] = i;

	io = gp_io_file(TFILE, GP_IO_WRONLY);

	if (!io) {
		tst_msg("Failed to open file I/O for writing: %s",
		        strerror(errno));
		return TST_FAILED;
	}

	ret = gp_io_write(io, buffer, sizeof(buffer));

	if (ret != sizeof(buffer)) {
		tst_msg("Failed to write: %s", strerror(errno));
		return TST_FAILED;
	}

	if (gp_io_close(io)) {
		tst_msg("Failed to close file I/O: %s", strerror(errno));
		return TST_FAILED;
	}

	io = gp_io_file(TFILE, GP_IO_RDONLY);

	if (!io) {
		tst_msg("Failed to open file I/O for reading: %s",
		        strerror(errno));
		return TST_FAILED;
	}

	ret = do_test(io, sizeof(buffer), 1);
	if (ret) {
		gp_io_close(io);
		return ret;
	}

	if (gp_io_close(io)) {
		tst_msg("Failed to close file I/O: %s", strerror(errno));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int test_io_fd(void)
{
	uint8_t buffer[128];
	unsigned int i;
	int ret, fd;
	gp_io *io;

	for (i = 0; i < sizeof(buffer); i++)
		buffer[i] = i;

	io = gp_io_file(TFILE, GP_IO_WRONLY);
	if (!io) {
		tst_msg("Failed to open file I/O for writing: %s",
		        strerror(errno));
		return TST_FAILED;
	}

	ret = gp_io_write(io, buffer, sizeof(buffer));
	if (ret != sizeof(buffer)) {
		tst_msg("Failed to write: %s", strerror(errno));
		return TST_FAILED;
	}

	if (gp_io_close(io)) {
		tst_msg("Failed to close file I/O: %s", strerror(errno));
		return TST_FAILED;
	}

	/* An invalid descriptor must be refused rather than wrapped. */
	if (gp_io_fd(-1, GP_IO_RDONLY)) {
		tst_msg("gp_io_fd(-1) succeeded unexpectedly");
		return TST_FAILED;
	}

	if (errno != EBADF) {
		tst_msg("gp_io_fd(-1) set errno %i expected EBADF", errno);
		return TST_FAILED;
	}

	fd = open(TFILE, O_RDONLY);
	if (fd < 0) {
		tst_msg("Failed to open '%s': %s", TFILE, strerror(errno));
		return TST_FAILED;
	}

	/* Asking for more than the descriptor has must fail, not downgrade. */
	if (gp_io_fd(fd, GP_IO_WRONLY) || errno != EACCES) {
		tst_msg("write-only I/O over a read-only fd was not refused");
		close(fd);
		return TST_FAILED;
	}

	if (gp_io_fd(fd, GP_IO_RDWR) || errno != EACCES) {
		tst_msg("read-write I/O over a read-only fd was not refused");
		close(fd);
		return TST_FAILED;
	}

	io = gp_io_fd(fd, GP_IO_RDONLY);
	if (!io) {
		tst_msg("Failed to create I/O from fd: %s", strerror(errno));
		close(fd);
		return TST_FAILED;
	}

	if (io->write) {
		tst_msg("Read-only fd produced a writeable I/O");
		gp_io_close(io);
		return TST_FAILED;
	}

	ret = do_test(io, sizeof(buffer), 1);
	if (ret) {
		gp_io_close(io);
		return ret;
	}

	if (gp_io_close(io)) {
		tst_msg("Failed to close fd I/O: %s", strerror(errno));
		return TST_FAILED;
	}

	/* The I/O owns the fd, so closing it closed the descriptor too. */
	if (fcntl(fd, F_GETFD) != -1 || errno != EBADF) {
		tst_msg("gp_io_close() left fd %i open", fd);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int test_io_fd_narrow(void)
{
	uint8_t buffer[128];
	unsigned int i;
	int ret, fd;
	gp_io *io;

	for (i = 0; i < sizeof(buffer); i++)
		buffer[i] = i;

	fd = open(TFILE, O_CREAT | O_RDWR | O_TRUNC, 0666);
	if (fd < 0) {
		tst_msg("Failed to open '%s': %s", TFILE, strerror(errno));
		return TST_FAILED;
	}

	if (write(fd, buffer, sizeof(buffer)) != sizeof(buffer)) {
		tst_msg("Failed to write: %s", strerror(errno));
		close(fd);
		return TST_FAILED;
	}

	if (lseek(fd, 0, SEEK_SET)) {
		tst_msg("Failed to rewind: %s", strerror(errno));
		close(fd);
		return TST_FAILED;
	}

	/*
	 * The descriptor is read-write but the I/O was asked for read-only,
	 * so it must come out readable and NOT writeable -- that narrowing is
	 * the point of the mode parameter.
	 */
	io = gp_io_fd(fd, GP_IO_RDONLY);
	if (!io) {
		tst_msg("Failed to narrow a RDWR fd to RDONLY: %s",
		        strerror(errno));
		close(fd);
		return TST_FAILED;
	}

	if (io->write) {
		tst_msg("RDONLY I/O over a RDWR fd stayed writeable");
		gp_io_close(io);
		return TST_FAILED;
	}

	if (!io->read) {
		tst_msg("RDONLY I/O over a RDWR fd is not readable");
		gp_io_close(io);
		return TST_FAILED;
	}

	ret = do_test(io, sizeof(buffer), 1);
	if (ret) {
		gp_io_close(io);
		return ret;
	}

	if (gp_io_close(io)) {
		tst_msg("Failed to close fd I/O: %s", strerror(errno));
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int test_io_sub_io(void)
{
	uint8_t buffer[128];
	unsigned int i;
	gp_io *io, *pio;
	off_t off;
	int ret;

	for (i = 0; i < sizeof(buffer); i++)
		buffer[i] = i;

	pio = gp_io_mem(buffer, sizeof(buffer), NULL);

	if (!pio) {
		tst_msg("Failed to initialize memory I/O");
		return TST_FAILED;
	}

	io = gp_io_sub_io(pio, 100);

	if (!io) {
		tst_msg("Failed to initialize sub I/O");
		gp_io_close(io);
		return TST_FAILED;
	}

	ret = do_test(io, 100, 0);
	if (ret) {
		gp_io_close(pio);
		gp_io_close(io);
		return ret;
	}

	if (gp_io_seek(io, 0, GP_SEEK_END) == (off_t)-1) {
		tst_msg("Failed to seek to the end of sub I/O: %s",
		        tst_strerr(errno));
		goto failed;
	}

	ret = gp_io_read(io, buffer, sizeof(buffer));

	if (ret != 0) {
		tst_msg("Read at the end of sub I/O returned %i", ret);
		goto failed;
	}

	off = gp_io_tell(pio);

	if (off != 100) {
		tst_msg("Wrong offset at the parent I/O: %zu", (ssize_t)off);
		goto failed;
	}

	if (gp_io_close(io)) {
		tst_msg("Failed to close sub I/O");
		gp_io_close(pio);
		return TST_FAILED;
	}

	if (gp_io_close(pio)) {
		tst_msg("Failed to close memory I/O");
		return TST_FAILED;
	}

	return TST_PASSED;
failed:
	gp_io_close(io);
	gp_io_close(pio);
	return TST_FAILED;
}

static int size_rem(gp_io *io, off_t exp)
{
	off_t ret = gp_io_size_rem(io);

	if (ret != exp) {
		tst_msg("gp_io_size_rem() returned %lli expected %lli",
		        (long long)ret, (long long)exp);
		return 1;
	}

	return 0;
}

static int test_io_size_rem(void)
{
	static char data[100];
	gp_io *io = gp_io_mem(data, sizeof(data), NULL);
	char buf[30];
	int fail = 0;

	if (!io) {
		tst_msg("Failed to create mem I/O");
		return TST_UNTESTED;
	}

	fail += size_rem(io, 100);

	if (gp_io_fill(io, buf, sizeof(buf))) {
		tst_msg("Failed to read");
		fail++;
	}

	fail += size_rem(io, 70);

	if (gp_io_tell(io) != 30) {
		tst_msg("gp_io_size_rem() moved the offset");
		fail++;
	}

	gp_io_seek(io, 0, GP_SEEK_END);
	fail += size_rem(io, 0);

	gp_io_close(io);

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

static ssize_t test_io_fill_read(gp_io GP_UNUSED(*io), void *buf, size_t size)
{
	ssize_t ret = GP_MIN(7u, size);

	memset(buf, 'a', ret);

	return ret;
}

static int try_io_fill_and_check(gp_io *io, unsigned int size)
{
	uint8_t buf[125];
	unsigned int i, fail = 0;

	memset(buf, 0, sizeof(buf));

	if (gp_io_fill(io, buf, size)) {
		tst_msg("Failed to fill buffer size=%u: %s",
		        size, strerror(errno));
		return TST_FAILED;
	}

	for (i = 0; i < size; i++) {
		if (buf[i] != 'a') {
			tst_msg("Wrong data in buffer at %u", i);
			fail++;
		}
	}

	for (i = size; i < sizeof(buf); i++) {
		if (buf[i] != 0) {
			tst_msg("Wrong data in buffer at %u", i);
			fail++;
		}
	}

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

static int check_block(gp_io *io, size_t size, ssize_t exp_size, uint8_t exp_first)
{
	const uint8_t *block;
	ssize_t ret;

	ret = gp_io_next_block(io, (const void **)&block, size);

	if (ret != exp_size) {
		tst_msg("Block of %zu returned %zi, expected %zi",
		        size, ret, exp_size);
		return 1;
	}

	if (ret > 0 && block[0] != exp_first) {
		tst_msg("Block starts with %u, expected %u", block[0], exp_first);
		return 1;
	}

	return 0;
}

static int test_io_next_block(void)
{
	uint8_t buffer[128];
	gp_io *mem, *sub, *file, *fsub;
	int ret = TST_FAILED;
	unsigned int i;
	uint8_t b;

	for (i = 0; i < sizeof(buffer); i++)
		buffer[i] = i;

	mem = gp_io_mem(buffer, sizeof(buffer), NULL);
	if (!mem) {
		tst_msg("Failed to initialize memory I/O");
		return TST_UNTESTED;
	}

	/* The size limits the block, the offset moves past the block */
	if (check_block(mem, 30, 30, 0) || check_block(mem, 200, 98, 30) ||
	    check_block(mem, 10, 0, 0))
		goto err0;

	/* The sub I/O limits the block to its size */
	gp_io_seek(mem, 10, GP_SEEK_SET);

	sub = gp_io_sub_io(mem, 100);
	if (!sub) {
		tst_msg("Failed to initialize sub I/O");
		goto err0;
	}

	if (check_block(sub, 40, 40, 10))
		goto err1;

	/* Reads continue after the block */
	if (gp_io_read(sub, &b, 1) != 1 || b != 50) {
		tst_msg("Read after a block failed");
		goto err1;
	}

	if (check_block(sub, 1000, 59, 51) || check_block(sub, 10, 0, 0))
		goto err1;

	if (gp_io_tell(sub) != 100 || gp_io_tell(mem) != 110) {
		tst_msg("Wrong offsets after the blocks");
		goto err1;
	}

	/* Unused data are returned by a seek */
	if (gp_io_seek(sub, -10, GP_SEEK_CUR) == (off_t)-1 ||
	    check_block(sub, 1000, 10, 100))
		goto err1;

	/* No blocks for a file and a sub I/O on the top of it */
	file = gp_io_file(TFILE, GP_IO_WRONLY);
	if (!file) {
		tst_msg("Failed to open file I/O: %s", strerror(errno));
		goto err1;
	}

	fsub = gp_io_sub_io(file, 0);
	if (!fsub) {
		tst_msg("Failed to initialize sub I/O");
		goto err2;
	}

	errno = 0;
	if (check_block(file, 10, -1, 0) || errno != ENOSYS) {
		tst_msg("File I/O block: %s, expected ENOSYS", strerror(errno));
		goto err3;
	}

	errno = 0;
	if (check_block(fsub, 10, -1, 0) || errno != ENOSYS) {
		tst_msg("Sub I/O on file block: %s, expected ENOSYS", strerror(errno));
		goto err3;
	}

	ret = TST_PASSED;
err3:
	gp_io_close(fsub);
err2:
	gp_io_close(file);
err1:
	gp_io_close(sub);
err0:
	gp_io_close(mem);
	return ret;
}

/* Reads the I/O by blocks of size, the data have to be start, start + 1 ... */
static int read_blocks(gp_io_block *blk, size_t start, size_t size,
                       size_t exp_len, size_t exp_block)
{
	const uint8_t *block;
	size_t len = 0, i;
	ssize_t ret;

	while ((ret = gp_io_block_next(blk, (const void **)&block, size)) > 0) {
		if (len + ret < exp_len && (size_t)ret != exp_block) {
			tst_msg("Block size %zi, expected %zu", ret, exp_block);
			return 1;
		}

		for (i = 0; i < (size_t)ret; i++) {
			if (block[i] != (uint8_t)(start + len + i)) {
				tst_msg("Wrong data at %zu", start + len + i);
				return 1;
			}
		}

		len += ret;
	}

	if (ret < 0) {
		tst_msg("Block read failed: %s", strerror(errno));
		return 1;
	}

	if (len != exp_len) {
		tst_msg("Read %zu bytes, expected %zu", len, exp_len);
		return 1;
	}

	return 0;
}

static int test_io_block(void)
{
	uint8_t buffer[1000];
	gp_io_block blk;
	int ret = TST_FAILED;
	unsigned int i;
	gp_io *io;

	for (i = 0; i < sizeof(buffer); i++)
		buffer[i] = i;

	/* In place blocks, the buffer size does not limit them */
	io = gp_io_mem(buffer, sizeof(buffer), NULL);
	if (!io) {
		tst_msg("Failed to initialize memory I/O");
		return TST_UNTESTED;
	}

	if (gp_io_block_init(&blk, io, 10)) {
		tst_msg("Block init failed: %s", strerror(errno));
		gp_io_close(io);
		return TST_FAILED;
	}

	if (blk.buf) {
		tst_msg("Buffer allocated for memory I/O");
		goto err_mem;
	}

	if (read_blocks(&blk, 0, 300, sizeof(buffer), 300))
		goto err_mem;

	gp_io_block_exit(&blk);
	gp_io_close(io);

	/* Read into the buffer, the buffer size limits the blocks */
	io = gp_io_file(TFILE, GP_IO_WRONLY);
	if (!io || gp_io_write(io, buffer, sizeof(buffer)) != sizeof(buffer) ||
	    gp_io_close(io)) {
		tst_msg("Failed to write test file: %s", strerror(errno));
		return TST_UNTESTED;
	}

	io = gp_io_file(TFILE, GP_IO_RDONLY);
	if (!io) {
		tst_msg("Failed to open file I/O: %s", strerror(errno));
		return TST_UNTESTED;
	}

	if (gp_io_block_init(&blk, io, 64)) {
		tst_msg("Block init failed: %s", strerror(errno));
		gp_io_close(io);
		return TST_FAILED;
	}

	if (!blk.buf) {
		tst_msg("No buffer allocated for file I/O");
		goto err_file;
	}

	if (read_blocks(&blk, 0, 300, sizeof(buffer), 64))
		goto err_file;

	/* Unused data are returned by a seek */
	if (gp_io_seek(io, 100, GP_SEEK_SET) != 100 ||
	    read_blocks(&blk, 100, 10, sizeof(buffer) - 100, 10))
		goto err_file;

	ret = TST_PASSED;
err_file:
err_mem:
	gp_io_block_exit(&blk);
	gp_io_close(io);
	return ret;
}

static int test_io_fill(void)
{
	gp_io io = {.read = test_io_fill_read};
	int ret = 0;

	ret += try_io_fill_and_check(&io, 7);
	ret += try_io_fill_and_check(&io, 10);
	ret += try_io_fill_and_check(&io, 43);
	ret += try_io_fill_and_check(&io, 69);

	if (ret)
		return TST_FAILED;

	return TST_PASSED;
}

static size_t read_all_len;
static size_t read_all_pos;
static int read_all_fail;
static off_t read_all_hint;

static uint8_t read_all_byte(size_t i)
{
	return (i * 31) % 251;
}

/* Short reads of a pattern, so that the buffer is filled in many steps */
static ssize_t read_all_read(gp_io GP_UNUSED(*io), void *buf, size_t size)
{
	size_t i, ret = GP_MIN(1000u, GP_MIN(size, read_all_len - read_all_pos));

	if (read_all_fail && read_all_pos >= 9000) {
		errno = EIO;
		return -1;
	}

	for (i = 0; i < ret; i++)
		((uint8_t*)buf)[i] = read_all_byte(read_all_pos + i);

	read_all_pos += ret;

	return ret;
}

/*
 * Reports read_all_hint as the size, which does not have to match what is
 * read, or fails when it's negative.
 */
static off_t read_all_seek(gp_io GP_UNUSED(*io), off_t off,
                           enum gp_seek_whence whence)
{
	if (read_all_hint < 0 || off) {
		errno = ENOSYS;
		return -1;
	}

	switch (whence) {
	case GP_SEEK_CUR:
		return read_all_pos;
	case GP_SEEK_END:
		return read_all_hint;
	case GP_SEEK_SET:
		return 0;
	}

	return -1;
}

static int try_read_all_(size_t len, size_t max_len, int fail, int exp_errno,
                         off_t hint)
{
	gp_io io = {.read = read_all_read, .seek = read_all_seek};
	uint8_t *buf;
	size_t i, out_len = 42;

	read_all_len = len;
	read_all_pos = 0;
	read_all_fail = fail;
	read_all_hint = hint;

	errno = 0;
	buf = gp_io_read_all(&io, max_len, &out_len);

	if (exp_errno) {
		if (buf) {
			tst_msg("len=%zu max_len=%zu succeeded", len, max_len);
			free(buf);
			return 1;
		}

		if (errno != exp_errno) {
			tst_msg("len=%zu max_len=%zu wrong errno: %s",
			        len, max_len, strerror(errno));
			return 1;
		}

		return 0;
	}

	if (!buf) {
		tst_msg("len=%zu max_len=%zu failed: %s",
		        len, max_len, strerror(errno));
		return 1;
	}

	if (out_len != len) {
		tst_msg("len=%zu read %zu", len, out_len);
		free(buf);
		return 1;
	}

	for (i = 0; i < len; i++) {
		if (buf[i] != read_all_byte(i)) {
			tst_msg("len=%zu wrong data at %zu", len, i);
			free(buf);
			return 1;
		}
	}

	if (buf[len]) {
		tst_msg("len=%zu not zero terminated", len);
		free(buf);
		return 1;
	}

	free(buf);
	return 0;
}

/* With a correct size, a smaller and a larger one and an unknown size */
static int try_read_all(size_t len, size_t max_len, int fail, int exp_errno)
{
	int ret = 0;

	ret += try_read_all_(len, max_len, fail, exp_errno, len);
	ret += try_read_all_(len, max_len, fail, exp_errno, len / 2);
	/* A size over max_len fails early, before anything is read */
	ret += try_read_all_(len, max_len, fail,
	                     2 * len + 1 > max_len ? EFBIG : exp_errno,
	                     2 * len + 1);
	ret += try_read_all_(len, max_len, fail, exp_errno, -1);

	return ret;
}

static int test_io_read_all_mem(void)
{
	static char data[] = "some data";
	gp_io *io = gp_io_mem(data, sizeof(data) - 1, NULL);
	char *buf, tmp[5];
	size_t len;
	int ret = TST_PASSED;

	if (!io) {
		tst_msg("Failed to create mem I/O");
		return TST_UNTESTED;
	}

	/* The size counts from the current offset */
	if (gp_io_fill(io, tmp, sizeof(tmp))) {
		tst_msg("Failed to read");
		gp_io_close(io);
		return TST_FAILED;
	}

	buf = gp_io_read_all(io, 4, &len);
	if (!buf) {
		tst_msg("Failed to read all: %s", strerror(errno));
		gp_io_close(io);
		return TST_FAILED;
	}

	if (len != 4 || strcmp(buf, "data")) {
		tst_msg("Read '%s' len=%zu", buf, len);
		ret = TST_FAILED;
	}

	free(buf);
	gp_io_rewind(io);

	buf = gp_io_read_all(io, 4, &len);
	if (buf || errno != EFBIG) {
		tst_msg("Read longer than max_len %p %s", buf, strerror(errno));
		free(buf);
		ret = TST_FAILED;
	}

	gp_io_close(io);

	return ret;
}

static int test_io_read_all(void)
{
	int fail = 0;

	fail += try_read_all(0, 0, 0, 0);
	fail += try_read_all(0, 100, 0, 0);
	fail += try_read_all(1, 0, 0, EFBIG);
	fail += try_read_all(100, 100, 0, 0);
	fail += try_read_all(101, 100, 0, EFBIG);
	fail += try_read_all(8191, 100000, 0, 0);
	fail += try_read_all(8192, 100000, 0, 0);
	fail += try_read_all(20000, 20000, 0, 0);
	fail += try_read_all(20001, 20000, 0, EFBIG);
	fail += try_read_all(100000, 20000, 0, EFBIG);
	fail += try_read_all(20000, SIZE_MAX, 0, 0);
	fail += try_read_all(20000, 100000, 1, EIO);

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

static size_t counter;

static ssize_t flush_write(gp_io GP_UNUSED(*io), const void *buf, size_t size)
{
	size_t to_write = GP_MIN(7u, size);

	if (((uint8_t*)buf)[0] != counter)
		return -1;

	counter += to_write;

	return to_write;
}

static int test_io_flush(void)
{
	gp_io io = {.write = flush_write};
	unsigned int i;
	int fail = 0;
	uint8_t buf[255];

	for (i = 0; i < 255; i++)
		buf[i] = i;

	for (i = 1; i < 255; i++) {
		counter = 0;
		if (gp_io_flush(&io, buf, i)) {
			if (!fail)
				tst_msg("gp_io_flush failed");
			fail++;
		}

		if (counter != i) {
			if (!fail)
				tst_msg("Bytes written %zu expected %u",
				        counter, i);
			fail++;
		}
	}

	if (fail)
		return TST_FAILED;

	return TST_PASSED;
}

static ssize_t wbuf_write(gp_io GP_UNUSED(*io), const void *buf, size_t size)
{
	unsigned int i;

	for (i = 0; i < size; i++) {
		if (((uint8_t*)buf)[i] != 'a') {
			tst_msg("Wrong data in buffer");
			return -1;
		}
	}

	counter += size;
	return size;
}

static int wbuf_close(gp_io GP_UNUSED(*io))
{
	return 0;
}

static int test_io_wbuffer(void)
{
	gp_io *bio;
	size_t cnt = 0;
	unsigned int i;
	gp_io io = {
		.write = wbuf_write,
		.close = wbuf_close,
	};

	counter = 0;

	bio = gp_io_wbuffer(&io, 100);

	if (!bio)
		return TST_FAILED;

	for (i = 0; i < 100; i++) {
		size_t to_write = i % 10 + 1;
		if (gp_io_flush(bio, "aaaaaaaaaaa", to_write)) {
			tst_msg("Failed to write data: %s", tst_strerr(errno));
			gp_io_close(bio);
			return TST_FAILED;
		}
		cnt += to_write;
	}

	if (gp_io_close(bio)) {
		tst_msg("Failed to close I/O: %s", tst_strerr(errno));
		return TST_FAILED;
	}

	if (counter != cnt) {
		tst_msg("Wrong number of bytes written have %zu expected %zu",
		        counter, cnt);
		return TST_FAILED;
	}

	return TST_PASSED;
}

const struct tst_suite tst_suite = {
	.suite_name = "IO",
	.tests = {
		{.name = "io_mem",
		 .tst_fn = test_io_mem,
		 .flags = TST_CHECK_MALLOC},

		{.name = "io_sub_io",
		 .tst_fn = test_io_sub_io,
		 .flags = TST_CHECK_MALLOC},

		{.name = "io_size_rem",
		 .tst_fn = test_io_size_rem,
		 .flags = TST_CHECK_MALLOC},

		{.name = "io_file",
		 .tst_fn = test_io_file,
		 .flags = TST_CHECK_MALLOC | TST_TMPDIR},

		{.name = "io_fd",
		 .tst_fn = test_io_fd,
		 .flags = TST_CHECK_MALLOC | TST_TMPDIR},

		{.name = "io_fd_narrow",
		 .tst_fn = test_io_fd_narrow,
		 .flags = TST_CHECK_MALLOC | TST_TMPDIR},

		{.name = "io_next_block",
		 .tst_fn = test_io_next_block,
		 .flags = TST_CHECK_MALLOC | TST_TMPDIR},

		{.name = "io_block",
		 .tst_fn = test_io_block,
		 .flags = TST_CHECK_MALLOC | TST_TMPDIR},

		{.name = "io_fill",
		 .tst_fn = test_io_fill},

		{.name = "io_read_all",
		 .tst_fn = test_io_read_all,
		 .flags = TST_CHECK_MALLOC},

		{.name = "io_read_all_mem",
		 .tst_fn = test_io_read_all_mem,
		 .flags = TST_CHECK_MALLOC},

		{.name = "io_flush",
		 .tst_fn = test_io_flush},

		{.name = "io_wbuffer",
		 .tst_fn = test_io_wbuffer,
		 .flags = TST_CHECK_MALLOC},

		{.name = NULL},
	}
};
