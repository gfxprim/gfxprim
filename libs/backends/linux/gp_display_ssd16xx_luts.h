// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2026 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Waveform macros common to SSD1677 and SSD1680.
 */

#ifndef GP_DISPLAY_SSD16XX_LUTS_H
#define GP_DISPLAY_SSD16XX_LUTS_H

#include <stdint.h>

/*
 * Waveforms
 * =========
 *
 * A waveform tells the controller what voltage to put on a pixel in each
 * frame of the refresh.
 *
 * SSD1677 and SSD1680 use the same model but the layout of the LUT register
 * differs, see gp_display_ssd1677_luts.h and gp_display_ssd1680_luts.h.
 *
 * The tables are built from macros so that the voltages and timing can be
 * read without decoding the register bytes.
 *
 * Groups and phases
 * -----------------
 *
 * The refresh is a sequence of groups, group 0 first. Each group is split into
 * four phases A, B, C and D that run in this order:
 *
 *               group 0                          group 1
 *   +--------+--------+--------+--------+ +--------+--------+-----
 *   |   A    |   B    |   C    |   D    | |   A    |   B    | ...
 *   +--------+--------+--------+--------+ +--------+--------+-----
 *    TP[0A]   TP[0B]   TP[0C]   TP[0D]     TP[1A]   TP[1B]
 *
 * TP[nX] is the length of the phase X of the group n in frames, it comes from
 * the timing part of the LUT. There is one timing row per group and it is
 * shared by all pixels, so all pixels go through the phases together, frame
 * by frame. A phase with zero length is skipped and a group with all four
 * phases zero ends the waveform.
 *
 * The groups can be repeated, we do not use that, the repeat counts are set to
 * zero, which means run once.
 *
 * On SSD1677 all four phases are equal. On SSD168x the phases A and B share a
 * repeat count and C and D share another one, so a pair of phases can be
 * repeated, e.g. to alternate black and white several times. We set these to
 * zero as well, so the phases behave the same on both chips.
 *
 * Voltages
 * --------
 *
 * What differs between pixels is the voltage they get in each phase. There
 * are four voltage rows, LUT0 to LUT3, and each pixel uses one of them for the
 * whole refresh. The row is selected by the pixel value in the RED RAM (old
 * frame) and in the BW RAM (new frame):
 *
 * LUT0 black -> black
 * LUT1 black -> white
 * LUT2 white -> black
 * LUT3 white -> white
 *
 * This works only in display mode 2 and only if the RED RAM has the frame that
 * is on the display, see ssd16xx_repaint_finish() in gp_display_ssd16xx.c.
 *
 * Each row has one byte per group. The byte has two bits for each of the four
 * phases of the group, phase A is in the two topmost bits:
 *
 *   bit  7 6   5 4   3 2   1 0
 *         A     B     C     D
 *
 * 00 - VSS  (no drive)
 * 01 - VSH1 (drives the pixel to black)
 * 10 - VSL  (drives the pixel to white)
 * 11 - VSH2 (unused)
 *
 * So the voltage a pixel gets during the phase X of the group n is the two
 * bits for X in the byte n of the row selected by its old and new value, and
 * it gets it for TP[nX] frames.
 *
 * Example, the partial refresh, a single group:
 *
 *                group 0
 *              A    B    C    D
 *   frames    30    1    0    0
 *
 *   LUT0     VSS  VSS  VSS  VSS
 *   LUT1     VSL  VSS  VSS  VSS
 *   LUT2     VSH1 VSS  VSS  VSS
 *   LUT3     VSS  VSS  VSS  VSS
 *
 * During the phase A, 30 frames, pixels that go from black to white get VSL,
 * pixels that go from white to black get VSH1 and pixels that do not change
 * get VSS. Then the phase B puts VSS on all pixels for one frame, which
 * discharges them. Phases C and D are skipped and group 1 has all phases zero,
 * which ends the waveform.
 *
 * Since the timing is shared, two phases with the same voltage in all rows
 * act as one longer phase, e.g. 15 frames in C and 15 in D of a row that has
 * the same voltage in both is the same as 30 frames in C. Phases are needed
 * only where the voltage changes in at least one row.
 *
 * That is what the phases are for. A row is not one voltage for the whole
 * refresh, it is a sequence of up to 10 x 4 voltages, the timing gives the
 * length of each of them:
 *
 *              group 0                   group 1               group 2
 *          A     B     C     D       A     B     C     D       A
 *   LUT0  v0A   v0B   v0C   v0D     v1A   v1B   v1C   v1D     v2A ...
 *   time  t0A   t0B   t0C   t0D     t1A   t1B   t1C   t1D     t2A ...
 *
 * The phases let the rows change voltage at different moments within a group.
 * The full refresh uses that in the group 0:
 *
 *   phase  frames   LUT0 B->B   LUT1 B->W   LUT2 W->B   LUT3 W->W
 *     A       0         -           -           -           -
 *     B       3       white        VSS         VSS        black
 *     C       5       white       black       white       black
 *     D      10       white       black       white       black
 *
 * In the phase B only the pixels that do not change are driven, in C and D all
 * of them. That is how the pixels that do not change get 18 frames of erase
 * while the pixels that change get 15, which is needed for the DC balance.
 * With a single voltage per group that would need one more group.
 *
 * The controllers have a fifth row, LUT4, for VCOM, with the same timing. We
 * keep VCOM at DCVCOM (set once in the display int), i.e. the row is all
 * zeroes. VCOM has to be balanced properly so that pixels that does not
 * change are not pulled towards white or black during partial refresh.
 *
 * Frame rate
 * ----------
 *
 * 4 bits per group, we use the same value for all groups.
 *
 * The SSD1677 datasheet does not describe the values. Measured on the
 * WaveShare 3.7 display the frame rate seems to be 25Hz * value. The SSD1680
 * datasheet says the values are 0 to 7 for 25Hz to 200Hz.
 *
 * 2 - 19.9ms per frame (50Hz)
 * 3 - 13.3ms per frame (75Hz)
 * 7 - around 6ms per frame (175Hz), estimated from the refresh rate with 13
 *     and 34 frames
 *
 * The upper four bits of a frame rate byte are for the even group, the lower
 * four bits for the odd group. The values for groups that are not used do not
 * matter.
 *
 * What moves the pigment is the time the pixel is driven for, not the number
 * of frames. If the frame rate is changed all phase lengths have to be scaled
 * to keep the times.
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
 *   changes for the same net time, i.e. both have to have the same frame rate
 *   and the same number of net frames. A pixel can be changed by any mix of
 *   partial and full refreshes, if the net drive differs, every change by one
 *   kind of refresh followed by a change back by the other leaves the
 *   difference in the pixel. For SSD1677 this is SSD1677_DRIVE_FRAMES, which
 *   both tables are built from.
 *
 * - The drive time is a tradeoff between speed and ghosting. On the WaveShare
 *   3.7 with 100ms (5 frames at 50Hz) or less the pixels do not switch
 *   completely, e.g. pixels turned white stay light gray. 140ms (7 frames at
 *   50Hz) is reasonably clean, 160ms to 170ms (12 frames at 75Hz or 30
 *   frames at 175Hz) looks the best.
 *
 * - Waveforms end with a frame or two of VSS to discharge the pixels. The time
 *   matters here as well, running the discharge frame at a higher frame rate
 *   than the rest of the waveform makes the ghosting worse. A second frame of
 *   discharge reduces the ghosting, but it does not make up for a shorter
 *   drive.
 */

