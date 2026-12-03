// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * SSD1677 waveforms.
 */

#ifndef GP_DISPLAY_SSD1677_LUTS_H
#define GP_DISPLAY_SSD1677_LUTS_H

#include "gp_display_ssd16xx.h"
#include "gp_display_ssd16xx_luts.h"

/* Frame rate values measured on SSD1677 */
#define SSD1677_FR_50HZ 2
#define SSD1677_FR_75HZ 3
#define SSD1677_FR_175HZ 7

/*
 * SSD1677 LUT register, 105 bytes, 10 groups:
 *
 *   0 -  49  5 x 10 bytes of voltages, LUT0 to LUT4, one byte per group
 *  50 -  99  10 x 5 bytes of timing, phase A, B, C, D length and group
 *            repeat count minus one
 * 100 - 104  frame rate, 4 bits per group
 *
 * We use at most three groups, the rest of the table is left zeroed, which is
 * what the designated initializers in the tables are for.
 */
#define SSD1677_LUT0 0
#define SSD1677_LUT1 10
#define SSD1677_LUT2 20
#define SSD1677_LUT3 30
#define SSD1677_TIMING 50
#define SSD1677_FRAME_RATE 100

/* Timing for one group, phase A, B, C, D length in frames, group runs once */
#define SSD1677_TP(a, b, c, d) (a), (b), (c), (d), 0

/* Frames of VSS that discharge the pixels at the end of a waveform */
#define SSD1677_TP_DISCHARGE(frames) SSD1677_TP(frames, 0, 0, 0)

#define SSD1677_FR(val) WF_FR(val), WF_FR(val), WF_FR(val), WF_FR(val), WF_FR(val)

/*
 * Net number of frames the SSD1677 drives a pixel that changes for, in both
 * the full and partial refresh.
 *
 * Both tables below are built from this so that they stay balanced against
 * each other, see the rules in gp_display_ssd16xx_luts.h.
 */
#define SSD1677_DRIVE_FRAMES 34

/*
 * How long the SSD1677 full refresh shows the inverse image and how long it
 * drives the new image at the end.
 */
#define SSD1677_ERASE_FRAMES 34

_Static_assert(SSD1677_DRIVE_FRAMES % 2 == 0, "SSD1677_DRIVE_FRAMES has to be even");

/*
 * SSD1677 flashing full refresh.
 *
 * In the table below N is the new color of the pixel and O is the opposite
 * one, D is SSD1677_DRIVE_FRAMES and E is SSD1677_ERASE_FRAMES:
 *
 *            group 0                 group 1           group 2
 * frames    D/2  D/2   E   12     12    8    8    4    4    E
 *
 * unchanged  O    N    O    N      O    N    O    N    O    N    sum 0
 * changed    N    N    O    N      O    N    O    N    O    N    sum D
 *
 * - The first two phases are what makes the pixels that change end with net
 *   SSD1677_DRIVE_FRAMES, the same as the phase A of the partial refresh, so
 *   the two are balanced against each other. Pixels that do not change switch
 *   back and forth once there.
 *
 * - Then all pixels show the inverse image for E frames.
 *
 * - Then all pixels switch back and forth 12, 8 and 4 frames and end with E
 *   frames of the new image. Every O has a matching N, so this part does not
 *   change the sum.
 *
 * Every pixel is driven in every phase, which is why D has to be even.
 */
static const uint8_t lut_ssd1677_full[SSD1677_LUT_SIZE] = {
	/*                         A       B       C       D          */
	[SSD1677_LUT0] = WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK), /* B -> B group 0 */
	                 WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK), /*        group 1 */
	                 WF_VS(WF_WHT, WF_BLK, WF_VSS, WF_VSS), /*        group 2 */
	[SSD1677_LUT1] = WF_VS(WF_WHT, WF_WHT, WF_BLK, WF_WHT), /* B -> W group 0 */
	                 WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT), /*        group 1 */
	                 WF_VS(WF_BLK, WF_WHT, WF_VSS, WF_VSS), /*        group 2 */
	[SSD1677_LUT2] = WF_VS(WF_BLK, WF_BLK, WF_WHT, WF_BLK), /* W -> B group 0 */
	                 WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK), /*        group 1 */
	                 WF_VS(WF_WHT, WF_BLK, WF_VSS, WF_VSS), /*        group 2 */
	[SSD1677_LUT3] = WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT), /* W -> W group 0 */
	                 WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT), /*        group 1 */
	                 WF_VS(WF_BLK, WF_WHT, WF_VSS, WF_VSS), /*        group 2 */

	[SSD1677_TIMING] =
		SSD1677_TP(SSD1677_DRIVE_FRAMES / 2, SSD1677_DRIVE_FRAMES / 2,
		           SSD1677_ERASE_FRAMES, 12),
		SSD1677_TP(12, 8, 8, 4),
		SSD1677_TP(4, SSD1677_ERASE_FRAMES, 0, 0),
		SSD1677_TP_DISCHARGE(2),

	[SSD1677_FRAME_RATE] = SSD1677_FR(SSD1677_FR_175HZ),
};

/*
 * SSD1677 fast non-flashing partial refresh.
 *
 * Only pixels that changed are driven, straight to the new color, in the phase
 * A for SSD1677_DRIVE_FRAMES. Pixels that did not change are left at VSS.
 *
 * The phase B is one frame of VSS for all pixels, which discharges them.
 *
 * The phase A has to be the same as the net drive of the full refresh, both
 * are SSD1677_DRIVE_FRAMES, see lut_ssd1677_full.
 *
 * Black pixels that do not change are lighter than pixels that were just
 * driven black and only a full refresh fixes that.
 */
static const uint8_t lut_ssd1677_part[SSD1677_LUT_SIZE] = {
	/*                         A       B       C       D          */
	[SSD1677_LUT0] = WF_VS(WF_VSS, WF_VSS, WF_VSS, WF_VSS), /* B -> B group 0 */
	[SSD1677_LUT1] = WF_VS(WF_WHT, WF_VSS, WF_VSS, WF_VSS), /* B -> W group 0 */
	[SSD1677_LUT2] = WF_VS(WF_BLK, WF_VSS, WF_VSS, WF_VSS), /* W -> B group 0 */
	[SSD1677_LUT3] = WF_VS(WF_VSS, WF_VSS, WF_VSS, WF_VSS), /* W -> W group 0 */

	/* drive, discharge */
	[SSD1677_TIMING] =
		SSD1677_TP(SSD1677_DRIVE_FRAMES, 1, 0, 0),

	[SSD1677_FRAME_RATE] = SSD1677_FR(SSD1677_FR_175HZ),
};

/*
 * SSD1677 waveforms, the end option is not used on SSD1677.
 */
static const struct ssd16xx_waveforms ssd1677_wf = {
	.full = {.lut = lut_ssd1677_full, .border = WF_BORDER_FULL},
	.part = {.lut = lut_ssd1677_part, .border = WF_BORDER_PART},
};

#endif /* GP_DISPLAY_SSD1677_LUTS_H */
