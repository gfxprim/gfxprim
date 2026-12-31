// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * SVG loader internals.
 *
 * The file is parsed into a tree of nodes that keeps the values the way they
 * were specified, i.e. lengths with units and properties with no inheritance
 * applied. Styles are computed while the tree is rendered, because a <use>
 * makes an element inherit from where it is used rather than from where it
 * is defined.
 *
 * The parser builds the tree in a block allocator. Once the CSS is applied
 * and the references are resolved, the tree is copied into the buffer at the
 * end of struct gp_svg, without what only the parser needs, see compact() in
 * gp_svg_parse.c. The XML buffer and the allocator are freed then, the tree
 * points only into itself and the whole document is a single allocation.
 */

#ifndef GP_SVG_PRIV_H
#define GP_SVG_PRIV_H

#include <stdint.h>
#include <utils/gp_block_alloc.h>

#include "gp_svg_matrix.h"

/* SVG units are CSS pixels, anchored to the reference 96 DPI. */
#define SVG_DPI 96

/* The font size the drawing starts with, the CSS medium. */
#define SVG_FONT_SIZE 16

/* Limits, the input is attacker controlled */

/* The largest file we are willing to parse. */
#define SVG_MAX_FILE_SIZE (16u<<20)

/* The largest bitmap we are willing to render into. */
#define SVG_MAX_PIXELS (64u<<20)

/* The largest dimension we are willing to render. */
#define SVG_MAX_SIZE 32767u

/*
 * The largest number of curve points a single rendering may walk. A file can
 * ask for an unbounded amount of work in very little space; this is where that
 * stops. Whatever was drawn up to the limit is kept.
 */
#define SVG_MAX_RENDER_POINTS (1u<<21)

/*
 * The largest number of elements a single rendering may walk, and all the
 * masks of a document together when they are approximated. A chain of <use>
 * elements each referencing the previous one twice doubles the work with
 * each link.
 */
#define SVG_MAX_VISITS (1u<<20)

/* The deepest nesting of elements, <use> references included. */
#define SVG_MAX_DEPTH 256

/* The longest chain of gradient references followed to find the stops. */
#define SVG_MAX_GRAD_REFS 16

/* The deepest nesting walked when a mask is approximated. */
#define SVG_MAX_MASK_DEPTH 16

/* The largest number of nodes in a document */
#define SVG_MAX_NODES (1u<<20)

/* The largest number of path points the parser may store for a document */
#define SVG_MAX_PATH_POINTS (1u<<22)

/* The longest string a single <text> can have */
#define SVG_MAX_TEXT 4096

/* The most CSS rules in a document */
#define SVG_MAX_CSS_RULES 4096

/*
 * How many times the CSS rules may be tested against the nodes and their
 * ancestors in a document, about a tenth of a second. The index only tests
 * the rules that may match, but a stylesheet can still make every rule a
 * candidate for every node.
 */
#define SVG_MAX_CSS_MATCHES (1u<<24)

enum svg_unit {
	SVG_UNIT_USER,
	SVG_UNIT_PX,
	SVG_UNIT_PT,
	SVG_UNIT_PC,
	SVG_UNIT_MM,
	SVG_UNIT_CM,
	SVG_UNIT_IN,
	SVG_UNIT_PERCENT,
	SVG_UNIT_EM,
	SVG_UNIT_EX,
};

/*
 * A color is 0xTTRRGGBB, where TT is the transparency, i.e. 255 - alpha, so
 * that 0x00RRGGBB, and a zeroed color, is opaque.
 */
#define SVG_RGB_TRANSP(c) ((c) >> 24)

/* A length as written, e.g. 10mm or 50% */
struct svg_len {
	float val;
	uint8_t unit;
};

enum svg_paint_type {
	SVG_PAINT_NONE,
	SVG_PAINT_COLOR,
	SVG_PAINT_CURRENT,
	SVG_PAINT_URL,
};

struct svg_node;

struct svg_paint {
	/* enum svg_paint_type */
	uint8_t type;
	/* What to paint if url does not resolve, NONE, COLOR or CURRENT */
	uint8_t fallback;
	/* 0xTTRRGGBB for COLOR and for a COLOR fallback */
	uint32_t color;
	union {
		/* An element id the url points to, until it is resolved */
		const char *url;
		/* The url resolved to a gradient, NULL if it does not resolve */
		struct svg_node *ref;
	};
};

