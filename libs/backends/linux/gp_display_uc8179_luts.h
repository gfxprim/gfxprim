// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023 Cyril Hrubis <metan@ucw.cz>
 */

#ifndef GP_DISPLAY_UC8179_LUTS_H
#define GP_DISPLAY_UC8179_LUTS_H

#include <stdint.h>

/*
 * Waveforms
 * =========
 *
 * A waveform tells the controller what voltage to put on a pixel in each
 * frame of the refresh. There are separate lookup tables (LUTs) for:
 *
 * LUTC  - VCOM, common to all pixels
 * LUTWW - white -> white
 * LUTKW - black -> white
 * LUTWK - white -> black
 * LUTKK - black -> black
 *
 * Which of the last four is used for a pixel is selected by the pixel value
 * in the OLD and NEW RAM. That works only in the KW mode with NEW/OLD data,
 * see the DDX bits in UC8179_CDI. The controller copies NEW RAM to OLD RAM
 * after each refresh if N2OCP is set in UC8179_CDI.
 *
 * Each LUT is a sequence of groups, in the KW mode 7 groups are used. A group
 * is 6 bytes:
 *
 * - one byte of voltages, two bits per phase, the first phase is in the two
 *   topmost bits
 * - four bytes of phase lengths in frames, zero skips the phase
 * - one byte of repeat count, 1 runs the group once, 0 ends the waveform
 *
 * Voltages for LUTWW, LUTKW, LUTWK and LUTKK:
 *
 * 00 - GND (no drive)
 * 01 - VDH (drives the pixel to black)
 * 10 - VDL (drives the pixel to white)
 * 11 - VDHR
 *
 * Voltages for LUTC:
 *
 * 00 - VCOM_DC
 * 01 - VDH + VCOM_DC
 * 10 - VDL + VCOM_DC
 * 11 - floating
 *
 * We keep VCOM at VCOM_DC, i.e. LUTC has only the timing.
 *
 * Each LUT has its own phase lengths, we keep these the same in all five.
 *
 * When the waveform ends the controller adds two frames with VCOM at VCOM_DC
 * and sources at 0V on its own, which discharges the pixels. Because of that
 * there is no discharge phase in the tables. Measured, the refresh takes about
 * five frames more than the waveform, see UC8179_FRAME_RATE.
 *
 * Frame rate
 * ----------
 *
 * The same for the whole waveform, set by UC8179_PLL, see enum uc8179_pll.
 *
 * If the frame rate is changed all phase lengths have to be scaled to keep
 * the times. That is not enough though, on this controller a higher frame
 * rate also drives the pixels less, see UC8179_FRAME_RATE.
 *
 * Rules
 * -----
 *
 * - All waveforms have to be DC balanced. If we drive a pixel to white and
 *   back to black the time we drive it black must be the same as the time we
 *   drive it white. Otherwise charge builds up in the pixels and ghosts slowly
 *   appear when the display is left alone.
 *
 * - Because of that the partial and full refresh have to drive a pixel that
 *   changes for the same net number of frames, UC8179_DRIVE_FRAMES.
 *
 * - The drive time is a tradeoff between speed and ghosting. If it is too
 *   short the pixels do not switch completely.
 */

/*
 * Frame rate for all waveforms.
 */
#define UC8179_FRAME_RATE UC8179_PLL_50HZ

/*
 * Net number of frames a pixel that changes is driven for.
 *
 * Has to be even, the full refresh splits it into two phases.
 */
#define UC8179_DRIVE_FRAMES 10

_Static_assert(UC8179_DRIVE_FRAMES % 2 == 0, "UC8179_DRIVE_FRAMES has to be even");

/*
 * How long the full refresh shows the inverse image and how long it drives the
 * new image at the end.
 */
#define UC8179_ERASE_FRAMES 10

/* Number of groups used in the KW mode */
#define UC8179_LUT_GROUPS 7
#define UC8179_LUT_SIZE (6 * UC8179_LUT_GROUPS)

struct uc8179_lut {
	uint8_t lut_c[UC8179_LUT_SIZE];
	uint8_t lut_ww[UC8179_LUT_SIZE];
	uint8_t lut_kw[UC8179_LUT_SIZE];
	uint8_t lut_wk[UC8179_LUT_SIZE];
	uint8_t lut_kk[UC8179_LUT_SIZE];
};

