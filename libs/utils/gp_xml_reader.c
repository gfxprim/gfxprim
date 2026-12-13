// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <stdint.h>

#include <utils/gp_utf.h>
#include <utils/gp_xml_reader.h>

enum reader_state {
	/* Before the root element */
	ST_START = 0,
	/* An element was returned, we are in the start tag before an attribute */
	ST_TAG,
	/* An element was returned and its start tag ended with '>' */
	ST_TAG_OPEN,
	/* An element was returned and its start tag ended with '/>' */
	ST_TAG_EMPTY,
	/* We are reading children of open[depth-1] */
	ST_CONTENT,
	/* The root element was closed */
	ST_DONE,
};

static inline int ch(gp_xml_reader *self, size_t off)
{
	return off < self->len ? (unsigned char)self->xml[off] : -1;
}

static inline bool is_ws(int c)
{
	switch (c) {
	case ' ':
	case '\t':
	case '\n':
	case '\r':
		return 1;
	default:
		return 0;
	}
}

static inline bool is_name_start(int c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
	       c == '_' || c == ':' || c >= 0x80;
}

static inline bool is_name(int c)
{
	return is_name_start(c) || (c >= '0' && c <= '9') ||
	       c == '-' || c == '.';
}

static void eat_ws(gp_xml_reader *self)
{
	while (is_ws(ch(self, self->off)))
		self->off++;
}

static bool at_str(gp_xml_reader *self, size_t off, const char *str)
{
	size_t len = strlen(str);

	if (off > self->len || self->len - off < len)
		return 0;

	return !memcmp(self->xml + off, str, len);
}

/*
 * Finds a terminator such as "-->" that starts at off or later.
 *
 * All the terminators end with '>' which is rare in comments, processing
 * instructions and CDATA, so we look for the '>' with memchr() and only then
 * check the one or two characters before it. The c2 is zero for a terminator
 * that has a single character before the '>' e.g. "?>".
 *
 * Returns the terminator offset or (size_t)-1 if not found.
 */
static size_t find_end(gp_xml_reader *self, size_t off, char c1, char c2)
{
	const char *xml = self->xml;
	size_t pre = c2 ? 2 : 1;
	size_t pos = off + pre;
	char last = c2 ? c2 : c1;
	const char *gt;

	while (pos < self->len) {
		gt = memchr(xml + pos, '>', self->len - pos);
		if (!gt)
			break;

		pos = gt - xml;

		if (xml[pos - 1] == last && (!c2 || xml[pos - 2] == c1))
			return pos - pre;

		pos++;
	}

	return (size_t)-1;
}

void gp_xml_err(gp_xml_reader *self, const char *fmt, ...)
{
	va_list va;

	va_start(va, fmt);
	vsnprintf(self->err, GP_XML_ERR_MAX, fmt, va);
	va_end(va);

	/* Make sure that the error is set even for an empty message */
	if (!self->err[0])
		strcpy(self->err, "Error");
}

static int err_at(gp_xml_reader *self, size_t off, const char *msg)
{
	self->off = off;
	gp_xml_err(self, "%s", msg);
	return 1;
}

void gp_xml_err_print(gp_xml_reader *self)
{
	if (!self->err_print)
		return;

	gp_parser_snippet(self->err_print, self->err_print_priv,
	                  self->xml, self->len, self->off, "Parse error");
	self->err_print(self->err_print_priv, self->err);
}

void gp_xml_warn(gp_xml_reader *self, const char *fmt, ...)
{
	char line[GP_XML_ERR_MAX];
	va_list va;

	if (!self->err_print)
		return;

	gp_parser_snippet(self->err_print, self->err_print_priv,
	                  self->xml, self->len, self->off, "Warning");

	va_start(va, fmt);
	vsnprintf(line, sizeof(line), fmt, va);
	va_end(va);

	self->err_print(self->err_print_priv, line);
}

const char *gp_xml_type_name(enum gp_xml_type type)
{
	switch (type) {
	case GP_XML_VOID:
		return "void";
	case GP_XML_ELEM:
		return "element";
	case GP_XML_ATTR:
		return "attribute";
	case GP_XML_TEXT:
		return "text";
	default:
		return "invalid";
	}
}

static void val_void(gp_xml_val *val)
{
	val->type = GP_XML_VOID;
	val->id = NULL;
	val->val_str = NULL;
	val->val_len = 0;
	val->idx = (size_t)-1;
}

