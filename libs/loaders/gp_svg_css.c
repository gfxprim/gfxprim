// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * A subset of CSS that is used in SVG files.
 *
 * Supported are compound selectors made of a type or '*', classes and an id,
 * e.g. "rect.a.b#c", joined by the descendant and child combinators, and
 * lists of these. Rules with any other selector, e.g. with a sibling
 * combinator or a pseudo-class, are skipped and so are at-rules.
 *
 * The rules are applied after the whole file has been parsed, since a
 * <style> may come after the elements it applies to, in the order of the
 * selector specificity and then in the document order. The style attributes
 * are applied last.
 *
 * The rules are indexed by a name from the compound that matches the element,
 * so a node is only tested against the rules that may match it rather than
 * against all of them.
 *
 * The parser works in place, the selectors and declarations are null
 * terminated in the <style> content.
 */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

#include <core/gp_debug.h>
#include <core/gp_common.h>
#include <utils/gp_vec.h>

#include "gp_svg_parse.h"
#include "gp_svg_css.h"

struct css_decl {
	const char *name;
	const char *val;
};

/* A class name in a selector, the length saves a strlen() for each match */
struct css_name {
	const char *name;
	size_t len;
};

enum css_comb {
	/* The whitespace, an ancestor */
	CSS_DESC,
	/* The '>', the parent */
	CSS_CHILD,
};

/*
 * A compound selector, e.g. "rect.a#b", the type and the id may be NULL. The
 * names point into the stylesheet.
 */
struct css_compound {
	const char *type;
	const char *id;
	struct css_name *cls;
	uint8_t cls_cnt;
	/* enum css_comb, how this is related to the compound on the left */
	uint8_t comb;
};

/* The most compound selectors in a selector */
#define CSS_COMPOUNDS_MAX 16

/* The most classes in a compound selector */
#define CSS_CLASSES_MAX 16

/*
 * How many ancestors a selector with both combinators may try for a node,
 * a backtracking match can take exponential time otherwise. The steps count
 * to SVG_MAX_CSS_MATCHES too.
 */
#define CSS_MATCH_STEPS 1024

struct css_rule {
	/*
	 * The compound that matches the element, it is tested against each
	 * node so it is kept in the rule.
	 */
	struct css_compound last;
	/* The compounds on the left of the last one, left to right */
	struct css_compound *sel;
	struct css_decl *decls;
	unsigned int decl_cnt;
	unsigned int spec;
	unsigned int order;
	uint8_t sel_cnt;
	/* No child combinators, the first matching ancestor is the only one to try */
	uint8_t greedy;
};

static char *skip_ws(char *str)
{
	while (svg_is_ws(*str))
		str++;

	return str;
}

/* Null terminates trailing whitespaces of a string that ends at end */
static void rtrim(char *start, char *end)
{
	while (end > start && svg_is_ws(end[-1]))
		end--;

	*end = 0;
}

static void strip_comments(char *str)
{
	char *end;

	while ((str = strstr(str, "/*"))) {
		end = strstr(str + 2, "*/");
		end = end ? end + 2 : str + strlen(str);

		memset(str, ' ', end - str);
		str = end;
	}
}

/*
 * The characters find_top() has to look at, anything else is skipped with a
 * single lookup.
 */
static const uint8_t css_special[256] = {
	['"'] = 1, ['\''] = 1, ['('] = 1, [')'] = 1,
	[';'] = 1, [':'] = 1, [','] = 1, ['{'] = 1,
};

/*
 * Finds a char that is not nested in parentheses or quotes, the chars have to
 * be in the css_special table.
 */
static char *find_top(char *str, const char *chars)
{
	int depth = 0;
	char quote = 0;

	for (; *str; str++) {
		if (!css_special[(unsigned char)*str])
			continue;

		if (quote) {
			if (*str == quote)
				quote = 0;
			continue;
		}

		switch (*str) {
		case '"':
		case '\'':
			quote = *str;
			continue;
		case '(':
			depth++;
			continue;
		case ')':
			if (depth)
				depth--;
			continue;
		}

		if (!depth && strchr(chars, *str))
			return str;
	}

	return str;
}

