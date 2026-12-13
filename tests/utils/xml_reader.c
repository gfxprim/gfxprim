// SPDX-License-Identifier: GPL-2.1-or-later
/*

  Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>

 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <utils/gp_xml_reader.h>
#include "tst_test.h"

struct out {
	char buf[1024];
	size_t len;
};

static void out_add(struct out *out, const char *str)
{
	size_t len = strlen(str);

	if (out->len + len >= sizeof(out->buf))
		len = sizeof(out->buf) - out->len - 1;

	memcpy(out->buf + out->len, str, len);
	out->len += len;
	out->buf[out->len] = 0;
}

static unsigned int warn_cnt;

static void count_warn(void *priv, const char *line)
{
	(void)priv;
	if (!strncmp(line, "Warning at", 10))
		warn_cnt++;
}

/*
 * Serializes the document into: <name a=v ...>children</name> and [text].
 */
static void dump_elem(gp_xml_reader *reader, gp_xml_val *val, struct out *out)
{
	/* The name is valid only until the next call */
	char *name = strdup(val->id);

	out_add(out, "<");
	out_add(out, name);

	GP_XML_ATTR_FOREACH(reader, val) {
		out_add(out, " ");
		out_add(out, val->id);
		out_add(out, "=");
		out_add(out, val->val_str);
	}

	out_add(out, ">");

	GP_XML_CHILD_FOREACH(reader, val) {
		switch (val->type) {
		case GP_XML_ELEM:
			dump_elem(reader, val, out);
		break;
		case GP_XML_TEXT:
			out_add(out, "[");
			out_add(out, val->val_str);
			out_add(out, "]");
			if (strlen(val->val_str) != val->val_len)
				out_add(out, "!LEN");
		break;
		default:
			out_add(out, "!TYPE");
		break;
		}
	}

	out_add(out, "</");
	out_add(out, name);
	out_add(out, ">");

	free(name);
}

static int dump(const char *in, struct out *out, unsigned int max_depth)
{
	char *buf = strdup(in);
	gp_xml_reader reader = GP_XML_READER_INIT(buf, strlen(buf));
	gp_xml_val val = {};
	int ret;

	reader.err_print = count_warn;
	if (max_depth)
		reader.max_depth = max_depth;

	out->len = 0;
	out->buf[0] = 0;
	warn_cnt = 0;

	if (!gp_xml_reader_start(&reader, &val))
		dump_elem(&reader, &val, out);

	gp_xml_reader_finish(&reader);

	ret = gp_xml_reader_err(&reader);
	if (ret)
		tst_msg("Error: %s", reader.err);

	free(buf);

	return ret;
}

struct valid {
	const char *in;
	const char *out;
	unsigned int warns;
};

