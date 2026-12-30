//SPDX-License-Identifier: LGPL-2.0-or-later

/*

   Copyright (c) 2014-2026 Cyril Hrubis <metan@ucw.cz>

 */

#include <string.h>
#include <time.h>
#include <inttypes.h>

#include <utils/gp_vec.h>
#include <gfx/gp_triangle.h>

#include <widgets/gp_widgets.h>
#include <widgets/gp_widget_ops.h>
#include <widgets/gp_widget_render.h>
#include <widgets/gp_widget_keys.h>

#define DEFAULT_STAMP_FMT "%H:%M"
#define DEFAULT_PREFIX_WIDTH 10

/*
 * A log line, the prefix and the text point into the data.
 */
struct log_entry {
	gp_widget_log_line line;
	char data[];
};

struct gp_widget_log {
	gp_widget_tattr tattr;
	unsigned int min_width;
	unsigned int min_lines;

	enum gp_widget_log_stamp_type stamp_type;
	/* A strftime() format for time stamps, NULL for the default */
	char *stamp_fmt;
	gp_widget_log_stamp_fmt stamp_cb;
	gp_widget_log_style stamp_style;
	/* The widest stamp in characters for gp_widget_log_line_fmt(), -1 if not known */
	int stamp_chars;

	/* GP_TATTR_HALIGN bits, 0 for fit */
	gp_widget_tattr prefix_align;
	unsigned int prefix_width;

	/* Rows scrolled up from the bottom, 0 follows the newest lines */
	size_t scroll_rows;

	gp_cbuffer log;
	struct log_entry **logs;
};

static unsigned int min_w(gp_widget *self, const gp_widget_render_ctx *ctx)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	const gp_text_style *font = gp_widget_tattr_font(log->tattr, ctx);

	return gp_text_avg_width(font, log->min_width) + 2 * ctx->padd;
}

static unsigned int min_h(gp_widget *self, const gp_widget_render_ctx *ctx)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	const gp_text_style *font = gp_widget_tattr_font(log->tattr, ctx);

	return log->min_lines * (ctx->padd + gp_text_ascent(font)) + ctx->padd;
}

/*
 * Formats a stamp into buf, an empty string for a zero stamp.
 */
static void stamp_fmt(gp_widget *self, uint64_t stamp, char *buf, size_t buf_size)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	const char *fmt = log->stamp_fmt ? log->stamp_fmt : DEFAULT_STAMP_FMT;
	struct tm tm;
	time_t t;
	size_t len;

	buf[0] = 0;

	if (!stamp)
		return;

	switch (log->stamp_type) {
	case GP_WIDGET_LOG_STAMP_NONE:
	break;
	case GP_WIDGET_LOG_STAMP_TIME:
	case GP_WIDGET_LOG_STAMP_TIME_MS:
		t = log->stamp_type == GP_WIDGET_LOG_STAMP_TIME ? stamp : stamp / 1000;

		if (!localtime_r(&t, &tm))
			return;

		len = strftime(buf, buf_size, fmt, &tm);
		if (!len) {
			buf[0] = 0;
			return;
		}

		if (log->stamp_type == GP_WIDGET_LOG_STAMP_TIME_MS)
			snprintf(buf + len, buf_size - len, ".%03u", (unsigned int)(stamp % 1000));
	break;
	case GP_WIDGET_LOG_STAMP_UINT:
		snprintf(buf, buf_size, "%" PRIu64, stamp);
	break;
	case GP_WIDGET_LOG_STAMP_CUSTOM:
		if (log->stamp_cb)
			log->stamp_cb(self, stamp, buf, buf_size);
	break;
	}
}

static const gp_text_style *style_font(struct gp_widget_log *log,
                                       const gp_widget_render_ctx *ctx,
                                       gp_widget_log_style style)
{
	gp_widget_tattr attr = log->tattr | (style.tattr & (GP_TATTR_BOLD | GP_TATTR_MONO));

	return gp_widget_tattr_font(attr, ctx);
}

