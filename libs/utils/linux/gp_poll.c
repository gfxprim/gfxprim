//SPDX-License-Identifier: LGPL-2.0-or-later
/*

   Copyright (c) 2019-2023 Cyril Hrubis <metan@ucw.cz>

 */

#include <errno.h>
#include <string.h>
#include <sys/epoll.h>

#include <core/gp_debug.h>
#include <utils/gp_poll.h>

/*
 * Events that are being processed by gp_poll_wait().
 *
 * There is more than one if gp_poll_wait() was called from a callback.
 */
struct gp_poll_batch {
	struct epoll_event events[16];
	int cnt;
	struct gp_poll_batch *prev;
};

void gp_poll_clear(gp_poll *self)
{
	GP_DEBUG(2, "Clearing all fds");

	if (self->ep_fd > 0)
		close(self->ep_fd);

	self->ep_fd = -1;
}

int gp_poll_add(gp_poll *self, gp_fd *fd)
{
	GP_DEBUG(2, "Adding fd %i event %p priv %p", fd->fd, fd->event, fd->priv);

	if (self->ep_fd <= 0) {
		GP_DEBUG(3, "Opening epoll instance");
		self->ep_fd = epoll_create(1);
		if (self->ep_fd < 0) {
			GP_WARN("epoll_create() failed: %s", strerror(errno));
			return -1;
		}
	}

	struct epoll_event ev = {
		.data = {.ptr = fd},
		.events = fd->events,
	};

	epoll_ctl(self->ep_fd, EPOLL_CTL_ADD, fd->fd, &ev);

	gp_dlist_push_head(&self->fds, &fd->lhead);

	return 0;
}

/* Makes sure that the callback is not called for a removed fd */
static void batch_rem(gp_poll *self, gp_fd *fd)
{
	struct gp_poll_batch *batch;
	int i;

	for (batch = self->batch; batch; batch = batch->prev) {
		for (i = 0; i < batch->cnt; i++) {
			if (batch->events[i].data.ptr == fd)
				batch->events[i].data.ptr = NULL;
		}
	}
}

int gp_poll_rem(gp_poll *self, gp_fd *fd)
{
	GP_DEBUG(2, "Removing fd %i event %p priv %p", fd->fd, fd->event, fd->priv);

	struct epoll_event ev = {
		.data = {.ptr = fd},
		.events = fd->events,
	};

	epoll_ctl(self->ep_fd, EPOLL_CTL_DEL, fd->fd, &ev);

	batch_rem(self, fd);

	gp_dlist_rem(&self->fds, &fd->lhead);

	if (!self->fds.cnt) {
		GP_DEBUG(3, "Closing epoll instance");
		close(self->ep_fd);
		self->ep_fd = -1;
	}

	return 0;
}

int gp_poll_mod(gp_poll *self, gp_fd *fd, uint32_t events)
{
	GP_DEBUG(2, "Modifying fd %i events %08x -> %08x", fd->fd, fd->events, events);

	struct epoll_event ev = {
		.data = {.ptr = fd},
		.events = events,
	};

	if (epoll_ctl(self->ep_fd, EPOLL_CTL_MOD, fd->fd, &ev)) {
		GP_WARN("epoll_ctl() failed: %s", strerror(errno));
		return -1;
	}

	fd->events = events;

	return 0;
}

gp_fd *gp_poll_rem_by_fd(gp_poll *self, int fd)
{
	gp_fd *ret;
	gp_dlist_head *i;

	GP_LIST_FOREACH(&self->fds, i) {
		ret = GP_LIST_ENTRY(i, gp_fd, lhead);

		if (ret->fd == fd)
			break;
	}

	if (i) {
		gp_poll_rem(self, ret);
		return ret;
	}

	return NULL;
}

int gp_poll_wait(gp_poll *self, int timeout_ms)
{
	struct gp_poll_batch batch = {.prev = self->batch};
	int i, ret = 0;

	batch.cnt = epoll_wait(self->ep_fd, batch.events,
	                       GP_ARRAY_SIZE(batch.events), timeout_ms);

	self->batch = &batch;

	for (i = 0; i < batch.cnt; i++) {
		gp_fd *fd = batch.events[i].data.ptr;

		/* Removed by one of the previous callbacks */
		if (!fd)
			continue;

		fd->revents = batch.events[i].events;

		switch (fd->event(fd)) {
		case GP_POLL_RET_OK:
		break;
		case GP_POLL_RET_REM:
			/* May have been removed by the callback already */
			if (batch.events[i].data.ptr)
				gp_poll_rem(self, fd);
		break;
		default:
			GP_WARN("Invalid event() callback return value!");
			ret = -1;
			goto exit;
		}
	}

exit:
	self->batch = batch.prev;

	return ret;
}
