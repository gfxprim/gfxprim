// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * SVG loader CSS internals, see gp_svg_css.c.
 */

#ifndef GP_SVG_CSS_H
#define GP_SVG_CSS_H

#include <utils/gp_block_alloc.h>

#include "gp_svg_priv.h"

struct css_rule;

/*
 * The rules from all <style> elements in the file.
 *
 * A zeroed structure is an empty stylesheet.
 */
struct svg_css {
	gp_balloc_pool *pool;
	/* A gp_vec, allocated by the first GP_VEC_APPEND() */
	struct css_rule *rules;
};

/*
 * Parses a <style> element content, modifies the string.
 *
 * Returns zero on success, ENOMEM on a failed allocation. A stylesheet with
 * more than SVG_MAX_CSS_RULES rules is not an error, the rest is ignored.
 */
__attribute__((visibility ("hidden")))
int svg_css_parse(struct svg_css *css, char *str);

/*
 * Applies CSS rules and style attributes to the tree.
 *
 * Returns zero on success, ENOMEM on a failed allocation.
 */
__attribute__((visibility ("hidden")))
int svg_css_apply(struct svg_css *css, gp_balloc_pool **pool, struct svg_node *root);

/* Frees the rules, the structure is an empty stylesheet afterwards */
__attribute__((visibility ("hidden")))
void svg_css_free(struct svg_css *css);

#endif /* GP_SVG_CSS_H */