/*
 * Splits the next declaration in a list e.g. "fill: red; stroke: blue".
 *
 * Returns zero at the end of the list.
 */
static int next_decl(char **str, char **name, char **val)
{
	char *s, *end, *colon, *imp;

	for (;;) {
		s = skip_ws(*str);

		if (!*s)
			return 0;

		/* A single pass over the declaration finds the colon and the end */
		end = find_top(s, ";:");
		colon = NULL;

		if (*end == ':') {
			colon = end;
			end = find_top(colon + 1, ";");
		}

		*str = *end ? end + 1 : end;

		if (!colon)
			continue;

		rtrim(s, colon);
		*end = 0;

		*val = skip_ws(colon + 1);

		imp = strstr(*val, "!important");
		if (imp)
			end = imp;

		rtrim(*val, end);

		for (*name = s; *s; s++)
			*s = tolower((unsigned char)*s);

		if (**name)
			return 1;
	}
}

/* Applies a style attribute, modifies the string */
static void svg_css_apply_decls(gp_balloc_pool **pool, struct svg_style *style, char *str)
{
	char *name, *val;

	strip_comments(str);

	while (next_decl(&str, &name, &val))
		svg_style_set(pool, style, name, val);
}

/*
 * Returns the declarations in the pool, NULL with zero cnt for an empty block
 * and NULL with nonzero cnt on a failed allocation.
 */
static struct css_decl *parse_decls(struct svg_css *css, char *str, unsigned int *cnt)
{
	struct css_decl *decls;
	char *name, *val, *s = str;
	unsigned int i = 0;

	*cnt = 0;

	/* The declarations are counted first, the string is not modified by that */
	while (*s) {
		s = find_top(s, ";");
		if (*s)
			s++;
		(*cnt)++;
	}

	if (!*cnt)
		return NULL;

	decls = gp_balloc(&css->pool, *cnt * sizeof(*decls));
	if (!decls)
		return NULL;

	while (i < *cnt && next_decl(&str, &name, &val)) {
		decls[i].name = name;
		decls[i].val = val;
		i++;
	}

	*cnt = i;

	return decls;
}

static int is_name_char(char c)
{
	return isalnum((unsigned char)c) || c == '-' || c == '_' ||
	       (unsigned char)c >= 0x80;
}

static char *skip_name(char *str)
{
	while (is_name_char(*str))
		str++;

	return str;
}

/* The parser return values, anything else is an errno */
#define CSS_OK 0
#define CSS_SKIP -1

/* Fails with E2BIG once the stylesheet is full */
static int add_rule(struct svg_css *css, struct css_rule *rule)
{
	size_t cnt = gp_vec_len(css->rules);

	if (cnt >= SVG_MAX_CSS_RULES) {
		GP_WARN("More than %u CSS rules, the rest is ignored",
		        SVG_MAX_CSS_RULES);
		return E2BIG;
	}

	rule->order = cnt;

	if (!GP_VEC_APPEND(css->rules, *rule))
		return ENOMEM;

	return CSS_OK;
}

static int is_comb_char(char c)
{
	return svg_is_ws(c) || c == '>' || c == '+' || c == '~';
}

/*
 * Parses a compound selector, e.g. "rect.a#b", that starts at *pstr and ends
 * at a combinator or at the end of the string. The names are terminated in
 * place, except for the last one, which ends at the combinator.
 *
 * Returns CSS_SKIP for a selector we do not support or one that cannot match.
 */
static int parse_compound(struct svg_css *css, char **pstr,
                          struct css_compound *comp, unsigned int *ids)
{
	struct css_name cls[CSS_CLASSES_MAX];
	char *s = *pstr, *name;
	unsigned int i;
	int any = 0;

	memset(comp, 0, sizeof(*comp));

	if (*s == '*') {
		s++;
		any = 1;
	} else if (is_name_char(*s)) {
		comp->type = s;
		s = skip_name(s);
	}

