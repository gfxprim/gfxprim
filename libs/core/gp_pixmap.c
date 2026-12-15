// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2011 Jiri "BlueBear" Dluhos
 *                         <jiri.bluebear.dluhos@gmail.com>
 *
 * Copyright (C) 2009-2023 Cyril Hrubis <metan@ucw.cz>
 */

#include <errno.h>
#include <string.h>

#include <core/gp_debug.h>
#include <core/gp_transform.h>
#include <core/gp_pixel.h>
#include <core/gp_get_put_pixel.h>
#include <core/gp_blit.h>
#include <core/gp_pixmap.h>

static uint32_t get_bpr(uint32_t bpp, uint32_t w)
{
	uint64_t bits_per_row = (uint64_t)bpp * w;
	uint8_t padd = !!(bits_per_row % 8);

	if (bits_per_row / 8 + padd > UINT32_MAX) {
		GP_WARN("Pixmap too wide %u (overflow detected)", w);
		return 0;
	}

	return bits_per_row / 8 + padd;
}

/*
 * Zeroes the bytes at the end of the rows that are not fully used by pixels,
 * the bits that pad rows of pixel types smaller than a byte and the stride.
 *
 * Drawing writes only pixels inside the width, while image writers save
 * whole rows, so the padding would be saved uninitialized.
 */
static void zero_padding(uint8_t *pixels, uint32_t bpp, gp_size w, gp_size h,
                         size_t bpr)
{
	size_t used = (uint64_t)bpp * w / 8;
	gp_size y;

	if (used == bpr)
		return;

	/* Usually just the last byte of a row without a stride */
	if (bpr - used == 1) {
		for (y = 0; y < h; y++)
			pixels[y * bpr + used] = 0;
		return;
	}

	for (y = 0; y < h; y++)
		memset(pixels + y * bpr + used, 0, bpr - used);
}

gp_pixmap *gp_pixmap_alloc_ex(gp_size w, gp_size h, gp_pixel_type type, uint32_t stride)
{
	gp_pixmap *pixmap;
	uint32_t bpp;
	size_t bpr = 0;
	void *pixels;
	int err;

	if (!GP_VALID_PIXELTYPE(type)) {
		GP_WARN("Invalid pixel type %u", type);
		errno = EINVAL;
		return NULL;
	}

	GP_DEBUG(1, "Allocating pixmap %u x %u - %s",
	         w, h, gp_pixel_type_name(type));

	pixmap = malloc(sizeof(gp_pixmap));
	if (!pixmap) {
		GP_DEBUG(1, "Malloc failed :(");
		errno = ENOMEM;
		return NULL;
	}

	pixmap->pixmap_allocated = 1;
	pixmap->pixels = NULL;
	pixmap->bytes_per_row = 0;
	pixmap->offset = 0;
	pixmap->gamma = NULL;

	pixmap->w = w;
	pixmap->h = h;

	pixmap->pixel_type = type;

	/* rotation and mirroring */
	gp_pixmap_rotation_set(pixmap, 0, 0, 0);

	if (!w || !h)
		return pixmap;

	bpp = gp_pixel_size(type);

	if (!(bpr = get_bpr(bpp, w))) {
		err = EOVERFLOW;
		goto err;
	}

	if (stride) {
		if (stride < bpr) {
			GP_WARN("Invalid stride %u need at least %u",
				(unsigned int)stride, (unsigned int)bpr);
			err = EINVAL;
			goto err;
		}
		bpr = stride;
	}

	size_t size = bpr * h;

	if (size / h != bpr) {
		GP_WARN("Pixmap too big %u x %u (owerflow detected)", w, h);
		err = EOVERFLOW;
		goto err;
	}

	pixels = malloc(size);
	if (!pixels) {
		GP_WARN("Malloc failed :(");
		free(pixmap);
		errno = ENOMEM;
		return NULL;
	}

	zero_padding(pixels, bpp, w, h, bpr);

	pixmap->pixels = pixels;
	pixmap->pixels_allocated = 1;
	pixmap->bytes_per_row = bpr;

	return pixmap;
err:
	free(pixmap);
	errno = err;
	return NULL;
}

int gp_pixmap_correction_set(gp_pixmap *self, gp_correction_desc *corr_desc)
{
	gp_gamma *old_gamma = self->gamma;

	self->gamma = gp_correction_acquire(self->pixel_type, corr_desc);

	gp_gamma_decref(old_gamma);

	return !self->gamma;
}

void gp_pixmap_free(gp_pixmap *pixmap)
{
	GP_DEBUG(1, "Freeing pixmap (%p)", pixmap);

	if (!pixmap)
		return;

	if (pixmap->pixels_allocated)
		free(pixmap->pixels);

	gp_gamma_decref(pixmap->gamma);

	if (pixmap->pixmap_allocated)
		free(pixmap);
}

