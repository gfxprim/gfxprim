// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023 Cyril Hrubis <metan@ucw.cz>
 */

/*
 * Constants for ssd1677, ssd1680, ssd1681
 *
 * These controllers mostly differ in maximal size of the display they can
 * drive.
 */

#ifndef GP_SSD16XX_H
#define GP_SSD16XX_H

#include <stdint.h>
#include <backends/gp_backend.h>

/*
 * Both SSD1677 and SSD1680 datasheets specify 20MHz maximum for SPI write.
 *
 * We run at twice that, which halves the time needed to send a frame and
 * seems to work reliably on the WaveShare 3.7 and WeAct 2.9.
 */
#define SSD16XX_SPI_SPEED_HZ 40000000

#define SSD1677_LUT_SIZE 105
#define SSD1680_LUT_SIZE 153

/* Booster soft start (SSD16XX_BSST) data size */
#define SSD1677_BSST_SIZE 5
#define SSD168X_BSST_SIZE 4

/*
 * SSD16XX e-ink driver constants
 */
enum ssd16xx_cmds {
	/*
	 * Driver output control
	 *
	 * First two bytes are last Y coordinate (H-1)
	 *
	 * Third byte sets gate order, default 0x00
	 *
	 * 0x01 - turn on inverse scanning H-1 ... 0
	 * 0x02 - enables even first, odd second
	 * 0x04 - swaps order or gates even first, odd second
	 */
	SSD16XX_DOC = 0x01,

	/*
	 * Gate driving voltage (VGH)
	 *
	 * 0x00 - 20V (default)
	 */
	SSD16XX_GDV = 0x03,

	/*
	 * Source driving voltage
	 *
	 * Three bytes VSH1, VSH2, VSL
	 */
	SSD16XX_SDV = 0x04,

	/*
	 * Booster soft start
	 */
	SSD16XX_BSST = 0x0c,

	/*
	 * Deep sleep mode
	 *
	 * 0x00 - normal mode
	 * 0x03 - deep sleep mode
	 *
	 * Hardware reset is required to exit the deep sleep mode.
	 */
	SSD16XX_DSLP = 0x10,

	/*
	 * Data entry mode
	 *
	 * How RAM address is updated on data write.
	 *
	 * x  x  x  x  x a2 a1 a0
	 *
	 * a2 = 1 increase Y first
	 * a2 = 0 increase X first
	 *
	 * a1 = 1 inc Y
	 * a1 = 0 dec Y
	 * a0 = 1 inc X
	 * a0 = 0 dec X
	 *
	 * The default is supposed to be 0x03 but the WeeAct 2.13 display has
	 * inverted Y after soft reset. Doh.
	 */
	SSD16XX_DEM = 0x11,

	/*
	 * Software reset
	 *
	 * Sleep for 10ms after reset.
	 */
	SSD16XX_SW_RESET = 0x12,

	/*
	 * Temperature control.
	 *
	 * 0x48 = external
	 * 0x80 = internal
	 */
	SSD16XX_TEMP_CTRL = 0x18,

	/*
	 * Activate update sequence.
	 *
	 * This command triggers the display refresh.
	 *
	 * The busy signal is high during the update.
	 */
	SSD16XX_DISP_UPDT = 0x20,

	/*
	 * Display update control 1
	 */
	SSD16XX_UPDT_CTRL1 = 0x21,

	/*
	 * Display update control 2
	 *
	 * 0x80 enable clock
	 * 0x40 enable analog
	 * 0x20 read temp
	 * 0x10 load lut mode1
	 * 0x10 | 0x08 load lut mode2
	 * 0x01 disable clock
	 * 0x02 disable analog
	 * 0x04 display mode1
	 * 0x04 | 0x08 display mode2
	 */
	SSD16XX_UPDT_CTRL2 = 0x22,

	/*
	 * Start write B/W RAM.
	 */
	SSD16XX_WRITE_BW_RAM = 0x24,
	SSD16XX_WRITE_RED_RAM = 0x26,


	/*
	 * Write LUT table.
	 *
	 * ssd1677 - 105 bytes
	 * ssd1680 - 153 bytes
	 */
	SSD16XX_WRITE_LUT = 0x32,

	/*
	 * VCOM DC level
	 *
	 * If wrong all pixels are driven with a DC offset.
	 */
	SSD16XX_VCOM = 0x2c,