	while (*s && !is_comb_char(*s)) {
		char c = *s;

		if (c != '.' && c != '#')
			return CSS_SKIP;

		/* Terminates the name before */
		*s++ = 0;

		if (!is_name_char(*s))
			return CSS_SKIP;

		name = s;
		s = skip_name(s);

		if (c == '.') {
			if (comp->cls_cnt >= CSS_CLASSES_MAX)
				return CSS_SKIP;
			cls[comp->cls_cnt].name = name;
			cls[comp->cls_cnt].len = s - name;
			comp->cls_cnt++;
		} else {
			/* An element has one id, "#a#a" is not worth matching */
			if (comp->id)
				return CSS_SKIP;
			comp->id = name;
			(*ids)++;
		}
	}

	if (!any && !comp->type && !comp->id && !comp->cls_cnt)
		return CSS_SKIP;

	if (comp->cls_cnt) {
		comp->cls = gp_balloc(&css->pool, comp->cls_cnt * sizeof(*cls));
		if (!comp->cls)
			return ENOMEM;

		for (i = 0; i < comp->cls_cnt; i++)
			comp->cls[i] = cls[i];
	}

	*pstr = s;

	return CSS_OK;
}

/*
 * Parses a selector, compounds separated by the descendant and the child
 * combinator, e.g. "svg.a > g path". The string is trimmed.
 *
 * Returns CSS_SKIP for a selector we do not support, the sibling combinators
 * included.
 */
static int parse_selector(struct svg_css *css, char *str, struct css_rule *rule)
{
	struct css_compound sel[CSS_COMPOUNDS_MAX];
	unsigned int ids = 0, cls = 0, types = 0, cnt = 0, i;
	uint8_t comb = CSS_DESC;
	char *end;
	int ret;

	rule->greedy = 1;

	for (;;) {
		if (cnt >= CSS_COMPOUNDS_MAX)
			return CSS_SKIP;

		ret = parse_compound(css, &str, &sel[cnt], &ids);
		if (ret)
			return ret;

		sel[cnt].comb = comb;
		cls += sel[cnt].cls_cnt;
		types += !!sel[cnt].type;
		cnt++;

		end = str;
		comb = CSS_DESC;
		str = skip_ws(str);

		if (*str == '+' || *str == '~')
			return CSS_SKIP;

		if (*str == '>') {
			comb = CSS_CHILD;
			rule->greedy = 0;
			str = skip_ws(str + 1);
		}

		/* Terminates the last name, once the combinator is known */
		*end = 0;

		if (!*str)
			break;
	}

	rule->last = sel[cnt - 1];
	rule->sel_cnt = cnt - 1;
	rule->sel = NULL;

	if (rule->sel_cnt) {
		rule->sel = gp_balloc(&css->pool, rule->sel_cnt * sizeof(*sel));
		if (!rule->sel)
			return ENOMEM;

		for (i = 0; i < rule->sel_cnt; i++)
			rule->sel[i] = sel[i];
	}

	/*
	 * The specificity is compared as the (ids, classes, types) tuple,
	 * there are at most 256 classes and 16 types, a selector made only
	 * of ids is limited by the length of the stylesheet so the count is
	 * clamped.
	 */
	rule->spec = GP_MIN(ids, 0xfffu) << 20 | cls << 10 | types;

	return CSS_OK;
}

static int parse_selectors(struct svg_css *css, char *str,
                           struct css_decl *decls, unsigned int decl_cnt)
{
	int ret;

	for (;;) {
		struct css_rule rule = {
			.decls = decls,
			.decl_cnt = decl_cnt,
		};
		char *s = skip_ws(str);
		char *end = find_top(s, ",");
		int last = !*end;

		rtrim(s, end);
		str = end + 1;

		if (*s) {
			ret = parse_selector(css, s, &rule);
			if (ret == CSS_OK)
				ret = add_rule(css, &rule);
			if (ret > 0)
				return ret;
		}

		if (last)
			return CSS_OK;
	}
}

/* Skips a block, str points after the opening brace */
static char *skip_block(char *str)
{
	int depth = 1;

	for (; *str; str++) {
		if (*str == '{')
			depth++;

		if (*str == '}' && !--depth)
			return str;
	}

	return str;
}

