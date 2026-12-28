// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * SVG loader parser internals, see gp_svg_parse.c and gp_svg_values.c.
 */

#ifndef GP_SVG_PARSE_H
#define GP_SVG_PARSE_H

#include <stddef.h>
#include <stdint.h>
#include <utils/gp_block_alloc.h>

#include "gp_svg_priv.h"

/* Values, gp_svg_values.c */

/*
 * Parses a number in the SVG/CSS syntax.
 *
 * Returns a pointer after the number or NULL if there is no number at str.
 */
__attribute__((visibility ("hidden")))
const char *svg_parse_number(const char *str, float *val);

static inline int svg_is_ws(char c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

__attribute__((visibility ("hidden")))
int svg_parse_len(const char *str, struct svg_len *len);

__attribute__((visibility ("hidden")))
int svg_parse_transform(const char *str, struct svg_matrix *m);

__attribute__((visibility ("hidden")))
int svg_parse_view_box(const char *str, struct svg_view_box *vb);

__attribute__((visibility ("hidden")))
void svg_parse_aspect(const char *str, struct svg_view_box *vb);

/*
 * Sets a property from a presentation attribute or a CSS declaration.
 *
 * Returns zero if the name is not a property we know about.
 */
__attribute__((visibility ("hidden")))
int svg_style_set(gp_balloc_pool **pool, struct svg_style *style,
                  const char *name, const char *val);

/*
 * Parses url(#id), only the same document references are supported.
 *
 * Returns a pointer after the closing parenthesis or NULL if str is not an
 * url(). The id_len is zero for an url() that does not point into the
 * document.
 */
__attribute__((visibility ("hidden")))
const char *svg_parse_url(const char *str, const char **id, size_t *id_len);

/* Accumulates a path */
struct svg_path_builder {
	uint8_t *cmds;
	float *pts;
	size_t cmd_cnt, cmd_size;
	size_t pt_cnt, pt_size;
	/* Limits the total number of points in a document */
	size_t budget;
	/* The start of the subpath, a segment after a close starts there */
	float sx, sy;
	int closed;
	/* E2BIG when out of the budget, ENOMEM on a failed allocation */
	int err;
};

/* Path data from the d attribute */
__attribute__((visibility ("hidden")))
void svg_parse_path_data(struct svg_path_builder *pb, const char *str);

/* Points from polyline and polygon */
__attribute__((visibility ("hidden")))
void svg_parse_points(struct svg_path_builder *pb, const char *str, int close);

/*
 * Copies the path into the pool and resets the builder, the buffers are kept
 * for the next path.
 *
 * Returns ENOMEM if an allocation failed while the path was built or copied.
 * A path that ran out of the point budget keeps what was parsed up to there
 * and is not an error.
 */
__attribute__((visibility ("hidden")))
int svg_path_finish(struct svg_path_builder *pb, gp_balloc_pool **pool,
                    struct svg_path *path);

/* Frees the builder buffers */
__attribute__((visibility ("hidden")))
void svg_path_builder_free(struct svg_path_builder *pb);

/* Parser, gp_svg_parse.c */

/*
 * Parses the XML buffer and allocates the svg with the tree in it, the rest
 * of the svg is zeroed. The buffer is modified and is not needed once the
 * call returns, the tree does not point into it.
 *
 * Returns zero on success, errno otherwise.
 */
__attribute__((visibility ("hidden")))
int svg_parse(char *xml, size_t len, struct gp_svg **svg);

#endif /* GP_SVG_PARSE_H */
