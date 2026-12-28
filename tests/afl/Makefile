TOPDIR=../..
include $(TOPDIR)/pre.mk

APPS=loaders svg

CSOURCES=$(shell echo *.c)

LDLIBS=$(shell $(TOPDIR)/gfxprim-config --libs-loaders --libs)
LDFLAGS=-L$(TOPDIR)/build/

afl: loaders svg
	./run_afl.sh

include $(TOPDIR)/app.mk
include $(TOPDIR)/post.mk
