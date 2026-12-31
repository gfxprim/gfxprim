// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_svg.h
 * @brief An SVG image render.
 *
 * Simplified SVG render geared towards 1bpp pixel types.
 *
 * @code
 * gp_svg *svg = gp_svg_read(io);
 * gp_pixmap *icon = gp_svg_render(svg, 24, 24);
 * gp_pixmap *big = gp_svg_render(svg, 48, 48);
 * gp_svg_free(svg);
 * @endcode
 *
 * What is implemented:
 *  - paths and the basic shapes
 *  - groups
 *  - transformations
 *  - fills with both fill rules, strokes, and opacity.
 *  - basic text support with compiled-in fonts
 *
 * What is not implemented:
 *  - masks
 *  - filters and the use element.
 *    An element with a filter that draws only its shadow is not painted.
 *  - a clip path is approximated by its bounding box
 *  - gradient is approximated by a single color
 *  - rendering is not anti-aliased.
 */
#ifndef LOADERS_GP_SVG_H
#define LOADERS_GP_SVG_H

#include <core/gp_types.h>
#include <core/gp_pixel.h>
#include <loaders/gp_io.h>

/**
 * @brief A parsed SVG image.
 *
 * An opaque structure, use gp_svg_open() to create one.
 */
typedef struct gp_svg gp_svg;

/**
 * @brief Parses an SVG image from an I/O stream.
 *
 * The whole stream is read and parsed, no pixels are produced.
 *
 * A gzip compressed stream, i.e. an .svgz, is decompressed on the way in. It
 * is recognized by its magic rather than by a file name, so a compressed file
 * called .svg works as well.
 *
 * @param io A readable I/O.
 * @return A parsed image or NULL in a case of a failure and errno is set.
 */
gp_svg *gp_svg_read(gp_io *io);

/**
 * @brief Parses an SVG image from a file.
 *
 * @param path A path to an SVG file, compressed (.svgz) or not.
 * @return A parsed image or NULL in a case of a failure and errno is set.
 */
gp_svg *gp_svg_load(const char *path);

/**
 * @brief Frees a parsed SVG image.
 *
 * @param self An SVG image, may be NULL.
 */
void gp_svg_free(gp_svg *self);

/**
 * @brief Returns the intrinsic size of an SVG image.
 *
 * This is the size the width and height attributes ask for, or the size of the
 * viewBox if there are none. Rendering at this size maps a single user unit to
 * a single pixel.
 *
 * @param self An SVG image.
 * @param w Where to store the width, may be NULL.
 * @param h Where to store the height, may be NULL.
 */
void gp_svg_size(const gp_svg *self, gp_size *w, gp_size *h);

/**
 * @brief Bits of a gp_svg_size_stated() answer.
 */
enum gp_svg_size_bits {
	/** @brief The file states a width. */
	GP_SVG_WIDTH = (1<<0),
	/** @brief The file states a height. */
	GP_SVG_HEIGHT = (1<<1),
};

/**
 * @brief Returns which of the intrinsic dimensions the file actually states.
 *
 * gp_svg_size() always answers with a size, because a drawing with only a
 * viewBox is measured by it. This says whether that is what happened. A
 * drawing that states neither has a shape but no size of its own, and it is
 * up to whoever draws it to pick one -- that is the common case, and it is
 * what a CSS background or an img without a width does with the box it is
 * given.
 *
 * A width of "100%" counts as not stated: it is a size relative to a box the
 * file itself does not know.
 *
 * @param self An SVG image.
 * @return A mask of enum gp_svg_size_bits.
 */
int gp_svg_size_stated(const gp_svg *self);

/**
 * @brief Renders an SVG image at a given size.
 *
 * The drawing is scaled uniformly to fit into the requested size and centered
 * in it, which is what the SVG preserveAspectRatio default asks for. The parts
 * of the pixmap the drawing does not cover are left transparent.
 *
 * @param self An SVG image.
 * @param w A width to render at, in pixels.
 * @param h A height to render at, in pixels.
 * @return A newly allocated GP_PIXEL_RGBA8888 pixmap or NULL in a case of a
 *         failure and errno is set.
 */
gp_pixmap *gp_svg_render(gp_svg *self, gp_size w, gp_size h);

/**
 * @brief Renders an SVG image at a given size for a given display.
 *
 * Like gp_svg_render() but for a display that is not RGBA8888.
 *
 * The pixel type asked for is the one the result is going to be drawn on, not
 * the one it is rendered into: a drawing has transparent parts, so what comes
 * back is the closest pixel type that has an alpha channel to keep them, e.g.
 * GA11 for a G1 display. Blitting it to the display converts it.
 *
 * A single bit of gray is a special case: there is no shade to paint a mid
 * gray with, so a shape with one is filled with a pattern instead, as long as
 * it is large enough for the pattern to read as a shade rather than as
 * scattered pixels. Outlines and small shapes are rounded to black or nothing.
 * A partially transparent shape gets a second pattern for its alpha channel.
 *
 * @param self An SVG image.
 * @param w A width to render at, in pixels.
 * @param h A height to render at, in pixels.
 * @param ptype A pixel type the result is going to be drawn on.
 * @return A newly allocated pixmap or NULL in a case of a failure and errno is
 *         set.
 */
gp_pixmap *gp_svg_render_ex(gp_svg *self, gp_size w, gp_size h,
                            gp_pixel_type ptype);

#endif /* LOADERS_GP_SVG_H */
