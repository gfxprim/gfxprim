// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2021-2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <stdio.h>
#include <string.h>
#include <core/gp_common.h>
#include <utils/gp_parser_common.h>

static inline const unsigned char *list_elem(const void *arr, size_t memb_size, size_t idx)
{
	return *(const unsigned char**)(arr + idx * memb_size);
}

size_t gp_parser_lookup(const void *arr, size_t memb_size, size_t arr_len,
                        const char *key)
{
	const unsigned char *k = (const unsigned char *)key;
	size_t l = 0, r = arr_len;
	size_t l_lcp = 0, r_lcp = 0;

	while (l < r) {
		size_t mid = l + (r - l) / 2;
		const unsigned char *s = list_elem(arr, memb_size, mid);
		size_t i = GP_MIN(l_lcp, r_lcp);

		while (k[i] && k[i] == s[i])
			i++;

		if (k[i] == s[i])
			return mid;

		if (s[i] < k[i]) {
			l = mid + 1;
			l_lcp = i;
		} else {
			r = mid;
			r_lcp = i;
		}
	}

	return (size_t)-1;
}

void gp_parser_err_handler(void *print_priv, const char *line)
{
	fputs(line, print_priv);
	putc('\n', print_priv);
}

/* Maximal number of characters printed from a line */
#define SNIPPET_WIDTH 100
/* Space for the line number prefix */
#define PREFIX_MAX 24

typedef void (*print_fn)(void *err_print_priv, const char *line);

static size_t print_line(print_fn err_print, void *err_print_priv, size_t line_nr,
                         const char *start, const char *end)
{
	char line[PREFIX_MAX + SNIPPET_WIDTH + 1];
	size_t plen, i;

	plen = snprintf(line, PREFIX_MAX, "%03zu: ", line_nr);

	for (i = 0; i < SNIPPET_WIDTH && start + i < end; i++) {
		char c = start[i];

		/* Keep the invalid input and the CRLF line ends printable */
		if (!c || c == '\r')
			c = ' ';

		line[plen + i] = c;
	}

	line[plen + i] = 0;

	err_print(err_print_priv, line);

	return plen;
}

static void print_arrow(print_fn err_print, void *err_print_priv,
                        size_t plen, const char *start, size_t col)
{
	char line[PREFIX_MAX + SNIPPET_WIDTH + 2];
	size_t i;

	for (i = 0; i < plen; i++)
		line[i] = ' ';

	for (i = 0; i < col; i++)
		line[plen + i] = start[i] == '\t' ? '\t' : ' ';

	line[plen + col] = '^';
	line[plen + col + 1] = 0;

	err_print(err_print_priv, line);
}

void gp_parser_snippet(print_fn err_print, void *err_print_priv,
                       const char *buf, size_t len, size_t off, const char *type)
{
	/* Line starts, the n-th line starts at [n % GP_PARSER_SNIPPET_LINES] */
	size_t starts[GP_PARSER_SNIPPET_LINES];
	size_t line = 0, first, i, col, plen, end;
	const char *start, *nl;
	char hdr[128];

	if (off > len)
		off = len;

	starts[0] = 0;

	while ((nl = memchr(buf + starts[line % GP_PARSER_SNIPPET_LINES], '\n',
	                    off - starts[line % GP_PARSER_SNIPPET_LINES]))) {
		line++;
		starts[line % GP_PARSER_SNIPPET_LINES] = nl - buf + 1;
	}

	nl = memchr(buf + off, '\n', len - off);
	end = nl ? (size_t)(nl - buf) : len;

	snprintf(hdr, sizeof(hdr), "%s at line %03zu", type, line + 1);
	err_print(err_print_priv, hdr);
	err_print(err_print_priv, "");

	first = line >= GP_PARSER_SNIPPET_LINES - 1 ? line - (GP_PARSER_SNIPPET_LINES - 1) : 0;

	/* The preceding lines end before the start of the next one */
	for (i = first; i < line; i++) {
		print_line(err_print, err_print_priv, i + 1,
		           buf + starts[i % GP_PARSER_SNIPPET_LINES],
		           buf + starts[(i + 1) % GP_PARSER_SNIPPET_LINES] - 1);
	}

	start = buf + starts[line % GP_PARSER_SNIPPET_LINES];
	col = buf + off - start;

	/* Line too long, print a window around the error */
	if (col >= SNIPPET_WIDTH) {
		start += col - SNIPPET_WIDTH/2;
		col = SNIPPET_WIDTH/2;
	}

	plen = print_line(err_print, err_print_priv, line + 1, start, buf + end);
	print_arrow(err_print, err_print_priv, plen, start, col);
}
