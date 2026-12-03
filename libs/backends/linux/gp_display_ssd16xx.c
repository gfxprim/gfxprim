// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023 Cyril Hrubis <metan@ucw.cz>
 */

#include <input/gp_time_stamp.h>
#include <backends/gp_backend.h>
#include <core/gp_pixmap.h>
#include <core/gp_debug.h>

#include "gp_display_eink.h"
#include "gp_display_conn.h"
#include "gp_display_ssd16xx.h"

struct ssd16xx;

/*
 * Controller description, what differs between the chips.
 */
struct ssd16xx_chip {
	const char *name;

	/* Size of the SSD16XX_WRITE_LUT data */
	size_t lut_size;

	/* Number of SSD16XX_BSST bytes */
	size_t bsst_size;

	/* Sets RAM address where the next RAM write starts */
	void (*set_ram_addr)(struct gp_display_spi *disp, uint16_t x, uint16_t y);

	/* Sets RAM window, i.e. where the RAM address wraps, in pixels */
	void (*set_ram_window)(struct gp_display_spi *disp,
	                       uint16_t x1, uint16_t x2,
	                       uint16_t y1, uint16_t y2);
};

/*
 * Driver private data.
 *
 * The e-ink display has to be first, the generic e-ink code expects it at the
 * start of the backend private data.
 */
struct ssd16xx {
	struct gp_display_eink eink;

	const struct ssd16xx_chip *chip;
	const struct ssd16xx_panel *panel;

	/* Waveform that is loaded in the controller, NULL if not known. */
	const uint8_t *cur_lut;

	/* Set if analog and clock were left on after a partial refresh. */
	int analog_on;

	/*
	 * The frame that was sent to the display last, becomes the old frame
	 * once the refresh is finished.
	 */
	uint8_t *frame;
	size_t frame_size;

	/*
	 * Part of the frame that is uploaded, set at the start of the refresh
	 * and used for both new and old frame upload. The x coordinates are in
	 * bytes i.e. eight pixels, the rows are inclusive.
	 */
	uint16_t win_bx0, win_bx1;
	uint16_t win_y0, win_y1;

	/* Buffer to pack the window rows into a single SPI write */
	uint8_t *win_buf;

	/* Refresh timing debug, start of the refresh and of the current stage */
	uint64_t t_start;
	uint64_t t_stage;
};

/*
 * Debug level the refresh stage timing is printed at.
 */
#define SSD16XX_TIMING_DEBUG 1

/*
 * Starts timing of a refresh.
 */
static void ssd16xx_timing_start(gp_backend *self)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);

	priv->t_start = gp_time_stamp();
	priv->t_stage = priv->t_start;
}

/*
 * Prints how long the stage that just finished took and starts the next one.
 */
static void ssd16xx_timing_stage(gp_backend *self, const char *stage)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);
	uint64_t now = gp_time_stamp();

	GP_DEBUG(SSD16XX_TIMING_DEBUG, "Timing: %-16s %6u ms", stage,
	         (unsigned int)(now - priv->t_stage));

	priv->t_stage = now;
}

static void ssd16xx_timing_total(gp_backend *self)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);

	GP_DEBUG(SSD16XX_TIMING_DEBUG, "Timing: %-16s %6u ms", "total",
	         (unsigned int)(gp_time_stamp() - priv->t_start));
}

/*
 * Loads a waveform, the LUT and the border waveform control.
 *
 * The waveform stays in the controller until it's overwritten, we send it only
 * if it differs from the one that is loaded.
 */
static void ssd16xx_load_wf(gp_backend *self, const struct ssd16xx_wf *wf)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;

	if (priv->cur_lut == wf->lut) {
		GP_DEBUG(4, "LUT already loaded");
		return;
	}

	GP_DEBUG(4, "Writing LUT");
	gp_display_spi_cmd(disp, SSD16XX_WRITE_LUT);
	gp_display_spi_data_write(disp, wf->lut, priv->chip->lut_size);
	gp_display_spi_wait_ready(disp, 0);

	gp_display_spi_cmd(disp, SSD16XX_BWC);
	gp_display_spi_data(disp, wf->border);

	priv->cur_lut = wf->lut;

	ssd16xx_timing_stage(self, "LUT upload");
}