gp_pixmap *gp_pixmap_init_ex(gp_pixmap *pixmap, gp_size w, gp_size h,
                             gp_pixel_type type, uint32_t bpr,
                             void *pixels, enum gp_pixmap_init_flags flags)
{
	pixmap->pixels = pixels;
	pixmap->bytes_per_row = bpr;
	pixmap->offset = 0;

	pixmap->w = w;
	pixmap->h = h;

	pixmap->pixel_type = type;

	pixmap->gamma = NULL;

	gp_pixmap_rotation_set(pixmap, 0, 0, 0);

	pixmap->pixels_allocated = !!(flags & GP_PIXMAP_FREE_PIXELS);
	pixmap->pixmap_allocated = !!(flags & GP_PIXMAP_FREE_PIXMAP);

	return pixmap;
}

gp_pixmap *gp_pixmap_init(gp_pixmap *pixmap, gp_size w, gp_size h,
                          gp_pixel_type type, void *pixels,
			  enum gp_pixmap_init_flags flags)
{
	uint32_t bpp = gp_pixel_size(type);

	return gp_pixmap_init_ex(pixmap, w, h, type, get_bpr(bpp, w), pixels, flags);
}

int gp_pixmap_resize(gp_pixmap *pixmap, gp_size w, gp_size h)
{
	uint32_t bpp = gp_pixel_size(pixmap->pixel_type);
	void *pixels;

	if (!pixmap->pixels_allocated)
		return EINVAL;

	uint32_t bpr = get_bpr(bpp, w);
	size_t size = bpr * h;

	if (!bpr || size / h != bpr) {
		GP_WARN("Pixmap too big %u x %u (owerflow detected)", w, h);
		return EOVERFLOW;
	}

	pixels = realloc(pixmap->pixels, size);
	if (!pixels)
		return ENOMEM;

	zero_padding(pixels, bpp, w, h, bpr);

	pixmap->w = w;
	pixmap->h = h;
	pixmap->bytes_per_row = bpr;
	pixmap->pixels = pixels;

	return 0;
}

gp_pixmap *gp_pixmap_copy(const gp_pixmap *src, enum gp_pixmap_copy_flags flags)
{
	gp_pixmap *new;
	uint8_t *pixels;

	if (!src)
		return NULL;

	new = malloc(sizeof(gp_pixmap));
	pixels = malloc(src->bytes_per_row * src->h);

	if (!pixels || !new) {
		free(pixels);
		free(new);
		GP_WARN("Malloc failed :(");
		errno = ENOMEM;
		return NULL;
	}

	new->pixels = pixels;
	new->pixmap_allocated = 1;

	if (flags & GP_PIXMAP_COPY_PIXELS) {
		memcpy(pixels, src->pixels, src->bytes_per_row * src->h);
	} else {
		zero_padding(pixels, gp_pixel_size(src->pixel_type),
		             src->w, src->h, src->bytes_per_row);
	}

	new->bytes_per_row = src->bytes_per_row;
	new->offset        = 0;

	new->w = src->w;
	new->h = src->h;

	new->pixel_type = src->pixel_type;

	if (flags & GP_PIXMAP_COPY_ROTATION)
		gp_pixmap_rotation_copy(src, new);
	else
		gp_pixmap_rotation_set(new, 0, 0, 0);

	if (flags & GP_PIXMAP_COPY_GAMMA)
		new->gamma = gp_gamma_incref(src->gamma);
	else
		new->gamma = NULL;

	new->pixels_allocated = 1;

	return new;
}


gp_pixmap *gp_pixmap_convert_alloc(const gp_pixmap *src,
                                   gp_pixel_type dst_pixel_type)
{
	int w = gp_pixmap_w(src);
	int h = gp_pixmap_h(src);

	gp_pixmap *ret = gp_pixmap_alloc(w, h, dst_pixel_type);

	if (ret == NULL)
		return NULL;

	/*
	 * Fill the buffer with zeroes, otherwise it will
	 * contain random data which will generate mess
	 * when converting image with alpha channel.
	 */
	memset(ret->pixels, 0, ret->bytes_per_row * ret->h);

	gp_blit(src, 0, 0, w, h, ret, 0, 0);

	return ret;
}

gp_pixmap *gp_pixmap_convert(const gp_pixmap *src, gp_pixmap *dst)
{
	//TODO: Asserts
	int w = gp_pixmap_w(src);
	int h = gp_pixmap_h(src);

	/*
	 * Fill the buffer with zeroes, otherwise it will
	 * contain random data which will generate mess
	 * when converting image with alpha channel.
	 */
	memset(dst->pixels, 0, dst->bytes_per_row * dst->h);

	gp_blit(src, 0, 0, w, h, dst, 0, 0);

	return dst;
}

gp_pixmap *gp_sub_pixmap_alloc(const gp_pixmap *pixmap,
                               gp_coord x, gp_coord y, gp_size w, gp_size h)
{
	gp_pixmap *res = malloc(sizeof(gp_pixmap));

	if (!res) {
		GP_WARN("Malloc failed :(");
		errno = ENOMEM;
		return NULL;
	}

	res->pixmap_allocated = 1;

	return gp_sub_pixmap(pixmap, res, x, y, w, h);
}

