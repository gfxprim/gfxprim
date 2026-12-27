// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2009-2012 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <errno.h>
#include <sys/stat.h>

#include <core/gp_pixmap.h>
#include <gfx/gp_polygon.h>

#include <gfx/gp_line.h>

#include "tst_test.h"

#include "common.h"

struct testcase {
	/* polygon description */
	unsigned int edge_count;
	gp_coord edges[128];

	/* expected result */
	gp_size w, h;
	const char pixmap[];
};

static int test_polygon(struct testcase *t)
{
	gp_pixmap *c;
	int err;

	c = pixmap_alloc_canary(t->w, t->h, GP_PIXEL_G8);

	if (!c) {
		tst_err("Failed to allocate pixmap");
		return TST_UNTESTED;
	}

	/* zero the pixels buffer */
	memset(c->pixels, 0, c->w * c->h);

	gp_fill_polygon(c, 0, 0, t->edge_count, t->edges, 1);
/*
	int lx = t->edges[2*t->edge_count-2];
	int ly = t->edges[2*t->edge_count-1];

	for (int i = 0; i < t->edge_count; i++) {
		int x = t->edges[2*i];
		int y = t->edges[2*i+1];

		gp_line(c, lx, ly, x, y, 1);
		lx=x;
		ly=y;
	}
*/
	err = compare_buffers(t->pixmap, c) || check_canary(c);

	if (err) {
		tst_msg("Patterns are different");
		return TST_FAILED;
	}

	return TST_PASSED;
}

struct testcase testcase_1_edge = {
	.edge_count = 1,
	.edges = {
		1, 1,
	},
	.w = 3,
	.h = 3,
	.pixmap = {
		0, 0, 0,
		0, 1, 0,
		0, 0, 0,
	}
};

struct testcase testcase_5_edges_1px = {
	.edge_count = 5,
	.edges = {
		1, 1,
		1, 1,
		1, 1,
		1, 1,
		1, 1,
	},
	.w = 3,
	.h = 3,
	.pixmap = {
		0, 0, 0,
		0, 1, 0,
		0, 0, 0,
	}
};