static void ssd1677_set_ram_addr(struct gp_display_spi *spi, uint16_t x, uint16_t y)
{
	GP_DEBUG(3, "Setting RAM start %u x %u", x, y);

	uint8_t x_addr[] = {x & 0xff, (x >> 8) & 0x03};
	uint8_t y_addr[] = {y & 0xff, (y >> 8) & 0x03};

	gp_display_spi_cmd(spi, SSD16XX_XRAM_ADDR);
	gp_display_spi_data_write(spi, x_addr, sizeof(x_addr));

	gp_display_spi_cmd(spi, SSD16XX_YRAM_ADDR);
	gp_display_spi_data_write(spi, y_addr, sizeof(y_addr));
}

static void ssd1677_set_ram_window(struct gp_display_spi *spi,
                                   uint16_t x1, uint16_t x2,
                                   uint16_t y1, uint16_t y2)
{
	GP_DEBUG(3, "Setting RAM window %u-%u x %u-%u", x1, x2, y1, y2);

	gp_display_spi_cmd(spi, SSD16XX_XRAM_RANGE);
	gp_display_spi_data(spi, x1 & 0xff);
	gp_display_spi_data(spi, (x1 >> 8) & 0x03);
	gp_display_spi_data(spi, x2 & 0xff);
	gp_display_spi_data(spi, (x2 >> 8) & 0x03);

	gp_display_spi_cmd(spi, SSD16XX_YRAM_RANGE);
	gp_display_spi_data(spi, y1 & 0xff);
	gp_display_spi_data(spi, (y1 >> 8) & 0x03);
	gp_display_spi_data(spi, y2 & 0xff);
	gp_display_spi_data(spi, (y2 >> 8) & 0x03);
}

static void ssd168x_set_ram_addr(struct gp_display_spi *spi, uint16_t x, uint16_t y)
{
	GP_DEBUG(3, "Setting RAM start %u x %u", x, y);

	uint8_t y_addr[] = {y & 0xff, (y >> 8) & 0x01};

	gp_display_spi_cmd(spi, SSD16XX_XRAM_ADDR);
	gp_display_spi_data(spi, (x/8) & 0x3f);

	gp_display_spi_cmd(spi, SSD16XX_YRAM_ADDR);
	gp_display_spi_data_write(spi, y_addr, sizeof(y_addr));
}

static void ssd168x_set_ram_window(struct gp_display_spi *spi,
                                   uint16_t x1, uint16_t x2,
                                   uint16_t y1, uint16_t y2)
{
	GP_DEBUG(3, "Setting RAM window %u-%u x %u-%u", x1, x2, y1, y2);

	gp_display_spi_cmd(spi, SSD16XX_XRAM_RANGE);
	gp_display_spi_data(spi, (x1/8) & 0x3f);
	gp_display_spi_data(spi, (x2/8) & 0x3f);

	gp_display_spi_cmd(spi, SSD16XX_YRAM_RANGE);
	gp_display_spi_data(spi, y1 & 0xff);
	gp_display_spi_data(spi, (y1 >> 8) & 0x01);
	gp_display_spi_data(spi, y2 & 0xff);
	gp_display_spi_data(spi, (y2 >> 8) & 0x01);
}

static void ssd16xx_pwr_on_and_reset(struct gp_display_spi *disp)
{
	GP_DEBUG(4, "Turning on display power + hardware and software reset");

	gp_gpio_write(&disp->gpio_map->reset, 0);
	usleep(1000);
	gp_gpio_write(&disp->gpio_map->pwr, 1);
	usleep(10000);
	gp_gpio_write(&disp->gpio_map->reset, 1);
	usleep(10000);
	gp_display_spi_wait_ready(disp, 0);

	/* BUSY is high until the reset is finished, commands sent before that are lost */
	gp_display_spi_cmd(disp, SSD16XX_SW_RESET);
	gp_display_spi_wait_ready(disp, 0);
}