static int check_err(gp_xml_reader *self, gp_xml_val *val)
{
	if (gp_xml_reader_err(self)) {
		val_void(val);
		return 1;
	}

	return 0;
}

static inline int str_append(gp_xml_reader *self, const char *buf, size_t len)
{
	if (gp_buf_append(&self->str, buf, len))
		return err_at(self, self->off, "Out of memory");

	return 0;
}

static inline void str_clear(gp_xml_reader *self)
{
	gp_buf_clear(&self->str);
}

static inline size_t str_len(gp_xml_reader *self)
{
	return self->str.len;
}

/*
 * Decodes a reference at r and appends the result to the str buffer.
 *
 * Returns zero on success.
 */
static int decode_ref(gp_xml_reader *self, size_t *r)
{
	size_t start = *r, semi, i;
	const char *xml = self->xml;
	const char *name;
	size_t name_len;

	/* The longest valid reference is &#x10FFFF; or &#1114111; */
	for (semi = start + 1; semi < self->len && semi - start < 16; semi++) {
		if (xml[semi] == ';')
			break;

		if (!is_name(ch(self, semi)) && xml[semi] != '#')
			break;
	}

	if (ch(self, semi) != ';')
		return err_at(self, start, "Unterminated entity reference");

	name = xml + start + 1;
	name_len = semi - start - 1;

	if (!name_len)
		return err_at(self, start, "Empty entity reference");

	if (name[0] == '#') {
		uint32_t cp = 0;
		int base = 10, digits = 0;

		i = 1;

		if (name_len > 1 && name[1] == 'x') {
			base = 16;
			i++;
		}

		for (; i < name_len; i++) {
			int v;

			if (name[i] >= '0' && name[i] <= '9')
				v = name[i] - '0';
			else if (base == 16 && name[i] >= 'a' && name[i] <= 'f')
				v = name[i] - 'a' + 10;
			else if (base == 16 && name[i] >= 'A' && name[i] <= 'F')
				v = name[i] - 'A' + 10;
			else
				return err_at(self, start, "Invalid character reference");

			cp = cp * base + v;
			digits++;

			if (cp > 0x10ffff)
				return err_at(self, start, "Character reference out of range");
		}

		if (!digits)
			return err_at(self, start, "Invalid character reference");

		if (!cp || (cp >= 0xd800 && cp <= 0xdfff))
			return err_at(self, start, "Invalid character reference");

		char utf8[4];

		*r = semi + 1;
		return str_append(self, utf8, gp_to_utf8(cp, utf8));
	}

	static const struct {
		const char *name;
		char ch;
	} predef[] = {
		{"amp", '&'},
		{"apos", '\''},
		{"gt", '>'},
		{"lt", '<'},
		{"quot", '"'},
	};

	for (i = 0; i < GP_ARRAY_SIZE(predef); i++) {
		if (strlen(predef[i].name) == name_len &&
		    !memcmp(predef[i].name, name, name_len)) {
			*r = semi + 1;
			return str_append(self, &predef[i].ch, 1);
		}
	}

	self->off = start;
	gp_xml_warn(self, "Unknown entity '&%.*s;' left as it is",
	            (int)name_len, name);

	*r = semi + 1;

	return str_append(self, xml + start, semi - start + 1);
}

/*
 * Characters that end a run that is copied as it is: the ones decode_char()
 * does something with, the attribute quotes and the '<'.
 */
#define RUN_ATTR 0x01
#define RUN_TEXT 0x02

static const uint8_t run_end[256] = {
	[0] = RUN_ATTR | RUN_TEXT,
	['&'] = RUN_ATTR | RUN_TEXT,
	['\r'] = RUN_ATTR | RUN_TEXT,
	['<'] = RUN_ATTR | RUN_TEXT,
	['"'] = RUN_ATTR,
	['\''] = RUN_ATTR,
};

/*
 * Appends a run of characters that decode to themselves to the str buffer
 * and moves r after it.
 */
static int copy_run(gp_xml_reader *self, size_t *r, uint8_t mask)
{
	const char *xml = self->xml;
	size_t start = *r, end = start;

	while (end < self->len && !(run_end[(unsigned char)xml[end]] & mask))
		end++;

	*r = end;

	return str_append(self, xml + start, end - start);
}