int svg_css_parse(struct svg_css *css, char *str)
{
	/* The warning was printed when the stylesheet filled up */
	if (gp_vec_len(css->rules) >= SVG_MAX_CSS_RULES)
		return 0;

	strip_comments(str);

	for (;;) {
		char *sel, *block, *end;
		struct css_decl *decls;
		unsigned int decl_cnt;
		int ret;

		str = skip_ws(str);
		if (!*str)
			return 0;

		/* The HTML comment tokens are allowed around a stylesheet */
		if (!strncmp(str, "<!--", 4)) {
			str += 4;
			continue;
		}

		if (!strncmp(str, "-->", 3)) {
			str += 3;
			continue;
		}

		if (*str == '@') {
			end = find_top(str, ";{");
			if (*end == '{')
				end = skip_block(end + 1);
			str = *end ? end + 1 : end;
			continue;
		}

		sel = str;
		block = find_top(str, "{");
		if (!*block)
			return 0;

		*block++ = 0;

		end = skip_block(block);
		str = *end ? end + 1 : end;
		*end = 0;

		decls = parse_decls(css, block, &decl_cnt);
		if (!decls) {
			if (decl_cnt)
				return ENOMEM;
			continue;
		}

		ret = parse_selectors(css, sel, decls, decl_cnt);
		if (ret == E2BIG)
			return 0;
		if (ret)
			return ret;
	}
}

static int rule_cmp(const void *a, const void *b)
{
	const struct css_rule *ra = a, *rb = b;

	if (ra->spec != rb->spec)
		return ra->spec < rb->spec ? -1 : 1;

	return (ra->order > rb->order) - (ra->order < rb->order);
}

static int has_class(const char *list, const struct css_name *cls)
{
	const char *start;

	for (;;) {
		while (svg_is_ws(*list))
			list++;

		if (!*list)
			return 0;

		start = list;
		while (*list && !svg_is_ws(*list))
			list++;

		if ((size_t)(list - start) == cls->len &&
		    !memcmp(start, cls->name, cls->len))
			return 1;
	}
}

static int compound_match(const struct css_compound *comp,
                          const struct svg_node_src *src)
{
	unsigned int i;

	if (comp->type && strcmp(comp->type, src->name))
		return 0;

	if (comp->id && (!src->id || strcmp(comp->id, src->id)))
		return 0;

	for (i = 0; i < comp->cls_cnt; i++) {
		if (!src->cls || !has_class(src->cls, &comp->cls[i]))
			return 0;
	}

	return 1;
}

/*
 * Matches the compounds 0 to i - 1 against the ancestors of a node that
 * matched the compound right of them.
 */
static int sel_match(const struct css_rule *rule, unsigned int i,
                     const struct css_compound *right,
                     const struct svg_node *node, unsigned int *steps)
{
	const struct css_compound *comp;
	const struct svg_node *p;

	if (!i)
		return 1;

	comp = &rule->sel[i - 1];
	p = node->src->parent;

	if (right->comb == CSS_CHILD) {
		return p && compound_match(comp, p->src) &&
		       sel_match(rule, i - 1, comp, p, steps);
	}

	for (; p; p = p->src->parent) {
		if (!(*steps)--)
			return 0;

		if (!compound_match(comp, p->src))
			continue;

		if (sel_match(rule, i - 1, comp, p, steps))
			return 1;

		/*
		 * With descendants only, the rest matches from the nearest
		 * ancestor if it matches from any.
		 */
		if (rule->greedy)
			return 0;
	}

	return 0;
}

/* Takes the tests it did from the budget, it may end up below zero */
static int rule_match(const struct css_rule *rule, const struct svg_node *node,
                      long *budget)
{
	unsigned int steps = CSS_MATCH_STEPS;
	int ret;

	(*budget)--;

	if (!compound_match(&rule->last, node->src))
		return 0;

	ret = sel_match(rule, rule->sel_cnt, &rule->last, node, &steps);

	*budget -= CSS_MATCH_STEPS - steps;

	return ret;
}

/* What a rule is indexed by */
enum css_key {
	CSS_KEY_ID,
	CSS_KEY_CLASS,
	CSS_KEY_TYPE,
};

/* The rules indexed by one name */
struct css_bucket {
	/* NULL for an unused slot */
	const char *name;
	size_t len;
	uint32_t hash;
	/* enum css_key */
	uint8_t kind;
	/* The node the rules were last collected for, a class may repeat */
	const struct svg_node *seen;
	/* Indexes into the sorted rules, in the cascade order */
	uint32_t *rules;
	uint32_t cnt;
};

