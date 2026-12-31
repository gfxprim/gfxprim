// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Turns the XML into a tree of SVG nodes.
 *
 * Elements we do not know are skipped along with their content, that is what
 * SVG asks for. The <a> and <switch> are rendered as groups, all children of
 * a <switch> are rendered since there are no conditions to evaluate.
 *
 * The <clipPath>, <mask>, <marker> and <pattern> are kept as non-rendering
 * containers, i.e. what they contain can be referenced by a <use> but they
 * are not painted.
 *
 * A <filter> is not applied, all that is kept is if it draws only a shadow.
 */

#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>

#include <core/gp_debug.h>
#include <core/gp_common.h>
#include <utils/gp_xml_reader.h>
#include <utils/gp_htable.h>
#include <utils/gp_utf.h>

#include "gp_svg_parse.h"
#include "gp_svg_css.h"

/* The first char is compared inline, most names differ there */
static inline int name_is(const char *name, const char *str)
{
	return name[0] == str[0] && !strcmp(name, str);
}

struct text_buf {
	char buf[SVG_MAX_TEXT];
	size_t len;
	/* Set once a character did not fit, the rest of the text is dropped */
	int full;
};

struct parser {
	gp_xml_reader *xml;
	gp_htable *ids;
	struct svg_css css;
	/*
	 * The tree is built here along with what only the parser needs, then
	 * the tree is copied into svg->buf, see compact().
	 */
	gp_balloc_pool *pool;
	/* Reused for all paths, the buffers grow to the largest one */
	struct svg_path_builder pb;
	size_t nodes;
	/* Reused for each <text> */
	struct text_buf text;
	int err;
};

enum elem_id {
	E_A,
	E_CIRCLE,
	E_CLIPPATH,
	E_DEFS,
	E_ELLIPSE,
	E_FILTER,
	E_G,
	E_LINE,
	E_LINEARGRADIENT,
	E_MARKER,
	E_MASK,
	E_PATH,
	E_PATTERN,
	E_POLYGON,
	E_POLYLINE,
	E_RADIALGRADIENT,
	E_RECT,
	E_STOP,
	E_STYLE,
	E_SVG,
	E_SWITCH,
	E_SYMBOL,
	E_TEXT,
	E_USE,
};

/* Sorted for a binary search */
static const char *const elem_names[] = {
	[E_A] = "a",
	[E_CIRCLE] = "circle",
	[E_CLIPPATH] = "clipPath",
	[E_DEFS] = "defs",
	[E_ELLIPSE] = "ellipse",
	[E_FILTER] = "filter",
	[E_G] = "g",
	[E_LINE] = "line",
	[E_LINEARGRADIENT] = "linearGradient",
	[E_MARKER] = "marker",
	[E_MASK] = "mask",
	[E_PATH] = "path",
	[E_PATTERN] = "pattern",
	[E_POLYGON] = "polygon",
	[E_POLYLINE] = "polyline",
	[E_RADIALGRADIENT] = "radialGradient",
	[E_RECT] = "rect",
	[E_STOP] = "stop",
	[E_STYLE] = "style",
	[E_SVG] = "svg",
	[E_SWITCH] = "switch",
	[E_SYMBOL] = "symbol",
	[E_TEXT] = "text",
	[E_USE] = "use",
};

static const gp_xml_names elems = GP_XML_NAMES(elem_names);

