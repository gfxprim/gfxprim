// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2022 Cyril Hrubis <metan@ucw.cz>
 */

#include <stddef.h>
#include <string.h>
#include <utils/gp_utf.h>

int8_t gp_utf8_next_chsz(const char *str, size_t off)
{
	char ch = str[off];
	uint8_t len = 0;

	if (!ch)
		return 0;

	if (GP_UTF8_IS_ASCII(ch))
		return 1;

	if (GP_UTF8_IS_2BYTE(ch)) {
		len = 2;
		goto ret;
	}

	if (GP_UTF8_IS_3BYTE(ch)) {
		len = 3;
		goto ret;
	}

	if (GP_UTF8_IS_4BYTE(ch)) {
		len = 4;
		goto ret;
	}

	return -1;
ret:
	if (!GP_UTF8_IS_NBYTE(str[off+1]))
		return -1;

	if (len > 2 && !GP_UTF8_IS_NBYTE(str[off+2]))
		return -1;

	if (len > 3 && !GP_UTF8_IS_NBYTE(str[off+3]))
		return -1;

	return len;
}

int8_t gp_utf8_prev_chsz(const char *str, size_t off)
{
	char ch;

	if (!off)
		return 0;

	ch = str[--off];

	if (GP_UTF8_IS_ASCII(ch))
		return 1;

	if (!GP_UTF8_IS_NBYTE(ch))
		return -1;

	if (off < 1)
		return -1;

	ch = str[--off];

	if (GP_UTF8_IS_2BYTE(ch))
		return 2;

	if (!GP_UTF8_IS_NBYTE(ch))
		return -1;

	if (off < 1)
		return -1;

	ch = str[--off];

	if (GP_UTF8_IS_3BYTE(ch))
		return 3;

	if (!GP_UTF8_IS_NBYTE(ch))
		return -1;

	if (off < 1)
		return -1;

	ch = str[--off];

	if (GP_UTF8_IS_4BYTE(ch))
		return 4;

	return -1;
}

int8_t gp_utf8_valid_chsz(const char *buf, size_t avail)
{
	const uint8_t *s = (const uint8_t *)buf;
	uint8_t lo = 0x80, hi = 0xbf;
	size_t trail, i;

	if (!avail)
		return 0;

	if (s[0] <= 0x7f)
		return 1;

	if (s[0] >= 0xc2 && s[0] <= 0xdf) {
		trail = 1;
	} else if (s[0] >= 0xe0 && s[0] <= 0xef) {
		trail = 2;
		if (s[0] == 0xe0)
			lo = 0xa0; /* no overlong form */
		else if (s[0] == 0xed)
			hi = 0x9f; /* no UTF-16 surrogate */
	} else if (s[0] >= 0xf0 && s[0] <= 0xf4) {
		trail = 3;
		if (s[0] == 0xf0)
			lo = 0x90; /* no overlong form */
		else if (s[0] == 0xf4)
			hi = 0x8f; /* nothing past U+10FFFF */
	} else {
		/* 0xC0, 0xC1, >= 0xF5, or a stray continuation */
		return -1;
	}

	if (avail <= trail)
		return -1;

	if (s[1] < lo || s[1] > hi)
		return -1;

	for (i = 2; i <= trail; i++) {
		if (s[i] < 0x80 || s[i] > 0xbf)
			return -1;
	}

	return trail + 1;
}

bool gp_utf8_valid(const char *buf, size_t len)
{
	while (len) {
		uint64_t w;
		int8_t n;

		if (len >= 8) {
			memcpy(&w, buf, 8);
			if (!(w & 0x8080808080808080ULL)) {
				buf += 8;
				len -= 8;
				continue;
			}
		}

		n = gp_utf8_valid_chsz(buf, len);

		if (n < 0)
			return false;

		buf += n;
		len -= n;
	}

	return true;
}

size_t gp_utf8_strlen(const char *str)
{
	size_t cnt = 0;

	while (gp_utf8_next(&str))
		cnt++;

	return cnt;
}