/*
 * An open addressing hash table, built once and never removed from, and the
 * rules without a name to be indexed by, e.g. "*". All of it is allocated
 * from the stylesheet pool.
 */
struct css_index {
	struct css_bucket *buckets;
	size_t mask;
	/* The rules tested against every node */
	uint32_t *any;
	uint32_t any_cnt;
	/* The rules to test for a node, there is at most one per rule */
	uint32_t *cands;
	size_t cand_cnt;
	/* How many lists the candidates were collected from */
	unsigned int lists;
	/* How many rule tests are left, see SVG_MAX_CSS_MATCHES */
	long budget;
};

static uint32_t key_hash(uint8_t kind, const char *name, size_t len)
{
	uint32_t h = 2166136261u ^ kind;
	size_t i;

	for (i = 0; i < len; i++)
		h = (h ^ (uint8_t)name[i]) * 16777619u;

	return h;
}

/*
 * Looks up the bucket for a name, an unused slot is returned for a name that
 * is not there, the table is never full.
 */
static struct css_bucket *index_slot(struct css_index *idx, uint8_t kind,
                                     const char *name, size_t len)
{
	uint32_t hash = key_hash(kind, name, len);
	size_t i = hash & idx->mask;

	for (;;) {
		struct css_bucket *b = &idx->buckets[i];

		if (!b->name)
			return b;

		if (b->hash == hash && b->kind == kind && b->len == len &&
		    !memcmp(b->name, name, len))
			return b;

		i = (i + 1) & idx->mask;
	}
}

/* Returns the bucket the rule is indexed in, NULL for one without a name */
static struct css_bucket *index_add(struct css_index *idx,
                                    const struct css_rule *rule)
{
	const struct css_compound *last = &rule->last;
	struct css_bucket *b;
	const char *name;
	size_t len;
	uint8_t kind;

	/* Indexed by the name that is the least likely to match many nodes */
	if (last->id) {
		kind = CSS_KEY_ID;
		name = last->id;
		len = strlen(name);
	} else if (last->cls_cnt) {
		kind = CSS_KEY_CLASS;
		name = last->cls[0].name;
		len = last->cls[0].len;
	} else if (last->type) {
		kind = CSS_KEY_TYPE;
		name = last->type;
		len = strlen(name);
	} else {
		return NULL;
	}

	b = index_slot(idx, kind, name, len);
	if (!b->name) {
		b->name = name;
		b->len = len;
		b->hash = key_hash(kind, name, len);
		b->kind = kind;
	}

	return b;
}

/*
 * Expects the rules to be sorted already. The rules are counted for each
 * bucket first, so that the lists are allocated at their final size and
 * filled in the cascade order.
 */
static int index_build(struct css_index *idx, gp_balloc_pool **pool,
                       const struct css_rule *rules, size_t cnt)
{
	struct css_bucket **slot;
	size_t i, size = 16;

	/* At most half full */
	while (size < 2 * cnt)
		size *= 2;

	idx->buckets = gp_balloc(pool, size * sizeof(*idx->buckets));
	idx->cands = gp_balloc(pool, cnt * sizeof(*idx->cands));
	slot = gp_balloc(pool, cnt * sizeof(*slot));
	if (!idx->buckets || !idx->cands || !slot)
		return ENOMEM;

	memset(idx->buckets, 0, size * sizeof(*idx->buckets));
	idx->mask = size - 1;

	for (i = 0; i < cnt; i++) {
		slot[i] = index_add(idx, &rules[i]);
		if (slot[i])
			slot[i]->cnt++;
		else
			idx->any_cnt++;
	}

	for (i = 0; i < size; i++) {
		struct css_bucket *b = &idx->buckets[i];

		if (!b->cnt)
			continue;

		b->rules = gp_balloc(pool, b->cnt * sizeof(*b->rules));
		if (!b->rules)
			return ENOMEM;

		b->cnt = 0;
	}

	if (idx->any_cnt) {
		idx->any = gp_balloc(pool, idx->any_cnt * sizeof(*idx->any));
		if (!idx->any)
			return ENOMEM;

		idx->any_cnt = 0;
	}

	for (i = 0; i < cnt; i++) {
		if (slot[i])
			slot[i]->rules[slot[i]->cnt++] = i;
		else
			idx->any[idx->any_cnt++] = i;
	}

	return 0;
}

