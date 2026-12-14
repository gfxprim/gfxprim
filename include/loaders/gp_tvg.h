// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_tvg.h
 * @brief A TinyVG image.
 *
 * TinyVG is a binary vector format that does what an icon needs and stops
 * there: paths, polygons, rectangles and lines, three fill styles, no markup,
 * no scripting, no text. A file is typically under a kilobyte and the whole
 * specification fits in a few dozen pages.
 *
 * @code
 * gp_tvg *tvg = gp_tvg_read(io);
 * gp_pixmap *icon = gp_tvg_render(tvg, 24, 24);
 * gp_pixmap *big = gp_tvg_render(tvg, 48, 48);
 * gp_tvg_free(tvg);
 * @endcode
 *
 * Implemented against the TinyVG specification 1.0. Everything in it is drawn
 * apart from the gradients, which are approximated by a single color, and the
 * text hint command, which carries no graphics. The rendering is not
 * anti-aliased.
 */
#ifndef LOADERS_GP_TVG_H
#define LOADERS_GP_TVG_H

#include <core/gp_types.h>
#include <core/gp_pixel.h>
#include <loaders/gp_io.h>

/**
 * @brief A parsed TinyVG image.
 *
 * An opaque structure, use gp_tvg_open() to create one.
 */
typedef struct gp_tvg gp_tvg;

/**
 * @brief Parses a TinyVG image from an I/O stream.
 *
 * Only the header and the color table are decoded here, the commands are
 * walked at a render time -- the encoding is dense enough that the file is its
 * own best in-memory representation.
 *
 * @param io A readable I/O.
 * @return A parsed image or NULL in a case of a failure and errno is set.
 */
gp_tvg *gp_tvg_read(gp_io *io);

/**
 * @brief Parses a TinyVG image from a file.
 *
 * @param path A path to a TinyVG file.
 * @return A parsed image or NULL in a case of a failure and errno is set.
 */
gp_tvg *gp_tvg_load(const char *path);

/**
 * @brief Frees a parsed TinyVG image.
 *
 * @param self A TinyVG image, may be NULL.
 */
void gp_tvg_free(gp_tvg *self);

/**
 * @brief Returns the intrinsic size of a TinyVG image.
 *
 * The size the file header asks for. TinyVG measures in display units of a
 * 1/96th of an inch, which is the CSS pixel, so this is a pixel size.
 *
 * @param self A TinyVG image.
 * @param w Where to store the width, may be NULL.
 * @param h Where to store the height, may be NULL.
 */
void gp_tvg_size(const gp_tvg *self, gp_size *w, gp_size *h);

/**
 * @brief Renders a TinyVG image at a given size.
 *
 * The drawing is scaled uniformly to fit into the requested size and centered
 * in it. The parts of the pixmap the drawing does not cover are left
 * transparent.
 *
 * @param self A TinyVG image.
 * @param w A width to render at, in pixels.
 * @param h A height to render at, in pixels.
 * @return A newly allocated GP_PIXEL_RGBA8888 pixmap or NULL in a case of a
 *         failure and errno is set.
 */
gp_pixmap *gp_tvg_render(gp_tvg *self, gp_size w, gp_size h);

/**
 * @brief Renders a TinyVG image at a given size for a given display.
 *
 * Like gp_tvg_render() but for a display that is not RGBA8888.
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
 * @param self A TinyVG image.
 * @param w A width to render at, in pixels.
 * @param h A height to render at, in pixels.
 * @param ptype A pixel type the result is going to be drawn on.
 * @return A newly allocated pixmap or NULL in a case of a failure and errno is
 *         set.
 */
gp_pixmap *gp_tvg_render_ex(gp_tvg *self, gp_size w, gp_size h,
                            gp_pixel_type ptype);

/**
 * @brief Matches a tvg signature.
 *
 * @buf At least 4 bytes from the start of the data.
 * @return True if tvg signature matched, false otherwise.
 */
bool gp_tvg_match(const void *buf);

#endif /* LOADERS_GP_TVG_H */