static const uint8_t elem_types[] = {
	[E_A] = SVG_NODE_G,
	[E_CIRCLE] = SVG_NODE_CIRCLE,
	[E_CLIPPATH] = SVG_NODE_CLIP,
	[E_DEFS] = SVG_NODE_DEFS,
	[E_ELLIPSE] = SVG_NODE_ELLIPSE,
	[E_FILTER] = SVG_NODE_FILTER,
	[E_G] = SVG_NODE_G,
	[E_LINE] = SVG_NODE_LINE,
	[E_LINEARGRADIENT] = SVG_NODE_LGRAD,
	[E_MARKER] = SVG_NODE_DEFS,
	[E_MASK] = SVG_NODE_MASK,
	[E_PATH] = SVG_NODE_PATH,
	[E_PATTERN] = SVG_NODE_DEFS,
	[E_POLYGON] = SVG_NODE_PATH,
	[E_POLYLINE] = SVG_NODE_PATH,
	[E_RADIALGRADIENT] = SVG_NODE_RGRAD,
	[E_RECT] = SVG_NODE_RECT,
	[E_STOP] = SVG_NODE_STOP,
	[E_SVG] = SVG_NODE_SVG,
	[E_SWITCH] = SVG_NODE_G,
	[E_SYMBOL] = SVG_NODE_SYMBOL,
	[E_TEXT] = SVG_NODE_TEXT,
	[E_USE] = SVG_NODE_USE,
};

/* The element name without the svg: prefix, if there is one */
static const char *elem_name(const char *name)
{
	if (!strncmp(name, "svg:", 4))
		return name + 4;

	return name;
}

static struct svg_node *new_node(struct parser *p, struct svg_node *parent,
                                 uint8_t type, const char *name)
{
	/* The source is dropped with the parser pool, compact() copies the node */
	struct {
		struct svg_node node;
		struct svg_node_src src;
	} *n;
	struct svg_node *node;

	if (p->nodes >= SVG_MAX_NODES) {
		GP_WARN("SVG has more than %u elements", SVG_MAX_NODES);
		p->err = EINVAL;
		return NULL;
	}

	n = gp_balloc(&p->pool, sizeof(*n));
	if (!n) {
		p->err = ENOMEM;
		return NULL;
	}

	memset(n, 0, sizeof(*n));

	node = &n->node;
	node->src = &n->src;
	node->type = type;
	node->src->name = name;

	/* The preserveAspectRatio defaults to xMidYMid meet */
	if (type == SVG_NODE_SVG || type == SVG_NODE_SYMBOL) {
		node->svg.vb.align_x = SVG_ALIGN_MID;
		node->svg.vb.align_y = SVG_ALIGN_MID;
	}

	node->src->parent = parent;

	if (parent) {
		if (parent->src->last_child)
			parent->src->last_child->next = node;
		else
			parent->child = node;

		parent->src->last_child = node;
	}

	p->nodes++;

	return node;
}

static void len_attr(const char *val, struct svg_len *len)
{
	struct svg_len l;

	if (!svg_parse_len(val, &l))
		*len = l;
}

/* A length that is used only when set, the flag says it was */
static void opt_len_attr(struct svg_node *node, const char *val,
                         struct svg_len *len, uint8_t flag)
{
	if (!svg_parse_len(val, len))
		node->flags |= flag;
}

