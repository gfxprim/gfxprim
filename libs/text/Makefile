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

FONTS_DIR=../../../fonts
GPFORGE_CLI?=gpforge-cli

# The fonts directory in the fonts repository and the font id
FONTS=c64:c64 \
      HaxorMedium-11:haxor_medium_11 \
      HaxorMedium-13:haxor_medium_13 \
      HaxorMedium-14:haxor_medium_14 \
      HaxorMedium-15:haxor_medium_15 \
      HaxorNarrow-17:haxor_narrow_17 \
      HaxorNarrow-18:haxor_narrow_18 \
      HaxorNarrow-19:haxor_narrow_19 \
      HaxorNarrow-23:haxor_narrow_23 \
      HaxorSquare-9:haxor_square_9 \
      HaxorTiny-6:haxor_tiny_6 \
      HaxorTiny-7:haxor_tiny_7

fonts:
	for font in $(FONTS); do \
		id=$${font#*:}; \
		$(GPFORGE_CLI) c $(FONTS_DIR)/$${font%%:*} $$id $$(echo $$id | tr _ -) > gp_font_$$id.c || exit 1; \
	done
	$(GPFORGE_CLI) c $(FONTS_DIR)/gfxprim-11 gfxprim gfxprim | \
		sed 's/^static struct gp_font_face font = /struct gp_font_face gp_default_font = /; s/^\t\t&font,$$/\t\t\&gp_default_font,/' > gp_font_gfxprim.c
	$(GPFORGE_CLI) c -n $(FONTS_DIR)/HaxorSymbols-13 haxor_symbols_13 haxor-symbols-13 > gp_font_haxor_symbols_13.c