	/*
	 * Write Register for Display Option
	 */
	SSD16XX_WRDO = 0x37,

	/*
	 * Border waveform control
	 *
	 * How should the border be update if at all.
	 *
	 * Default 0xc0 - HiZ (does not update border)
	 */
	SSD16XX_BWC = 0x3c,

	/*
	 * End option (EOPT)
	 *
	 * 0x22 normal
	 * 0x07 keep source output level until power off
	 */
	SSD16XX_EOPT = 0x3f,

	/*
	 * Set X RAM start/end
	 *
	 * Defines display width.
	 *
	 * Default 0x000 - 0x3bf
	 */
	SSD16XX_XRAM_RANGE = 0x44,

	/*
	 * Set X RAM start/end
	 *
	 * Defines display height.
	 *
	 * Default 0x000 - 0x2a7
	 */
	SSD16XX_YRAM_RANGE = 0x45,

	/*
	 * Set X RAM address counter initial value.
	 */
	SSD16XX_XRAM_ADDR = 0x4e,

	/*
	 * Set Y RAM address counter initial value.
	 */
	SSD16XX_YRAM_ADDR = 0x4f,
};

enum ssd16xx_updt_ctrl2 {
	SSD16XX_UPDT_EN_CLK = 0x80,
	SSD16XX_UPDT_EN_ANALOG = 0x40,
	SSD16XX_UPDT_READ_TEMP = 0x20,
	SSD16XX_UPDT_DIS_CLK = 0x01,
	SSD16XX_UPDT_DIS_ANALOG = 0x02,
	/* Loads LUT from OTP */
	SSD16XX_UPDT_LOAD_LUT = 0x10,
	/* Display image on the display */
	SSD16XX_UPDT_DISPLAY = 0x04,
	/* Sets MODE2 for DISPLAY and LOAD_LUT */
	SSD16XX_UPDT_MODE2 = 0x08,
};

/*
 * Controllers supported by the driver.
 */
enum ssd16xx_chip_id {
	SSD1677,
	SSD1680,
};

/*
 * Which of the struct ssd16xx_power values are written on init.
 *
 * Values that are not set stay at what the OTP load set. Flags are needed
 * because zero is a valid value, e.g. VGH 0x00 is 20V.
 */
enum ssd16xx_power_flags {
	/* SSD16XX_GDV */
	SSD16XX_SET_VGH = 0x01,
	/* SSD16XX_SDV */
	SSD16XX_SET_VSRC = 0x02,
	/* SSD16XX_VCOM */
	SSD16XX_SET_VCOM = 0x04,
	/* SSD16XX_BSST, the number of bytes depends on the chip */
	SSD16XX_SET_BSST = 0x08,
};

/*
 * Voltages and other analog settings, raw register values.
 */
struct ssd16xx_power {
	uint8_t flags;
	uint8_t vgh;
	uint8_t vsh1;
	uint8_t vsh2;
	uint8_t vsl;
	uint8_t vcom;
	uint8_t bsst[5];
};

/*
 * A waveform, loaded into the controller before a refresh.
 */
struct ssd16xx_wf {
	/* The LUT in the chip format, see gp_display_ssd16xx_luts.h */
	const uint8_t *lut;
	/* SSD16XX_BWC value, how the border is driven by this waveform */
	uint8_t border;
};

/*
 * Waveforms for a display.
 *
 * The same waveforms can be used for several displays.
 */
struct ssd16xx_waveforms {
	struct ssd16xx_wf full;
	struct ssd16xx_wf part;
	/*
	 * SSD16XX_EOPT value, SSD168x only, written after the OTP load which
	 * sets it as well.
	 */
	uint8_t eopt;
};

/*
 * Display description.
 *
 * Everything that depends on the display rather than on the controller.
 */
struct ssd16xx_panel {
	enum ssd16xx_chip_id chip;
	uint16_t w;
	uint16_t h;
	int dpi;
	struct ssd16xx_power pwr;
	const struct ssd16xx_waveforms *wf;
};

/*
 * Initializes a display.
 *
 * @conn_id A connection name, see gp_display_conn.h.
 * @panel A display description.
 *
 * @return A backend or NULL on failure.
 */
gp_backend *gp_ssd16xx_init(const char *conn_id, const struct ssd16xx_panel *panel);

#endif /* GP_SSD16XX_H */
