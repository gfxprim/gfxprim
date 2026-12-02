// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * There are a few rebranded driver chips that are mostly the same:
 *
 * UC8179: https://www.buydisplay.com/download/ic/UC8179.pdf
 * GD7965: https://www.waveshare.net/datasheet/EK_PDF/EK79655.pdf
 *
 * This chip is used in these displays:
 *
 * https://www.waveshare.com/w/upload/6/60/7.5inch_e-Paper_V2_Specification.pdf
 */

#ifndef GP_DISPLAY_UC8179_H
#define GP_DISPLAY_UC8179_H

/*
 * The datasheet specifies 10MHz maximum for SPI write.
 *
 * We run at twice that, which halves the time needed to send a frame and
 * works reliably on the WaveShare 7.5 V2.
 */
#define UC8179_SPI_SPEED_HZ 21000000

enum uc8179_psr {
	/* Use LUT from register instead of OTP */
	UC8179_PSR_LUT_REG = 0x20,
	/* B/W mode (KW) instead of B/W/R (KWR) */
	UC8179_PSR_KW = 0x10,
	/* Gate scan direction scans up instead of down */
	UC8179_PSR_UD = 0x08,
	/* Source shift direction shift right instead of left */
	UC8179_PSR_SHL = 0x04,
	/* Turn on booster switch */
	UC8179_PSR_SHD_N = 0x02,
	/* Turn off soft reset */
	UC8179_PSR_RST_N = 0x01,
};

/*
 * Frame rates for UC8179_PLL.
 */
enum uc8179_pll {
	UC8179_PLL_5HZ = 0x00,
	UC8179_PLL_10HZ = 0x01,
	UC8179_PLL_15HZ = 0x02,
	UC8179_PLL_20HZ = 0x03,
	UC8179_PLL_30HZ = 0x04,
	UC8179_PLL_40HZ = 0x05,
	UC8179_PLL_50HZ = 0x06,
	UC8179_PLL_60HZ = 0x07,
	UC8179_PLL_70HZ = 0x08,
	UC8179_PLL_80HZ = 0x09,
	UC8179_PLL_90HZ = 0x0a,
	UC8179_PLL_100HZ = 0x0b,
	UC8179_PLL_110HZ = 0x0c,
	UC8179_PLL_130HZ = 0x0d,
	UC8179_PLL_150HZ = 0x0e,
	UC8179_PLL_200HZ = 0x0f,
};

/*
 * First byte of UC8179_CDI.
 */
enum uc8179_cdi {
	/* Border output is Hi-Z */
	UC8179_CDI_BDZ = 0x80,
	/* Copy NEW RAM to OLD RAM after display refresh */
	UC8179_CDI_N2OCP = 0x08,
	/*
	 * KW mode with NEW/OLD data, 1 is white and 0 is black.
	 *
	 * NEW OLD
	 *  0   0   LUTKK
	 *  0   1   LUTWK
	 *  1   0   LUTKW
	 *  1   1   LUTWW
	 */
	UC8179_CDI_DDX_NEW_OLD = 0x01,
	/*
	 * KW mode without NEW/OLD data, 1 is white and 0 is black.
	 *
	 * The OLD RAM is ignored, all pixels are driven on each refresh.
	 *
	 * NEW
	 *  0   LUTWK
	 *  1   LUTKW
	 */
	UC8179_CDI_DDX_NEW = 0x03,
};

/*
 * UC8179 e-ink driver constants
 */
enum uc8179_cmds {
	/* Panel settings */
	UC8179_PSR = 0x00,
	/*
	 * Power settings
	 *
	 * Five bytes:
	 *
	 * 0x07 - internal DC/DC for gate and source voltages
	 * 0x17 - VGH 20V, VGL -20V
	 * VDH  - 0x3a 14V (default), 0x3f 15V, 200mV steps
	 * VDL  - 0x3a -14V (default), 0x3f -15V, 200mV steps
	 * VDHR - 0x03 3V (default)
	 */
	UC8179_PWR = 0x01,
	/* High voltage boosters, controllers, regulators, temperature sensor, power off */
	UC8179_POF = 0x02,
	/* Power off sequence setting */
	UC8179_PFS = 0x03,
	/*
	 * High voltage boosters, controllers, regulators, temperature sensor, power on
	 *
	 * May damage display if it's kept on for a long time!
	 */
	UC8179_PON = 0x04,

	/* Booster soft start */
	UC8179_BSST = 0x06,

	/*
	 * Deep sleep mode, can be waken up by reset
	 *
	 * Has to be followed by a check code 0xa5 otherwise it's ignored.
	 */
	UC8179_DSLP = 0x07,

	/*
	 * Data start transmission 1
	 *
	 * In B&W mode writes OLD data
	 * IN B&W&R mode writes B&W data
	 */
	UC8179_DTM1 = 0x10,

	/* Display refresh */
	UC8179_DRF = 0x12,

	/*
	 * Data start transmission 2
	 *
	 * In B&W mode writes NEW data
	 * IN B&W&R mode writes RED data
	 */
	UC8179_DTM2 = 0x13,

	/* Dual SPI */
	UC8179_DUSPI = 0x15,

	/* VCOM LUT */
	UC8179_LUTC = 0x20,
	/* Waveform LUTs */
	UC8179_LUTWW = 0x21,
	UC8179_LUTKW = 0x22,
	UC8179_LUTWK = 0x23,
	UC8179_LUTKK = 0x24,
	UC8179_LUTBD = 0x25,
	UC8179_LUTR1 = 0x26,
	UC8179_LUTR2 = 0x27,

	/* Frame rate, see enum uc8179_pll */
	UC8179_PLL = 0x30,

	/* VCOM and data interval settings, see enum uc8179_cdi */
	UC8179_CDI = 0x50,

	/* TCON settings */
	UC8179_TCON = 0x60,

	/* Set display resolution */
	UC8179_TRES = 0x61,

	/* Gate source start settings */
	UC8179_GSST = 0x65,

	/*
	 * VCOM_DC voltage
	 *
	 * -0.1V - 0.05V * value, 0x00 -0.1V (default), 0x24 -1.9V
	 *
	 * When waveforms from OTP are used this is loaded from OTP as well.
	 */
	UC8179_VDCS = 0x82,

	/*
	 * Sets partial window
	 *
	 * 10 bit integers are send as:
	 *
	 * b0 - - - - - - 9 8
	 * b1 7 6 5 4 3 2 1 0
	 *
	 * Horizontal start & 0x03
	 * Horizontal end   | 0x03
	 *
	 * Vertical start
	 * Vertical end
	 *
	 * Followed by one byte, 0x01 scans gates both inside and outside of
	 * the window (default), 0x00 only inside.
	 */
	UC8179_PTL = 0x90,
	/* Enter partial mode */
	UC8179_PTIN = 0x91,
	/* Exit partial mode */
	UC8179_PTOUT = 0x92,
};

#endif /* GP_DISPLAY_UC8179_H */