static gp_pixel style_color(const gp_widget_render_ctx *ctx, gp_widget_log_style style)
{
	return gp_widgets_color(ctx, style.color);
}

/*
 * Column layout, computed for each render since it depends on the fonts.
 */
struct layout {
	const gp_widget_render_ctx *ctx;
	gp_widget *self;
	/* Text width without padding */
	gp_size line_w;
	gp_size space_w;
	/* Stamp column width including a space, 0 if no stamp is shown */
	gp_size stamp_w;
	/* Prefix column width including a space, 0 for fit */
	gp_size prefix_w;
};

static void layout_init(struct layout *layout, gp_widget *self,
                        const gp_widget_render_ctx *ctx, gp_size line_w)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	const gp_text_style *font = gp_widget_tattr_font(log->tattr, ctx);
	const gp_text_style *stamp_font = style_font(log, ctx, log->stamp_style);
	gp_widget_log_style bold = {.tattr = GP_TATTR_BOLD};
	gp_cbuffer_iter iter;
	char buf[64];

	layout->ctx = ctx;
	layout->self = self;
	layout->line_w = line_w;
	layout->space_w = gp_text_width(font, GP_TEXT_ADVANCE, " ");
	layout->stamp_w = 0;
	layout->prefix_w = 0;

	/* The stamp column fits the widest stamp in the log */
	if (log->stamp_type != GP_WIDGET_LOG_STAMP_NONE) {
		GP_CBUFFER_FOREACH(&log->log, &iter) {
			stamp_fmt(self, log->logs[iter.idx]->line.stamp, buf, sizeof(buf));

			if (buf[0]) {
				layout->stamp_w = GP_MAX(layout->stamp_w,
				                         gp_text_width(stamp_font, GP_TEXT_BOX_ADVANCE, buf) + layout->space_w);
			}
		}
	}

	/* Prefixes are usually bold, make sure that they fit */
	if (log->prefix_align) {
		layout->prefix_w = gp_text_avg_width(style_font(log, ctx, bold), log->prefix_width) +
		                   layout->space_w;
	}
}

/*
 * Returns the text offset for a line, the prefix may push it to the right.
 */
static gp_size text_x(struct layout *layout, const gp_widget_log_line *line)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(layout->self);
	gp_size prefix_w = 0;

	if (line->prefix) {
		const gp_text_style *font = style_font(log, layout->ctx, line->prefix_style);

		prefix_w = gp_text_width(font, GP_TEXT_BOX_ADVANCE, line->prefix) + layout->space_w;
	}

	return layout->stamp_w + GP_MAX(prefix_w, layout->prefix_w);
}

/*
 * Wrapped lines continue at the text column unless it's too far to the right.
 */
static gp_size text_indent(struct layout *layout, gp_size tx)
{
	return tx <= layout->line_w / 2 ? tx : 0;
}

/*
 * Wraps the first row of the text of a log line, which starts at tx after the
 * stamp and the prefix. The row is empty if there is no space for a character.
 */
static gp_utf8_pos first_row(struct layout *layout, const gp_text_style *font,
                             const char **text, gp_size tx,
                             enum gp_text_wrap_type wrap)
{
	if (tx && tx + gp_text_max_width(font, 1) > layout->line_w)
		return gp_utf8_pos_first();

	return gp_text_wrap(font, text, layout->line_w - tx, wrap);
}

/*
 * Returns the number of rows a log line takes.
 */
static size_t line_rows(struct layout *layout, const gp_widget_log_line *line)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(layout->self);
	const gp_text_style *font = style_font(log, layout->ctx, line->text_style);
	gp_size tx = text_x(layout, line);
	gp_size indent = text_indent(layout, tx);
	const char *text = line->text;
	size_t rows = 1;

	first_row(layout, font, &text, tx, line->wrap);

	while (*text) {
		gp_text_wrap(font, &text, layout->line_w - indent, line->wrap);
		rows++;
	}

	return rows;
}