/*
 * Sets the gates accordingly to the display pixel height.
 *
 * The first two bytes is the last y coordinate i.e. height-1.
 */
static void ssd16xx_doc(struct gp_display_spi *disp, uint16_t last_y)
{
	gp_display_spi_cmd(disp, SSD16XX_DOC);
	gp_display_spi_data(disp, (last_y & 0xff));
	gp_display_spi_data(disp, (last_y >> 8));
	gp_display_spi_data(disp, 0x00);
}

static void ssd16xx_data_entry_mode(struct gp_display_spi *disp, uint8_t dem)
{
	gp_display_spi_cmd(disp, SSD16XX_DEM);
	gp_display_spi_data(disp, dem);
}

/*
 * Loads the waveform from the display OTP for the temperature measured by the
 * build-in sensor. Along with the waveform this sets the voltages and VCOM the
 * display was made for.
 *
 * Some panels doesn't have anything in OTP and the voltages and waveforms have
 * to be uploaded before use.
 *
 * The waveform in OTP is for full flashing refresh, partial refresh needs
 * custom waveforms anyways.
 */
static void ssd16xx_load_otp(struct gp_display_spi *disp)
{
	GP_DEBUG(4, "Loading waveform and voltages from OTP");

	/* Read temperature */
	gp_display_spi_cmd(disp, SSD16XX_TEMP_CTRL);
	gp_display_spi_data(disp, 0x80);

	/* Load OTP */
	gp_display_spi_cmd(disp, SSD16XX_UPDT_CTRL2);
	gp_display_spi_data(disp, SSD16XX_UPDT_EN_CLK | SSD16XX_UPDT_READ_TEMP |
	                          SSD16XX_UPDT_LOAD_LUT | SSD16XX_UPDT_DIS_CLK);
	gp_display_spi_cmd(disp, SSD16XX_DISP_UPDT);
	gp_display_spi_wait_ready(disp, 0);
}

/*
 * Fills both RAMs with white.
 *
 * Writes the frame copy instead, which ssd16xx_backend_init() fills with white
 * and which is not used for anything else at this point.
 *
 * Expects the RAM window to be set to the whole display.
 */
static void ssd16xx_clear_ram(struct ssd16xx *priv)
{
	struct gp_display_spi *disp = &priv->eink.spi;

	priv->chip->set_ram_addr(disp, 0, 0);
	gp_display_spi_cmd(disp, SSD16XX_WRITE_BW_RAM);
	gp_display_spi_data_write(disp, priv->frame, priv->frame_size);

	priv->chip->set_ram_addr(disp, 0, 0);
	gp_display_spi_cmd(disp, SSD16XX_WRITE_RED_RAM);
	gp_display_spi_data_write(disp, priv->frame, priv->frame_size);
}

/*
 * Writes the booster soft start, see struct ssd16xx_power.
 *
 * @bsst_size Number of SSD16XX_BSST bytes, depends on the chip.
 */
static void ssd16xx_set_bsst(struct gp_display_spi *disp,
                             const struct ssd16xx_power *pwr,
                             size_t bsst_size)
{
	if (pwr->flags & SSD16XX_SET_BSST) {
		gp_display_spi_cmd(disp, SSD16XX_BSST);
		gp_display_spi_data_write(disp, pwr->bsst, bsst_size);
	}
}

/*
 * Writes the panel voltages, see struct ssd16xx_power.
 */