struct testcase testcase_line_vert_3px = {
	.edge_count = 2,
	.edges = {
		1, 1,
		1, 3,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 0, 0, 0,
		0, 1, 0, 0, 0,
		0, 1, 0, 0, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_line_horiz_3px = {
	.edge_count = 2,
	.edges = {
		3, 1,
		1, 1,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 1, 1, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_line_4px = {
	.edge_count = 2,
	.edges = {
		1, 1,
		2, 3,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 0, 0, 0,
		0, 1, 1, 0, 0,
		0, 0, 1, 0, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_line_3px = {
	.edge_count = 2,
	.edges = {
		1, 1,
		3, 3,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 0, 0, 0,
		0, 0, 1, 0, 0,
		0, 0, 0, 1, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_2x2_square = {
	.edge_count = 4,
	.edges = {
		1, 1,
		2, 1,
		2, 2,
		1, 2,
	},
	.w = 4,
	.h = 4,
	.pixmap = {
		0, 0, 0, 0,
		0, 1, 1, 0,
		0, 1, 1, 0,
		0, 0, 0, 0,
	}
};

struct testcase testcase_3x3_square = {
	.edge_count = 4,
	.edges = {
		1, 1,
		3, 1,
		3, 3,
		1, 3,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 1, 1, 0,
		0, 1, 1, 1, 0,
		0, 1, 1, 1, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_4x4_square = {
	.edge_count = 4,
	.edges = {
		1, 1,
		4, 1,
		4, 4,
		1, 4,
	},
	.w = 6,
	.h = 6,
	.pixmap = {
		0, 0, 0, 0, 0, 0,
		0, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 0,
		0, 0, 0, 0, 0, 0,
	}
};

struct testcase testcase_4px_triangle = {
	.edge_count = 3,
	.edges = {
		2, 1,
		1, 2,
		3, 2,
	},
	.w = 5,
	.h = 4,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 0, 1, 0, 0,
		0, 1, 1, 1, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_6px_triangle = {
	.edge_count = 3,
	.edges = {
		1, 1,
		1, 3,
		3, 3,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 0, 0, 0,
		0, 1, 1, 0, 0,
		0, 1, 1, 1, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_triangle_1 = {
	.edge_count = 3,
	.edges = {
		1, 4,
		8, 2,
		2, 8,
	},
	.w = 10,
	.h = 10,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 1, 1, 1, 0,
		0, 0, 0, 1, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 0, 0, 0,
		0, 1, 1, 1, 1, 1, 0, 0, 0, 0,
		0, 1, 1, 1, 1, 0, 0, 0, 0, 0,
		0, 0, 1, 1, 0, 0, 0, 0, 0, 0,
		0, 0, 1, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

struct testcase testcase_triangle_2 = {
	.edge_count = 3,
	.edges = {
		1, 2,
		7, 2,
		7, 1,
	},
	.w = 9,
	.h = 4,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};


struct testcase testcase_bow_4edges_7px = {
	.edge_count = 4,
	.edges = {
		1, 1,
		1, 3,
		3, 1,
		3, 3,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 1, 0, 1, 0,
		0, 1, 1, 1, 0,
		0, 1, 0, 1, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_square_45_1 = {
	.edge_count = 4,
	.edges = {
		1, 2,
		2, 1,
		3, 2,
		2, 3,
	},
	.w = 5,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0,
		0, 0, 1, 0, 0,
		0, 1, 1, 1, 0,
		0, 0, 1, 0, 0,
		0, 0, 0, 0, 0,
	}
};

struct testcase testcase_square_45_2 = {
	.edge_count = 4,
	.edges = {
		1, 3,
		3, 1,
		5, 3,
		3, 5,
	},
	.w = 7,
	.h = 7,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 1, 0, 0, 0,
		0, 0, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 0,
		0, 0, 1, 1, 1, 0, 0,
		0, 0, 0, 1, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0,
	}
};

struct testcase testcase_square_45_cut = {
	.edge_count = 5,
	.edges = {
		1, 3,
		3, 1,
		5, 3,
		3, 5,
		3, 3,
	},
	.w = 7,
	.h = 7,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 1, 0, 0, 0,
		0, 0, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 0,
		0, 0, 0, 1, 1, 0, 0,
		0, 0, 0, 1, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0,
	}
};

struct testcase testcase_cross_5 = {
	.edge_count = 20,
	.edges = {
		1, 1,
		2, 1,
		3, 2,
		3, 2,
		4, 1,
		5, 1,
		5, 2,
		4, 3,
		4, 3,
		5, 4,
		5, 5,
		4, 5,
		3, 4,
		3, 4,
		2, 5,
		1, 5,
		1, 4,
		2, 3,
		2, 3,
		1, 2,
	},
	.w = 7,
	.h = 7,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0,
		0, 1, 1, 0, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 0,
		0, 0, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 0, 1, 1, 0,
		0, 0, 0, 0, 0, 0, 0,
	}
};

struct testcase testcase_cross_6 = {
	.edge_count = 20,
	.edges = {
		1, 1,
		2, 1,
		3, 2,
		4, 2,
		5, 1,
		6, 1,
		6, 2,
		5, 3,
		5, 4,
		6, 5,
		6, 6,
		5, 6,
		4, 5,
		3, 5,
		2, 6,
		1, 6,
		1, 5,
		2, 4,
		2, 3,
		1, 2,
	},
	.w = 8,
	.h = 8,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0,
		0, 1, 1, 0, 0, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 1, 0,
		0, 0, 1, 1, 1, 1, 0, 0,
		0, 0, 1, 1, 1, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 0, 0, 1, 1, 0,
		0, 0, 0, 0, 0, 0, 0, 0,
	}
};


/*
 * A sawtooth with 50 crossings in the scanline in the middle of the teeth. That
 * many crossings are sorted by qsort() instead of the bubble sort.
 */
struct testcase testcase_sawtooth = {
	.edge_count = 51,
	.edges = {
		1, 3, 2, 1,
		3, 3, 4, 1,
		5, 3, 6, 1,
		7, 3, 8, 1,
		9, 3, 10, 1,
		11, 3, 12, 1,
		13, 3, 14, 1,
		15, 3, 16, 1,
		17, 3, 18, 1,
		19, 3, 20, 1,
		21, 3, 22, 1,
		23, 3, 24, 1,
		25, 3, 26, 1,
		27, 3, 28, 1,
		29, 3, 30, 1,
		31, 3, 32, 1,
		33, 3, 34, 1,
		35, 3, 36, 1,
		37, 3, 38, 1,
		39, 3, 40, 1,
		41, 3, 42, 1,
		43, 3, 44, 1,
		45, 3, 46, 1,
		47, 3, 48, 1,
		49, 3, 50, 1,
		51, 3,
	},
	.w = 53,
	.h = 5,
	.pixmap = {
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
		0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	}
};

/* A single point outside of the pixmap must not be drawn */
struct testcase testcase_1_edge_left = {
	.edge_count = 1,
	.edges = {
		-1, 1,
	},
	.w = 3,
	.h = 3,
	.pixmap = {
		0, 0, 0,
		0, 0, 0,
		0, 0, 0,
	}
};

struct testcase testcase_1_edge_right = {
	.edge_count = 1,
	.edges = {
		3, 1,
	},
	.w = 3,
	.h = 3,
	.pixmap = {
		0, 0, 0,
		0, 0, 0,
		0, 0, 0,
	}
};

struct testcase testcase_1_edge_above = {
	.edge_count = 1,
	.edges = {
		1, -1,
	},
	.w = 3,
	.h = 3,
	.pixmap = {
		0, 0, 0,
		0, 0, 0,
		0, 0, 0,
	}
};

struct testcase testcase_1_edge_below = {
	.edge_count = 1,
	.edges = {
		1, 3,
	},
	.w = 3,
	.h = 3,
	.pixmap = {
		0, 0, 0,
		0, 0, 0,
		0, 0, 0,
	}
};

const struct tst_suite tst_suite = {
	.suite_name = "Polygon Testsuite",
	.tests = {
		{.name = "1 Edge Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_1_edge},

		{.name = "1 Edge Polygon outside left",
		 .tst_fn = test_polygon,
		 .data = &testcase_1_edge_left},

		{.name = "1 Edge Polygon outside right",
		 .tst_fn = test_polygon,
		 .data = &testcase_1_edge_right},

		{.name = "1 Edge Polygon outside above",
		 .tst_fn = test_polygon,
		 .data = &testcase_1_edge_above},

		{.name = "1 Edge Polygon outside below",
		 .tst_fn = test_polygon,
		 .data = &testcase_1_edge_below},

		{.name = "5 Edges 1px Polygon",
		.tst_fn = test_polygon,
		.data = &testcase_5_edges_1px},

		{.name = "Vertical Line 3px Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_line_vert_3px},

		{.name = "Horizontal Line 3px Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_line_horiz_3px},

		{.name = "Line 3px Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_line_3px},

		{.name = "Line 4px Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_line_4px},

		{.name = "2x2 Square Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_2x2_square},

		{.name = "3x3 Square Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_3x3_square},

		{.name = "4x4 Square Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_4x4_square},

		{.name = "Triangle 4px Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_4px_triangle},

		{.name = "Triangle 6px Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_6px_triangle},

		{.name = "Triangle 1. Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_triangle_1},

		{.name = "Triangle 2. Polygon",
		 .tst_fn = test_polygon,
		 .data = &testcase_triangle_2},

		{.name = "Bow 4edges 7px",
		 .tst_fn = test_polygon,
		 .data = &testcase_bow_4edges_7px},

		{.name = "Square rotated by 45 1",
		 .tst_fn = test_polygon,
		 .data = &testcase_square_45_1},

		{.name = "Square rotated by 45 2",
		 .tst_fn = test_polygon,
		 .data = &testcase_square_45_2},

		{.name = "Square rotated by 45 cut",
		 .tst_fn = test_polygon,
		 .data = &testcase_square_45_cut},

		{.name = "Cross 5x5",
		 .tst_fn = test_polygon,
		 .data = &testcase_cross_5},

		{.name = "Cross 6x6",
		 .tst_fn = test_polygon,
		 .data = &testcase_cross_6},

		{.name = "Sawtooth 50 crossings",
		 .tst_fn = test_polygon,
		 .data = &testcase_sawtooth},

		{.name = NULL}
	}
};