/* Voltage for a single phase */
#define WF_VSS 0 /* no drive */
#define WF_BLK 1 /* VSH1, drives the pixel to black */
#define WF_WHT 2 /* VSL, drives the pixel to white */

/*
 * Voltage byte for a group, one voltage for each of the phases A, B, C, D.
 *
 * The tables use this directly so that it is obvious which voltage is used in
 * which phase.
 */
#define WF_VS(a, b, c, d) (((a) << 6) | ((b) << 4) | ((c) << 2) | (d))

/* Frame rate byte, two groups per byte, the same value for both */
#define WF_FR(val) (((val) << 4) | (val))

/*
 * Border waveform control (SSD16XX_BWC) values.
 *
 * The full refresh drives the border with the W -> W waveform (LUT3), which
 * is balanced and ends white. The partial refresh leaves the border floating,
 * it's not driven at all. A fixed level makes the border dark, driving it with
 * the B -> W waveform in the partial refresh is not balanced and the border
 * turns dark once analog is turned off.
 *
 * Measured on WeAct 2.9, WeAct 2.13 (SSD1680) and WaveShare 3.7 (SSD1677).
 */
#define WF_BORDER_FULL 0x03
#define WF_BORDER_PART 0xc0

#endif /* GP_DISPLAY_SSD16XX_LUTS_H */