/* Returns non-zero if the attribute was used */
static int geometry_attr(struct svg_node *node,
                         struct svg_path_builder *pb, enum elem_id elem,
                         const char *name, const char *val)
{
	switch (node->type) {
	case SVG_NODE_RECT:
		if (name_is(name, "x"))
			len_attr(val, &node->rect.x);
		else if (name_is(name, "y"))
			len_attr(val, &node->rect.y);
		else if (name_is(name, "width"))
			len_attr(val, &node->rect.w);
		else if (name_is(name, "height"))
			len_attr(val, &node->rect.h);
		else if (name_is(name, "rx"))
			opt_len_attr(node, val, &node->rect.rx, SVG_F_RX);
		else if (name_is(name, "ry"))
			opt_len_attr(node, val, &node->rect.ry, SVG_F_RY);
		else
			return 0;
		return 1;
	case SVG_NODE_CIRCLE:
		if (name_is(name, "cx"))
			len_attr(val, &node->circle.cx);
		else if (name_is(name, "cy"))
			len_attr(val, &node->circle.cy);
		else if (name_is(name, "r"))
			len_attr(val, &node->circle.r);
		else
			return 0;
		return 1;
	case SVG_NODE_ELLIPSE:
		if (name_is(name, "cx"))
			len_attr(val, &node->ellipse.cx);
		else if (name_is(name, "cy"))
			len_attr(val, &node->ellipse.cy);
		else if (name_is(name, "rx"))
			opt_len_attr(node, val, &node->ellipse.rx, SVG_F_RX);
		else if (name_is(name, "ry"))
			opt_len_attr(node, val, &node->ellipse.ry, SVG_F_RY);
		else
			return 0;
		return 1;
	case SVG_NODE_LINE:
		if (name_is(name, "x1"))
			len_attr(val, &node->line.x1);
		else if (name_is(name, "y1"))
			len_attr(val, &node->line.y1);
		else if (name_is(name, "x2"))
			len_attr(val, &node->line.x2);
		else if (name_is(name, "y2"))
			len_attr(val, &node->line.y2);
		else
			return 0;
		return 1;
	case SVG_NODE_PATH:
		if (elem == E_PATH && name_is(name, "d"))
			svg_parse_path_data(pb, val);
		else if (elem != E_PATH && name_is(name, "points"))
			svg_parse_points(pb, val, elem == E_POLYGON);
		else
			return 0;
		return 1;
	case SVG_NODE_TEXT:
		/*
		 * A list of per-glyph positions is legal here, the first value
		 * is where the string starts, which is as much of it as one
		 * call to a text renderer can express.
		 */
		if (name_is(name, "x"))
			len_attr(val, &node->text.x);
		else if (name_is(name, "y"))
			len_attr(val, &node->text.y);
		else
			return 0;
		return 1;
	case SVG_NODE_USE:
		if (name_is(name, "x"))
			len_attr(val, &node->use.x);
		else if (name_is(name, "y"))
			len_attr(val, &node->use.y);
		else if (name_is(name, "width"))
			opt_len_attr(node, val, &node->use.w, SVG_F_W);
		else if (name_is(name, "height"))
			opt_len_attr(node, val, &node->use.h, SVG_F_H);
		else
			return 0;
		return 1;
	case SVG_NODE_SVG:
	case SVG_NODE_SYMBOL:
		if (name_is(name, "x"))
			len_attr(val, &node->svg.x);
		else if (name_is(name, "y"))
			len_attr(val, &node->svg.y);
		else if (name_is(name, "width"))
			opt_len_attr(node, val, &node->svg.w, SVG_F_W);
		else if (name_is(name, "height"))
			opt_len_attr(node, val, &node->svg.h, SVG_F_H);
		else if (name_is(name, "viewBox"))
			svg_parse_view_box(val, &node->svg.vb);
		else if (name_is(name, "preserveAspectRatio"))
			svg_parse_aspect(val, &node->svg.vb);
		else
			return 0;
		return 1;
	case SVG_NODE_STOP:
		if (name_is(name, "offset")) {
			float off;
			const char *end = svg_parse_number(val, &off);

			if (end) {
				if (*end == '%')
					off /= 100;
				node->stop.offset = GP_MAX(GP_MIN(off, 1.0f), 0.0f);
			}
			return 1;
		}
		return 0;
	case SVG_NODE_CLIP:
		if (!name_is(name, "clipPathUnits"))
			return 0;

		if (!strcmp(val, "objectBoundingBox"))
			node->flags |= SVG_F_CLIP_BBOX;
		return 1;
	default:
		return 0;
	}
}

/* Copies a string needed until the end of the parsing */
static char *tmp_strndup(struct parser *p, const char *str, size_t len)
{
	char *ret = gp_balloc(&p->pool, len + 1);

	if (!ret) {
		p->err = ENOMEM;
		return NULL;
	}

	memcpy(ret, str, len);
	ret[len] = 0;

	return ret;
}

/* The reader reuses its buffers, copies a value needed until the end */
static char *tmp_dup(struct parser *p, const gp_xml_val *val)
{
	return tmp_strndup(p, val->val_str, val->val_len);
}

/* The id from an url(#id), NULL if there is none */
static const char *url_attr(struct parser *p, const char *val)
{
	const char *id;
	size_t id_len;

	if (!svg_parse_url(val, &id, &id_len) || !id_len)
		return NULL;

	return tmp_strndup(p, id, id_len);
}

