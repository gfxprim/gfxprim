// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * SVG loader 2D affine transformations.
 */

#ifndef GP_SVG_MATRIX_H
#define GP_SVG_MATRIX_H

#include <math.h>

/*
 * A 2D affine transformation.
 *
 * x' = a*x + c*y + e
 * y' = b*x + d*y + f
 */
struct svg_matrix {
	float a, b, c, d, e, f;
};

#define SVG_MATRIX_IDENTITY ((struct svg_matrix){1, 0, 0, 1, 0, 0})

/* Returns m * n, i.e. n is applied first. */
static inline struct svg_matrix svg_matrix_mul(const struct svg_matrix *m,
                                               const struct svg_matrix *n)
{
	struct svg_matrix r = {
		.a = m->a * n->a + m->c * n->b,
		.b = m->b * n->a + m->d * n->b,
		.c = m->a * n->c + m->c * n->d,
		.d = m->b * n->c + m->d * n->d,
		.e = m->a * n->e + m->c * n->f + m->e,
		.f = m->b * n->e + m->d * n->f + m->f,
	};

	return r;
}

static inline void svg_matrix_apply(const struct svg_matrix *m, float x, float y,
                                    float *rx, float *ry)
{
	*rx = m->a * x + m->c * y + m->e;
	*ry = m->b * x + m->d * y + m->f;
}

static inline struct svg_matrix svg_matrix_translate(float x, float y)
{
	return (struct svg_matrix){1, 0, 0, 1, x, y};
}

static inline struct svg_matrix svg_matrix_scale(float sx, float sy)
{
	return (struct svg_matrix){sx, 0, 0, sy, 0, 0};
}

/* How much a matrix scales lengths, on average over the two axes. */
static inline float svg_matrix_avg_scale(const struct svg_matrix *m)
{
	float sx = sqrtf(m->a * m->a + m->c * m->c);
	float sy = sqrtf(m->b * m->b + m->d * m->d);

	return (sx + sy) * 0.5f;
}

#endif /* GP_SVG_MATRIX_H */
