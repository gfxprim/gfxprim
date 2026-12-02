// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023 Cyril Hrubis <metan@ucw.cz>
 */

#include <inttypes.h>
#include <input/gp_time_stamp.h>
#include <backends/gp_backend.h>
#include <core/gp_pixmap.h>
#include <core/gp_debug.h>

#include "gp_display_eink.h"
#include "gp_display_conn.h"
#include "gp_display_uc8179.h"
#include "gp_display_uc8179_luts.h"

/*
 * Driver private data.
 *
 * The e-ink display has to be first, the generic e-ink code expects it at the
 * start of the backend private data.
 */
struct uc8179 {
	struct gp_display_eink eink;

	/* Waveform that is loaded in the controller, NULL if not known. */
	const struct uc8179_lut *cur_lut;

	/* Buffer to pack the rows of a partial window into a single write */
	uint8_t *win_buf;

	/* Set if power was left on after a partial refresh */
	int power_on;

	/* Refresh timing debug, start of the refresh and of the current stage */
	uint64_t t_start;
	uint64_t t_stage;
};

/*
 * Debug level the refresh stage timing is printed at.
 */
#define UC8179_TIMING_DEBUG 1

/*
 * Starts timing of a refresh.
 */
static void uc8179_timing_start(gp_backend *self)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);

	priv->t_start = gp_time_stamp();
	priv->t_stage = priv->t_start;
}

/*
 * Prints how long the stage that just finished took and starts the next one.
 */
static void uc8179_timing_stage(gp_backend *self, const char *stage)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);
	uint64_t now = gp_time_stamp();

	GP_DEBUG(UC8179_TIMING_DEBUG, "Timing: %-16s %6u ms", stage,
	         (unsigned int)(now - priv->t_stage));

	priv->t_stage = now;
}

static void uc8179_timing_total(gp_backend *self)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);

	GP_DEBUG(UC8179_TIMING_DEBUG, "Timing: %-16s %6u ms", "total",
	         (unsigned int)(gp_time_stamp() - priv->t_start));
}

static void uc81xx_tres(struct gp_display_spi *disp, uint16_t w, uint16_t h)
{
	uint8_t tx_buf[4] = {w>>8, w & 0xff, h>>8, h & 0xff};

	GP_DEBUG(4, "Setting display resolution %"PRIu16" x %"PRIu16, w, h);

	gp_display_spi_cmd(disp, UC8179_TRES);
	gp_display_spi_data_write(disp, tx_buf, sizeof(tx_buf));
}

static void uc81xx_init(struct gp_display_spi *self)
{
	GP_DEBUG(4, "Turning on display power & hardware reset");

	gp_gpio_write(&self->gpio_map->reset, 0);
	usleep(1000);
	gp_gpio_write(&self->gpio_map->pwr, 1);
	usleep(10000);
	gp_gpio_write(&self->gpio_map->reset, 1);
	usleep(10000);

	/*
	 * We use our waveforms, not the ones from OTP. Because of that we have
	 * to set the voltages, VCOM_DC and frame rate that would be otherwise
	 * loaded from OTP along with the waveform.
	 *
	 * The values are the ones used by the WaveShare example code.
	 */

	/* VGH 20V, VGL -20V, VDH 15V, VDL -15V */
	const uint8_t pwr[] = {0x07, 0x17, 0x3f, 0x3f, 0x11};

	gp_display_spi_cmd(self, UC8179_PWR);
	gp_display_spi_data_write(self, pwr, sizeof(pwr));

	/*
	 * Booster soft start, stronger drive in the third phase than the
	 * default. Both WaveShare and Good Display example code set this,
	 * the latter calls it enhanced display drive.
	 */
	const uint8_t bsst[] = {0x17, 0x17, 0x28, 0x17};

	gp_display_spi_cmd(self, UC8179_BSST);
	gp_display_spi_data_write(self, bsst, sizeof(bsst));

	/* VCOM_DC -2.3V */
	gp_display_spi_cmd(self, UC8179_VDCS);
	gp_display_spi_data(self, 0x2c);

	gp_display_spi_cmd(self, UC8179_PLL);
	gp_display_spi_data(self, UC8179_FRAME_RATE);

	/* LUT from register, Black & White, buffer direction settings */
	gp_display_spi_cmd(self, UC8179_PSR);
	gp_display_spi_data(self, UC8179_PSR_KW | UC8179_PSR_LUT_REG |
	                          UC8179_PSR_UD | UC8179_PSR_SHL |
				  UC8179_PSR_SHD_N | UC8179_PSR_RST_N);

	/* Set resolution */
	uc81xx_tres(self, self->w, self->h);

	/*
	 * - Set border to Hi-Z so that it does not flash on refresh.
	 *
	 * - Select waveform by both old and new pixel value, 1 == white and
	 *   0 == black.
	 *
	 * - Make the controller copy new frame to old frame after each
	 *   refresh.
	 */
	gp_display_spi_cmd(self, UC8179_CDI);
	gp_display_spi_data(self, UC8179_CDI_BDZ | UC8179_CDI_N2OCP |
	                          UC8179_CDI_DDX_NEW_OLD);
}