static void parse_attrs(struct parser *p, struct svg_node *node, gp_xml_val *val,
                        struct svg_path_builder *pb, enum elem_id elem)
{
	GP_XML_ATTR_FOREACH(p->xml, val) {
		const char *name = val->id;
		const char *v = val->val_str;

		/* The href may come with the xlink prefix, other prefixes are not ours */
		if (name[0] == 'x' && !strncmp(name, "xlink:", 6))
			name += 6;
		else if (strchr(name, ':'))
			continue;

		if (name_is(name, "id")) {
			char *id = tmp_dup(p, val);

			node->src->id = id;
			if (id && !gp_htable_get(p->ids, id))
				gp_htable_put(p->ids, node, id);
		} else if (name_is(name, "class")) {
			node->src->cls = tmp_dup(p, val);
		} else if (name_is(name, "style")) {
			/* The copy is ours and we may modify it */
			node->src->style_attr = tmp_dup(p, val);
		} else if (name_is(name, "transform")) {
			struct svg_matrix *m = gp_balloc(&p->pool, sizeof(*m));

			if (!m)
				p->err = ENOMEM;
			else if (!svg_parse_transform(v, m))
				node->transform = m;
		} else if (name_is(name, "href")) {
			node->src->href = tmp_dup(p, val);
		} else if (name_is(name, "mask")) {
			node->src->mask_id = url_attr(p, v);
		} else if (name_is(name, "clip-path")) {
			node->src->clip_id = url_attr(p, v);
		} else if (name_is(name, "filter")) {
			if (!strncmp(v, "url(", 4)) {
				node->flags |= SVG_F_FILTER;
				node->src->filter_id = url_attr(p, v);
			}
		} else if (!geometry_attr(node, pb, elem, name, v)) {
			svg_style_set(&p->pool, &node->style, name, v);
		}
	}
}

/*
 * Appends text, collapses whitespaces, and never starts with one.
 *
 * Only whole characters are appended, a text that does not fit is cut at a
 * character boundary. Invalid UTF-8 bytes are dropped.
 */
static void text_append(struct text_buf *tb, const char *str)
{
	size_t off = 0;
	int8_t sz;

	while (!tb->full && (sz = gp_utf8_next_chsz(str, off))) {
		const char *c = str + off;

		if (sz < 0) {
			off++;
			continue;
		}

		off += sz;

		if (svg_is_ws(*c)) {
			if (!tb->len || tb->buf[tb->len - 1] == ' ')
				continue;
			c = " ";
		}

		if (tb->len + sz >= sizeof(tb->buf)) {
			tb->full = 1;
			return;
		}

		memcpy(tb->buf + tb->len, c, sz);
		tb->len += sz;
	}
}

/* The text of a <text>, the <tspan> and alike children included */
static void collect_text(struct parser *p, gp_xml_val *val, struct text_buf *tb)
{
	GP_XML_CHILD_FOREACH(p->xml, val) {
		const char *name;

		switch (val->type) {
		case GP_XML_TEXT:
			text_append(tb, val->val_str);
		break;
		case GP_XML_ELEM:
			name = elem_name(val->id);
			if (!strcmp(name, "tspan") || !strcmp(name, "a") ||
			    !strcmp(name, "textPath"))
				collect_text(p, val, tb);
		break;
		default:
		break;
		}
	}
}

static void parse_text(struct parser *p, struct svg_node *node, gp_xml_val *val)
{
	struct text_buf *tb = &p->text;
	char *str;

	tb->len = 0;
	tb->full = 0;

	collect_text(p, val, tb);

	/* Trailing space, from the newline before the closing tag */
	while (tb->len && tb->buf[tb->len - 1] == ' ')
		tb->len--;

	if (tb->len) {
		str = gp_balloc(&p->pool, tb->len + 1);
		if (str) {
			memcpy(str, tb->buf, tb->len);
			str[tb->len] = 0;
			node->text.str = str;
		} else {
			p->err = ENOMEM;
		}
	}
}