static int decode_char(gp_xml_reader *self, size_t *r)
{
	const char *xml = self->xml;

	switch (xml[*r]) {
	case '&':
		return decode_ref(self, r);
	case '\r':
		(*r)++;
		if (ch(self, *r) == '\n')
			(*r)++;
		return str_append(self, "\n", 1);
	case 0:
		return err_at(self, *r, "Unexpected null byte");
	default:
		return str_append(self, xml + (*r)++, 1);
	}
}

static int str_end(gp_xml_reader *self)
{
	return str_append(self, "", 1);
}


static size_t name_len(gp_xml_reader *self, size_t off)
{
	size_t i = off;

	if (!is_name_start(ch(self, i)))
		return 0;

	while (is_name(ch(self, i)))
		i++;

	return i - off;
}

static int err_end_tag(gp_xml_reader *self, size_t start)
{
	unsigned int d = self->depth - 1;

	self->off = start;
	gp_xml_err(self, "Expected '</%.*s>'",
	           (int)self->open_len[d], self->xml + self->open[d]);

	return 1;
}

/*
 * Parses a start tag, the offset points to the '<'.
 */
static int parse_start_tag(gp_xml_reader *self, gp_xml_val *val)
{
	size_t start = self->off + 1;
	size_t len = name_len(self, start);
	size_t end = start + len;
	int c = ch(self, end);

	if (!len)
		return err_at(self, start, "Expected element name");

	if (is_ws(c)) {
		self->state = ST_TAG;
		self->off = end + 1;
	} else if (c == '>') {
		self->state = ST_TAG_OPEN;
		self->off = end + 1;
	} else if (c == '/') {
		if (ch(self, end + 1) != '>')
			return err_at(self, end + 1, "Expected '>'");
		self->state = ST_TAG_EMPTY;
		self->off = end + 2;
	} else if (c < 0) {
		return err_at(self, end, "Unexpected end in a tag");
	} else {
		return err_at(self, end, "Unexpected character in a tag");
	}

	self->open[self->depth] = start;
	self->open_len[self->depth] = len;
	self->attr_cnt = 0;

	str_clear(self);
	if (str_append(self, self->xml + start, len) || str_end(self))
		return 1;

	val->type = GP_XML_ELEM;
	val->id = self->str.buf;
	val->val_str = NULL;
	val->val_len = 0;
	val->idx = (size_t)-1;

	return 0;
}

/*
 * Parses an attribute.
 *
 * Returns 1 if attribute was parsed, 0 at the end of the tag and -1 on an
 * error.
 */
static int parse_attr(gp_xml_reader *self, gp_xml_val *val)
{
	size_t start, len, vstart, r;
	const char *xml = self->xml;
	int c, q;
	unsigned int i;

	eat_ws(self);

	c = ch(self, self->off);

	if (c == '>') {
		self->off++;
		self->state = ST_TAG_OPEN;
		return 0;
	}

	if (c == '/') {
		if (ch(self, self->off + 1) != '>') {
			err_at(self, self->off + 1, "Expected '>'");
			return -1;
		}
		self->off += 2;
		self->state = ST_TAG_EMPTY;
		return 0;
	}

	if (c < 0) {
		err_at(self, self->off, "Unexpected end in a tag");
		return -1;
	}

	start = self->off;
	len = name_len(self, start);

	if (!len) {
		err_at(self, start, "Expected attribute name");
		return -1;
	}

	self->off = start + len;

	eat_ws(self);

	if (ch(self, self->off) != '=') {
		err_at(self, self->off, "Expected '='");
		return -1;
	}

	self->off++;

	eat_ws(self);

	q = ch(self, self->off);
	if (q != '"' && q != '\'') {
		err_at(self, self->off, "Expected quoted attribute value");
		return -1;
	}

	r = ++self->off;

	/* The name and the value go into str as two strings */
	str_clear(self);

	if (str_append(self, xml + start, len) || str_end(self))
		return -1;

	vstart = str_len(self);

	for (;;) {
		if (copy_run(self, &r, RUN_ATTR))
			return -1;

		c = ch(self, r);

		if (c == q)
			break;

		if (c < 0) {
			err_at(self, self->off, "Unterminated attribute value");
			return -1;
		}

		if (c == '<') {
			err_at(self, r, "Unexpected '<' in attribute value");
			return -1;
		}

		if (decode_char(self, &r))
			return -1;
	}

	if (str_end(self))
		return -1;

	c = ch(self, r + 1);
	if (!is_ws(c) && c != '>' && c != '/') {
		err_at(self, r + 1, "Expected whitespace after attribute");
		return -1;
	}

	for (i = 0; i < self->attr_cnt && i < GP_XML_ATTRS_MAX; i++) {
		if (self->attrs_len[i] == len &&
		    !memcmp(xml + self->attrs[i], xml + start, len)) {
			err_at(self, start, "Duplicate attribute");
			return -1;
		}
	}

	if (self->attr_cnt < GP_XML_ATTRS_MAX) {
		self->attrs[self->attr_cnt] = start;
		self->attrs_len[self->attr_cnt++] = len;
	}

	val->type = GP_XML_ATTR;
	val->id = self->str.buf;
	val->val_str = self->str.buf + vstart;
	val->val_len = str_len(self) - vstart - 1;
	val->idx = (size_t)-1;

	self->off = r + 1;

	return 1;
}

