// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * WeAct e-ink displays.
 */

#ifndef GP_DISPLAY_WEACT_H
#define GP_DISPLAY_WEACT_H

#include "gp_display_ssd16xx.h"
#include "gp_display_ssd1680_luts.h"

/*
 * WeAct 2.13 inch, SSD1680, voltages and VCOM from OTP.
 */
static const struct ssd16xx_panel weact_2_13 = {
	.chip = SSD1680,
	.w = 122,
	.h = 250,
	.dpi = 130,
	.wf = &ssd1680_wf,
};

/*
 * WeAct 2.9 inch, SSD1680, voltages and VCOM from OTP.
 */
static const struct ssd16xx_panel weact_2_9 = {
	.chip = SSD1680,
	.w = 128,
	.h = 296,
	.dpi = 125,
	.wf = &ssd1680_wf,
};

#endif /* GP_DISPLAY_WEACT_H */