/*
 * Renders rows of a log line, skips the first skip rows.
 *
 * Returns the y coordinate after the last rendered row.
 */
static gp_coord render_line(struct layout *layout, const gp_widget_log_line *line,
                            gp_coord x, gp_coord y, gp_size row_h,
                            size_t skip, size_t max_rows)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(layout->self);
	const gp_widget_render_ctx *ctx = layout->ctx;
	const gp_text_style *font = style_font(log, ctx, line->text_style);
	gp_pixel color = style_color(ctx, line->text_style);
	int flags = GP_VALIGN_BELOW | GP_ALIGN_RIGHT;
	gp_size tx = text_x(layout, line);
	gp_size indent = text_indent(layout, tx);
	const char *text = line->text, *row = text;
	gp_utf8_pos len;

	/* The first row has the stamp and the prefix */
	len = first_row(layout, font, &text, tx, line->wrap);

	if (!skip) {
		char buf[64];

		stamp_fmt(layout->self, line->stamp, buf, sizeof(buf));

		if (buf[0]) {
			gp_print(ctx->buf, style_font(log, ctx, log->stamp_style), x, y, flags,
			         style_color(ctx, log->stamp_style), ctx->fg_color, "%s", buf);
		}

		if (line->prefix) {
			const gp_text_style *prefix_font = style_font(log, ctx, line->prefix_style);
			gp_coord px = x + layout->stamp_w;

			if (log->prefix_align != GP_TATTR_LEFT) {
				gp_size w = gp_text_width(prefix_font, GP_TEXT_BOX_ADVANCE, line->prefix) + layout->space_w;

				if (w < layout->prefix_w) {
					gp_size off = layout->prefix_w - w;

					px += log->prefix_align == GP_TATTR_CENTER ? off / 2 : off;
				}
			}

			gp_print(ctx->buf, prefix_font, px, y, flags,
			         style_color(ctx, line->prefix_style), ctx->fg_color,
			         "%s", line->prefix);
		}

		gp_text_ext(ctx->buf, font, x + tx, y, flags, color, ctx->fg_color,
		            row, len.chars);

		y += row_h;
		max_rows--;
	} else {
		skip--;
	}

	while (*text && max_rows) {
		row = text;
		len = gp_text_wrap(font, &text, layout->line_w - indent, line->wrap);

		if (skip) {
			skip--;
		} else {
			gp_text_ext(ctx->buf, font, x + indent, y, flags, color, ctx->fg_color,
			            row, len.chars);
			y += row_h;
			max_rows--;
		}
	}

	return y;
}

