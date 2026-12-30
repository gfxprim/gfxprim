//SPDX-License-Identifier: LGPL-2.0-or-later
/*

   Copyright (c) 2014-2026 Cyril Hrubis <metan@ucw.cz>

 */

/**
 * @file gp_widget_log.h
 * @brief A text log widget.
 *
 * Each log line consists of a stamp, an optional prefix and a text, rendered
 * in three columns:
 *
 * @code
 * 12:34    WARN    a short message
 * 12:35    INFO    a long message that does not fit into a single line is
 *                  wrapped with a hanging indent at the text column
 * @endcode
 *
 * The stamp is a 64bit number, which is interpreted according to the log
 * stamp type, e.g. as a time. A zero stamp is not shown.
 *
 * The log shows the newest lines and can be scrolled towards the older ones
 * with the up and down arrows, page up and page down, home and end keys and
 * with the mouse wheel. While scrolled the view stays in place when new
 * lines are appended and a marker is shown in the bottom right corner, the
 * end key returns to the newest lines.
 *
 * Log widget JSON attributes
 * --------------------------
 *
 * |     Attribute      |  Type  | Default | Description                                                      |
 * |--------------------|--------|---------|------------------------------------------------------------------|
 * |    **max_logs**    |  uint  |         | A maximal number of log lines the widget can store.              |
 * |   **min_lines**    |  uint  |   25    | A minimal number of log lines visible on the screen.             |
 * |   **min_width**    |  uint  |   80    | A minimal widget width in text characters.                       |
 * |     **tattr**      | string | normal  | Log text attributes #gp_widget_tattr, e.g. `mono` for monospace. |
 * |     **stamp**      | string |  none   | A stamp type `none`, `time`, `time_ms` or `uint`.                |
 * |   **stamp_fmt**    | string | "%H:%M" | A strftime() format for the `time` and `time_ms` stamps.         |
 * |  **prefix_align**  | string |   fit   | A prefix alignment `fit`, `left`, `center` or `right`.           |
 * |  **prefix_width**  |  uint  |   10    | A prefix column width in characters, ignored for `fit`.          |
 */

#ifndef GP_WIDGET_LOG_H
#define GP_WIDGET_LOG_H

#include <stdint.h>
#include <stdlib.h>
#include <utils/gp_cbuffer.h>
#include <text/gp_text_metric.h>
#include <widgets/gp_widget_types.h>

/**
 * @brief A log text style.
 */
typedef struct gp_widget_log_style {
	/**
	 * @brief Text attributes.
	 *
	 * A bitwise combination of GP_TATTR_BOLD and GP_TATTR_MONO. The
	 * GP_TATTR_LARGE and the alignment are ignored.
	 *
	 * This is additive to the global widget settings, e.g. if monospace is
	 * set in the global widget tattr text attributes it can't be disable here.
	 */
	uint8_t tattr;
	/**
	 * @brief A text color.
	 *
	 * An enum #gp_widgets_color, the default GP_WIDGETS_COL_TEXT is 0.
	 */
	uint8_t color;
} gp_widget_log_style;

/**
 * @brief A log line.
 */
typedef struct gp_widget_log_line {
	/** @brief A stamp, interpreted according to the log stamp type, 0 is not shown. */
	uint64_t stamp;
	/** @brief An optional prefix, e.g. a nick, NULL if there is none. */
	const char *prefix;
	/** @brief A line text. */
	const char *text;
	/** @brief A prefix style. */
	gp_widget_log_style prefix_style;
	/** @brief A text style. */
	gp_widget_log_style text_style;
	/**
	 * @brief How the line is wrapped.
	 *
	 * The default GP_TEXT_WRAP_UNICODE is 0, GP_TEXT_WRAP_SPACES is useful
	 * for text such as URLs, paths or code.
	 *
	 * In all modes the lines are broken after mandatory breaks, e.g. a
	 * '\n', and words that do not fit into a row are cut.
	 */
	enum gp_text_wrap_type wrap;
} gp_widget_log_line;

/**
 * @brief How the log line stamps are interpreted.
 */
enum gp_widget_log_stamp_type {
	/** @brief Stamps are not shown. */
	GP_WIDGET_LOG_STAMP_NONE,
	/** @brief Seconds since the epoch formatted by strftime(). */
	GP_WIDGET_LOG_STAMP_TIME,
	/** @brief Milliseconds since the epoch formatted by strftime(). */
	GP_WIDGET_LOG_STAMP_TIME_MS,
	/** @brief An unsigned number, e.g. a line or a packet number. */
	GP_WIDGET_LOG_STAMP_UINT,
	/** @brief Formatted by an application callback. */
	GP_WIDGET_LOG_STAMP_CUSTOM,
};

/**
 * @brief A log stamp formatting callback.
 *
 * @param self A log widget.
 * @param stamp A non-zero stamp.
 * @param buf A buffer to format the stamp into.
 * @param buf_size The buffer size.
 */
typedef void (*gp_widget_log_stamp_fmt)(gp_widget *self, uint64_t stamp,
                                        char *buf, size_t buf_size);

