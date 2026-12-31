// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2009-2013 Cyril Hrubis <metan@ucw.cz>
 */

#include <errno.h>

#include <core/gp_debug.h>

#include <loaders/gp_loaders.h>

#include "cpu_timer.h"
#include "image_cache.h"
#include "image_list.h"
#include "image_loader.h"

static struct image_cache *img_cache;
static struct image_list *img_list;
static gp_container *cur_cont;

/* Current image header, set only until the image is loaded and cached. */
static gp_size cur_w;
static gp_size cur_h;
static gp_storage *cur_meta_data;

int image_loader_init(const char *args[], unsigned int cache_max_bytes)
{
	img_cache = image_cache_create(cache_max_bytes);

	if (!img_cache) {
		GP_WARN("Failed to initialize image cache (size=%u)",
		        cache_max_bytes);
	}

	img_list = image_list_create(args);

	if (!img_list) {
		GP_FATAL("Failed to initialize image list");
		return 1;
	}

	return 0;
}

static int load_cur(gp_pixmap **img, gp_image_info *info, gp_progress_cb *callback)
{
	if (cur_cont)
		return gp_container_load_ex(cur_cont, img, info, callback);

	return gp_load_image_ex(image_list_img_path(img_list), img, info, callback);
}

static void drop_cur_header(void)
{
	gp_storage_destroy(cur_meta_data);
	cur_meta_data = NULL;
	cur_w = 0;
	cur_h = 0;
}

static int load_header(gp_progress_cb *callback)
{
	gp_image_info info = {.meta_data = gp_storage_create()};

	errno = EINVAL;

	if (load_cur(NULL, &info, callback) || !info.w || !info.h) {
		gp_storage_destroy(info.meta_data);
		return 1;
	}

	cur_meta_data = info.meta_data;
	cur_w = info.w;
	cur_h = info.h;

	return 0;
}

int image_loader_get_size(gp_progress_cb *callback, gp_size *w, gp_size *h)
{
	int err;

	if (!image_cache_get(img_cache, NULL, NULL, w, h, 0, image_loader_img_path()))
		return 0;

	if (!cur_w && load_header(callback)) {
		if (cur_cont)
			return 1;

		err = errno;

		/* Try containers */
		cur_cont = gp_container_open(image_list_img_path(img_list));

		if (!cur_cont || load_header(callback)) {
			if (cur_cont)
				gp_container_close(cur_cont);
			cur_cont = NULL;
			errno = err;
			return 1;
		}
	}

	*w = cur_w;
	*h = cur_h;

	return 0;
}

gp_pixmap *image_loader_get_image(gp_progress_cb *callback, int elevate,
                                  gp_size w, gp_size h)
{
	gp_image_info info = {.hint_w = w, .hint_h = h};
	const char *path = image_loader_img_path();
	gp_size orig_w, orig_h;
	struct cpu_timer timer;
	gp_pixmap *img;

	if (!image_cache_get(img_cache, &img, NULL, &orig_w, &orig_h, elevate, path)) {
		if (img->w >= w && img->h >= h)
			return img;

		/* There is nothing bigger to load */
		if (img->w == orig_w && img->h == orig_h)
			return img;
	}

	cpu_timer_start(&timer, "Loading");

	info.meta_data = gp_storage_create();

	if (load_cur(&img, &info, callback)) {
		gp_storage_destroy(info.meta_data);
		return NULL;
	}

	/* Replaces the smaller image, if there was any */
	image_cache_put(img_cache, img, info.meta_data, info.w, info.h, path);
	drop_cur_header();

	cpu_timer_stop(&timer);

	return img;
}

gp_storage *image_loader_get_meta_data(void)
{
	gp_storage *meta_data = cur_meta_data;

	image_cache_get(img_cache, NULL, &meta_data, NULL, NULL, 0,
	                image_loader_img_path());

	return meta_data;
}

const char *image_loader_img_path(void)
{
	//TODO: Make this more elegant
	static char path[512];

	if (cur_cont) {
		snprintf(path, sizeof(path), "%s:%u",
		         image_list_img_path(img_list), cur_cont->cur_img);
		return path;
	}

	return image_list_img_path(img_list);
}

const char *image_loader_img_name(void)
{
	return image_list_img_path(img_list);
}

void image_loader_seek(enum img_seek_offset offset, int whence)
{
	drop_cur_header();

	if (cur_cont) {
		switch (offset) {
		case IMG_FIRST:
		case IMG_LAST:
		//TODO  do something better for IMG_DIR
		case IMG_DIR:
			gp_container_close(cur_cont);
			cur_cont = NULL;
			goto list_seek;
		case IMG_CUR:
		break;
		}
		/*
		 * TODO: We should be able to count how much
		 *       we get out of the container and seek
		 *       N images in the list
		 *
		 *       What about wrapping around?
		 */
		if (gp_container_seek(cur_cont, whence, GP_SEEK_CUR)) {
			gp_container_close(cur_cont);
			cur_cont = NULL;
			goto list_seek;
		}

		return;
	}

list_seek:

	switch (offset) {
	case IMG_FIRST:
		image_list_first(img_list);
	break;
	case IMG_LAST:
		image_list_last(img_list);
	break;
	case IMG_CUR:
	break;
	case IMG_DIR:
		image_list_dir_move(img_list, whence);
		return;
	}

	if (!whence)
		return;

	image_list_move(img_list, whence);
}

unsigned int image_loader_count(void)
{
	return image_list_count(img_list);
}

unsigned int image_loader_pos(void)
{
	return image_list_pos(img_list);
}

int image_loader_is_in_dir(void)
{
	return image_list_dir_count(img_list) != 0;
}

unsigned int image_loader_dir_count(void)
{
	return image_list_dir_count(img_list);
}

unsigned int image_loader_dir_pos(void)
{
	return image_list_dir_pos(img_list);
}

void image_loader_drop_cache(void)
{
	drop_cur_header();
	image_cache_drop(img_cache);
}

void image_loader_destroy(void)
{
	GP_DEBUG(1, "Destroying loader");
	drop_cur_header();
	GP_DEBUG(1, "Destroying cache");
	image_cache_destroy(img_cache);
	GP_DEBUG(1, "Destroying image list");
	image_list_destroy(img_list);
}