static void render(gp_widget *self, const gp_offset *offset,
                   const gp_widget_render_ctx *ctx, int flags)
{
	(void) flags;

	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	unsigned int x = self->x + offset->x;
	unsigned int y = self->y + offset->y;
	unsigned int w = self->w;
	unsigned int h = self->h;

	const gp_text_style *font = gp_widget_tattr_font(log->tattr, ctx);

	unsigned int line_h = gp_text_ascent(font) + ctx->padd;
	unsigned int line_w = w - 2 * ctx->padd;

	gp_widget_ops_blit(ctx, x, y, w, h);

	gp_fill_rrect_xywh(ctx->buf, x, y, w, h, ctx->bg_color, ctx->fg_color,
	                   self->focused ? ctx->sel_color : ctx->text_color);

	if (!gp_cbuffer_used(&log->log))
		return;

	struct layout layout;

	layout_init(&layout, self, ctx, line_w);

	/* Figure out how many lines we can fit into the box first */
	size_t box_lines = (h - ctx->padd) / line_h;
	size_t want_lines = box_lines + log->scroll_rows;
	size_t cur_line = 0;

	gp_cbuffer_iter iter;

	GP_CBUFFER_FOREACH_REV(&log->log, &iter) {
		if (cur_line >= want_lines)
			break;

		cur_line += line_rows(&layout, &log->logs[iter.idx]->line);
	}

	/* Lines were dropped from the buffer or the widget was resized */
	if (cur_line < want_lines)
		log->scroll_rows = cur_line > box_lines ? cur_line - box_lines : 0;

	size_t visible_lines = cur_line - log->scroll_rows;
	size_t render_lines = GP_MIN(visible_lines, box_lines);
	size_t off_lines = visible_lines - render_lines;

	/* Then finally render it */
	gp_coord lx = x + ctx->padd;
	gp_coord ly = y + ctx->padd;

	size_t count = iter.cnt;
	size_t first = gp_cbuffer_used(&log->log) - count;

	GP_CBUFFER_FORRANGE(&log->log, &iter, first, count) {
		const gp_widget_log_line *line = &log->logs[iter.idx]->line;
		size_t rows = line_rows(&layout, line);
		size_t skip = GP_MIN(off_lines, rows);
		size_t draw = GP_MIN(rows - skip, render_lines);

		if (draw)
			ly = render_line(&layout, line, lx, ly, line_h, skip, draw);

		off_lines -= skip;
		render_lines -= draw;

		if (!render_lines)
			break;
	}

	/* A marker in the bottom right corner when there are newer lines */
	if (log->scroll_rows) {
		gp_size s = GP_MAX(line_h / 2, 4u);
		gp_coord mx = x + w - ctx->padd - s;
		gp_coord my = y + h - ctx->padd - s;

		gp_fill_triangle(ctx->buf, mx, my, mx + s, my, mx + s/2, my + s, ctx->sel_color);
	}
}

static size_t row_h(gp_widget *self, const gp_widget_render_ctx *ctx)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	const gp_text_style *font = gp_widget_tattr_font(log->tattr, ctx);

	return gp_text_ascent(font) + ctx->padd;
}

/* Number of rows that fit into the widget */
static size_t box_rows(gp_widget *self, const gp_widget_render_ctx *ctx)
{
	if (self->h <= ctx->padd)
		return 0;

	return (self->h - ctx->padd) / row_h(self, ctx);
}

/*
 * Counts rows of the lines starting at the newest one, stops counting once
 * limit is reached.
 */
static size_t rows_from_bottom(gp_widget *self, const gp_widget_render_ctx *ctx,
                               size_t limit)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	struct layout layout;
	gp_cbuffer_iter iter;
	size_t rows = 0;

	layout_init(&layout, self, ctx, self->w - 2 * ctx->padd);

	GP_CBUFFER_FOREACH_REV(&log->log, &iter) {
		if (rows >= limit)
			break;

		rows += line_rows(&layout, &log->logs[iter.idx]->line);
	}

	return rows;
}

static void scroll_set(gp_widget *self, size_t rows)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	if (log->scroll_rows == rows)
		return;

	GP_DEBUG(3, "Log widget (%p) scrolled to %zu", self, rows);

	log->scroll_rows = rows;
	gp_widget_redraw(self);
}

static void scroll_up(gp_widget *self, const gp_widget_render_ctx *ctx, size_t rows)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	size_t box = box_rows(self, ctx);
	size_t cur = log->scroll_rows;
	size_t limit, total, max;

	/* Saturate, SIZE_MAX scrolls to the top */
	limit = rows > SIZE_MAX - cur - box ? SIZE_MAX : cur + box + rows;
	total = rows_from_bottom(self, ctx, limit);
	max = total > box ? total - box : 0;

	scroll_set(self, GP_MIN(max, rows > SIZE_MAX - cur ? SIZE_MAX : cur + rows));
}

static void scroll_down(gp_widget *self, size_t rows)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	scroll_set(self, log->scroll_rows > rows ? log->scroll_rows - rows : 0);
}

/* Rows scrolled by a single mouse wheel step */
#define WHEEL_ROWS 3