/* Which properties are set in a struct svg_style */
enum svg_prop {
	SVG_P_FILL = (1<<0),
	SVG_P_FILL_OPACITY = (1<<1),
	SVG_P_FILL_RULE = (1<<2),
	SVG_P_STROKE = (1<<3),
	SVG_P_STROKE_OPACITY = (1<<4),
	SVG_P_STROKE_WIDTH = (1<<5),
	SVG_P_LINECAP = (1<<6),
	SVG_P_LINEJOIN = (1<<7),
	SVG_P_OPACITY = (1<<8),
	SVG_P_DISPLAY = (1<<9),
	SVG_P_VISIBILITY = (1<<10),
	SVG_P_COLOR = (1<<11),
	SVG_P_FONT_SIZE = (1<<12),
	SVG_P_FONT_WEIGHT = (1<<13),
	SVG_P_TEXT_ANCHOR = (1<<14),
	SVG_P_STOP_COLOR = (1<<15),
	SVG_P_STOP_OPACITY = (1<<16),
	SVG_P_FONT_FAMILY = (1<<17),
};

enum svg_fill_rule {
	SVG_FILL_NONZERO,
	SVG_FILL_EVENODD,
};

enum svg_linecap {
	SVG_CAP_BUTT,
	SVG_CAP_ROUND,
	SVG_CAP_SQUARE,
};

enum svg_linejoin {
	SVG_JOIN_MITER,
	SVG_JOIN_ROUND,
	SVG_JOIN_BEVEL,
};

enum svg_anchor {
	SVG_ANCHOR_START,
	SVG_ANCHOR_MIDDLE,
	SVG_ANCHOR_END,
};

/* Properties as they were specified on an element */
struct svg_style {
	/* Bitmask of enum svg_prop */
	uint32_t set;

	struct svg_paint fill;
	struct svg_paint stroke;
	/* COLOR or CURRENT */
	struct svg_paint stop_color;

	float fill_opacity;
	float stroke_opacity;
	float opacity;
	float stop_opacity;

	struct svg_len stroke_width;
	struct svg_len font_size;

	/* 0xTTRRGGBB */
	uint32_t color;

	uint8_t fill_rule;
	uint8_t linecap;
	uint8_t linejoin;
	uint8_t display_none;
	uint8_t hidden;
	uint8_t bold;
	/* The font-family asks for a monospace font */
	uint8_t mono;
	uint8_t anchor;
};

enum svg_node_type {
	/* The root and nested <svg> */
	SVG_NODE_SVG,
	/* A <g> and anything else that just renders its children */
	SVG_NODE_G,
	/* Containers that are rendered only when referenced */
	SVG_NODE_DEFS,
	SVG_NODE_SYMBOL,
	SVG_NODE_MASK,
	SVG_NODE_CLIP,
	SVG_NODE_FILTER,
	/* Shapes */
	SVG_NODE_PATH,
	SVG_NODE_RECT,
	SVG_NODE_CIRCLE,
	SVG_NODE_ELLIPSE,
	SVG_NODE_LINE,
	SVG_NODE_TEXT,
	SVG_NODE_USE,
	/* Paint servers */
	SVG_NODE_LGRAD,
	SVG_NODE_RGRAD,
	SVG_NODE_STOP,
};

enum svg_path_cmd {
	SVG_CMD_MOVE,
	SVG_CMD_LINE,
	SVG_CMD_CUBIC,
	SVG_CMD_QUAD,
	SVG_CMD_CLOSE,
};

/* A path in user units, arcs are converted to cubic curves */
struct svg_path {
	uint32_t cmd_cnt;
	/* Number of points, there are twice as many floats */
	uint32_t pt_cnt;
	/* enum svg_path_cmd */
	uint8_t *cmds;
	/* x, y pairs */
	float *pts;
};

enum svg_align {
	SVG_ALIGN_MIN,
	SVG_ALIGN_MID,
	SVG_ALIGN_MAX,
};

enum svg_align_type {
	SVG_ALIGN_MEET,
	SVG_ALIGN_SLICE,
	SVG_ALIGN_NONE,
};

