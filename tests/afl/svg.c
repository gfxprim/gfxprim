// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * The SVG loader call to be used by american fuzzy lop (afl).
 *
 * A vector image has no single size and gp_load_image() does not load it, so
 * the image is opened and rendered directly: at its own size, halved down to
 * at most 128x128, stretched to 300x50 and to G1, which takes the patterned
 * paint path.
 */

#include <stdio.h>

#include <gfxprim.h>

int main(int argc, char *argv[])
{
	gp_svg *svg;
	gp_size w, h;

	if (argc != 2) {
		fprintf(stderr, "Takes an SVG image as a parameter\n");
		return 1;
	}

	svg = gp_svg_load(argv[1]);
	if (!svg)
		return 0;

	gp_svg_size(svg, &w, &h);

	while (w > 128 || h > 128) {
		w = (w + 1) / 2;
		h = (h + 1) / 2;
	}

	gp_pixmap_free(gp_svg_render(svg, w, h));
	gp_pixmap_free(gp_svg_render(svg, 300, 50));
	gp_pixmap_free(gp_svg_render_ex(svg, 64, 64, GP_PIXEL_G1));

	gp_svg_free(svg);

	return 0;
}