static void cands_add(struct css_index *idx, const uint32_t *rules, size_t n)
{
	if (!n)
		return;

	memcpy(idx->cands + idx->cand_cnt, rules, n * sizeof(*rules));
	idx->cand_cnt += n;
	idx->lists++;
}

static void cands_add_key(struct css_index *idx, const struct svg_node *node,
                          uint8_t kind, const char *name, size_t len)
{
	struct css_bucket *b = index_slot(idx, kind, name, len);

	/* A rule is in one bucket, a bucket is collected once for a node */
	if (!b->name || b->seen == node)
		return;

	b->seen = node;
	cands_add(idx, b->rules, b->cnt);
}

static int cand_cmp(const void *a, const void *b)
{
	uint32_t ia = *(const uint32_t *)a, ib = *(const uint32_t *)b;

	return (ia > ib) - (ia < ib);
}

/* Collects the rules that may match the node in the cascade order */
static void collect_cands(struct css_index *idx, const struct svg_node *node)
{
	const struct svg_node_src *src = node->src;
	const char *cls, *start;

	idx->cand_cnt = 0;
	idx->lists = 0;

	if (src->id)
		cands_add_key(idx, node, CSS_KEY_ID, src->id, strlen(src->id));

	for (cls = src->cls; cls && *cls;) {
		while (svg_is_ws(*cls))
			cls++;

		start = cls;
		while (*cls && !svg_is_ws(*cls))
			cls++;

		if (cls > start)
			cands_add_key(idx, node, CSS_KEY_CLASS, start, cls - start);
	}

	cands_add_key(idx, node, CSS_KEY_TYPE, src->name, strlen(src->name));
	cands_add(idx, idx->any, idx->any_cnt);

	/* Each list is sorted, the lists are not ordered among themselves */
	if (idx->lists > 1)
		qsort(idx->cands, idx->cand_cnt, sizeof(*idx->cands), cand_cmp);
}

static void apply_node(struct css_index *idx, const struct css_rule *rules,
                       gp_balloc_pool **pool, struct svg_node *node)
{
	struct svg_node *child;
	unsigned int j;
	size_t i;

	/*
	 * Once out of the budget the rest of the nodes gets no rules. A node
	 * is styled by all the rules that match it or by none, it is checked
	 * before a node rather than before each rule.
	 */
	if (rules && idx->budget <= 0)
		rules = NULL;

	if (rules) {
		collect_cands(idx, node);

		for (i = 0; i < idx->cand_cnt; i++) {
			const struct css_rule *rule = &rules[idx->cands[i]];

			if (!rule_match(rule, node, &idx->budget))
				continue;

			for (j = 0; j < rule->decl_cnt; j++) {
				svg_style_set(pool, &node->style, rule->decls[j].name,
				              rule->decls[j].val);
			}
		}
	}

	if (node->src->style_attr)
		svg_css_apply_decls(pool, &node->style, node->src->style_attr);

	for (child = node->child; child; child = child->next)
		apply_node(idx, rules, pool, child);
}

int svg_css_apply(struct svg_css *css, gp_balloc_pool **pool, struct svg_node *root)
{
	size_t cnt = gp_vec_len(css->rules);
	struct css_index idx = {};
	int err;

	if (cnt) {
		qsort(css->rules, cnt, sizeof(*css->rules), rule_cmp);

		/* Freed with the stylesheet, svg_css_free() follows */
		err = index_build(&idx, &css->pool, css->rules, cnt);
		if (err)
			return err;
	}

	idx.budget = SVG_MAX_CSS_MATCHES;

	apply_node(&idx, cnt ? css->rules : NULL, pool, root);

	if (idx.budget <= 0)
		GP_WARN("Out of the CSS match budget, rules were not applied to all elements");

	return 0;
}

void svg_css_free(struct svg_css *css)
{
	gp_bfree(&css->pool);
	gp_vec_free(css->rules);
	*css = (struct svg_css){};
}