/* The viewBox and the preserveAspectRatio */
struct svg_view_box {
	float x, y, w, h;
	uint8_t set;
	uint8_t align_x;
	uint8_t align_y;
	uint8_t align_type;
};

/* Which of the optional lengths of a node were set and other node bits */
enum svg_node_flags {
	SVG_F_RX = (1<<0),
	SVG_F_RY = (1<<1),
	SVG_F_W = (1<<2),
	SVG_F_H = (1<<3),
	/* The element has a filter */
	SVG_F_FILTER = (1<<4),
	/* The mask_opacity of a <mask> has been computed */
	SVG_F_MASK_DONE = (1<<5),
	/* The clipPathUnits of a <clipPath> is objectBoundingBox */
	SVG_F_CLIP_BBOX = (1<<6),
	/* A <filter> that draws only a shadow, or an element that has one */
	SVG_F_SHADOW = (1<<7),
};

/*
 * The parts of a node that are needed only while the document is parsed: the
 * strings point into the XML buffer, which is freed once the references are
 * resolved and the styles applied.
 */
struct svg_node_src {
	struct svg_node *parent;
	struct svg_node *last_child;

	/* The element name, for CSS type selectors */
	const char *name;
	const char *id;
	/* The class attribute, space separated list */
	const char *cls;
	/* The style attribute, applied after CSS */
	char *style_attr;
	/* The <use> and gradient href */
	const char *href;
	/* The id from the mask attribute url(#id) */
	const char *mask_id;
	/* The id from the clip-path attribute url(#id) */
	const char *clip_id;
	/* The id from the filter attribute url(#id) */
	const char *filter_id;
};

struct svg_node {
	/* enum svg_node_type */
	uint8_t type;
	/* enum svg_node_flags */
	uint8_t flags;
	/* Set while the node is being rendered, breaks <use> cycles */
	uint8_t rendering;

	struct svg_node *child;
	struct svg_node *next;

	union {
		/* What only the parser needs, freed with the parser pool */
		struct svg_node_src *src;
		/* Where the node was moved to when the tree is compacted */
		struct svg_node *fwd;
	};

	struct svg_style style;
	/* NULL for identity */
	struct svg_matrix *transform;

	/* What the <use> or gradient href resolved to */
	struct svg_node *ref;
	/* The <mask> the mask attribute resolved to */
	struct svg_node *mask;
	/* The <clipPath> the clip-path attribute resolved to */
	struct svg_node *clip;

	/*
	 * Has to be the last member, a node in the compacted tree is allocated
	 * only up to the member its type uses, see node_size().
	 */
	union {
		struct svg_path path;
		struct {
			struct svg_len x, y, w, h, rx, ry;
		} rect;
		struct {
			struct svg_len cx, cy, r;
		} circle;
		struct {
			struct svg_len cx, cy, rx, ry;
		} ellipse;
		struct {
			struct svg_len x1, y1, x2, y2;
		} line;
		struct {
			struct svg_len x, y;
			const char *str;
		} text;
		struct {
			struct svg_len x, y, w, h;
		} use;
		struct {
			struct svg_len x, y, w, h;
			struct svg_view_box vb;
		} svg;
		struct {
			float offset;
		} stop;
		/* A <mask> approximated, see mask_opacity() in gp_svg_render.c */
		float mask_opacity;
	};
};

/* The alignment of everything in the compacted tree */
#define SVG_ALIGN 8

struct gp_svg {
	/* Points to the first node in buf */
	struct svg_node *root;

	/* The intrinsic size in pixels */
	float width;
	float height;
	/* Bitmask of GP_SVG_WIDTH and GP_SVG_HEIGHT */
	int size_stated;

	/* Maps the root user space to the intrinsic size */
	struct svg_matrix view;
	/* The root viewport in user units, for percentages */
	float vp_w;
	float vp_h;

	/* The tree, the parser copies the finished one in here */
	char buf[] __attribute__((aligned(SVG_ALIGN)));
};

/*
 * Computes what the renderer needs to know about a parsed document: the mask
 * approximations and the intrinsic size, which may be measured by what is
 * drawn, see gp_svg_render.c.
 *
 * Returns zero on success, errno otherwise.
 */
__attribute__((visibility ("hidden")))
int svg_render_prepare(struct gp_svg *svg);

#endif /* GP_SVG_PRIV_H */
