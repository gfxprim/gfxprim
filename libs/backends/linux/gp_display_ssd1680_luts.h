// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * SSD1680 waveforms, SSD1681 uses the same LUT format.
 */

#ifndef GP_DISPLAY_SSD1680_LUTS_H
#define GP_DISPLAY_SSD1680_LUTS_H

#include "gp_display_ssd16xx.h"
#include "gp_display_ssd16xx_luts.h"

/*
 * SSD1680 LUT register, 153 bytes, 12 groups:
 *
 *   0 -  59  5 x 12 bytes of voltages, LUT0 to LUT4, one byte per group
 *  60 - 143  12 x 7 bytes of timing, phase A and B length, AB repeat count
 *            minus one, phase C and D length, CD repeat count minus one, group
 *            repeat count minus one
 * 144 - 149  frame rate, 4 bits per group
 * 150 - 152  XON, all gates on selection, zero for normal gate scan
 */
#define SSD1680_LUT0 0
#define SSD1680_LUT1 12
#define SSD1680_LUT2 24
#define SSD1680_LUT3 36
#define SSD1680_TIMING 60
#define SSD1680_FRAME_RATE 144

/* Timing for one group, phase A, B, C, D length in frames, all runs once */
#define SSD1680_TP(a, b, c, d) (a), (b), 0, (c), (d), 0, 0

#define SSD1680_FR(val) WF_FR(val), WF_FR(val), WF_FR(val), \
                        WF_FR(val), WF_FR(val), WF_FR(val)

/*
 * Net number of frames the SSD1680 drives a pixel that changes for, in both
 * the full and partial refresh.
 *
 * Both tables below are built from this so that they stay balanced against
 * each other, see the rules in gp_display_ssd16xx_luts.h.
 */
#define SSD1680_DRIVE_FRAMES 12

/*
 * Frame rate value for SSD1680 waveforms.
 * See the frame rate notes in gp_display_ssd16xx_luts.h.
 */
#define SSD1680_FR_VAL 2

/*
 * How long the SSD1680 full refresh shows the inverse image and how long it
 * drives the new image at the end.
 */
#define SSD1680_ERASE_FRAMES 12

_Static_assert(SSD1680_DRIVE_FRAMES % 2 == 0, "SSD1680_DRIVE_FRAMES has to be even");

/*
 * SSD1680 flashing full refresh.
 *
 * In the table below N is the new color of the pixel and O is the opposite
 * one, D is SSD1680_DRIVE_FRAMES and E is SSD1680_ERASE_FRAMES:
 *
 *            group 0                group 1            group 2
 * frames    D/2  D/2   E    3      3    2    2    1     1    E
 *
 * unchanged  O    N    O    N      O    N    O    N     O    N    sum 0
 * changed    N    N    O    N      O    N    O    N     O    N    sum D
 *
 * - The first two phases are what makes the pixels that change end with net
 *   SSD1680_DRIVE_FRAMES, the same as in the partial refresh, so the two are
 *   balanced against each other. Pixels that do not change switch back and
 *   forth once there.
 *
 * - Then all pixels show the inverse image for E frames.
 *
 * - Then all pixels switch back and forth 3, 2 and 1 frames and end with E
 *   frames of the new image. Every O has a matching N, so this part does not
 *   change the sum.
 *
 * The display OTP waveform itself is not used since it is not balanced
 * against our partial refresh.
 */
static const uint8_t lut_ssd1680_full[SSD1680_LUT_SIZE] = {
	/*                         A       B       C       D          */
	[SSD1680_LUT0] = WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK), /* B -> B group 0 */
	                 WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK), /*        group 1 */
	                 WF_VS(WF_WHT, WF_BLK, WF_VSS, WF_VSS), /*        group 2 */
	[SSD1680_LUT1] = WF_VS(WF_WHT, WF_WHT, WF_BLK, WF_WHT), /* B -> W group 0 */
	                 WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT), /*        group 1 */
	                 WF_VS(WF_BLK, WF_WHT, WF_VSS, WF_VSS), /*        group 2 */
	[SSD1680_LUT2] = WF_VS(WF_BLK, WF_BLK, WF_WHT, WF_BLK), /* W -> B group 0 */
	                 WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK), /*        group 1 */
	                 WF_VS(WF_WHT, WF_BLK, WF_VSS, WF_VSS), /*        group 2 */
	[SSD1680_LUT3] = WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT), /* W -> W group 0 */
	                 WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT), /*        group 1 */
	                 WF_VS(WF_BLK, WF_WHT, WF_VSS, WF_VSS), /*        group 2 */

	[SSD1680_TIMING] =
		SSD1680_TP(SSD1680_DRIVE_FRAMES / 2, SSD1680_DRIVE_FRAMES / 2,
		           SSD1680_ERASE_FRAMES, 3),
		SSD1680_TP(3, 2, 2, 1),
		SSD1680_TP(1, SSD1680_ERASE_FRAMES, 0, 0),
		/* discharge */
		SSD1680_TP(2, 0, 0, 0),

	[SSD1680_FRAME_RATE] = SSD1680_FR(SSD1680_FR_VAL),
};

/*
 * SSD1680 partial refresh.
 *
 * The phase A has to be the same as the net drive of the full refresh, both
 * are SSD1680_DRIVE_FRAMES, see lut_ssd1680_full.
 */
static const uint8_t lut_ssd1680_part[SSD1680_LUT_SIZE] = {
	/*                         A       B       C       D          */
	[SSD1680_LUT0] = WF_VS(WF_VSS, WF_VSS, WF_VSS, WF_VSS), /* B -> B group 0 */
	[SSD1680_LUT1] = WF_VS(WF_WHT, WF_VSS, WF_VSS, WF_VSS), /* B -> W group 0 */
	[SSD1680_LUT2] = WF_VS(WF_BLK, WF_VSS, WF_VSS, WF_VSS), /* W -> B group 0 */
	[SSD1680_LUT3] = WF_VS(WF_VSS, WF_VSS, WF_VSS, WF_VSS), /* W -> W group 0 */

	/* drive, discharge */
	[SSD1680_TIMING] =
		SSD1680_TP(SSD1680_DRIVE_FRAMES, 1, 0, 0),

	[SSD1680_FRAME_RATE] = SSD1680_FR(SSD1680_FR_VAL),
};

/*
 * End option, keep the source output level until power off, see
 * ssd168x_end_option() in gp_display_ssd16xx.c.
 */
#define SSD1680_EOPT 0x07

static const struct ssd16xx_waveforms ssd1680_wf = {
	.full = {.lut = lut_ssd1680_full, .border = WF_BORDER_FULL},
	.part = {.lut = lut_ssd1680_part, .border = WF_BORDER_PART},
	.eopt = SSD1680_EOPT,
};

#endif /* GP_DISPLAY_SSD1680_LUTS_H */