static void ssd16xx_set_power(struct gp_display_spi *disp,
                              const struct ssd16xx_power *pwr)
{
	if (pwr->flags & SSD16XX_SET_VGH) {
		gp_display_spi_cmd(disp, SSD16XX_GDV);
		gp_display_spi_data(disp, pwr->vgh);
	}

	if (pwr->flags & SSD16XX_SET_VSRC) {
		gp_display_spi_cmd(disp, SSD16XX_SDV);
		gp_display_spi_data(disp, pwr->vsh1);
		gp_display_spi_data(disp, pwr->vsh2);
		gp_display_spi_data(disp, pwr->vsl);
	}

	if (pwr->flags & SSD16XX_SET_VCOM) {
		gp_display_spi_cmd(disp, SSD16XX_VCOM);
		gp_display_spi_data(disp, pwr->vcom);
	}
}

/*
 * End option, what the source outputs do after the waveform ends.
 *
 * 0x22 normal
 * 0x07 keep the source output level until the power off
 *
 * The OTP load sets it from the waveform setting, so it has to be written
 * after it. On the WeAct 2.9 (SSD1680) the image faded with 0x22 when analog
 * was turned off after a partial refresh.
 */
static void ssd168x_end_option(struct gp_display_spi *disp, uint8_t eopt)
{
	gp_display_spi_cmd(disp, SSD16XX_EOPT);
	gp_display_spi_data(disp, eopt);
}

/*
 * Display Mode, sixth byte would be 0x4f to enable RAM ping-pong, we keep it
 * off and upload the old frame ourselves.
 */
static void ssd1677_display_mode(struct gp_display_spi *disp)
{
	static const uint8_t wrdo[] = {
		0x00, 0xff, 0xff, 0xff, 0xff, 0x0f, 0xff, 0xff, 0xff, 0xff
	};

	gp_display_spi_cmd(disp, SSD16XX_WRDO);
	gp_display_spi_data_write(disp, wrdo, sizeof(wrdo));
}

/*
 * Initializes the controller and writes the panel settings.
 *
 * The OTP load sets the voltages, VCOM and the end option, the panel settings
 * are written after it.
 */
static void ssd16xx_init(struct ssd16xx *priv)
{
	const struct ssd16xx_panel *panel = priv->panel;
	const struct ssd16xx_chip *chip = priv->chip;
	struct gp_display_spi *disp = &priv->eink.spi;

	ssd16xx_pwr_on_and_reset(disp);
	ssd16xx_doc(disp, disp->h - 1);
	ssd16xx_load_otp(disp);

	if (panel->chip == SSD1677)
		ssd1677_display_mode(disp);
	else
		ssd168x_end_option(disp, panel->wf->eopt);

	ssd16xx_set_bsst(disp, &panel->pwr, chip->bsst_size);
	ssd16xx_set_power(disp, &panel->pwr);
	ssd16xx_data_entry_mode(disp, 0x03);
	chip->set_ram_window(disp, 0, disp->w - 1, 0, disp->h - 1);
	ssd16xx_clear_ram(priv);
	chip->set_ram_addr(disp, 0, 0);
}

static void ssd16xx_deep_sleep(struct gp_display_spi *self)
{
	GP_DEBUG(4, "Entering deep sleep");
	gp_display_spi_cmd(self, SSD16XX_DSLP);
	gp_display_spi_data(self, 0x03);
	usleep(10000);
}

/*
 * Turning the analog (voltage boosters) on and off takes a good part of a
 * partial refresh. We leave it on after a partial refresh so that the next
 * one starts faster, the full refresh, which is done when the display is idle
 * after partial refreshes, turns analog off when it finishes.
 *
 * This is the reason why we do not use RAM ping-pong. With ping-pong the RAMs
 * are not swapped unless the refresh ends with the analog and clock turned
 * off.
 */
static void ssd16xx_analog_off(gp_backend *self)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;

	if (!priv->analog_on)
		return;

	GP_DEBUG(4, "Turning off analog and clock");

	gp_display_spi_cmd(disp, SSD16XX_UPDT_CTRL2);
	gp_display_spi_data(disp, SSD16XX_UPDT_DIS_ANALOG | SSD16XX_UPDT_DIS_CLK);
	gp_display_spi_cmd(disp, SSD16XX_DISP_UPDT);
	gp_display_spi_wait_ready(disp, 0);

	priv->analog_on = 0;
}

