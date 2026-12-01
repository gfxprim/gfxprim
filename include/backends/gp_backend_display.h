// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2023-2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_display.h
 * @brief Hardware displays.
 *
 * Hardware display backends support various displays connected to hardware
 * GPIO e.g. SPI e-ink RPi Hat. These displays are coupled with Linux input
 * driver so that you can get a computer with a keyboard, mouse and display
 * just by connecting display to GPIOs as well as USB keyboard and/or mouse.
 *
 * In order to start an application with a hardware display backend
 * display:$display_name string has to be passed to the display init function.
 * This is usually done on a commandline by passing the -b option.
 *
 * E-ink displays do a flashing full refresh once the display was idle for a
 * while after a partial refresh. The idle time defaults to 5 seconds and can
 * be set to 1 to 10 seconds by appending the idle ms option, e.g.
 * display:WeAct-2.9:idle=3000.
 *
 * @attention In order to run display backends as a regular user the user has
 *            to be in the right groups that is gpio and for SPI displays spi
 *            group as well.
 *
 * SPI displays need spidev userspace SPI driver and a few GPIOs for additional
 * signaling. The default RPi GPIO mapping is compatible with WaveShare e-ink
 * display hats.
 *
 * @attention SPI displays require spidev (userspace SPI interface) driver
 *            that is bind to the hardware SPI driver. On RPi this is done by
 *            raspi-config where you enable SPI and reboot. After the reboot
 *            the /dev/spidev0.0 should be available.
 *
 * RPi GPIO Map
 *
 * | Display  | GPIO | Display SPI | GPIO |
 * |----------|------|-------------|------|
 * |  Reset   |  17  |     MOSI    |  10  |
 * | Data/Cmd |  25  |     MISO    |   9  |
 * |  Power   |  18  |     SCLK    |  11  |
 * |  Bussy   |  24  |     CS0     |   8  |
 */
#ifndef BACKENDS_GP_DISPLAY_H
#define BACKENDS_GP_DISPLAY_H

#include <backends/gp_backend.h>

/** @brief Supported displays */
enum gp_backend_display_model_ids {
	/**
	 * @brief WaveShare RPi e-ink HAT 1BPP grayscale 800x480
	 *
	 * Chip GD7965 aka UC8179c
	 */
	GP_WAVESHARE_7_5_V2,
	/**
	 * @brief WaveShare RPi e-ink HAT 1BPP/4BPP grayscale 280x480
	 *
	 * Chip SSD1677
	 */
	GP_WAVESHARE_3_7,
	/**
	 * @brief WeeAct 2.13 inch BW display
	 *
	 * 250x122
	 *
	 * Chip SSD1680
	 */
	GP_WEACT_2_13_BW,
	/**
	 * @brief WeeAct 2.9 inch BW display
	 *
	 * 296x128
	 *
	 * Chip SSD1680
	 */
	GP_WEACT_2_9_BW,
	/**
	 * @brief An 128 x 64 BW LCD display.
	 *
	 * 1BPP Grayscale 58.5x46.5mm SPI LCD display.
	 *
	 * Chip ST7565
	 */
	GP_GMG12864,

	/**
	 * @brief A 256x128 LCD display 1bpp mode
	 *
	 * Chip ST75256
	 */
	GP_JLX256128_1,
	/**
	 * @brief A 256x128 LCD display 2bpp mode
	 *
	 * Chip ST75256
	 */
	GP_JLX256128_2,

	/**
	 * @brief A 256x160 LCD display 1bpp mode
	 *
	 * Chip ST75256
	 */
	GP_JLX256160_1,
	/**
	 * @brief A 256x160 LCD display 2bpp mode
	 *
	 * Chip ST75256
	 */
	GP_JLX256160_2,


	/**
	 * @brief 170x320 1.9 TFT LCD.
	 *
	 * The display has inverse colors!
	 *
	 * Chip ST7789
	 */
	GP_ST7789_1_9,

	/**
	 * @brief 240x320 2.0 TFT LCD.
	 *
	 * The display has inverse colors!
	 *
	 * Chip ST7789
	 */
	GP_GMT020_02,

	/**
	 * @brief 240x320 2.8 TFT LCD.
	 *
	 * Chip ST7789
	 */
	GP_ST7789_2_8,

	/**
	 * @brief 320x480 3.5 TFT LCD.
	 *
	 * Chip ST7796
	 */
	GP_ST7796_3_5,

	/**
	 * @brief 128x160 1.8 TFT LCD.
	 *
	 * Chip ST7735
	 */
	GP_ST7735_1_8,
};

/** @brief A display type. */
enum gp_backend_display_type {
	/** @brief An e-ink display. */
	GP_DISPLAY_EINK,
	/** @brief A grayscale or monochrome LCD display. */
	GP_DISPLAY_LCD_GRAY,
	/** @brief A color LCD display. */
	GP_DISPLAY_LCD_RGB,
};

/** @brief A display model description.  */
struct gp_backend_display_model {
	/** @brief A human readable display name used as id. */
	const char *name;
	/** @brief A display description. */
	const char *desc;
	/** @brief A display type. */
	enum gp_backend_display_type type;
};

/**
 * @brief NULL-terminated array of display model names indexed by
 *        enum #gp_backend_display_model_ids.
 */
extern const struct gp_backend_display_model gp_backend_display_models[];

/**
 * @brief Options to be passed down to the display driver.
 */
struct gp_backend_display_opts {
	/**
	 * @brief E-ink idle full refresh timeout. Ignored on non e-ink drivers.
	 */
	unsigned int idle_ms;
	/**
	 * @brief Describes display coonection mapping.
	 *
	 * E.g. rpi-1 maps the SPI bus to /dev/spidev0.0 and GPIOs to be
	 * compatible with most RPi display shileds.
	 *
	 * Passing NULL defaults to "rpi-1".
	 */
	const char *conn;

	/**
	 * @brief Display model.
	 */
	enum gp_backend_display_model_ids model;
};

/**
 * @brief Initializes a hardware display.
 *
 * @warning Using wrong display model or connecting it wrongly can damage your
 *          hardware!
 *
 * The backend uses Linux input devices for keyboard and mouse support.
 *
 * @param conn A connection mapping name pass "help" for a list.
 * @param model A display model.
 *
 * @return An initialized backend.
 */
gp_backend *gp_backend_display_init(const struct gp_backend_display_opts *opts);

/**
 * @brief Initializes a display from the display init string after the display: prefix.
 *
 * The string looks like [conn=connection:]display_model[:option...].
 *
 * @warning Using wrong display model or connecting it wrongly can damage your
 *          hardware!
 *
 * @params The backend init string without the "display:" prefix. The string is
 *         modified while parsed. Passing help instead of the model or the
 *         connection prints a list.
 * @retrun A display backend or in a case of a failure NULL.
 */
gp_backend *gp_backend_display_init_params(char *params);


#endif /* BACKENDS_GP_DISPLAY_H */