static uint32_t strip_diacritics(uint32_t ch)
{
	/* Latin supplement */
	switch (ch) {
	case 0xc0 ... 0xc5:
		return 'A';
	case 0xc7:
		return 'C';
	case 0xc8 ... 0xcb:
		return 'E';
	case 0xcc ... 0xcf:
		return 'I';
	case 0xd1:
		return 'N';
	case 0xd2 ... 0xd6:
	case 0xd8:
		return 'O';
	case 0xd9 ... 0xdc:
		return 'U';
	case 0xdd:
		return 'Y';
	/* map sharp s to s */
	case 0xdf:
		return 's';
	case 0xe0 ... 0xe5:
		return 'a';
	case 0xe7:
		return 'c';
	case 0xe8 ... 0xeb:
		return 'e';
	case 0xec ... 0xef:
		return 'i';
	case 0xf1:
		return 'n';
	case 0xf2 ... 0xf6:
	case 0xf8:
		return 'o';
	case 0xf9 ... 0xfc:
		return 'u';
	case 0xfd ... 0xff:
		return 'y';
	}

	/* Latin extended A */
	switch (ch) {
	case 0x100:
	case 0x102:
	case 0x104:
		return 'A';
	case 0x101:
	case 0x103:
	case 0x105:
		return 'a';
	case 0x106:
	case 0x108:
	case 0x10a:
	case 0x10c:
		return 'C';
	case 0x107:
	case 0x109:
	case 0x10b:
	case 0x10d:
		return 'c';
	case 0x10e:
	case 0x110:
		return 'D';
	case 0x10f:
	case 0x111:
		return 'd';
	case 0x112:
	case 0x114:
	case 0x116:
	case 0x118:
	case 0x11a:
		return 'E';
	case 0x113:
	case 0x115:
	case 0x117:
	case 0x119:
	case 0x11b:
		return 'e';
	case 0x11c:
	case 0x11e:
	case 0x120:
	case 0x122:
		return 'G';
	case 0x11d:
	case 0x11f:
	case 0x121:
	case 0x123:
		return 'g';
	case 0x124:
	case 0x126:
		return 'H';
	case 0x125:
	case 0x127:
		return 'h';
	case 0x128:
	case 0x12a:
	case 0x12c:
	case 0x12e:
	case 0x130:
		return 'I';
	case 0x129:
	case 0x12b:
	case 0x12d:
	case 0x12f:
	case 0x131:
		return 'i';
	case 0x134:
		return 'J';
	case 0x135:
		return 'j';
	case 0x136:
		return 'K';
	case 0x137:
		return 'k';
	case 0x139:
	case 0x13b:
	case 0x13d:
	case 0x13f:
	case 0x141:
		return 'L';
	case 0x13a:
	case 0x13c:
	case 0x13e:
	case 0x140:
	case 0x142:
		return 'l';
	case 0x143:
	case 0x145:
	case 0x147:
		return 'N';
	case 0x144:
	case 0x146:
	case 0x148:
		return 'n';
	case 0x14c:
	case 0x14e:
	case 0x150:
		return 'O';
	case 0x14d:
	case 0x14f:
	case 0x151:
		return 'o';
	case 0x154:
	case 0x156:
	case 0x158:
		return 'R';
	case 0x155:
	case 0x157:
	case 0x159:
		return 'r';
	case 0x15a:
	case 0x15c:
	case 0x15e:
	case 0x160:
		return 'S';
	case 0x15b:
	case 0x15d:
	case 0x15f:
	case 0x161:
		return 's';
	case 0x162:
	case 0x164:
	case 0x166:
		return 'T';
	case 0x163:
	case 0x165:
	case 0x167:
		return 't';
	case 0x168:
	case 0x16a:
	case 0x16c:
	case 0x16e:
	case 0x170:
	case 0x172:
		return 'U';
	case 0x169:
	case 0x16b:
	case 0x16d:
	case 0x16f:
	case 0x171:
	case 0x173:
		return 'u';
	case 0x174:
		return 'W';
	case 0x175:
		return 'w';
	case 0x176:
	case 0x178:
		return 'Y';
	case 0x177:
		return 'y';
	case 0x179:
	case 0x17b:
	case 0x17d:
		return 'Z';
	case 0x17a:
	case 0x17c:
	case 0x17e:
		return 'z';
	}

	return ch;
}