static int skip_attrs(gp_xml_reader *self)
{
	gp_xml_val dummy;
	int ret;

	while (self->state == ST_TAG) {
		ret = parse_attr(self, &dummy);
		if (ret < 0)
			return 1;
	}

	return 0;
}

/*
 * Parses text, the offset points to the start of the text.
 *
 * Returns 1 if text was parsed, 0 if it was whitespace only and -1 on error.
 */
static int parse_text(gp_xml_reader *self, gp_xml_val *val)
{
	size_t start = self->off, r;
	int c;

	for (r = start; is_ws(ch(self, r)); r++);

	if (ch(self, r) == '<') {
		self->off = r;
		return 0;
	}

	r = start;
	str_clear(self);

	for (;;) {
		if (copy_run(self, &r, RUN_TEXT))
			return -1;

		c = ch(self, r);

		if (c == '<')
			break;

		if (c < 0) {
			err_at(self, r, "Unexpected end, missing an end tag");
			return -1;
		}

		if (decode_char(self, &r))
			return -1;
	}

	if (str_end(self))
		return -1;

	self->off = r;

	val->type = GP_XML_TEXT;
	val->id = NULL;
	val->val_str = self->str.buf;
	val->val_len = str_len(self) - 1;
	val->idx = (size_t)-1;

	return 1;
}

static int skip_comment(gp_xml_reader *self)
{
	size_t end = find_end(self, self->off + 4, '-', '-');

	if (end == (size_t)-1)
		return err_at(self, self->off, "Unterminated comment");

	self->off = end + 3;
	return 0;
}

static int skip_pi(gp_xml_reader *self)
{
	size_t end = find_end(self, self->off + 2, '?', 0);

	if (end == (size_t)-1)
		return err_at(self, self->off, "Unterminated processing instruction");

	self->off = end + 2;
	return 0;
}

/*
 * Parses an end tag, the offset points to the '<'.
 */
static int parse_end_tag(gp_xml_reader *self)
{
	size_t start = self->off + 2;
	size_t len = name_len(self, start);
	unsigned int d = self->depth - 1;

	if (!len || self->open_len[d] != len ||
	    memcmp(self->xml + self->open[d], self->xml + start, len))
		return err_end_tag(self, start);

	self->off = start + len;
	eat_ws(self);

	if (ch(self, self->off) != '>')
		return err_at(self, self->off, "Expected '>'");

	self->off++;
	self->depth--;
	self->state = self->depth ? ST_CONTENT : ST_DONE;

	return 0;
}

/*
 * Parses next item in content of open[depth-1].
 *
 * Returns GP_XML_VOID at the end tag.
 */
