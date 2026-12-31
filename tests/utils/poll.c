// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <stdlib.h>
#include <unistd.h>
#include <utils/gp_poll.h>

#include "tst_test.h"

static int called;

static enum gp_poll_event_ret count_event(gp_fd *self)
{
	(void) self;

	called++;

	return GP_POLL_RET_OK;
}

static int open_pipe(int fds[2])
{
	if (pipe(fds)) {
		tst_msg("pipe() failed");
		return 1;
	}

	return 0;
}

static int poll_mod(void)
{
	gp_poll poll = {};
	int fds[2];
	int ret = TST_FAILED;
	gp_fd fd = {
		.fd = -1,
		.event = count_event,
		.events = GP_POLLIN,
	};

	if (open_pipe(fds))
		return TST_UNTESTED;

	fd.fd = fds[0];
	called = 0;

	if (gp_poll_add(&poll, &fd)) {
		tst_msg("gp_poll_add() failed");
		goto exit;
	}

	if (write(fds[1], "a", 1) != 1) {
		tst_msg("write() failed");
		goto exit;
	}

	gp_poll_wait(&poll, 0);
	if (called != 1) {
		tst_msg("Callback called %i times expected 1", called);
		goto exit;
	}

	if (gp_poll_mod(&poll, &fd, 0)) {
		tst_msg("gp_poll_mod() failed");
		goto exit;
	}

	if (fd.events != 0) {
		tst_msg("fd.events not updated");
		goto exit;
	}

	gp_poll_wait(&poll, 0);
	if (called != 1) {
		tst_msg("Callback called after events were cleared");
		goto exit;
	}

	if (gp_poll_mod(&poll, &fd, GP_POLLIN)) {
		tst_msg("gp_poll_mod() failed");
		goto exit;
	}

	gp_poll_wait(&poll, 0);
	if (called != 2) {
		tst_msg("Callback not called after events were restored");
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_poll_rem(&poll, &fd);
	close(fds[0]);
	close(fds[1]);
	return ret;
}

/*
 * Removing the last fd closes the epoll instance, adding a fd afterwards has
 * to open a new one.
 */
static int poll_rem_add(void)
{
	gp_poll poll = {};
	int fds[2], ret = TST_FAILED;
	gp_fd fd = {
		.fd = -1,
		.event = count_event,
		.events = GP_POLLIN,
	};

	if (open_pipe(fds))
		return TST_UNTESTED;

	fd.fd = fds[0];
	called = 0;

	gp_poll_add(&poll, &fd);
	gp_poll_rem(&poll, &fd);

	if (poll.ep_fd != -1) {
		tst_msg("Epoll fd %i not reset after the last fd was removed", poll.ep_fd);
		goto exit;
	}

	gp_poll_add(&poll, &fd);

	if (write(fds[1], "a", 1) != 1) {
		tst_msg("write() failed");
		goto exit;
	}

	if (gp_poll_wait(&poll, 0)) {
		tst_msg("gp_poll_wait() failed");
		goto exit;
	}

	if (called != 1) {
		tst_msg("Callback called %i times expected 1", called);
		goto exit;
	}

	ret = TST_PASSED;
exit:
	gp_poll_rem(&poll, &fd);
	close(fds[0]);
	close(fds[1]);
	return ret;
}

enum rem_action {
	/* Removes and frees the other fd */
	REM_OTHER,
	/* Removes the other fd and adds it back */
	REM_READD,
	/* The other fd is removed and freed in a nested gp_poll_wait() */
	REM_NESTED,
	/* Removes and frees itself */
	REM_SELF,
	/* Removes itself and returns GP_POLL_RET_REM as well */
	REM_SELF_TWICE,
};

static gp_poll rem_poll;
static gp_fd *rem_fds[2];
static enum rem_action rem_action;

static void rem_free(int i)
{
	if (!rem_fds[i])
		return;

	gp_poll_rem(&rem_poll, rem_fds[i]);
	free(rem_fds[i]);
	rem_fds[i] = NULL;
}

static enum gp_poll_event_ret rem_event(gp_fd *self)
{
	int me = self == rem_fds[1];

	called++;

	switch (rem_action) {
	case REM_OTHER:
		rem_free(!me);
	break;
	case REM_READD:
		gp_poll_rem(&rem_poll, rem_fds[!me]);
		gp_poll_add(&rem_poll, rem_fds[!me]);
	break;
	case REM_NESTED:
		rem_action = REM_OTHER;
		gp_poll_wait(&rem_poll, 0);
	break;
	case REM_SELF:
		rem_free(me);
	break;
	case REM_SELF_TWICE:
		gp_poll_rem(&rem_poll, self);
		return GP_POLL_RET_REM;
	}

	return GP_POLL_RET_OK;
}

struct rem_test {
	enum rem_action action;
	/* Expected number of callback calls */
	int called;
	/* Expected number of fds left in the poll */
	size_t left;
};

/*
 * Events for both fds are returned by a single epoll_wait(), the callbacks
 * remove fds from the poll.
 */
static int poll_rem_callback(struct rem_test *t)
{
	int fds[2][2], i, ret = TST_FAILED;

	if (open_pipe(fds[0]))
		return TST_UNTESTED;

	if (open_pipe(fds[1])) {
		close(fds[0][0]);
		close(fds[0][1]);
		return TST_UNTESTED;
	}

	rem_action = t->action;
	called = 0;

	for (i = 0; i < 2; i++) {
		rem_fds[i] = malloc(sizeof(gp_fd));

		if (!rem_fds[i]) {
			tst_msg("malloc() failed");
			ret = TST_UNTESTED;
			goto exit;
		}

		*rem_fds[i] = (gp_fd) {
			.fd = fds[i][0],
			.event = rem_event,
			.events = GP_POLLIN,
		};

		gp_poll_add(&rem_poll, rem_fds[i]);

		if (write(fds[i][1], "a", 1) != 1) {
			tst_msg("write() failed");
			goto exit;
		}
	}

	if (gp_poll_wait(&rem_poll, 0)) {
		tst_msg("gp_poll_wait() failed");
		goto exit;
	}

	if (called != t->called) {
		tst_msg("Callback called %i times expected %i", called, t->called);
		goto exit;
	}

	if (gp_poll_fds(&rem_poll) != t->left) {
		tst_msg("Have %zu fds in the poll expected %zu",
		        gp_poll_fds(&rem_poll), t->left);
		goto exit;
	}

	/* The rest of the fds has to be still polled */
	called = 0;
	rem_action = REM_SELF;
	gp_poll_wait(&rem_poll, 0);

	if (called != (int)t->left) {
		tst_msg("Callback called %i times expected %zu in the second poll",
		        called, t->left);
		goto exit;
	}

	ret = TST_PASSED;
exit:
	for (i = 0; i < 2; i++) {
		if (t->action == REM_SELF_TWICE)
			free(rem_fds[i]);
		else
			rem_free(i);

		rem_fds[i] = NULL;

		close(fds[i][0]);
		close(fds[i][1]);
	}

	return ret;
}

#define POLL_REM_TEST(tname, ...) \
	{.name = "Poll rem " tname, \
	 .tst_fn = poll_rem_callback, \
	 .data = &(struct rem_test){__VA_ARGS__}, \
	 .flags = TST_CHECK_MALLOC}

const struct tst_suite tst_suite = {
	.suite_name = "Poll testsuite",
	.tests = {
		{.name = "Poll mod",
		 .tst_fn = poll_mod,
		 .flags = TST_CHECK_MALLOC},
		{.name = "Poll rem then add",
		 .tst_fn = poll_rem_add,
		 .flags = TST_CHECK_MALLOC},
		POLL_REM_TEST("other fd from callback", REM_OTHER, 1, 1),
		POLL_REM_TEST("and add other fd from callback", REM_READD, 1, 2),
		POLL_REM_TEST("other fd from nested poll", REM_NESTED, 2, 1),
		POLL_REM_TEST("itself from callback", REM_SELF, 2, 0),
		POLL_REM_TEST("itself twice from callback", REM_SELF_TWICE, 2, 0),
		{.name = NULL},
	}
};