static int event(gp_widget *self, const gp_widget_render_ctx *ctx, gp_event *ev)
{
	size_t page;

	if (gp_widget_key_mod_pressed(ev))
		return 0;

	page = box_rows(self, ctx);
	page = page > 1 ? page - 1 : 1;

	switch (ev->type) {
	case GP_EV_KEY:
		if (ev->code == GP_EV_KEY_UP)
			return 0;

		switch (ev->val) {
		case GP_KEY_UP:
			scroll_up(self, ctx, 1);
			return 1;
		case GP_KEY_DOWN:
			scroll_down(self, 1);
			return 1;
		case GP_KEY_PAGE_UP:
			scroll_up(self, ctx, page);
			return 1;
		case GP_KEY_PAGE_DOWN:
			scroll_down(self, page);
			return 1;
		case GP_KEY_HOME:
			scroll_up(self, ctx, SIZE_MAX);
			return 1;
		case GP_KEY_END:
			scroll_set(self, 0);
			return 1;
		}
	break;
	case GP_EV_REL:
		if (ev->code != GP_EV_REL_WHEEL)
			return 0;

		if (ev->val > 0)
			scroll_up(self, ctx, (size_t)ev->val * WHEEL_ROWS);
		else
			scroll_down(self, (size_t)-ev->val * WHEEL_ROWS);

		return 1;
	}

	return 0;
}

enum keys {
	MAX_LOGS,
	MIN_LINES,
	MIN_WIDTH,
	PREFIX_ALIGN,
	PREFIX_WIDTH,
	STAMP,
	STAMP_FMT,
	TATTR,
};

static const gp_json_obj_attr attrs[] = {
	GP_JSON_OBJ_ATTR_IDX(MAX_LOGS, "max_logs", GP_JSON_INT),
	GP_JSON_OBJ_ATTR_IDX(MIN_LINES, "min_lines", GP_JSON_INT),
	GP_JSON_OBJ_ATTR_IDX(MIN_WIDTH, "min_width", GP_JSON_INT),
	GP_JSON_OBJ_ATTR_IDX(PREFIX_ALIGN, "prefix_align", GP_JSON_STR),
	GP_JSON_OBJ_ATTR_IDX(PREFIX_WIDTH, "prefix_width", GP_JSON_INT),
	GP_JSON_OBJ_ATTR_IDX(STAMP, "stamp", GP_JSON_STR),
	GP_JSON_OBJ_ATTR_IDX(STAMP_FMT, "stamp_fmt", GP_JSON_STR),
	GP_JSON_OBJ_ATTR_IDX(TATTR, "tattr", GP_JSON_STR),
};

static const gp_json_obj obj_filter = {
	.attrs = attrs,
	.attr_cnt = GP_ARRAY_SIZE(attrs),
};

static const char *const stamp_types[] = {
	[GP_WIDGET_LOG_STAMP_NONE] = "none",
	[GP_WIDGET_LOG_STAMP_TIME] = "time",
	[GP_WIDGET_LOG_STAMP_TIME_MS] = "time_ms",
	[GP_WIDGET_LOG_STAMP_UINT] = "uint",
};

/* Indexed by the GP_TATTR_HALIGN bits */
static const char *const prefix_aligns[] = {
	[0] = "fit",
	[GP_TATTR_LEFT] = "left",
	[GP_TATTR_CENTER] = "center",
	[GP_TATTR_RIGHT] = "right",
};

static int str_idx(const char *const strs[], size_t cnt, const char *str)
{
	size_t i;

	for (i = 0; i < cnt; i++) {
		if (!strcmp(strs[i], str))
			return i;
	}

	return -1;
}