/**
 * @brief Appends text to the log.
 *
 * The line has a zero stamp, no prefix and the default style.
 *
 * @param self A log widget.
 * @param text Text to be appended.
 */
void gp_widget_log_append(gp_widget *self, const char *text);

/**
 * @brief Appends a line to the log.
 *
 * @param self A log widget.
 * @param line A line to be appended, the prefix and the text are copied.
 */
void gp_widget_log_line_append(gp_widget *self, const gp_widget_log_line *line);

/**
 * @brief Removes all lines from the log.
 *
 * The view is scrolled back to the bottom, i.e. it follows the newest lines.
 *
 * @param self A log widget.
 */
void gp_widget_log_clear(gp_widget *self);

/**
 * @brief Returns the number of lines stored in the log.
 *
 * At most max_logs lines are stored, older lines are dropped from the log.
 *
 * @param self A log widget.
 * @return The number of lines stored in the log.
 */
size_t gp_widget_log_lines(gp_widget *self);

/**
 * @brief Returns how far the log is scrolled.
 *
 * @param self A log widget.
 * @return A number of rows the view is scrolled up from the newest line, 0
 *         if the newest lines are shown.
 */
size_t gp_widget_log_scroll_rows(gp_widget *self);

/**
 * @brief Returns a line stored in the log.
 *
 * The pointer is valid until the line is dropped from the log, i.e. until
 * max_logs more lines are appended, or the widget is freed.
 *
 * @param self A log widget.
 * @param idx A line index, the oldest stored line has index 0.
 * @return A log line or NULL if idx is not smaller than gp_widget_log_lines().
 */
const gp_widget_log_line *gp_widget_log_line_get(gp_widget *self, size_t idx);

/**
 * @brief Formats a line stored in the log as plain text.
 *
 * The line is laid out as the widget renders it, in characters instead of
 * pixels, so that the lines formatted one after another are aligned, e.g.:
 *
 * @code
 * 12:34      <alice> a short message
 * 12:35 <a_very_long_nick> longer prefixes push the text to the right
 * 12:36              a line without a prefix
 * @endcode
 *
 * The stamp column is as wide as the widest stamp in the log, the prefix
 * column is prefix_width characters wide unless the prefix alignment is fit,
 * columns are separated by a space. Lines are not wrapped.
 *
 * The stamp column width is cached and changes when lines are appended, so
 * all lines should be formatted with no appends in between.
 *
 * @param self A log widget.
 * @param idx A line index, the oldest stored line has index 0.
 * @param buf A buffer to format the line into.
 * @param buf_size The buffer size.
 * @return The formatted line length as snprintf() would return it, 0 if idx
 *         is not smaller than gp_widget_log_lines().
 */
size_t gp_widget_log_line_fmt(gp_widget *self, size_t idx, char *buf, size_t buf_size);

/**
 * @brief Sets how the log line stamps are interpreted.
 *
 * @param self A log widget.
 * @param type A stamp type, use gp_widget_log_stamp_fmt_set() for
 *             GP_WIDGET_LOG_STAMP_CUSTOM.
 * @param fmt A strftime() format for the time stamps, NULL for "%H:%M".
 */
void gp_widget_log_stamp_set(gp_widget *self, enum gp_widget_log_stamp_type type,
                             const char *fmt);

/**
 * @brief Sets a stamp formatting callback.
 *
 * Sets the stamp type to GP_WIDGET_LOG_STAMP_CUSTOM.
 *
 * @param self A log widget.
 * @param fmt A stamp formatting callback.
 */
void gp_widget_log_stamp_fmt_set(gp_widget *self, gp_widget_log_stamp_fmt fmt);

/**
 * @brief Sets the stamp style.
 *
 * @param self A log widget.
 * @param style A stamp style.
 */
void gp_widget_log_stamp_style_set(gp_widget *self, gp_widget_log_style style);

/**
 * @brief Sets the prefix alignment.
 *
 * With GP_TATTR_LEFT, GP_TATTR_CENTER or GP_TATTR_RIGHT the prefixes are
 * aligned in a column of a fixed width. With no alignment bits set the text
 * follows the prefix directly. Prefixes longer than the column push the text
 * to the right.
 *
 * @param self A log widget.
 * @param align A prefix alignment, only the GP_TATTR_HALIGN bits are used.
 * @param width A prefix column width in characters, ignored when there is no
 *              alignment.
 */
void gp_widget_log_prefix_set(gp_widget *self, gp_widget_tattr align,
                              unsigned int width);

/**
 * @brief Allocates a log widget.
 *
 * The log widget is a circular buffer of loglines, when size reaches the
 * max_log_lines the oldest message gets removed from the log.
 *
 * @param tattr Text attributes, these are applied for each long line text.
 * @param min_width Minimal width in letters of the tattr style
 * @param min_lines Minimal number of lines of the tattr style.
 * @param max_logs Maximal number of log lines stored internally.
 *
 * @return Newly allocated log widget.
 */
gp_widget *gp_widget_log_new(gp_widget_tattr tattr,
                             unsigned int min_width, unsigned int min_lines,
			     size_t max_logs);

#endif /* GP_WIDGET_LOG_H */
