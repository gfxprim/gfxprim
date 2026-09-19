// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_path.h
 * @brief A vector path and a path filling algorithm.
 *
 * A #gp_path is a list of contours built from lines and bezier curves. Unlike
 * the gp_polygon() family the coordinates are floating point, the curves are
 * flattened into line segments by the path itself, and a path may consist of
 * more than one contour, which is what makes shapes with holes possible.
 *
 * Filling is not anti-aliased, a pixel is painted if and only if its center
 * lies inside the path. The geometry is however tracked with a subpixel
 * precision, i.e. it's only the final decision that is binary, which is what
 * keeps small shapes from wobbling.
 *
 * @code
 * gp_path *path = gp_path_new();
 *
 * gp_path_move_to(path, 1, 1);
 * gp_path_line_to(path, 9, 1);
 * gp_path_curve_to(path, 9, 9, 1, 9, 1, 1);
 *
 * gp_fill_path(pixmap, 0, 0, path, GP_FILL_NONZERO, black);
 *
 * gp_path_free(path);
 * @endcode
 */
#ifndef GFX_GP_PATH_H
#define GFX_GP_PATH_H

#include <core/gp_types.h>

/**
 * @brief A fill rule.
 *
 * Decides which parts of a path that intersects itself, or that has more than
 * one contour, are inside of the shape.
 */
enum gp_fill_rule {
	/**
	 * @brief A non-zero winding rule.
	 *
	 * A point is inside if the contours wind around it a non-zero number
	 * of times, i.e. two contours that run in the same direction add up
	 * and only a contour that runs the other way cuts a hole.
	 *
	 * This is the SVG and PostScript default.
	 */
	GP_FILL_NONZERO,
	/**
	 * @brief An even-odd rule.
	 *
	 * A point is inside if a ray cast from it crosses the path an odd
	 * number of times, i.e. any overlap of two contours is a hole.
	 */
	GP_FILL_EVENODD,
};

/**
 * @brief A vector path.
 *
 * An opaque structure, use gp_path_new() to create one.
 */
typedef struct gp_path gp_path;

/**
 * @brief Allocates an empty path.
 *
 * @return A newly allocated path or NULL in a case of a failure.
 */
gp_path *gp_path_new(void);

/**
 * @brief Frees a path.
 *
 * @param self A path, may be NULL.
 */
void gp_path_free(gp_path *self);

/**
 * @brief Removes all contours from a path.
 *
 * The memory stays allocated, which makes this the cheap way to draw a number
 * of shapes with a single path.
 *
 * @param self A path.
 */
void gp_path_reset(gp_path *self);

/**
 * @brief Starts a new contour.
 *
 * Contours are closed implicitly, i.e. the fill always connects the last point
 * of a contour back to its first one.
 *
 * @param self A path.
 * @param x An x coordinate.
 * @param y An y coordinate.
 * @return Zero on success, non-zero on an allocation failure.
 */
int gp_path_move_to(gp_path *self, float x, float y);

/**
 * @brief Adds a line segment from the current point.
 *
 * If there is no current point the call is equivalent to gp_path_move_to().
 *
 * @param self A path.
 * @param x An x coordinate of the segment end.
 * @param y An y coordinate of the segment end.
 * @return Zero on success, non-zero on an allocation failure.
 */
int gp_path_line_to(gp_path *self, float x, float y);

/**
 * @brief Adds a cubic bezier curve from the current point.
 *
 * The curve is flattened into line segments, the number of them depends on how
 * curved the segment is.
 *
 * If there is no current point the call is equivalent to gp_path_move_to() to
 * the curve end point.
 *
 * @param self A path.
 * @param x0 An x coordinate of the first control point.
 * @param y0 An y coordinate of the first control point.
 * @param x1 An x coordinate of the second control point.
 * @param y1 An y coordinate of the second control point.
 * @param x An x coordinate of the curve end.
 * @param y An y coordinate of the curve end.
 * @return Zero on success, non-zero on an allocation failure.
 */
int gp_path_curve_to(gp_path *self, float x0, float y0,
                     float x1, float y1, float x, float y);

/**
 * @brief Adds a quadratic bezier curve from the current point.
 *
 * Converted into a cubic curve and flattened, see gp_path_curve_to().
 *
 * @param self A path.
 * @param x0 An x coordinate of the control point.
 * @param y0 An y coordinate of the control point.
 * @param x An x coordinate of the curve end.
 * @param y An y coordinate of the curve end.
 * @return Zero on success, non-zero on an allocation failure.
 */
int gp_path_quad_to(gp_path *self, float x0, float y0, float x, float y);