static gp_widget *json_to_log(gp_json_reader *json, gp_json_val *val, gp_widget_json_ctx *ctx)
{
	int width = 80;
	int lines = 25;
	int max_logs = 0;
	int stamp = GP_WIDGET_LOG_STAMP_NONE;
	int prefix_align = 0;
	int prefix_width = DEFAULT_PREFIX_WIDTH;
	char *fmt = NULL;
	gp_widget_tattr attr = 0;
	gp_widget *ret;

	(void)ctx;

	GP_JSON_OBJ_FOREACH_FILTER(json, val, &obj_filter, gp_widget_json_attrs) {
		switch (val->idx) {
		case MAX_LOGS:
			max_logs = val->val_int;
			if (max_logs <= 0) {
				gp_json_warn(json, "Invalid max logs %i", max_logs);
				goto err;
			}
		break;
		case MIN_LINES:
			lines = val->val_int;
			if (lines <= 0) {
				gp_json_warn(json, "Invalid min lines %i", lines);
				goto err;
			}
		break;
		case MIN_WIDTH:
			width = val->val_int;
			if (width <= 0) {
				gp_json_warn(json, "Invalid min width %i", width);
				goto err;
			}
		break;
		case PREFIX_ALIGN:
			prefix_align = str_idx(prefix_aligns, GP_ARRAY_SIZE(prefix_aligns), val->val_str);
			if (prefix_align < 0) {
				gp_json_warn(json, "Invalid prefix align '%s'", val->val_str);
				prefix_align = 0;
			}
		break;
		case PREFIX_WIDTH:
			prefix_width = val->val_int;
			if (prefix_width < 0) {
				gp_json_warn(json, "Invalid prefix width %i", prefix_width);
				prefix_width = DEFAULT_PREFIX_WIDTH;
			}
		break;
		case STAMP:
			stamp = str_idx(stamp_types, GP_ARRAY_SIZE(stamp_types), val->val_str);
			if (stamp < 0) {
				gp_json_warn(json, "Invalid stamp type '%s'", val->val_str);
				stamp = GP_WIDGET_LOG_STAMP_NONE;
			}
		break;
		case STAMP_FMT:
			free(fmt);
			fmt = strdup(val->val_str);
		break;
		case TATTR:
			if (gp_widget_tattr_parse(val->val_str, &attr, GP_TATTR_FONT | GP_TATTR_HALIGN))
				gp_json_warn(json, "Invalid text attribute '%s'", val->val_str);
		break;
		}
	}

	ret = gp_widget_log_new(attr, width, lines, max_logs);
	if (!ret)
		goto err;

	gp_widget_log_stamp_set(ret, stamp, fmt);
	gp_widget_log_prefix_set(ret, prefix_align, prefix_width);
	free(fmt);

	return ret;
err:
	free(fmt);
	return NULL;
}

static void free_(gp_widget *self)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	gp_cbuffer_iter iter;

	free(log->stamp_fmt);

	if (!log->logs)
		return;

	GP_CBUFFER_FOREACH(&log->log, &iter)
		free(log->logs[iter.idx]);

	free(log->logs);
}

struct gp_widget_ops gp_widget_log_ops = {
	.min_w = min_w,
	.min_h = min_h,
	.render = render,
	.event = event,
	.free = free_,
	.from_json = json_to_log,
	.id = "log",
};

void gp_widget_log_line_append(gp_widget *self, const gp_widget_log_line *line)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, );
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	size_t prefix_len = line->prefix ? strlen(line->prefix) + 1 : 0;
	size_t text_len = strlen(line->text) + 1;
	const gp_widget_render_ctx *ctx = gp_widgets_render_ctx();
	struct log_entry *entry;

	GP_DEBUG(3, "Appending to log widget (%p) '%s'", self, line->text);

	entry = malloc(sizeof(*entry) + prefix_len + text_len);
	if (!entry) {
		GP_DEBUG(3, "Malloc failed :(");
		return;
	}

	entry->line = *line;

	if (line->prefix) {
		memcpy(entry->data, line->prefix, prefix_len);
		entry->line.prefix = entry->data;
	}

	memcpy(entry->data + prefix_len, line->text, text_len);
	entry->line.text = entry->data + prefix_len;

	size_t idx = gp_cbuffer_append(&log->log);

	free(log->logs[idx]);
	log->logs[idx] = entry;
	log->stamp_chars = -1;

	/* Keep the scrolled view in place, the new line is added below it */
	if (log->scroll_rows && self->w > 2 * ctx->padd) {
		struct layout layout;

		layout_init(&layout, self, ctx, self->w - 2 * ctx->padd);
		log->scroll_rows += line_rows(&layout, &entry->line);
	}

	gp_widget_redraw(self);
}

