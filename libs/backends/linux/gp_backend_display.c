// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2026 Cyril Hrubis <metan@ucw.cz>
 */

#include <string.h>
#include <inttypes.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

#include <core/gp_core.h>
#include <backends/gp_backend.h>
#include <backends/gp_display_st77xx.h>
#include <backends/gp_display_st75256.h>
#include <backends/gp_backend_display.h>

#include "gp_display_conn.h"
#include "gp_display_eink.h"

const struct gp_backend_display_model gp_backend_display_models[] = {
	[GP_WAVESHARE_7_5_V2] = {.name = "WaveShare-7.5-v2",
	                         .desc = "1BPP Grayscale 7.5 inch SPI e-ink display",
	                         .type = GP_DISPLAY_EINK},
	[GP_WAVESHARE_3_7] = {.name = "WaveShare-3.7",
	                      .desc = "1BPP/4BPP Grayscale 3.7 inch SPI e-ink display",
	                      .type = GP_DISPLAY_EINK},
	[GP_WEACT_2_13_BW] = {.name = "WeAct-2.13",
	                      .desc = "1BPP Grayscale 2.13 inch SPI e-ink display",
	                      .type = GP_DISPLAY_EINK},
	[GP_WEACT_2_9_BW] = {.name = "WeAct-2.9",
	                      .desc = "1BPP Grayscale 2.9 inch SPI e-ink display",
	                      .type = GP_DISPLAY_EINK},
	[GP_GMG12864] = {.name = "GMG12864",
	                 .desc = "1BPP Grayscale 58.5x46.5mm SPI LCD display",
	                 .type = GP_DISPLAY_LCD_GRAY},
	[GP_JLX256128_1] = {.name = "JLX256128-1",
	                    .desc = "JLX Grayscale SPI LCD display 1bpp mode",
	                    .type = GP_DISPLAY_LCD_GRAY},
	[GP_JLX256128_2] = {.name = "JLX256128-2",
	                    .desc = "JLX Grayscale SPI LCD display 2bpp mode",
	                    .type = GP_DISPLAY_LCD_GRAY},
	[GP_JLX256160_1] = {.name = "JLX256160-1",
	                    .desc = "JLX Grayscale SPI LCD display 1bpp mode",
	                    .type = GP_DISPLAY_LCD_GRAY},
	[GP_JLX256160_2] = {.name = "JLX256160-2",
	                    .desc = "JLX Grayscale SPI LCD display 2bpp mode",
	                    .type = GP_DISPLAY_LCD_GRAY},
	[GP_ST7789_1_9] = {.name = "ST7789-1.9",
	                   .desc = "TFT 1.9\" 170x320 ST7789 LCD display",
	                   .type = GP_DISPLAY_LCD_RGB},
	[GP_GMT020_02] = {.name = "GMT020-02",
	                   .desc = "TFT 2.0\" 240x320 ST7789 LCD display",
	                   .type = GP_DISPLAY_LCD_RGB},
	[GP_ST7789_2_8] = {.name = "ST7789-2.8",
	                   .desc = "TFT 2.8\" 240x320 ST7789 LCD display",
	                   .type = GP_DISPLAY_LCD_RGB},
	[GP_ST7796_3_5] = {.name = "ST7796-3.5",
	                   .desc = "TFT 3.5\" 320x480 ST7796 LCD display",
	                   .type = GP_DISPLAY_LCD_RGB},
	[GP_ST7735_1_8] = {.name = "ST7735-1.8",
	                   .desc = "TFT 1.8\" 128x160 ST7735 LCD display",
	                   .type = GP_DISPLAY_LCD_RGB},
	{}
};

gp_backend *gp_waveshare_7_5_v2_init(const char *conn_id);
gp_backend *gp_waveshare_3_7_init(const char *conn_id);
gp_backend *gp_weact_2_13_init(const char *conn_id);

gp_backend *gp_ssd16xx_init(const char *conn_id, unsigned int w, unsigned int h, int dpi);

gp_backend *gp_st7565_init(const char *conn_id, unsigned int dpi);

/*
 * Horizontal DPI is 108
 * Vertical DPI is 100
 */
#define JLX256128_DPI 104

#define JLX256160_DPI 102

static gp_ev_queue event_queue;