static void content_next(gp_xml_reader *self, gp_xml_val *val)
{
	for (;;) {
		int c;

		c = ch(self, self->off);

		if (c < 0) {
			unsigned int d = self->depth - 1;

			self->off = self->len;
			gp_xml_err(self, "Unexpected end, missing '</%.*s>'",
			           (int)self->open_len[d], self->xml + self->open[d]);
			goto err;
		}

		if (c != '<') {
			int ret = parse_text(self, val);

			if (ret < 0)
				goto err;

			if (ret)
				return;

			continue;
		}

		if (at_str(self, self->off + 1, "!--")) {
			if (skip_comment(self))
				goto err;
			continue;
		}

		if (ch(self, self->off + 1) == '?') {
			if (skip_pi(self))
				goto err;
			continue;
		}

		if (at_str(self, self->off + 1, "![CDATA[")) {
			size_t start = self->off + 9;
			size_t end = find_end(self, start, ']', ']');
			const char *nul;

			if (end == (size_t)-1) {
				err_at(self, self->off, "Unterminated CDATA section");
				goto err;
			}

			/* CDATA is not decoded, the null bytes are checked here */
			nul = memchr(self->xml + start, 0, end - start);

			if (nul) {
				err_at(self, nul - self->xml, "Unexpected null byte");
				goto err;
			}

			self->off = end + 3;

			if (end == start)
				continue;

			str_clear(self);

			if (str_append(self, self->xml + start, end - start) ||
			    str_end(self))
				goto err;

			val->type = GP_XML_TEXT;
			val->id = NULL;
			val->val_str = self->str.buf;
			val->val_len = str_len(self) - 1;
			val->idx = (size_t)-1;
			return;
		}

		if (ch(self, self->off + 1) == '/') {
			if (parse_end_tag(self))
				goto err;
			val_void(val);
			return;
		}

		if (ch(self, self->off + 1) == '!') {
			err_at(self, self->off, "Unexpected markup declaration");
			goto err;
		}

		if (parse_start_tag(self, val))
			goto err;

		return;
	}
err:
	val_void(val);
}

/*
 * Starts reading children of the element that was returned last.
 */
static int push(gp_xml_reader *self)
{
	if (self->depth >= self->max_depth ||
	    self->depth >= GP_XML_RECURSION_MAX)
		return err_at(self, self->off, "Elements nested too deep");

	self->depth++;
	self->state = ST_CONTENT;

	return 0;
}

/*
 * Skips content until depth is target.
 */
static void skip_to_depth(gp_xml_reader *self, unsigned int target)
{
	gp_xml_val dummy;

	while (self->depth > target && !gp_xml_reader_err(self)) {
		content_next(self, &dummy);

		if (dummy.type != GP_XML_ELEM)
			continue;

		if (skip_attrs(self))
			return;

		if (self->state == ST_TAG_EMPTY)
			self->state = ST_CONTENT;
		else
			push(self);
	}
}

static int is_pending(gp_xml_reader *self)
{
	switch (self->state) {
	case ST_TAG:
	case ST_TAG_OPEN:
	case ST_TAG_EMPTY:
		return 1;
	default:
		return 0;
	}
}

/*
 * Skips an element that was returned but whose children were not entered.
 */
static void skip_pending(gp_xml_reader *self)
{
	if (skip_attrs(self))
		return;

	if (self->state == ST_TAG_EMPTY) {
		self->state = self->depth ? ST_CONTENT : ST_DONE;
		return;
	}

	if (push(self))
		return;

	skip_to_depth(self, self->depth - 1);
}

static int skip_doctype(gp_xml_reader *self)
{
	size_t off = self->off + 9;
	int in_subset = 0;

	for (;;) {
		int c = ch(self, off);

		switch (c) {
		case -1:
			return err_at(self, self->off, "Unterminated DOCTYPE");
		case '"':
		case '\'':
			off++;
			while (ch(self, off) != c && ch(self, off) >= 0)
				off++;
		break;
		case '[':
			in_subset = 1;
		break;
		case ']':
			in_subset = 0;
		break;
		case '<':
			if (in_subset && at_str(self, off, "<!--")) {
				size_t end = find_end(self, off + 4, '-', '-');

				if (end == (size_t)-1)
					return err_at(self, off, "Unterminated comment");

				off = end + 2;
			}
		break;
		case '>':
			if (!in_subset) {
				self->off = off + 1;
				return 0;
			}
		break;
		}

		off++;
	}
}

static void check_encoding(gp_xml_reader *self)
{
	size_t end = find_end(self, self->off + 2, '?', 0);
	size_t off, len;
	int q, c;

	/* Unterminated declaration is reported when skipped */
	if (end == (size_t)-1)
		return;

	/* Look for the keyword only in the declaration */
	for (off = self->off + 5; off + 8 <= end; off++) {
		if (!memcmp(self->xml + off, "encoding", 8))
			break;
	}

	if (off + 8 > end)
		return;

	off += 8;

	while (is_ws(ch(self, off)))
		off++;

	if (ch(self, off++) != '=')
		return;

	while (is_ws(ch(self, off)))
		off++;

	q = ch(self, off++);
	if (q != '"' && q != '\'')
		return;

	for (len = 0; off + len < end; len++) {
		c = ch(self, off + len);
		if (c == q || c < 0)
			break;
	}

	if ((len == 5 && !strncasecmp(self->xml + off, "utf-8", 5)) ||
	    (len == 8 && !strncasecmp(self->xml + off, "us-ascii", 8)))
		return;

	self->off = off;
	gp_xml_warn(self, "Unsupported encoding '%.*s' parsing as UTF-8",
	            (int)len, self->xml + off);
}

