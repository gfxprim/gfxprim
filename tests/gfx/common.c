// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2009-2013 Cyril Hrubis <metan@ucw.cz>
 */

#include <stdio.h>
#include <string.h>

#include <core/gp_fill.h>
#include <core/gp_get_put_pixel.h>
#include <gfx/gp_line.h>

#include "tst_test.h"
#include "common.h"

static void dump_buffer(const char *pattern, int w, int h)
{
	int x, y;

	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++)
			printf("%2x ", (uint8_t)pattern[x + y * w]);
		printf("\n");
	}
}

void dump_buffers(const char *pattern, const gp_pixmap *c)
{
	printf("Expected pattern:\n");
	dump_buffer(pattern, c->w, c->h);
	printf("Rendered pattern:\n");
	dump_buffer((char*)c->pixels, c->w, c->h);
	printf("Difference:\n");

	unsigned int x, y;

	for (y = 0; y < c->h; y++) {
		for (x = 0; x < c->w; x++) {
			unsigned int idx = x + y * c->w;
			char p = ((char*)c->pixels)[idx];

			if (pattern[idx] != p) {
				/* TODO: we expect background to be 0 */
				if (p == 0)
					printf(" x ");
				else
					printf(" * ");
			} else {
				printf("%2x ", (uint8_t)pattern[idx]);
			}

		}

		printf("\n");
	}
}

int compare_buffers(const char *pattern, const gp_pixmap *c)
{
	gp_size x, y;
	int err = 0;

	for (x = 0; x < c->w; x++) {
		for (y = 0; y < c->h; y++) {
			unsigned int idx = x + y * c->w;

			if (pattern[idx] != ((char*)c->pixels)[idx])
				err++;
		}
	}

	if (err)
		dump_buffers(pattern, c);

	return err;
}

#define CANARY_BYTES 100

gp_pixmap *pixmap_alloc_canary(gp_size w, gp_size h, gp_pixel_type ptype)
{
	gp_pixmap *ret = gp_pixmap_alloc(w, h, ptype);

	if (!ret)
		return NULL;

	free(ret->pixels);

	size_t size = ret->bytes_per_row * h;

	ret->pixels = malloc(size + 2 * CANARY_BYTES);
	if (!ret->pixels) {
		free(ret);
		return NULL;
	}

	memset(ret->pixels, 0, size + 2 * CANARY_BYTES);
	ret->pixels += CANARY_BYTES;

	return ret;
}

void pixmap_free_canary(gp_pixmap *pixmap)
{
	free(pixmap->pixels - CANARY_BYTES);
	free(pixmap);
}

int check_canary(gp_pixmap *pixmap)
{
	unsigned int i, ret = 0;
	unsigned char *sc = pixmap->pixels - CANARY_BYTES;
	unsigned char *ec = pixmap->pixels + pixmap->bytes_per_row * pixmap->h;

	for (i = 0; i < CANARY_BYTES; i++) {
		if (sc[i]) {
			tst_msg("Corrupted memmory %i bytes before pixmap", -(i - 50));
			ret = 1;
		}
	}

	for (i = 0; i < CANARY_BYTES; i++) {
		if (ec[i]) {
			tst_msg("Corrupted memmory %i bytes after pixmap", i);
			ret = 1;
		}
	}

	return ret;
}

static unsigned int rnd(unsigned int *seed, unsigned int max)
{
	*seed = *seed * 1103515245 + 12345;

	return (*seed >> 8) % max;
}

static void draw_line(gp_pixmap *p, gp_coord x0, gp_coord y0,
                      gp_coord x1, gp_coord y1, int r)
{
	if (r < 0)
		gp_line(p, x0, y0, x1, y1, 1);
	else
		gp_line_th(p, x0, y0, x1, y1, r, 1);
}

int check_shifted_lines(gp_pixel_type ptype, int r)
{
	const gp_size size = 100;
	gp_pixmap *big = gp_pixmap_alloc(size, size, ptype);
	unsigned int seed = 42, i, fails = 0, drawn = 0;
	gp_coord x, y;

	if (!big) {
		tst_err("Failed to allocate pixmap");
		return TST_UNTESTED;
	}

	for (i = 0; i < 1000; i++) {
		/* End points well outside of the large pixmap for a third of the lines */
		int span = rnd(&seed, 3) ? size : 10 * size;
		gp_coord off = (span - size) / 2;
		gp_coord x0 = rnd(&seed, span) - off, y0 = rnd(&seed, span) - off;
		gp_coord x1 = rnd(&seed, span) - off, y1 = rnd(&seed, span) - off;
		gp_size w = 1 + rnd(&seed, 30), h = 1 + rnd(&seed, 30);
		gp_coord ox = rnd(&seed, size - w), oy = rnd(&seed, size - h);
		gp_pixmap *small = pixmap_alloc_canary(w, h, ptype);
		int diff = 0;

		if (!small) {
			tst_err("Failed to allocate pixmap");
			gp_pixmap_free(big);
			return TST_UNTESTED;
		}

		/* Short lines too */
		if (rnd(&seed, 3) == 0) {
			x1 = x0 + rnd(&seed, 9) - 4;
			y1 = y0 + rnd(&seed, 9) - 4;
		}

		gp_fill(big, 0);
		draw_line(big, x0, y0, x1, y1, r);
		draw_line(small, x0 - ox, y0 - oy, x1 - ox, y1 - oy, r);

		for (y = 0; y < (gp_coord)h; y++) {
			for (x = 0; x < (gp_coord)w; x++) {
				gp_pixel p = gp_getpixel_raw(small, x, y);

				diff += p != gp_getpixel_raw(big, x + ox, y + oy);
				drawn += !!p;
			}
		}

		if (diff || check_canary(small)) {
			if (fails++ < 5) {
				tst_msg("Line %i,%i-%i,%i r=%i differs in %ux%u+%i+%i",
				        x0, y0, x1, y1, r, w, h, ox, oy);
			}
		}

		pixmap_free_canary(small);
	}

	gp_pixmap_free(big);

	/* Make sure that the lines were actually drawn */
	if (!drawn) {
		tst_msg("No pixels were drawn");
		return TST_FAILED;
	}

	return fails ? TST_FAILED : TST_PASSED;
}