gp_backend *gp_backend_display_init(const struct gp_backend_display_opts *opts)
{
	gp_backend *ret = NULL;
	const char *conn_id = opts->conn;

	if (conn_id && !strcasecmp(conn_id, "help")) {
		gp_display_conn_by_name(conn_id);
		return NULL;
	}

	switch (opts->model) {
	case GP_WAVESHARE_7_5_V2:
		ret = gp_waveshare_7_5_v2_init(conn_id);
	break;
	case GP_WAVESHARE_3_7:
		ret = gp_waveshare_3_7_init(conn_id);
	break;
	case GP_WEACT_2_13_BW:
		ret = gp_ssd16xx_init(conn_id, 122, 250, 130);
	break;
	case GP_WEACT_2_9_BW:
		ret = gp_ssd16xx_init(conn_id, 128, 296, 125);
	break;
	case GP_GMG12864:
		ret = gp_st7565_init(conn_id, 67);
	break;
	case GP_JLX256128_1:
		ret = gp_display_st75256_init(conn_id, 128, 256, 312, JLX256128_DPI, 1);
	break;
	case GP_JLX256128_2:
		ret = gp_display_st75256_init(conn_id, 128, 256, 312, JLX256128_DPI, 2);
	break;
	case GP_JLX256160_1:
		ret = gp_display_st75256_init(conn_id, 160, 256, 284, JLX256160_DPI, 1);
	break;
	case GP_JLX256160_2:
		ret = gp_display_st75256_init(conn_id, 160, 256, 284, JLX256160_DPI, 2);
	break;
	case GP_ST7789_1_9:
		ret = gp_display_st77xx_init(conn_id, 170, 320, 35, 0, 184, GP_DISPLAY_ST77XX_INV);
	break;
	case GP_GMT020_02:
		ret = gp_display_st77xx_init(conn_id, 240, 320, 0, 0, 199, GP_DISPLAY_ST77XX_INV);
	break;
	case GP_ST7789_2_8:
		ret = gp_display_st77xx_init(conn_id, 240, 320, 0, 0, 141, 0);
	break;
	case GP_ST7796_3_5:
		ret = gp_display_st77xx_init(conn_id, 320, 480, 0, 0, 166,
		                             GP_DISPLAY_ST77XX_BGR |
		                             GP_DISPLAY_ST77XX_MIRROR_X);
	break;
	case GP_ST7735_1_8:
		ret = gp_display_st77xx_init(conn_id, 128, 160, 0, 0, 115, 0);
	break;
	default:
		GP_FATAL("Invalid model %i\n", opts->model);
		return NULL;
	}

	if (ret && opts && opts->idle_ms)
		gp_display_eink_idle_ms_set(ret, opts->idle_ms);

	if (ret) {
		ret->event_queue = &event_queue;
		gp_ev_queue_init(ret->event_queue,
		                 ret->pixmap->w, ret->pixmap->h,
		                 0, NULL, NULL, GP_EVENT_QUEUE_LOAD_KEYMAP);
		gp_ev_queue_push_pixel_type(ret->event_queue, ret->pixmap->pixel_type, 0);
		gp_ev_queue_push_focus_in(ret->event_queue, 0);
		gp_ev_queue_push_resize_start(ret->event_queue, ret->pixmap->w, ret->pixmap->h, 0);
	}

	return ret;
}

static char *next_param(char *params)
{
	char *sep = strchr(params, ':');

	if (!sep)
		return NULL;

	*sep = 0;

	return sep + 1;
}

static int parse_idle(const char *val, struct gp_backend_display_opts *opts)
{
	unsigned long idle_ms;
	char *end;

	if (*val < '0' || *val > '9')
		goto err;

	errno = 0;
	idle_ms = strtoul(val, &end, 10);

	if (*end || errno)
		goto err;

	if (idle_ms < GP_DISPLAY_EINK_IDLE_MS_MIN || idle_ms > GP_DISPLAY_EINK_IDLE_MS_MAX)
		goto err;

	opts->idle_ms = idle_ms;

	return 0;
err:
	GP_WARN("Invalid display idle ms value '%s'", val);
	return 1;
}

static int parse_opt(const char *opt, enum gp_backend_display_model_ids model,
                     struct gp_backend_display_opts *opts)
{
	const char *name = gp_backend_display_models[model].name;

	if (!strncasecmp(opt, "idle=", 5)) {
		if (gp_backend_display_models[model].type != GP_DISPLAY_EINK) {
			GP_WARN("Display '%s' is not e-ink, idle is not supported", name);
			return 1;
		}

		return parse_idle(opt + 5, opts);
	}

	GP_WARN("Unknown display '%s' option '%s'", name, opt);
	return 1;
}

static const char *type_to_name(enum gp_backend_display_type type)
{
	switch (type) {
	case GP_DISPLAY_EINK:
		return " e-ink  ";
	case GP_DISPLAY_LCD_GRAY:
		return "lcd-gray";
	case GP_DISPLAY_LCD_RGB:
		return "lcd-rgb ";
	default:
		return "invalid";
	}
}

static void print_models(void)
{
	unsigned int i;

	printf("   display model  |   type   | desc\n");
	printf(" ----------------- ---------- ------\n");

	for (i = 0; gp_backend_display_models[i].name; i++) {
		printf(" %-16s | %s | %s\n",
		       gp_backend_display_models[i].name,
		       type_to_name(gp_backend_display_models[i].type),
		       gp_backend_display_models[i].desc);
	}

	printf("\n");
}

gp_backend *gp_backend_display_init_params(char *params)
{
	struct gp_backend_display_opts opts = {};
	const char *model_name;
	unsigned int i;

	if (params && !strcasecmp(params, "help")) {
		print_models();
		return NULL;
	}

	if (params && !strncasecmp(params, "conn=", 5)) {
		opts.conn = params + 5;
		params = next_param(params);

		if (!strcasecmp(opts.conn, "help")) {
			gp_display_conn_by_name(opts.conn);
			return NULL;
		}
	}

	if (!params || !*params) {
		GP_WARN("Missing display model, pass help for a list");
		return NULL;
	}

	model_name = params;
	params = next_param(params);

	for (i = 0; gp_backend_display_models[i].name; i++) {
		if (!strcasecmp(gp_backend_display_models[i].name, model_name))
			break;
	}

	if (!gp_backend_display_models[i].name) {
		GP_WARN("Unknown display model '%s', pass help for a list", model_name);
		return NULL;
	}

	opts.model = i;

	while (params) {
		const char *opt = params;

		params = next_param(params);

		if (parse_opt(opt, i, &opts))
			return NULL;
	}

	return gp_backend_display_init(&opts);
}