static void parse_style(struct parser *p, gp_xml_val *val)
{
	GP_XML_CHILD_FOREACH(p->xml, val) {
		if (val->type != GP_XML_TEXT)
			continue;

		/* The CSS parser works in place and keeps pointers into the text */
		char *css = tmp_dup(p, val);

		if (!css || svg_css_parse(&p->css, css))
			p->err = ENOMEM;
	}
}

/* What was found in a filter, see parse_filter() */
struct filter_scan {
	/* The shape is blurred or moved */
	int shadow;
	/* Uses the shape without its paint */
	int alpha;
	/* Draws the shape as it is, or in a color */
	int other;
};

static void scan_filter(struct parser *p, struct filter_scan *scan, gp_xml_val *val)
{
	GP_XML_CHILD_FOREACH(p->xml, val) {
		const char *name;

		if (val->type != GP_XML_ELEM)
			continue;

		name = elem_name(val->id);

		if (!strcmp(name, "feGaussianBlur") || !strcmp(name, "feOffset"))
			scan->shadow = 1;
		else if (!strcmp(name, "feFlood"))
			scan->other = 1;

		GP_XML_ATTR_FOREACH(p->xml, val) {
			if (!strcmp(val->val_str, "SourceAlpha"))
				scan->alpha = 1;
			else if (!strcmp(val->val_str, "SourceGraphic"))
				scan->other = 1;
		}

		scan_filter(p, scan, val);
	}
}

/*
 * Filters are not applied, an element that has one is painted as it is.
 *
 * That is wrong for a shadow, or a shade along the inner edge, which is drawn
 * as a copy of the shape filled with black and a filter that blurs or moves
 * its SourceAlpha. The copy may well be on top of the shape.
 */
static void parse_filter(struct parser *p, struct svg_node *node, gp_xml_val *val)
{
	struct filter_scan scan = {};

	scan_filter(p, &scan, val);

	if (scan.shadow && scan.alpha && !scan.other)
		node->flags |= SVG_F_SHADOW;
}

static void parse_children(struct parser *p, struct svg_node *parent, gp_xml_val *val);

static struct svg_node *parse_elem(struct parser *p, struct svg_node *parent,
                                   gp_xml_val *val)
{
	const char *name = elem_name(val->id);
	size_t idx = gp_xml_names_lookup(&elems, name);
	struct svg_node *node;

	if (idx == (size_t)-1)
		return NULL;

	if (idx == E_STYLE) {
		parse_style(p, val);
		return NULL;
	}

	/* The reader reuses the name buffer, the table name is the same */
	node = new_node(p, parent, elem_types[idx], elem_names[idx]);
	if (!node)
		return NULL;

	parse_attrs(p, node, val, &p->pb, idx);

	if (node->type == SVG_NODE_PATH) {
		int err = svg_path_finish(&p->pb, &p->pool, &node->path);

		if (err)
			p->err = err;
	}

	switch (node->type) {
	case SVG_NODE_SVG:
	case SVG_NODE_G:
	case SVG_NODE_DEFS:
	case SVG_NODE_SYMBOL:
	case SVG_NODE_MASK:
	case SVG_NODE_CLIP:
	case SVG_NODE_LGRAD:
	case SVG_NODE_RGRAD:
		parse_children(p, node, val);
	break;
	case SVG_NODE_TEXT:
		parse_text(p, node, val);
	break;
	case SVG_NODE_FILTER:
		parse_filter(p, node, val);
	break;
	default:
	break;
	}

	return node;
}

static void parse_children(struct parser *p, struct svg_node *parent, gp_xml_val *val)
{
	GP_XML_CHILD_FOREACH(p->xml, val) {
		if (p->err) {
			gp_xml_children_skip(p->xml);
			return;
		}

		if (val->type == GP_XML_ELEM)
			parse_elem(p, parent, val);
	}
}

static struct svg_node *lookup_ref(struct parser *p, const char *href)
{
	if (!href || href[0] != '#')
		return NULL;

	return gp_htable_get(p->ids, href + 1);
}

static int is_gradient(const struct svg_node *node)
{
	return node && (node->type == SVG_NODE_LGRAD || node->type == SVG_NODE_RGRAD);
}