gp_pixmap *gp_sub_pixmap(const gp_pixmap *src, gp_pixmap *subpixmap,
                         gp_coord x, gp_coord y, gp_size w, gp_size h)
{
	GP_CHECK(src, "NULL pixmap");

	GP_TRANSFORM_RECT(src, x, y, w, h);

	if (src->w <= (gp_size)x)
		w = 0;
	else if (src->w - x < w)
		w = src->w - x;

	if (src->h <= (gp_size)y)
		h = 0;
	else if (src->h - y < h)
		h = src->h - y;

	subpixmap->bytes_per_row = src->bytes_per_row;
	subpixmap->offset = gp_pixel_addr_offset(src, x);

	subpixmap->w = w;
	subpixmap->h = h;

	subpixmap->pixel_type = src->pixel_type;

	/* gamma */
	subpixmap->gamma = gp_gamma_incref(src->gamma);

	/* rotation and mirroring */
	gp_pixmap_rotation_copy(src, subpixmap);

	subpixmap->pixels = GP_PIXEL_ADDR(src, x, y);

	subpixmap->pixels_allocated = 0;

	return subpixmap;
}

void gp_pixmap_print_info(const gp_pixmap *self)
{
	printf("Pixmap info\n");
	printf("------------\n");
	printf("Size\t%ux%u\n", self->w, self->h);
	printf("BPP\t%u\n", gp_pixel_size(self->pixel_type));
	printf("BPR\t%u\n", self->bytes_per_row);
	printf("Pixel\t%s (%u)\n", gp_pixel_type_name(self->pixel_type),
	       self->pixel_type);
	printf("Offset\t%u (only unaligned pixel types)\n", self->offset);
	printf("Flags\taxes_swap=%u x_swap=%u y_swap=%u pixmap_allocated=%u pixels_allocated=%u\n",
	       self->axes_swap, self->x_swap, self->y_swap, self->pixmap_allocated, self->pixels_allocated);

	if (self->gamma)
		gp_gamma_print(self->gamma);
}

/*
 * The pixmap rotations consists of two cyclic permutation groups that are
 * mirrored.
 *
 * The flags change as follows:
 *
 * Clockwise group:
 *
 * x_swap y_swap axes_swap
 *      0      0         0
 *      1      0         1
 *      1      1         0
 *      0      1         1
 *
 * And mirrored counter clockwise group:
 *
 * x_swap y_swap axes_swap
 *      0      0         1
 *      1      0         0
 *      1      1         1
 *      0      1         0
 *
 * Also note that at any point doing the rotation twice (i.e. rotation by 180
 * degrees) just inverts the x_swap and y_swap flags.
 */
static void pixmap_rotate_cw(gp_pixmap *pixmap)
{
	pixmap->axes_swap = !pixmap->axes_swap;

	if (!pixmap->x_swap && !pixmap->y_swap) {
		pixmap->x_swap = 1;
		return;
	}

	if (pixmap->x_swap && !pixmap->y_swap) {
		pixmap->y_swap = 1;
		return;
	}

	if (pixmap->x_swap && pixmap->y_swap) {
		pixmap->x_swap = 0;
		return;
	}

	pixmap->y_swap  = 0;
}

static void pixmap_rotate_ccw(gp_pixmap *pixmap)
{
	pixmap->axes_swap = !pixmap->axes_swap;

	if (!pixmap->x_swap && !pixmap->y_swap) {
		pixmap->y_swap = 1;
		return;
	}

	if (pixmap->x_swap && !pixmap->y_swap) {
		pixmap->x_swap = 0;
		return;
	}

	if (pixmap->x_swap && pixmap->y_swap) {
		pixmap->y_swap = 0;
		return;
	}

	pixmap->x_swap  = 1;
}

void gp_pixmap_rotate(gp_pixmap *pixmap, gp_symmetry symmetry)
{
	switch (symmetry) {
	case GP_ROTATE_90:
		pixmap_rotate_cw(pixmap);
	break;
	case GP_ROTATE_180:
		pixmap->y_swap = !pixmap->y_swap;
		pixmap->x_swap = !pixmap->x_swap;
	break;
	case GP_ROTATE_CCW:
		pixmap_rotate_ccw(pixmap);
	break;
	case GP_MIRROR_H:
		pixmap->y_swap = !pixmap->y_swap;
	break;
	case GP_MIRROR_V:
		pixmap->x_swap = !pixmap->x_swap;
	break;
	case GP_ROTATE_INVALID:
	break;
	}
}

int gp_pixmap_equal(const gp_pixmap *pixmap1, const gp_pixmap *pixmap2)
{
	if (pixmap1->pixel_type != pixmap2->pixel_type)
		return 0;

	if (gp_pixmap_w(pixmap1) != gp_pixmap_w(pixmap2))
		return 0;

	if (gp_pixmap_h(pixmap1) != gp_pixmap_h(pixmap2))
		return 0;

	gp_coord x, y, w = gp_pixmap_w(pixmap1), h = gp_pixmap_h(pixmap1);

	for (x = 0; x < w; x++)
		for (y = 0; y < h; y++)
			if (gp_getpixel(pixmap1, x, y) != gp_getpixel(pixmap2, x, y))
				return 0;

	return 1;
}
