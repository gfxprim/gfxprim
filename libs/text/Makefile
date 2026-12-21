TOPDIR=../..
include $(TOPDIR)/pre.mk
include $(TOPDIR)/config.mk

GENSOURCES=gp_text.gen.c
CSOURCES=$(filter-out $(wildcard *.gen.c),$(wildcard *.c))
LIBNAME=text

include $(TOPDIR)/gen.mk
include $(TOPDIR)/lib.mk
include $(TOPDIR)/post.mk

ifeq ($(HAVE_FREETYPE),yes)
gp_free_type.dep: CFLAGS+=$(FREETYPE_CFLAGS)
gp_free_type.o: CFLAGS+=$(FREETYPE_CFLAGS)
endif

FONTS_DIR="../../../fonts/"

fonts:
	export LICENSE="SPDX-License-Identifier: LGPL-2.1-or-later" && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 GREEK=1 CYRILIC=1 EM=12 ./bdf2c.pl $(FONTS_DIR)/HaxorTiny-utf.bdf haxor_tiny haxor-tiny 5 > gp_font_haxor_tiny.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 KATAKANA=1 HIRAGANA=1 GREEK=1 CYRILIC=1 EM=12 ./bdf2c.pl $(FONTS_DIR)/HaxorMedium-10-utf.bdf haxor_medium_10 haxor-medium-10 9 > gp_haxor_medium_10.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 GREEK=1 CYRILIC=1 EM=14 ./bdf2c.pl $(FONTS_DIR)/HaxorMedium-11-utf.bdf haxor_medium_11 haxor-medium-11 10 > gp_haxor_medium_11.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 GREEK=1 CYRILIC=1 EM=16 ./bdf2c.pl $(FONTS_DIR)/HaxorMedium-12-utf.bdf haxor_medium_12 haxor-medium-12 11 > gp_haxor_medium_12.c && \
	GREEK=1 CYRILIC=1 EM=18 ./bdf2c.pl $(FONTS_DIR)/HaxorMedium-13-utf.bdf haxor_medium_13 haxor-medium-13 12 > gp_haxor_medium_13.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 HIRAGANA=1 KATAKANA=1 GREEK=1 CYRILIC=1 EM=16 ./bdf2c.pl $(FONTS_DIR)/HaxorNarrow-15-utf.bdf haxor_narrow_15 haxor-narrow-15 14 > gp_haxor_narrow_15.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 GREEK=1 CYRILIC=1 EM=18 ./bdf2c.pl $(FONTS_DIR)/HaxorNarrow-16-utf.bdf haxor_narrow_16 haxor-narrow-16 15 > gp_haxor_narrow_16.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 GREEK=1 CYRILIC=1 EM=20 ./bdf2c.pl $(FONTS_DIR)/HaxorNarrow-17-utf.bdf haxor_narrow_17 haxor-narrow-17 16 > gp_haxor_narrow_17.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 HIRAGANA=1 KATAKANA=1 GREEK=1 CYRILIC=1 EM=22 ./bdf2c.pl $(FONTS_DIR)/HaxorNarrow-18-utf.bdf haxor_narrow_18 haxor-narrow-18 18 > gp_font_haxor_narrow_18.c && \
	ARROWS=1 BOX=1 SUBSUPER=1 PUNCTUATION=1 CYRILIC=1 EM=16 ./bdf2c.pl $(FONTS_DIR)/HaxorSquare-8x8-utf.bdf square square > gp_haxor_square_8x8.c
	gpforge-cli c $(FONTS_DIR)/gfxprim-11/ gfxprim gfxprim > gp_font_gfxprim.c
	gpforge-cli c -n $(FONTS_DIR)/HaxorSymbols-13/ haxor_symbols_13 haxor-symbols-13 > gp_font_haxor_symbols_13.c