static void resolve_paint(struct parser *p, struct svg_paint *paint)
{
	struct svg_node *ref;

	if (paint->type != SVG_PAINT_URL || !paint->url)
		return;

	/* The url and the ref share the space */
	ref = gp_htable_get(p->ids, paint->url);

	paint->ref = is_gradient(ref) ? ref : NULL;
}

static void resolve_refs(struct parser *p, struct svg_node *node)
{
	for (; node; node = node->next) {
		node->ref = lookup_ref(p, node->src->href);

		if (is_gradient(node) && !is_gradient(node->ref))
			node->ref = NULL;

		if (node->src->mask_id) {
			node->mask = gp_htable_get(p->ids, node->src->mask_id);
			if (node->mask && node->mask->type != SVG_NODE_MASK)
				node->mask = NULL;
		}

		if (node->src->clip_id) {
			node->clip = gp_htable_get(p->ids, node->src->clip_id);
			if (node->clip && node->clip->type != SVG_NODE_CLIP)
				node->clip = NULL;
		}

		if (node->src->filter_id) {
			struct svg_node *filter = gp_htable_get(p->ids, node->src->filter_id);

			if (filter && filter->type == SVG_NODE_FILTER)
				node->flags |= filter->flags & SVG_F_SHADOW;
		}

		resolve_paint(p, &node->style.fill);
		resolve_paint(p, &node->style.stroke);

		resolve_refs(p, node->child);
	}
}

/*
 * The finished tree is copied into a single block of the exact size.
 *
 * The parser pool grows in blocks that double, so a tree there carries up to
 * as much unused space as it uses, and the pool holds what only the parser
 * needs: the node sources, the paint urls and the strings of the CSS. The copy
 * drops all of that, after which the XML buffer is not needed either.
 */
struct compact {
	char *mem;
	size_t off;
};

static size_t compact_align(size_t size)
{
	return (size + SVG_ALIGN - 1) & ~(size_t)(SVG_ALIGN - 1);
}

/*
 * The size of a node in the compacted tree, the geometry union is the last
 * member and only the part the node type uses is kept.
 */
static size_t node_size(const struct svg_node *node)
{
	size_t geom = 0;

	switch (node->type) {
	case SVG_NODE_SVG:
	case SVG_NODE_SYMBOL:
		geom = sizeof(node->svg);
	break;
	case SVG_NODE_PATH:
		geom = sizeof(node->path);
	break;
	case SVG_NODE_RECT:
		geom = sizeof(node->rect);
	break;
	case SVG_NODE_CIRCLE:
		geom = sizeof(node->circle);
	break;
	case SVG_NODE_ELLIPSE:
		geom = sizeof(node->ellipse);
	break;
	case SVG_NODE_LINE:
		geom = sizeof(node->line);
	break;
	case SVG_NODE_TEXT:
		geom = sizeof(node->text);
	break;
	case SVG_NODE_USE:
		geom = sizeof(node->use);
	break;
	case SVG_NODE_STOP:
		geom = sizeof(node->stop);
	break;
	case SVG_NODE_MASK:
		geom = sizeof(node->mask_opacity);
	break;
	default:
	break;
	}

	return offsetof(struct svg_node, path) + geom;
}

static size_t compact_size(const struct svg_node *node)
{
	size_t size = 0;

	for (; node; node = node->next) {
		size += compact_align(node_size(node));

		if (node->transform)
			size += compact_align(sizeof(*node->transform));

		if (node->type == SVG_NODE_PATH) {
			size += compact_align(2 * node->path.pt_cnt * sizeof(float));
			size += compact_align(node->path.cmd_cnt);
		}

		if (node->type == SVG_NODE_TEXT && node->text.str)
			size += compact_align(strlen(node->text.str) + 1);

		size += compact_size(node->child);
	}

	return size;
}

static void *compact_dup(struct compact *c, const void *ptr, size_t size)
{
	void *ret = c->mem + c->off;

	if (!size)
		return NULL;

	memcpy(ret, ptr, size);
	c->off += compact_align(size);

	return ret;
}

