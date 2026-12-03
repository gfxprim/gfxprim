// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * WaveShare 3.7 inch e-ink display, SSD1677.
 */

#ifndef GP_DISPLAY_WAVESHARE_3_7_H
#define GP_DISPLAY_WAVESHARE_3_7_H

#include "gp_display_ssd16xx.h"
#include "gp_display_ssd1677_luts.h"

/*
 * The voltages and booster soft start are the values from the WaveShare 3.7
 * example code, VCOM was tuned for our waveforms, the -1.7V from the example
 * code makes the partial refresh drift towards white.
 */
static const struct ssd16xx_panel waveshare_3_7 = {
	.chip = SSD1677,
	.w = 280,
	.h = 480,
	.dpi = 150,
	.pwr = {
		.flags = SSD16XX_SET_BSST | SSD16XX_SET_VGH | SSD16XX_SET_VSRC |
		         SSD16XX_SET_VCOM,
		.bsst = {0xae, 0xc7, 0xc3, 0xc0, 0xc0},
		/* VGH 20V */
		.vgh = 0x00,
		/* VSH1 15V, VSH2 5V, VSL -15V */
		.vsh1 = 0x41,
		.vsh2 = 0xa8,
		.vsl = 0x32,
		/* VCOM -2.3V */
		.vcom = 0x5c,
	},
	.wf = &ssd1677_wf,
};

#endif /* GP_DISPLAY_WAVESHARE_3_7_H */