/*
 * Skips whitespaces, comments and processing instructions.
 */
static int skip_misc(gp_xml_reader *self)
{
	for (;;) {
		eat_ws(self);

		if (at_str(self, self->off, "<!--")) {
			if (skip_comment(self))
				return 1;
			continue;
		}

		if (at_str(self, self->off, "<?")) {
			if (at_str(self, self->off, "<?xml") &&
			    is_ws(ch(self, self->off + 5)))
				check_encoding(self);

			if (skip_pi(self))
				return 1;
			continue;
		}

		return 0;
	}
}

int gp_xml_reader_start(gp_xml_reader *self, gp_xml_val *val)
{
	if (check_err(self, val))
		return 1;

	if (self->state != ST_START) {
		gp_xml_err(self, "Document already started");
		goto err;
	}

	/* Big enough for most of the values, the buffer never shrinks */
	if (gp_buf_reserve(&self->str, 256)) {
		err_at(self, 0, "Out of memory");
		goto err;
	}

	if (at_str(self, 0, "\xfe\xff") || at_str(self, 0, "\xff\xfe")) {
		err_at(self, 0, "UTF-16 is not supported");
		goto err;
	}

	if (at_str(self, 0, "\xef\xbb\xbf"))
		self->off = 3;

	if (skip_misc(self))
		goto err;

	if (at_str(self, self->off, "<!DOCTYPE")) {
		if (skip_doctype(self))
			goto err;

		if (skip_misc(self))
			goto err;
	}

	if (ch(self, self->off) != '<') {
		err_at(self, self->off, "Expected root element");
		goto err;
	}

	if (parse_start_tag(self, val))
		goto err;

	return 0;
err:
	val_void(val);
	return 1;
}

static int attr_next(gp_xml_reader *self, gp_xml_val *val)
{
	switch (self->state) {
	case ST_TAG:
	break;
	case ST_TAG_OPEN:
	case ST_TAG_EMPTY:
		val_void(val);
		return 0;
	default:
		gp_xml_err(self, "Attributes must be read right after an element");
		val_void(val);
		return 1;
	}

	switch (parse_attr(self, val)) {
	case 1:
		return 0;
	case 0:
		val_void(val);
		return 0;
	default:
		val_void(val);
		return 1;
	}
}

int gp_xml_attr_first(gp_xml_reader *self, gp_xml_val *val)
{
	if (check_err(self, val))
		return 1;

	return attr_next(self, val);
}

int gp_xml_attr_next(gp_xml_reader *self, gp_xml_val *val)
{
	if (check_err(self, val))
		return 1;

	return attr_next(self, val);
}

static int attr_next_filter(gp_xml_reader *self, gp_xml_val *val,
                            const gp_xml_names *names, const gp_xml_names *ign)
{
	for (;;) {
		if (attr_next(self, val))
			return 1;

		if (!gp_xml_val_valid(val))
			return 0;

		val->idx = names ? gp_xml_names_lookup(names, val->id) : (size_t)-1;

		if (val->idx != (size_t)-1)
			return 0;

		if (ign && gp_xml_names_lookup(ign, val->id) == (size_t)-1)
			gp_xml_warn(self, "Unexpected attribute '%s'", val->id);
	}
}

int gp_xml_attr_first_filter(gp_xml_reader *self, gp_xml_val *val,
                             const gp_xml_names *names, const gp_xml_names *ign)
{
	if (check_err(self, val))
		return 1;

	return attr_next_filter(self, val, names, ign);
}

int gp_xml_attr_next_filter(gp_xml_reader *self, gp_xml_val *val,
                            const gp_xml_names *names, const gp_xml_names *ign)
{
	if (check_err(self, val))
		return 1;

	return attr_next_filter(self, val, names, ign);
}

/*
 * Enters the element that was returned last.
 *
 * Returns 1 if there are children to be read.
 */
static int enter(gp_xml_reader *self)
{
	if (!is_pending(self)) {
		gp_xml_err(self, "No element to read children of");
		return 0;
	}

	if (skip_attrs(self))
		return 0;

	if (self->state == ST_TAG_EMPTY) {
		self->state = self->depth ? ST_CONTENT : ST_DONE;
		return 0;
	}

	return !push(self);
}