/* Copies the nodes, leaving a forwarding pointer in each old node */
static struct svg_node *compact_copy(struct compact *c, struct svg_node *node)
{
	struct svg_node *first = NULL, *prev = NULL, *new;

	for (; node; node = node->next) {
		new = compact_dup(c, node, node_size(node));
		new->src = NULL;
		new->next = NULL;
		node->fwd = new;

		if (node->transform)
			new->transform = compact_dup(c, node->transform, sizeof(*node->transform));

		if (node->type == SVG_NODE_PATH) {
			new->path.pts = compact_dup(c, node->path.pts,
			                            2 * node->path.pt_cnt * sizeof(float));
			new->path.cmds = compact_dup(c, node->path.cmds, node->path.cmd_cnt);
		}

		if (node->type == SVG_NODE_TEXT && node->text.str) {
			new->text.str = compact_dup(c, node->text.str,
			                            strlen(node->text.str) + 1);
		}

		new->child = compact_copy(c, node->child);

		if (prev)
			prev->next = new;
		else
			first = new;

		prev = new;
	}

	return first;
}

static struct svg_node *fwd(struct svg_node *node)
{
	return node ? node->fwd : NULL;
}

static void compact_paint(struct svg_paint *paint)
{
	if (paint->type == SVG_PAINT_URL)
		paint->ref = fwd(paint->ref);
	else
		paint->ref = NULL;
}

/* Points the references in the new tree at the new nodes */
static void compact_refs(struct svg_node *node)
{
	for (; node; node = node->next) {
		node->ref = fwd(node->ref);
		node->mask = fwd(node->mask);
		node->clip = fwd(node->clip);

		compact_paint(&node->style.fill);
		compact_paint(&node->style.stroke);
		compact_paint(&node->style.stop_color);

		compact_refs(node->child);
	}
}

/* Allocates the svg with the tree copied in its buffer */
static struct gp_svg *compact(struct svg_node *root)
{
	size_t size = compact_size(root);
	struct gp_svg *svg = malloc(sizeof(*svg) + size);
	struct compact c = {};

	if (!svg)
		return NULL;

	memset(svg, 0, sizeof(*svg));

	c.mem = svg->buf;

	svg->root = compact_copy(&c, root);
	compact_refs(svg->root);

	return svg;
}

static void xml_print(void *priv, const char *line)
{
	(void)priv;
	GP_DEBUG(1, "%s", line);
}

int svg_parse(char *xml_buf, size_t len, struct gp_svg **svg)
{
	gp_xml_reader xml = GP_XML_READER_INIT(xml_buf, len);
	gp_xml_val val = {};
	struct svg_node *root = NULL;
	struct parser p = {
		.xml = &xml,
		.pb.budget = SVG_MAX_PATH_POINTS,
	};

	xml.err_print = xml_print;

	if (gp_xml_reader_start(&xml, &val)) {
		p.err = EINVAL;
		goto finish;
	}

	if (strcmp(elem_name(val.id), "svg")) {
		GP_DEBUG(1, "Root element is '%s' not 'svg'", val.id);
		p.err = EINVAL;
		goto finish;
	}

	p.ids = gp_htable_new(0, 0);
	if (!p.ids) {
		p.err = ENOMEM;
		goto finish;
	}

	root = parse_elem(&p, NULL, &val);

finish:
	gp_xml_reader_finish(&xml);

	if (gp_xml_reader_err(&xml) && !p.err)
		p.err = EINVAL;

	if (!root && !p.err)
		p.err = ENOMEM;

	if (!p.err) {
		p.err = svg_css_apply(&p.css, &p.pool, root);
		if (!p.err)
			resolve_refs(&p, root);
	}

	gp_htable_free(p.ids);
	svg_css_free(&p.css);
	svg_path_builder_free(&p.pb);

	if (!p.err) {
		*svg = compact(root);
		if (!*svg)
			p.err = ENOMEM;
	}

	/* The tree is in the svg buffer now, or there is no tree */
	gp_bfree(&p.pool);

	return p.err;
}