void gp_widget_log_append(gp_widget *self, const char *text)
{
	gp_widget_log_line line = {.text = text};

	gp_widget_log_line_append(self, &line);
}

void gp_widget_log_clear(gp_widget *self)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, );
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	gp_cbuffer_iter iter;

	GP_DEBUG(3, "Clearing log widget (%p)", self);

	/* Appends free the slot they reuse, the slots have to be NULL */
	GP_CBUFFER_FOREACH(&log->log, &iter) {
		free(log->logs[iter.idx]);
		log->logs[iter.idx] = NULL;
	}

	gp_cbuffer_reset(&log->log);
	log->scroll_rows = 0;
	log->stamp_chars = -1;

	gp_widget_redraw(self);
}

size_t gp_widget_log_scroll_rows(gp_widget *self)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, 0);
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	return log->scroll_rows;
}

size_t gp_widget_log_lines(gp_widget *self)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, 0);
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	return gp_cbuffer_used(&log->log);
}

const gp_widget_log_line *gp_widget_log_line_get(gp_widget *self, size_t idx)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, NULL);
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	if (idx >= gp_cbuffer_used(&log->log))
		return NULL;

	size_t off = gp_cbuffer_off(&log->log, idx);

	return &log->logs[off]->line;
}

/*
 * The stamp column width in characters, the widget uses the widest stamp.
 */
static size_t stamp_chars(gp_widget *self)
{
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	gp_cbuffer_iter iter;
	size_t ret = 0;
	char buf[64];

	if (log->stamp_type == GP_WIDGET_LOG_STAMP_NONE)
		return 0;

	if (log->stamp_chars >= 0)
		return log->stamp_chars;

	GP_CBUFFER_FOREACH(&log->log, &iter) {
		stamp_fmt(self, log->logs[iter.idx]->line.stamp, buf, sizeof(buf));
		ret = GP_MAX(ret, gp_utf8_strlen(buf));
	}

	log->stamp_chars = ret;

	return ret;
}

/*
 * Appends to a buffer like snprintf(), the length counts truncated data too.
 */
struct fmt_buf {
	char *buf;
	size_t size;
	size_t len;
};

static void fmt_str(struct fmt_buf *fb, const char *str)
{
	size_t len = strlen(str);

	if (fb->len + 1 < fb->size) {
		size_t cpy = GP_MIN(len, fb->size - fb->len - 1);

		memcpy(fb->buf + fb->len, str, cpy);
		fb->buf[fb->len + cpy] = 0;
	}

	fb->len += len;
}

static void fmt_spaces(struct fmt_buf *fb, size_t cnt)
{
	while (cnt--)
		fmt_str(fb, " ");
}