uint32_t gp_utf_fallback(uint32_t ch)
{
	uint32_t ret;

	ret = strip_diacritics(ch);
	if (ret != ch)
		return ret;

	switch (ch) {
	/* NBSP */
	case 0xa0:
		return ' ';
	/* Latin 1 supplement block */
	case 0xa9: /* copyright */
		return 'C';
	case 0xab: /* left-pointing double quotation mark */
		return '<';
	case 0xbb: /* right-pointing double quotation mark */
		return '>';
	case 0xae: /* registered */
		return 'R';
	case 0xb5: /* micro sign */
		return 0x3bc; /* Greek small letter mu */
	case 0xb7: /* middle dot */
		return '*';

	/* General punctuation */
	case 0x2000 ... 0x200a: /* Various spaces */
		return ' ';

	case 0x2010 ... 0x2015: /* Various dashes */
		return '-';

	case 0x2018: /* Left single quotation mark. */
	case 0x2019: /* Right single quotation mark. */
	case 0x201b: /* Single high reversed quotation mark. */
	case 0x2032: /* Prime. */
		return '\'';
	case 0x201a: /* Single low quotation mark. */
		return ',';

	case 0x201c: /* Left double quotation mark. */
	case 0x201d: /* Right double quotation mark. */
	case 0x201e: /* Double low quotation mark. */
	case 0x201f: /* Double high reversed quotation mark. */
	case 0x2033: /* Double prime. */
		return '"';
	case 0x2022: /* Bullet point. */
		return '*';
	case 0x2044: /* Fraction slash. */
		return '/';

	/* Letterlike symbols */
	case 0x2126: /* Ohm sign */
		return 0x3a9; /* Greek capital letter omega */

	/* Mathematical operators */
	case 0x2206: /* Increment */
		return 0x394; /* Greek capital letter delta */
	case 0x2212: /* Minus sign */
		return '-';
	case 0x2215: /* Division slash */
		return '/';
	case 0x2219: /* Bullet operator */
	case 0x22c5: /* Dot operator */
		return 0xb7; /* Middle dot */
	case 0x223c: /* Tilde operator */
	case 0x2248: /* Almost equal to */
		return '~';

	/* Block elements */
	/* TODO: maybe render these? */
	case 0x2591: /* block element 25% shade */
		return '-';
	case 0x2592: /* block element 50% shade */
		return '=';
	case 0x2593: /* block element 75% shade */
		return '#';

	/* Arrows */
	case 0x2190: /* leftward arrow */
	case 0x21d0: /* double leftward arrow */
		return '<';
	case 0x2191: /* upward arrow */
	case 0x21d1: /* double upward arrow */
		return '^';
	case 0x2192: /* rightward arrow */
	case 0x21d2: /* double rightward arrow */
		return '>';
	case 0x2193: /* downward arrow */
	case 0x21d3: /* double downward arrow */
		return 'v';
	case 0x2194: /* left right arrow */
	case 0x21d4: /* double left right arrow */
		return '-';
	case 0x2195: /* up down arrow */
	case 0x21d5: /* double up down arrow */
		return '|';

	/* heavy wide-headed rightwards arrow */
	case 0x2794:
		return '-';
	/* utf dingbat right arrow used by mpv osd info */
	case 0x279c:
		return 0x2794;

	/* Misc math symbols */
	case 0x27e8: /* Left angle bracket */
		return '<';
	case 0x27e9: /* Right angle bracket */
		return '>';
	case 0x27ea: /* Left double angle bracket */
		return 0x00ab; /* Left double angle quotation mark */
	case 0x27eb: /* Right double angle bracket */
		return 0x00bb; /* Right double angle quotation mark */

	case 0xfeff: /* byte-order mark (BOM) */
		return ' ';
	}

	return ch;
}