static void uc81xx_deep_sleep(struct gp_display_spi *self)
{
	gp_display_spi_cmd(self, UC8179_DSLP);
	gp_display_spi_data(self, 0xa5);
}

/*
 * The power is turned on before each refresh, it's left on after a partial
 * refresh and turned off at the end of the full refresh, which is done when
 * the display is idle after partial refreshes.
 */
static void uc8179_power_on(gp_backend *self)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;

	if (priv->power_on)
		return;

	GP_DEBUG(4, "Turning power on");

	gp_display_spi_cmd(disp, UC8179_PON);
	gp_display_spi_wait_ready(disp, 1);

	priv->power_on = 1;

	uc8179_timing_stage(self, "power on");
}

static void uc8179_power_off(gp_backend *self)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;

	GP_DEBUG(4, "Turning power off");

	gp_display_spi_cmd(disp, UC8179_POF);
	gp_display_spi_wait_ready(disp, 1);

	priv->power_on = 0;
}

/*
 * The waveform stays in the controller until it's overwritten, we send it only
 * if it differs from the one that is loaded.
 */
static void uc8179_load_lut(gp_backend *self, const struct uc8179_lut *lut)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;

	if (priv->cur_lut == lut) {
		GP_DEBUG(4, "LUT already loaded");
		return;
	}

	GP_DEBUG(4, "Writing LUT");

	gp_display_spi_cmd(disp, UC8179_LUTC);
	gp_display_spi_data_write(disp, lut->lut_c, sizeof(lut->lut_c));

	gp_display_spi_cmd(disp, UC8179_LUTWW);
	gp_display_spi_data_write(disp, lut->lut_ww, sizeof(lut->lut_ww));

	gp_display_spi_cmd(disp, UC8179_LUTKW);
	gp_display_spi_data_write(disp, lut->lut_kw, sizeof(lut->lut_kw));

	gp_display_spi_cmd(disp, UC8179_LUTWK);
	gp_display_spi_data_write(disp, lut->lut_wk, sizeof(lut->lut_wk));

	gp_display_spi_cmd(disp, UC8179_LUTKK);
	gp_display_spi_data_write(disp, lut->lut_kk, sizeof(lut->lut_kk));

	priv->cur_lut = lut;

	uc8179_timing_stage(self, "LUT upload");
}

static void uc8179_refresh_start(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &eink->spi;

	/* Setup interrupt source */
	gp_display_spi_busy_edge_set(disp, GP_GPIO_EDGE_RISE);

	/* Refresh display */
	gp_display_spi_cmd(disp, UC8179_DRF);

	uc8179_timing_stage(self, "refresh start");
}

static void uc8179_refresh_finish(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &eink->spi;

	/* From the refresh command to the busy signal handler */
	uc8179_timing_stage(self, "refresh");

	/* Disable interrupt source */
	gp_display_spi_busy_edge_set(disp, GP_GPIO_EDGE_NONE);
}

static void display_exit(gp_backend *self)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);

	/*
	 * The power is off, the generic e-ink code finishes with a full
	 * refresh if there was a partial one since the last full refresh.
	 */
	uc81xx_deep_sleep(&priv->eink.spi);

	gp_display_spi_exit(&priv->eink.spi);

	free(priv->win_buf);
	gp_pixmap_free(self->pixmap);
	free(self);
}

/*
 * The controller picks a waveform for each pixel based on its old and new
 * value. We write only the new frame, the controller copies the new frame to
 * the old frame on its own after each refresh.
 */
static void repaint_full_start(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &eink->spi;
	gp_pixmap *pixmap = self->pixmap;

	uc8179_timing_start(self);

	uc8179_power_on(self);

	/* Start data transfer into NEW RAM */
	gp_display_spi_cmd(disp, UC8179_DTM2);
	gp_display_spi_data_write(disp, pixmap->pixels,
	                          pixmap->bytes_per_row * pixmap->h);

	uc8179_timing_stage(self, "frame upload");

	uc8179_load_lut(self, &uc8179_lut_full);

	uc8179_refresh_start(self);
}