/**
 * @brief Adds an elliptical arc from the current point.
 *
 * This is the endpoint parametrization both SVG uses. The ellipse is
 * described by its radii and rotation, and of the four arcs that then connect
 * the current point to the end point one is picked by the two flags.
 *
 * The arc is approximated by bezier curves and flattened, see
 * gp_path_curve_to().
 *
 * Degenerate input degrades into a line: a zero radius, an end point equal to
 * the current point. Radii too small to connect the two points are scaled up
 * until they fit, as the SVG specification asks.
 *
 * @param self A path.
 * @param rx A horizontal radius.
 * @param ry A vertical radius.
 * @param rot A rotation of the ellipse, in degrees.
 * @param large_arc If non-zero the larger of the two arcs is taken.
 * @param sweep If non-zero the arc is drawn in the direction of increasing
 *              angles, i.e. clockwise on a screen where y grows downwards.
 * @param x An x coordinate of the arc end.
 * @param y An y coordinate of the arc end.
 * @return Zero on success, non-zero on an allocation failure.
 */
int gp_path_arc_to(gp_path *self, float rx, float ry, float rot,
                   int large_arc, int sweep, float x, float y);

/**
 * @brief Closes the current contour.
 *
 * Only the stroking cares, a closed contour is stroked all the way around
 * while an open one stops at its last point. The fill closes every contour
 * regardless.
 *
 * @param self A path.
 */
void gp_path_close(gp_path *self);

/**
 * @brief Returns the bounding box of a path.
 *
 * The box the flattened geometry occupies, which for a curve is the box of the
 * line segments it was turned into rather than of its control points.
 *
 * @param self A path.
 * @param x0 Where to store the left edge, may be NULL.
 * @param y0 Where to store the top edge, may be NULL.
 * @param x1 Where to store the right edge, may be NULL.
 * @param y1 Where to store the bottom edge, may be NULL.
 * @return Zero for an empty path, in which case nothing is stored.
 */
int gp_path_bbox(const gp_path *self, float *x0, float *y0,
                 float *x1, float *y1);

/**
 * @brief Fills a path.
 * @ingroup gfx
 *
 * Paints all pixels whose center lies inside of the path, accordingly to the
 * fill rule. The painting is not anti-aliased.
 *
 * Coordinates that are not finite, or that are far outside of any pixmap, are
 * clamped rather than rejected, i.e. a path built out of garbage draws garbage
 * but does not misbehave.
 *
 * @param pixmap A pixmap to draw the path into.
 * @param x_off An x offset to draw the path at.
 * @param y_off An y offset to draw the path at.
 * @param path A path.
 * @param fill_rule A fill rule.
 * @param pixel A pixel value to fill the path with.
 */
void gp_fill_path(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                  const gp_path *path, enum gp_fill_rule fill_rule,
                  gp_pixel pixel);

void gp_fill_path_raw(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                      const gp_path *path, enum gp_fill_rule fill_rule,
                      gp_pixel pixel);

/**
 * @brief How the free ends of a stroke are finished.
 * @ingroup gfx
 *
 * A closed contour has no ends and is not affected by any of these.
 */
enum gp_line_cap {
	/** @brief The stroke stops at the end point. */
	GP_LINE_CAP_BUTT,
	/** @brief A half disc of the line radius past the end point. */
	GP_LINE_CAP_ROUND,
	/** @brief The stroke carries on for the line radius past the end. */
	GP_LINE_CAP_SQUARE,
};

/**
 * @brief How the corners between the segments of a stroke are finished.
 * @ingroup gfx
 *
 * On a curve flattened into short segments the three are indistinguishable --
 * they only differ where the outline actually turns a corner.
 */
enum gp_line_join {
	/** @brief The two outer edges are carried on until they meet. */
	GP_LINE_JOIN_MITER,
	/** @brief A disc of the line radius at the corner. */
	GP_LINE_JOIN_ROUND,
	/** @brief The two outer corners are joined by a straight edge. */
	GP_LINE_JOIN_BEVEL,
};

/**
 * @brief Strokes a path.
 * @ingroup gfx
 *
 * Traces the path with gp_line_th(), i.e. the segments are drawn one by one and
 * the corner each pair of them leaves is filled in according to @join.
 *
 * @attention A miter is limited at four times the line width, which is what
 *            SVG defaults to, and falls back to a bevel beyond that. Without a
 *            limit a corner approaching a needle grows a spike without bound.
 *
 * @param pixmap A pixmap to draw the path into.
 * @param x_off An x offset to draw the path at.
 * @param y_off An y offset to draw the path at.
 * @param path A path.
 * @param r A line radius, r=0 is a single pixel line.
 * @param cap How to finish the free ends of an open contour.
 * @param join How to finish the corners between the segments.
 * @param pixel A pixel value to stroke the path with.
 */
void gp_stroke_path(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                    const gp_path *path, gp_size r, enum gp_line_cap cap,
                    enum gp_line_join join, gp_pixel pixel);

void gp_stroke_path_raw(gp_pixmap *pixmap, gp_coord x_off, gp_coord y_off,
                        const gp_path *path, gp_size r, enum gp_line_cap cap,
                        enum gp_line_join join, gp_pixel pixel);

#endif /* GFX_GP_PATH_H */