static int child_next(gp_xml_reader *self, gp_xml_val *val)
{
	if (is_pending(self))
		skip_pending(self);

	if (self->state != ST_CONTENT || gp_xml_reader_err(self)) {
		val_void(val);
		return gp_xml_reader_err(self);
	}

	content_next(self, val);

	return gp_xml_reader_err(self);
}

int gp_xml_child_first(gp_xml_reader *self, gp_xml_val *val)
{
	if (check_err(self, val))
		return 1;

	if (!enter(self)) {
		val_void(val);
		return gp_xml_reader_err(self);
	}

	content_next(self, val);

	return gp_xml_reader_err(self);
}

int gp_xml_child_next(gp_xml_reader *self, gp_xml_val *val)
{
	if (check_err(self, val))
		return 1;

	return child_next(self, val);
}

static int child_filter(gp_xml_reader *self, gp_xml_val *val,
                        const gp_xml_names *names, const gp_xml_names *ign)
{
	for (;;) {
		if (val->type != GP_XML_ELEM)
			return gp_xml_reader_err(self);

		val->idx = names ? gp_xml_names_lookup(names, val->id) : (size_t)-1;

		if (val->idx != (size_t)-1)
			return 0;

		if (ign && gp_xml_names_lookup(ign, val->id) == (size_t)-1)
			gp_xml_warn(self, "Unexpected element '%s'", val->id);

		child_next(self, val);
	}
}

int gp_xml_child_first_filter(gp_xml_reader *self, gp_xml_val *val,
                              const gp_xml_names *names, const gp_xml_names *ign)
{
	if (gp_xml_child_first(self, val))
		return 1;

	return child_filter(self, val, names, ign);
}

int gp_xml_child_next_filter(gp_xml_reader *self, gp_xml_val *val,
                             const gp_xml_names *names, const gp_xml_names *ign)
{
	if (gp_xml_child_next(self, val))
		return 1;

	return child_filter(self, val, names, ign);
}

int gp_xml_children_skip(gp_xml_reader *self)
{
	if (gp_xml_reader_err(self))
		return 1;

	if (!self->depth) {
		gp_xml_err(self, "Not reading children of an element");
		return 1;
	}

	if (is_pending(self))
		skip_pending(self);

	if (gp_xml_reader_err(self))
		return 1;

	skip_to_depth(self, self->depth - 1);

	return gp_xml_reader_err(self);
}

static void check_end(gp_xml_reader *self)
{
	if (gp_xml_reader_err(self)) {
		gp_xml_err_print(self);
		return;
	}

	if (self->state != ST_DONE) {
		gp_xml_warn(self, "Document was not fully parsed");
		return;
	}

	if (skip_misc(self)) {
		gp_xml_err_print(self);
		return;
	}

	if (self->off < self->len)
		gp_xml_warn(self, "Garbage after the root element");
}

void gp_xml_reader_finish(gp_xml_reader *self)
{
	check_end(self);

	gp_buf_free(&self->str);
}

gp_xml_reader *gp_xml_reader_load(const char *path)
{
	int fd = open(path, O_RDONLY);
	gp_xml_reader *ret;
	ssize_t res;
	off_t len, off = 0;

	if (fd < 0)
		return NULL;

	len = lseek(fd, 0, SEEK_END);
	if (len == (off_t)-1)
		goto err0;

	if (lseek(fd, 0, SEEK_SET) == (off_t)-1)
		goto err0;

	ret = malloc(sizeof(gp_xml_reader) + len + 1);
	if (!ret)
		goto err0;

	memset(ret, 0, sizeof(*ret));

	ret->buf[len] = 0;
	ret->len = len;
	ret->max_depth = GP_XML_RECURSION_MAX;
	ret->xml = ret->buf;
	ret->err_print = GP_XML_ERR_PRINT;
	ret->err_print_priv = GP_XML_ERR_PRINT_PRIV;

	while (off < len) {
		res = read(fd, ret->buf + off, len - off);
		if (res <= 0)
			goto err1;

		off += res;
	}

	close(fd);

	return ret;
err1:
	free(ret);
err0:
	close(fd);
	return NULL;
}

void gp_xml_reader_free(gp_xml_reader *self)
{
	if (!self)
		return;

	gp_buf_free(&self->str);
	free(self);
}