static void repaint_full_finish(gp_backend *self)
{
	uc8179_refresh_finish(self);

	uc8179_power_off(self);

	uc8179_timing_stage(self, "power off");
	uc8179_timing_total(self);
}

static void repaint_part_start(gp_backend *self, gp_coord x0, gp_coord y0, gp_coord x1, gp_coord y1)
{
	struct uc8179 *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;
	gp_pixmap *pixmap = self->pixmap;

	/* Horizontal direction is rounded to whole bytes */
	uint16_t horiz_start = x0 & ~0x07;
	uint16_t horiz_end = x1 | 0x07;
	uint16_t vert_start = y0;
	uint16_t vert_end = y1;

	uc8179_timing_start(self);

	uc8179_power_on(self);

	/* Set partial window, 10bit integers and gate scan mode */
	uint8_t ptl[] = {
		horiz_start >> 8, horiz_start & 0xff,
		horiz_end >> 8, horiz_end & 0xff,
		vert_start >> 8, vert_start & 0xff,
		vert_end >> 8, vert_end & 0xff,
		0x01
	};

	gp_display_spi_cmd(disp, UC8179_PTL);
	gp_display_spi_data_write(disp, ptl, sizeof(ptl));

	/* Enter partial mode */
	gp_display_spi_cmd(disp, UC8179_PTIN);

	/*
	 * Pack the window into a single buffer, sending each row in a separate
	 * SPI message is much slower.
	 */
	size_t len = (horiz_end - horiz_start)/8 + 1;
	uint8_t *buf = priv->win_buf;
	gp_coord y;

	for (y = y0; y <= y1; y++, buf += len)
		memcpy(buf, &pixmap->pixels[pixmap->bytes_per_row * y + x0/8], len);

	/* Start partial data transfer into NEW RAM */
	gp_display_spi_cmd(disp, UC8179_DTM2);
	gp_display_spi_data_write(disp, priv->win_buf, buf - priv->win_buf);

	/*
	 * Exit partial mode, the whole display is refreshed.
	 *
	 * The waveform drives only pixels that differ between the OLD and NEW
	 * RAM, so this does nothing to the pixels outside of the window.
	 *
	 * The controller can refresh only the window if the refresh is started
	 * in the partial mode. That was tried and the rest of the display gets
	 * more noisy after each such refresh, so we do not do that.
	 */
	gp_display_spi_cmd(disp, UC8179_PTOUT);

	uc8179_timing_stage(self, "window upload");

	uc8179_load_lut(self, &uc8179_lut_part);

	uc8179_refresh_start(self);
}

/*
 * The power is left on, it's turned off at the end of the full refresh, which
 * is done when the display is idle after partial refreshes.
 */
static void repaint_part_finish(gp_backend *self)
{
	uc8179_refresh_finish(self);

	uc8179_timing_total(self);
}

gp_backend *gp_waveshare_7_5_v2_init(const char *conn_id)
{
	struct gp_display_conn *conn = gp_display_conn_by_name(conn_id);
	gp_backend *backend;
	int ret;

	backend = malloc(sizeof(gp_backend) + sizeof(struct uc8179));
	if (!backend) {
		GP_WARN("malloc() failed :(");
		return NULL;
	}

	memset(backend, 0, sizeof(gp_backend) + sizeof(struct uc8179));

	backend->pixmap = gp_pixmap_alloc(800, 480, GP_PIXEL_G1);
	if (!backend->pixmap)
		goto err0;

	struct uc8179 *priv = GP_BACKEND_PRIV(backend);
	struct gp_display_eink *eink = &priv->eink;

	priv->win_buf = malloc(backend->pixmap->bytes_per_row * backend->pixmap->h);
	if (!priv->win_buf) {
		GP_WARN("malloc() failed :(");
		goto err1;
	}

	ret = gp_display_spi_init(&eink->spi, conn, EINK_SPI_MODE, UC8179_SPI_SPEED_HZ, 800, 480);
	if (ret)
		goto err1;

	uc81xx_init(&eink->spi);

	eink->repaint_full_start = repaint_full_start;
	eink->repaint_full_finish = repaint_full_finish;
	eink->repaint_part_start = repaint_part_start;
	eink->repaint_part_finish = repaint_part_finish;
	eink->display_exit = display_exit;

	gp_display_eink_init(backend);

	backend->dpi = 125;

	return backend;
err1:
	free(priv->win_buf);
	gp_pixmap_free(backend->pixmap);
err0:
	free(backend);
	return NULL;
}