/*
 * Turns on clock and analog in a separate sequence.
 *
 * Done before the new frame is written, both for SSD1677 and SSD168x.
 *
 * SSD1680 seems to swap the B/W and RED RAMs when analog is turned on. Right
 * after a refresh both RAMs hold the same image, so as long as we power on
 * before the new frame is written the swap does not matter. Powering on in the
 * same sequence as the refresh, or after the new frame was written, left the
 * old image on the display.
 */
static void ssd16xx_power_on(gp_backend *self)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;

	if (priv->analog_on)
		return;

	GP_DEBUG(4, "Turning on analog and clock");

	gp_display_spi_cmd(disp, SSD16XX_UPDT_CTRL2);
	gp_display_spi_data(disp, SSD16XX_UPDT_EN_CLK | SSD16XX_UPDT_EN_ANALOG);
	gp_display_spi_cmd(disp, SSD16XX_DISP_UPDT);
	gp_display_spi_wait_ready(disp, 0);

	priv->analog_on = 1;
}

/*
 * Sets up and starts the refresh.
 *
 * @flags Additional SSD16XX_UPDT_* flags.
 * @keep_analog_on If set analog and clock are not turned off after the refresh.
 */
static void ssd16xx_update_start(gp_backend *self, uint8_t flags, int keep_analog_on)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;

	flags |= SSD16XX_UPDT_DISPLAY;

	/* Analog was turned on by ssd16xx_power_on() before the frame upload */
	if (!keep_analog_on)
		flags |= SSD16XX_UPDT_DIS_ANALOG | SSD16XX_UPDT_DIS_CLK;

	priv->analog_on = keep_analog_on;

	gp_display_spi_cmd(disp, SSD16XX_UPDT_CTRL2);
	gp_display_spi_data(disp, flags);

	gp_display_spi_busy_edge_set(disp, GP_GPIO_EDGE_FALL);
	gp_display_spi_cmd(disp, SSD16XX_DISP_UPDT);

	ssd16xx_timing_stage(self, "update start");
}

static void ssd16xx_display_exit(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);

	ssd16xx_analog_off(self);

	ssd16xx_deep_sleep(&eink->spi);
	gp_display_spi_exit(&eink->spi);

	free(((struct ssd16xx *)eink)->frame);
	free(((struct ssd16xx *)eink)->win_buf);
	free(self->pixmap);
	free(self);
}

/*
 * The controller picks a waveform for each pixel based on its old and new
 * value. The new frame is in the BW RAM, the old frame is in the RED RAM.
 *
 * The controller does not keep the old frame for us, we have to upload it. We
 * keep a copy of each frame we send, once the refresh is finished the copy is
 * what is on the display and we upload it into the RED RAM.
 *
 * We need the copy because the refresh is asynchronous and application can
 * draw into the pixmap before it finishes.
 *
 * Partial refresh uploads only the window that was updated, both into the BW
 * and the RED RAM. Outside of the window both RAMs, and the copy, already
 * hold what is on the display. The refresh itself still runs over the whole
 * display, but only pixels that differ between the RAMs are driven.
 *
 * The window is set before each upload, since the RAM address wraps at the
 * window boundaries.
 */