size_t gp_widget_log_line_fmt(gp_widget *self, size_t idx, char *buf, size_t buf_size)
{
	const gp_widget_log_line *line = gp_widget_log_line_get(self, idx);
	struct fmt_buf fb = {.buf = buf, .size = buf_size};
	struct gp_widget_log *log;
	size_t stamp_w;
	char stamp[64];

	if (buf_size)
		buf[0] = 0;

	if (!line)
		return 0;

	log = GP_WIDGET_PAYLOAD(self);
	stamp_w = stamp_chars(self);

	/* The stamp column, empty for zero stamps */
	if (stamp_w) {
		stamp_fmt(self, line->stamp, stamp, sizeof(stamp));
		fmt_str(&fb, stamp);
		fmt_spaces(&fb, stamp_w - gp_utf8_strlen(stamp) + 1);
	}

	/* The prefix column, longer prefixes push the text to the right */
	if (log->prefix_align) {
		const char *prefix = line->prefix ? line->prefix : "";
		size_t len = gp_utf8_strlen(prefix);
		size_t pad = len < log->prefix_width ? log->prefix_width - len : 0;
		size_t before = 0;

		if (log->prefix_align == GP_TATTR_RIGHT)
			before = pad;
		else if (log->prefix_align == GP_TATTR_CENTER)
			before = pad / 2;

		fmt_spaces(&fb, before);
		fmt_str(&fb, prefix);
		fmt_spaces(&fb, pad - before + 1);
	} else if (line->prefix) {
		fmt_str(&fb, line->prefix);
		fmt_str(&fb, " ");
	}

	fmt_str(&fb, line->text);

	return fb.len;
}

void gp_widget_log_stamp_set(gp_widget *self, enum gp_widget_log_stamp_type type,
                             const char *fmt)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, );
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);
	char *new_fmt = NULL;

	if (type > GP_WIDGET_LOG_STAMP_UINT) {
		GP_WARN("Invalid stamp type %i", type);
		return;
	}

	if (fmt) {
		new_fmt = strdup(fmt);
		if (!new_fmt) {
			GP_WARN("Malloc failed :(");
			return;
		}
	}

	free(log->stamp_fmt);
	log->stamp_fmt = new_fmt;
	log->stamp_type = type;
	log->stamp_chars = -1;

	gp_widget_redraw(self);
}

void gp_widget_log_stamp_fmt_set(gp_widget *self, gp_widget_log_stamp_fmt fmt)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, );
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	log->stamp_cb = fmt;
	log->stamp_type = GP_WIDGET_LOG_STAMP_CUSTOM;
	log->stamp_chars = -1;

	gp_widget_redraw(self);
}

void gp_widget_log_stamp_style_set(gp_widget *self, gp_widget_log_style style)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, );
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	log->stamp_style = style;

	gp_widget_redraw(self);
}

void gp_widget_log_prefix_set(gp_widget *self, gp_widget_tattr align,
                              unsigned int width)
{
	GP_WIDGET_TYPE_ASSERT(self, GP_WIDGET_LOG, );
	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(self);

	log->prefix_align = gp_widget_tattr_halign(align);
	log->prefix_width = width;

	gp_widget_redraw(self);
}

gp_widget *gp_widget_log_new(gp_widget_tattr tattr,
                             unsigned int min_width, unsigned int min_lines,
			     size_t max_logs)
{
	gp_widget *ret;

	if (min_width <= 0 || min_lines <= 0) {
		GP_WARN("Invalid min_width or min_lines");
		return NULL;
	}

	if (!max_logs) {
		max_logs = (size_t)10 * min_lines;
		GP_DEBUG(1, "Defaulting to max logs = 10 * min_lines = %zu", max_logs);
	}

	ret = gp_widget_new(GP_WIDGET_LOG, GP_WIDGET_CLASS_NONE, sizeof(struct gp_widget_log));
	if (!ret)
		return NULL;

	struct gp_widget_log *log = GP_WIDGET_PAYLOAD(ret);

	log->tattr = tattr;
	log->min_width = min_width;
	log->min_lines = min_lines;
	log->prefix_width = DEFAULT_PREFIX_WIDTH;
	log->stamp_chars = -1;
	log->logs = malloc(sizeof(*log->logs) * max_logs);

	if (!log->logs) {
		gp_widget_free(ret);
		return NULL;
	}

	memset(log->logs, 0, sizeof(*log->logs) * max_logs);
	gp_cbuffer_init(&log->log, max_logs);

	return ret;
}