/* Voltage for a single phase */
#define WF_GND 0 /* no drive */
#define WF_BLK 1 /* VDH, drives the pixel to black */
#define WF_WHT 2 /* VDL, drives the pixel to white */

/* Voltage byte for a group, one voltage for each of the four phases */
#define WF_VS(a, b, c, d) (((a) << 6) | ((b) << 4) | ((c) << 2) | (d))

/*
 * Flashing full refresh.
 *
 * In the table below N is the new color of the pixel and O is the opposite
 * one, D is DRIVE_FRAMES and E is ERASE_FRAMES:
 *
 *            group 0                group 1            group 2
 * frames    D/2  D/2   E    3      3    2    2    1     1    E
 *
 * unchanged  O    N    O    N      O    N    O    N     O    N    sum 0
 * changed    N    N    O    N      O    N    O    N     O    N    sum D
 *
 * - The first two phases are what makes the pixels that change end with net
 *   DRIVE_FRAMES, the same as in the partial refresh, so the two are balanced
 *   against each other. Pixels that do not change switch back and forth once
 *   there.
 *
 * - Then all pixels show the inverse image for E frames.
 *
 * - Then all pixels switch back and forth 3, 2 and 1 frames and end with E
 *   frames of the new image. Every O has a matching N, so this part does not
 *   change the sum.
 */
#define UC8179_FULL_G0_TIMING \
	UC8179_DRIVE_FRAMES / 2, UC8179_DRIVE_FRAMES / 2, UC8179_ERASE_FRAMES, 3, 1
#define UC8179_FULL_G1_TIMING 3, 2, 2, 1, 1
#define UC8179_FULL_G2_TIMING 1, UC8179_ERASE_FRAMES, 0, 0, 1

/* Voltages for the three groups and the timing */
#define UC8179_FULL_LUT(g0, g1, g2) \
	g0, UC8179_FULL_G0_TIMING, \
	g1, UC8179_FULL_G1_TIMING, \
	g2, UC8179_FULL_G2_TIMING

static const struct uc8179_lut uc8179_lut_full = {
	.lut_c  = {UC8179_FULL_LUT(WF_VS(WF_GND, WF_GND, WF_GND, WF_GND),
	                           WF_VS(WF_GND, WF_GND, WF_GND, WF_GND),
	                           WF_VS(WF_GND, WF_GND, WF_GND, WF_GND))},
	.lut_kk = {UC8179_FULL_LUT(WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK),
	                           WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK),
	                           WF_VS(WF_WHT, WF_BLK, WF_GND, WF_GND))},
	.lut_ww = {UC8179_FULL_LUT(WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT),
	                           WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT),
	                           WF_VS(WF_BLK, WF_WHT, WF_GND, WF_GND))},
	.lut_kw = {UC8179_FULL_LUT(WF_VS(WF_WHT, WF_WHT, WF_BLK, WF_WHT),
	                           WF_VS(WF_BLK, WF_WHT, WF_BLK, WF_WHT),
	                           WF_VS(WF_BLK, WF_WHT, WF_GND, WF_GND))},
	.lut_wk = {UC8179_FULL_LUT(WF_VS(WF_BLK, WF_BLK, WF_WHT, WF_BLK),
	                           WF_VS(WF_WHT, WF_BLK, WF_WHT, WF_BLK),
	                           WF_VS(WF_WHT, WF_BLK, WF_GND, WF_GND))},
};

/*
 * Fast non-flashing partial refresh.
 *
 * Only pixels that changed are driven, straight to the new color for
 * DRIVE_FRAMES. Pixels that did not change are left at GND.
 */
#define UC8179_PART_TIMING UC8179_DRIVE_FRAMES, 0, 0, 0, 1

static const struct uc8179_lut uc8179_lut_part = {
	.lut_c  = {WF_VS(WF_GND, WF_GND, WF_GND, WF_GND), UC8179_PART_TIMING},
	.lut_ww = {WF_VS(WF_GND, WF_GND, WF_GND, WF_GND), UC8179_PART_TIMING},
	.lut_kw = {WF_VS(WF_WHT, WF_GND, WF_GND, WF_GND), UC8179_PART_TIMING},
	.lut_wk = {WF_VS(WF_BLK, WF_GND, WF_GND, WF_GND), UC8179_PART_TIMING},
	.lut_kk = {WF_VS(WF_GND, WF_GND, WF_GND, WF_GND), UC8179_PART_TIMING},
};

#endif /* GP_DISPLAY_UC8179_LUTS_H */