static void ssd16xx_write_ram(gp_backend *self, enum ssd16xx_cmds ram_cmd)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &priv->eink.spi;
	size_t bpr = self->pixmap->bytes_per_row;
	size_t len = priv->win_bx1 - priv->win_bx0 + 1;
	uint16_t y;

	priv->chip->set_ram_window(disp, 8 * priv->win_bx0, 8 * priv->win_bx1 + 7,
	                           priv->win_y0, priv->win_y1);
	priv->chip->set_ram_addr(disp, 8 * priv->win_bx0, priv->win_y0);

	gp_display_spi_cmd(disp, ram_cmd);

	/* Whole rows, the window is a continuous part of the frame */
	if (len == bpr) {
		gp_display_spi_data_write(disp, priv->frame + bpr * priv->win_y0,
		                          bpr * (priv->win_y1 - priv->win_y0 + 1));
		return;
	}

	/*
	 * Pack the window into a single buffer, sending each row in a separate
	 * SPI message is much slower.
	 */
	uint8_t *buf = priv->win_buf;

	for (y = priv->win_y0; y <= priv->win_y1; y++, buf += len)
		memcpy(buf, priv->frame + bpr * y + priv->win_bx0, len);

	gp_display_spi_data_write(disp, priv->win_buf, buf - priv->win_buf);
}

/*
 * Sets the upload window and copies it from the pixmap into the frame copy.
 */
static void ssd16xx_set_win(gp_backend *self, gp_coord x0, gp_coord y0,
                            gp_coord x1, gp_coord y1)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);
	gp_pixmap *pixmap = self->pixmap;
	size_t bpr = pixmap->bytes_per_row;
	uint16_t y;

	priv->win_bx0 = x0 / 8;
	priv->win_bx1 = x1 / 8;
	priv->win_y0 = y0;
	priv->win_y1 = y1;

	size_t len = priv->win_bx1 - priv->win_bx0 + 1;

	for (y = priv->win_y0; y <= priv->win_y1; y++) {
		size_t off = bpr * y + priv->win_bx0;
		memcpy(priv->frame + off, pixmap->pixels + off, len);
	}
}

static void ssd16xx_write_new_frame(gp_backend *self, gp_coord x0, gp_coord y0,
                                    gp_coord x1, gp_coord y1)
{
	ssd16xx_timing_start(self);

	ssd16xx_set_win(self, x0, y0, x1, y1);

	ssd16xx_timing_stage(self, "frame copy");

	ssd16xx_write_ram(self, SSD16XX_WRITE_BW_RAM);

	ssd16xx_timing_stage(self, "new frame upload");
}

static void ssd16xx_repaint_finish(gp_backend *self)
{
	struct gp_display_eink *eink = GP_BACKEND_PRIV(self);
	struct gp_display_spi *disp = &eink->spi;

	/* From the update command to the busy signal handler */
	ssd16xx_timing_stage(self, "refresh");

	gp_display_spi_busy_edge_set(disp, GP_GPIO_EDGE_NONE);

	/*
	 * Make sure the refresh is really finished. If we wrote the RED RAM
	 * during the refresh the controller would pick wrong waveforms for
	 * part of the display and the next refresh would be ignored, which
	 * leaves parts of the old image on the display.
	 */
	if (gp_gpio_read(&disp->gpio_map->busy)) {
		GP_WARN("Busy edge but the display is still busy, waiting");
		gp_display_spi_wait_ready(disp, 0);
		ssd16xx_timing_stage(self, "busy wait");
	}

	/*
	 * What was new frame for this refresh is old frame for the next one.
	 *
	 * The window is written into both RAMs. SSD1680 seems to swap the
	 * B/W and RED RAMs on refresh, with the windowed upload the RAM that
	 * ends up as B/W would hold the old image outside of the window and
	 * the next refresh would drive these pixels back to it. With both
	 * RAMs holding the same image the swap does not matter. GxEPD2 writes
	 * both RAMs after a refresh as well.
	 */
	ssd16xx_write_ram(self, SSD16XX_WRITE_RED_RAM);
	ssd16xx_write_ram(self, SSD16XX_WRITE_BW_RAM);

	ssd16xx_timing_stage(self, "old frame upload");
	ssd16xx_timing_total(self);
}

static void ssd16xx_full_repaint_start(gp_backend *self)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);

	ssd16xx_power_on(self);
	ssd16xx_write_new_frame(self, 0, 0, self->pixmap->w - 1, self->pixmap->h - 1);

	ssd16xx_load_wf(self, &priv->panel->wf->full);
	ssd16xx_update_start(self, SSD16XX_UPDT_MODE2, 0);
}