static int xml_valid(struct valid *v)
{
	struct out out;

	if (dump(v->in, &out, 0)) {
		tst_msg("Unexpected error");
		return TST_FAILED;
	}

	if (strcmp(out.buf, v->out)) {
		tst_msg("Expected '%s' got '%s'", v->out, out.buf);
		return TST_FAILED;
	}

	if (warn_cnt != v->warns) {
		tst_msg("Expected %u warnings got %u", v->warns, warn_cnt);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int xml_invalid(const char *in)
{
	struct out out;

	if (!dump(in, &out, 0)) {
		tst_msg("No error, got '%s'", out.buf);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static void xml_walk(gp_xml_reader *reader, gp_xml_val *val)
{
	GP_XML_ATTR_FOREACH(reader, val)
		;

	GP_XML_CHILD_FOREACH(reader, val) {
		if (val->type == GP_XML_ELEM)
			xml_walk(reader, val);
	}
}

struct err_pos {
	const char *in;
	unsigned int line;
	unsigned int col;
	/* Optional, the error line as printed in the snippet */
	const char *text;
};

static unsigned int snippet_line, snippet_col, snippet_lines;
static char snippet_text[256];

/* Parses the header line number and the arrow column */
static void snippet_print(void *priv, const char *line)
{
	const char *arrow = strchr(line, '^');
	unsigned int nr;

	(void)priv;

	if (sscanf(line, "Parse error at line %u", &nr) == 1)
		snippet_line = nr;

	if (sscanf(line, "%u: ", &nr) == 1) {
		snippet_lines++;
		snprintf(snippet_text, sizeof(snippet_text), "%s", line);
	}

	/* The printed lines are prefixed with "%03u: " */
	if (arrow && !strchr(line, ':'))
		snippet_col = arrow - line - 5;
}

/*
 * Checks that the error points to the right place in the source and that the
 * source was not modified by the parser.
 */
static int xml_err_pos(struct err_pos *e)
{
	char *buf = strdup(e->in);
	gp_xml_reader reader = GP_XML_READER_INIT(buf, strlen(buf));
	gp_xml_val val = {};
	int ret = TST_PASSED;

	reader.err_print = snippet_print;
	snippet_line = snippet_col = snippet_lines = 0;

	if (!gp_xml_reader_start(&reader, &val))
		xml_walk(&reader, &val);

	gp_xml_reader_finish(&reader);

	if (strcmp(buf, e->in)) {
		tst_msg("The buffer was modified");
		ret = TST_FAILED;
		goto end;
	}

	if (!gp_xml_reader_err(&reader)) {
		tst_msg("No error");
		ret = TST_FAILED;
		goto end;
	}

	if (snippet_line != e->line || snippet_col != e->col) {
		tst_msg("Error at %u:%u expected %u:%u",
		        snippet_line, snippet_col, e->line, e->col);
		ret = TST_FAILED;
		goto end;
	}

	/* The error line and all the preceding ones, at most ten */
	if (snippet_lines != (e->line < 10 ? e->line : 10)) {
		tst_msg("Printed %u lines", snippet_lines);
		ret = TST_FAILED;
		goto end;
	}

	if (e->text && strcmp(snippet_text, e->text)) {
		tst_msg("Printed '%s' expected '%s'", snippet_text, e->text);
		ret = TST_FAILED;
		goto end;
	}

	tst_msg("Error at %u:%u", snippet_line, snippet_col);
end:
	free(buf);
	return ret;
}

static struct err_pos err_pos_names = {
	.in = "<a\n b='1'>\n<b\n c='&amp;\r\nx'\n/>\n<c\n d='1' d='2'/></a>",
	.line = 8,
	.col = 7,
};

static struct err_pos err_pos_text = {
	.in = "<a>\n&lt;\r\r\n\n<b\n>t&amp;\n\n</b>\n x <![CDATA[\n]]>\n</c>\n</a>",
	.line = 10,
	.col = 2,
};

static struct err_pos err_pos_decoded = {
	.in = "<a x='a&amp;bc' y='&#65;&#66;'>t&lt;&gt;u<b c='1' c='2'/></a>",
	.line = 1,
	.col = 50,
	.text = "001: <a x='a&amp;bc' y='&#65;&#66;'>t&lt;&gt;u<b c='1' c='2'/></a>",
};

static struct err_pos err_pos_many = {
	.in = "<a>\n<b\n/>\n<b\n/>\n<b\n/>\n<b\n/>\n<b\n/>\n<b\n/>\n<b\n/>\n"
	      "<b\n/>\n<b\n/>\n<b\n/>\n<b\n/>\n<b\n/>\n<b x='1'\n x='2'/></a>",
	.line = 27,
	.col = 1,
};

static int xml_depth(void)
{
	const char *in = "<a><b><c><d/></c></b></a>";
	struct out out;

	if (!dump(in, &out, 2)) {
		tst_msg("No error on depth 2");
		return TST_FAILED;
	}

	if (dump(in, &out, 3)) {
		tst_msg("Error on depth 3");
		return TST_FAILED;
	}

	return TST_PASSED;
}

enum svg_elems {
	SVG_CIRCLE,
	SVG_G,
	SVG_RECT,
};

static const char *const svg_elem_names[] = {
	[SVG_CIRCLE] = "circle",
	[SVG_G] = "g",
	[SVG_RECT] = "rect",
};

static const gp_xml_names svg_elems = GP_XML_NAMES(svg_elem_names);

enum rect_attrs {
	RECT_X,
	RECT_Y,
};

static const char *const rect_attr_names[] = {
	[RECT_X] = "x",
	[RECT_Y] = "y",
};

static const gp_xml_names rect_attrs = GP_XML_NAMES(rect_attr_names);

static const char *const rect_ign_names[] = {
	"id",
};

static const gp_xml_names rect_ign = GP_XML_NAMES(rect_ign_names);

static int xml_filter(void)
{
	char buf[] = "<svg><metadata><a><b/></a></metadata>"
	             "<rect id='r' x='1' foo='bar' y='2'/>"
	             "<g><circle/></g><title>t</title><circle r='5'>x</circle></svg>";
	gp_xml_reader reader = GP_XML_READER_INIT(buf, sizeof(buf) - 1);
	gp_xml_val val = {};
	struct out out = {};

	reader.err_print = count_warn;
	warn_cnt = 0;

	gp_xml_reader_start(&reader, &val);

	GP_XML_CHILD_FOREACH_FILTER(&reader, &val, &svg_elems, NULL) {
		switch (val.idx) {
		case SVG_RECT:
			out_add(&out, "rect");
			GP_XML_ATTR_FOREACH_FILTER(&reader, &val, &rect_attrs, &rect_ign) {
				switch (val.idx) {
				case RECT_X:
					out_add(&out, " x");
				break;
				case RECT_Y:
					out_add(&out, " y");
				break;
				}
				out_add(&out, val.val_str);
			}
			out_add(&out, ";");
		break;
		case SVG_G:
			out_add(&out, "g;");
		break;
		case SVG_CIRCLE:
			out_add(&out, "circle;");
		break;
		default:
			out_add(&out, "text;");
		break;
		}
	}

	gp_xml_reader_finish(&reader);

	if (gp_xml_reader_err(&reader)) {
		tst_msg("Error: %s", reader.err);
		return TST_FAILED;
	}

	if (strcmp(out.buf, "rect x1 y2;g;circle;")) {
		tst_msg("Got '%s'", out.buf);
		return TST_FAILED;
	}

	/* foo='bar' is not in the ignore list */
	if (warn_cnt != 1) {
		tst_msg("Expected 1 warning got %u", warn_cnt);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static int xml_children_skip(void)
{
	char buf[] = "<r><a><b>x</b><c/><d><e/></d></a><f/></r>";
	gp_xml_reader reader = GP_XML_READER_INIT(buf, sizeof(buf) - 1);
	gp_xml_val val = {};
	struct out out = {};
	int i = 0;

	gp_xml_reader_start(&reader, &val);

	GP_XML_CHILD_FOREACH(&reader, &val) {
		out_add(&out, val.id);

		if (strcmp(val.id, "a"))
			continue;

		/* Break out of the loop of <a> on <c>, which is not entered */
		GP_XML_CHILD_FOREACH(&reader, &val) {
			out_add(&out, val.id);
			if (i++)
				break;
		}

		gp_xml_children_skip(&reader);
	}

	gp_xml_reader_finish(&reader);

	if (gp_xml_reader_err(&reader)) {
		tst_msg("Error: %s", reader.err);
		return TST_FAILED;
	}

	if (strcmp(out.buf, "abcf")) {
		tst_msg("Got '%s'", out.buf);
		return TST_FAILED;
	}

	return TST_PASSED;
}

#define NAMES_DEPTH 40
#define NAME_LEN 300

/* A name for a depth, different lengths so that nothing matches by chance */
static void depth_name(char *buf, unsigned int depth)
{
	size_t len = NAME_LEN - depth;

	memset(buf, 'a' + depth % 26, len);
	buf[len] = 0;
}

/* Writes <name0><name1>...</name1></name0>, returns a pointer after it */
static char *names_doc(char *p, unsigned int depth)
{
	char name[NAME_LEN + 1];

	if (depth >= NAMES_DEPTH)
		return p;

	depth_name(name, depth);

	p += sprintf(p, "<%s>", name);
	p = names_doc(p, depth + 1);
	p += sprintf(p, "</%s>", name);

	return p;
}

/* Checks the element names, the end tags are matched against the input */
static int names_walk(gp_xml_reader *reader, gp_xml_val *val, unsigned int depth)
{
	char exp[NAME_LEN + 1];
	int ret = 0;

	depth_name(exp, depth);

	if (strcmp(val->id, exp)) {
		tst_msg("Wrong name at depth %u", depth);
		return 1;
	}

	GP_XML_CHILD_FOREACH(reader, val) {
		if (val->type == GP_XML_ELEM)
			ret |= names_walk(reader, val, depth + 1);
	}

	return ret;
}

static int xml_long_names(void)
{
	char *doc = malloc(NAMES_DEPTH * (2 * NAME_LEN + 5) + 1);
	gp_xml_val val = {};
	int ret = TST_PASSED;
	size_t len;

	if (!doc)
		return TST_FAILED;

	len = names_doc(doc, 0) - doc;

	gp_xml_reader reader = GP_XML_READER_INIT(doc, len);

	if (gp_xml_reader_start(&reader, &val) || names_walk(&reader, &val, 0))
		ret = TST_FAILED;

	gp_xml_reader_finish(&reader);

	if (gp_xml_reader_err(&reader)) {
		tst_msg("Unexpected error: %s", reader.err);
		ret = TST_FAILED;
	}

	free(doc);

	return ret;
}

#define NUL_TEST(name, in) {name, in, sizeof(in) - 1}

static int xml_null_bytes(void)
{
	static const struct {
		const char *name;
		const char *in;
		size_t len;
	} tests[] = {
		NUL_TEST("text", "<a>x\0y</a>"),
		NUL_TEST("attribute", "<a b='x\0y'/>"),
		NUL_TEST("CDATA", "<a><![CDATA[x\0y]]></a>"),
	};
	unsigned int i;
	int ret = TST_PASSED;

	for (i = 0; i < GP_ARRAY_SIZE(tests); i++) {
		gp_xml_reader reader = GP_XML_READER_INIT(tests[i].in, tests[i].len);
		gp_xml_val val = {};

		reader.err_print = NULL;

		if (!gp_xml_reader_start(&reader, &val))
			xml_walk(&reader, &val);

		gp_xml_reader_finish(&reader);

		if (!gp_xml_reader_err(&reader)) {
			tst_msg("No error for a null byte in %s", tests[i].name);
			ret = TST_FAILED;
			continue;
		}

		tst_msg("%s: %s", tests[i].name, reader.err);
	}

	return ret;
}

static int xml_attr_after_children(void)
{
	char buf[] = "<r a='1'><b/></r>";
	gp_xml_reader reader = GP_XML_READER_INIT(buf, sizeof(buf) - 1);
	gp_xml_val val = {};

	reader.err_print = NULL;

	gp_xml_reader_start(&reader, &val);
	gp_xml_child_first(&reader, &val);
	gp_xml_child_next(&reader, &val);
	gp_xml_attr_first(&reader, &val);

	if (!gp_xml_reader_err(&reader)) {
		tst_msg("No error on attributes after children");
		return TST_FAILED;
	}

	tst_msg("Got: %s", reader.err);

	return TST_PASSED;
}

static int xml_not_consumed(void)
{
	char buf[] = "<r><a/></r>";
	gp_xml_reader reader = GP_XML_READER_INIT(buf, sizeof(buf) - 1);
	gp_xml_val val = {};

	reader.err_print = count_warn;
	warn_cnt = 0;

	gp_xml_reader_start(&reader, &val);
	gp_xml_reader_finish(&reader);

	if (warn_cnt != 1) {
		tst_msg("Expected 1 warning got %u", warn_cnt);
		return TST_FAILED;
	}

	return TST_PASSED;
}

static struct valid valid_simple = {
	.in = "<a/>",
	.out = "<a></a>",
};

static struct valid valid_prolog = {
	.in = "\xef\xbb\xbf<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
	      "<!-- comment -->\n"
	      "<!DOCTYPE svg PUBLIC \"-//W3C//DTD SVG 1.1//EN\" \"x.dtd\" [\n"
	      "  <!ENTITY ns \"<a>\"> <!-- ] > -->\n"
	      "]>\n"
	      "<?pi?><svg/>\n<!-- trailer -->\n",
	.out = "<svg></svg>",
};

static struct valid valid_attrs = {
	.in = "<a x=\"1\" y = '2' z='a\"b' w=\"a'b\"\n\tv=''></a>",
	.out = "<a x=1 y=2 z=a\"b w=a'b v=></a>",
};

static struct valid valid_text = {
	.in = "<a>\n  <b>hello</b>\n  world <c/>!\n</a>",
	.out = "<a><b>[hello]</b>[\n  world ]<c></c>[!\n]</a>",
};

static struct valid valid_entities = {
	.in = "<a t='&lt;&gt;&amp;&apos;&quot;'>&#65;&#x42;&#x10348;&#xe9;&amp;x</a>",
	.out = "<a t=<>&'\">[AB\xf0\x90\x8d\x88\xc3\xa9&x]</a>",
};

static struct valid valid_unknown_entity = {
	.in = "<a x='&ns_svg;'>&nbsp;y</a>",
	.out = "<a x=&ns_svg;>[&nbsp;y]</a>",
	.warns = 2,
};

static struct valid valid_cdata = {
	.in = "<a>x<![CDATA[<b>&amp;]]>y<![CDATA[]]><!--c-->z<?pi?></a>",
	.out = "<a>[x][<b>&amp;][y][z]</a>",
};

static struct valid valid_crlf = {
	.in = "<a x='1\r\n2\r3'>a\r\nb\rc</a>",
	.out = "<a x=1\n2\n3>[a\nb\nc]</a>",
};

static struct valid valid_ns = {
	.in = "<svg:svg xmlns:svg='u' xlink:href='#x'><svg:g/></svg:svg>",
	.out = "<svg:svg xmlns:svg=u xlink:href=#x><svg:g></svg:g></svg:svg>",
};

static struct valid valid_nested = {
	.in = "<a><b><c>1</c><c>2</c></b><b ><c/></b ></a>",
	.out = "<a><b><c>[1]</c><c>[2]</c></b><b><c></c></b></a>",
};

static struct valid valid_bad_encoding = {
	.in = "<?xml version='1.0' encoding='ISO-8859-1'?><a/>",
	.out = "<a></a>",
	.warns = 1,
};

static struct valid valid_terminators = {
	.in = "<a><!-- > - -- ---><!----><?pi a>b ? ?\?>"
	      "<![CDATA[]>]]]>x<![CDATA[>]]></a>",
	.out = "<a>[]>]][x][>]</a>",
};

static struct valid valid_encoding_outside = {
	.in = "<?xml version='1.0'?><a encoding='ISO-8859-1'/>",
	.out = "<a encoding=ISO-8859-1></a>",
};

const struct tst_suite tst_suite = {
	.suite_name = "XML reader testsuite",
	.tests = {
		{.name = "XML simple", .tst_fn = xml_valid, .data = &valid_simple},
		{.name = "XML prolog", .tst_fn = xml_valid, .data = &valid_prolog},
		{.name = "XML attributes", .tst_fn = xml_valid, .data = &valid_attrs},
		{.name = "XML text", .tst_fn = xml_valid, .data = &valid_text},
		{.name = "XML entities", .tst_fn = xml_valid, .data = &valid_entities},
		{.name = "XML unknown entity", .tst_fn = xml_valid, .data = &valid_unknown_entity},
		{.name = "XML CDATA", .tst_fn = xml_valid, .data = &valid_cdata},
		{.name = "XML CRLF", .tst_fn = xml_valid, .data = &valid_crlf},
		{.name = "XML namespaces", .tst_fn = xml_valid, .data = &valid_ns},
		{.name = "XML nested", .tst_fn = xml_valid, .data = &valid_nested},
		{.name = "XML encoding", .tst_fn = xml_valid, .data = &valid_bad_encoding},
		{.name = "XML terminators", .tst_fn = xml_valid, .data = &valid_terminators},
		{.name = "XML encoding outside of declaration", .tst_fn = xml_valid, .data = &valid_encoding_outside},

		{.name = "XML empty", .tst_fn = xml_invalid, .data = ""},
		{.name = "XML text only", .tst_fn = xml_invalid, .data = "hello"},
		{.name = "XML null bytes", .tst_fn = xml_null_bytes},
		{.name = "XML long names", .tst_fn = xml_long_names},
		{.name = "XML end tag mismatch", .tst_fn = xml_invalid, .data = "<a><b></a></b>"},
		{.name = "XML end tag prefix", .tst_fn = xml_invalid, .data = "<ab></a>"},
		{.name = "XML missing end tag", .tst_fn = xml_invalid, .data = "<a><b></b>"},
		{.name = "XML truncated text", .tst_fn = xml_invalid, .data = "<a>text"},
		{.name = "XML truncated tag", .tst_fn = xml_invalid, .data = "<a x='1'"},
		{.name = "XML truncated value", .tst_fn = xml_invalid, .data = "<a x='1"},
		{.name = "XML unquoted value", .tst_fn = xml_invalid, .data = "<a x=1/>"},
		{.name = "XML missing =", .tst_fn = xml_invalid, .data = "<a x '1'/>"},
		{.name = "XML no ws between attrs", .tst_fn = xml_invalid, .data = "<a x='1'y='2'/>"},
		{.name = "XML duplicate attr", .tst_fn = xml_invalid, .data = "<a x='1' x='2'/>"},
		{.name = "XML < in value", .tst_fn = xml_invalid, .data = "<a x='<'/>"},
		{.name = "XML bad name", .tst_fn = xml_invalid, .data = "<1a/>"},
		{.name = "XML unterminated ref", .tst_fn = xml_invalid, .data = "<a>&amp</a>"},
		{.name = "XML ref zero", .tst_fn = xml_invalid, .data = "<a>&#0;</a>"},
		{.name = "XML ref surrogate", .tst_fn = xml_invalid, .data = "<a>&#xd800;</a>"},
		{.name = "XML ref range", .tst_fn = xml_invalid, .data = "<a>&#x110000;</a>"},
		{.name = "XML ref bad digit", .tst_fn = xml_invalid, .data = "<a>&#12a;</a>"},
		{.name = "XML unterminated comment", .tst_fn = xml_invalid, .data = "<a><!-- </a>"},
		{.name = "XML unterminated CDATA", .tst_fn = xml_invalid, .data = "<a><![CDATA[ </a>"},
		{.name = "XML comment <!-->", .tst_fn = xml_invalid, .data = "<a><!--></a>"},
		{.name = "XML comment <!--->", .tst_fn = xml_invalid, .data = "<a><!---></a>"},
		{.name = "XML CDATA <![CDATA[]>", .tst_fn = xml_invalid, .data = "<a><![CDATA[]></a>"},
		{.name = "XML PI <?>", .tst_fn = xml_invalid, .data = "<?><a/>"},
		{.name = "XML unterminated PI", .tst_fn = xml_invalid, .data = "<a><?pi </a>"},
		{.name = "XML unterminated declaration", .tst_fn = xml_invalid, .data = "<?xml encoding='x'"},
		{.name = "XML unterminated DOCTYPE", .tst_fn = xml_invalid, .data = "<!DOCTYPE a [ <a/>"},
		{.name = "XML DOCTYPE in content", .tst_fn = xml_invalid, .data = "<a><!DOCTYPE a></a>"},
		{.name = "XML UTF-16", .tst_fn = xml_invalid, .data = "\xff\xfe<\0a\0/\0>\0"},

		{.name = "XML error after names", .tst_fn = xml_err_pos, .data = &err_pos_names},
		{.name = "XML error after text", .tst_fn = xml_err_pos, .data = &err_pos_text},
		{.name = "XML error after many lines", .tst_fn = xml_err_pos, .data = &err_pos_many},
		{.name = "XML error after decoded values", .tst_fn = xml_err_pos, .data = &err_pos_decoded},

		{.name = "XML depth limit", .tst_fn = xml_depth},
		{.name = "XML filter", .tst_fn = xml_filter},
		{.name = "XML children skip", .tst_fn = xml_children_skip},
		{.name = "XML attrs after children", .tst_fn = xml_attr_after_children},
		{.name = "XML not consumed", .tst_fn = xml_not_consumed},
		{}
	}
};