static void ssd16xx_part_repaint_start(gp_backend *self,
                                       gp_coord x0, gp_coord y0,
                                       gp_coord x1, gp_coord y1)
{
	struct ssd16xx *priv = GP_BACKEND_PRIV(self);

	ssd16xx_power_on(self);
	ssd16xx_write_new_frame(self, x0, y0, x1, y1);

	ssd16xx_load_wf(self, &priv->panel->wf->part);
	ssd16xx_update_start(self, SSD16XX_UPDT_MODE2, 1);
}

static const struct ssd16xx_chip ssd16xx_chips[] = {
	[SSD1677] = {
		.name = "SSD1677",
		.lut_size = SSD1677_LUT_SIZE,
		.bsst_size = SSD1677_BSST_SIZE,
		.set_ram_addr = ssd1677_set_ram_addr,
		.set_ram_window = ssd1677_set_ram_window,
	},
	[SSD1680] = {
		.name = "SSD1680",
		.lut_size = SSD1680_LUT_SIZE,
		.bsst_size = SSD168X_BSST_SIZE,
		.set_ram_addr = ssd168x_set_ram_addr,
		.set_ram_window = ssd168x_set_ram_window,
	},
};

gp_backend *gp_ssd16xx_init(const char *conn_id, const struct ssd16xx_panel *panel)
{
	gp_backend *backend;
	struct gp_display_conn *conn;
	int ret;

	if (panel->chip >= GP_ARRAY_SIZE(ssd16xx_chips) ||
	    !ssd16xx_chips[panel->chip].name) {
		GP_WARN("Invalid chip id %i", panel->chip);
		return NULL;
	}

	const struct ssd16xx_chip *chip = &ssd16xx_chips[panel->chip];

	conn = gp_display_conn_by_name(conn_id);

	backend = malloc(sizeof(gp_backend) + sizeof(struct ssd16xx));
	if (!backend) {
		GP_WARN("malloc() failed :(");
		return NULL;
	}

	memset(backend, 0, sizeof(gp_backend) + sizeof(struct ssd16xx));

	backend->pixmap = gp_pixmap_alloc(panel->w, panel->h, GP_PIXEL_G1);
	if (!backend->pixmap)
		goto err0;

	struct ssd16xx *priv = GP_BACKEND_PRIV(backend);
	struct gp_display_eink *eink = &priv->eink;

	priv->chip = chip;
	priv->panel = panel;
	priv->frame_size = backend->pixmap->bytes_per_row * panel->h;
	priv->frame = malloc(priv->frame_size);
	priv->win_buf = malloc(priv->frame_size);
	if (!priv->frame || !priv->win_buf) {
		GP_WARN("malloc() failed :(");
		goto err1;
	}

	/* Both RAMs are cleared to white on init */
	memset(priv->frame, 0xff, priv->frame_size);

	ret = gp_display_spi_init(&eink->spi, conn, EINK_SPI_MODE,
	                          SSD16XX_SPI_SPEED_HZ, panel->w, panel->h);
	if (ret)
		goto err1;

	GP_DEBUG(1, "Initializing %s %ux%u", chip->name, panel->w, panel->h);

	ssd16xx_init(priv);

	eink->display_exit = ssd16xx_display_exit;

	eink->repaint_full_start = ssd16xx_full_repaint_start;
	eink->repaint_full_finish = ssd16xx_repaint_finish;
	eink->repaint_part_start = ssd16xx_part_repaint_start;
	eink->repaint_part_finish = ssd16xx_repaint_finish;

	gp_display_eink_init(backend);

	backend->dpi = panel->dpi;

	return backend;
err1:
	free(priv->win_buf);
	free(priv->frame);
	gp_pixmap_free(backend->pixmap);
err0:
	free(backend);
	return NULL;
}
