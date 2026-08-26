// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2009-2010 Jiri "BlueBear" Dluhos
 *                         <jiri.bluebear.dluhos@gmail.com>
 *
 * Copyright (C) 2009-2026 Cyril Hrubis <metan@ucw.cz>
 *
 * Copyright (C) 2011      Tomas Gavenciak <gavento@ucw.cz>
 */

/**
 * @file gp_pixel.h
 * @brief A pixel description.
 */

#ifndef CORE_GP_PIXEL_H
#define CORE_GP_PIXEL_H

#include <stdint.h>
#include <stdbool.h>

#include <core/gp_types.h>
#include <core/gp_common.h>

#define GP_PIXEL_BITS (sizeof(gp_pixel) * 8)

#include <core/gp_pixel.gen.h>
#include <core/gp_pixel_channel.gen.h>
#include <core/gp_pixel_alias.h>
#include <core/gp_get_set_bits.h>

/**
 * @brief Description of one pixel channel.
 */
typedef struct gp_pixel_channel {
	/**
	 * @brief Pixel channel name.
	 *
	 * Pixel channel name is single letter long.
	 *
	 * The common channel names are:
	 *
	 *  R, G, B     - RGB as usual
	 *  C, M, Y, K  - CMYK
	 *  V           - value, for grayscale
	 *  A           - opacity (0=transparent)
	 *  P           - palette (index)
	 */
	char name[2];
	/** @brief Channel offset in pixel in bits. */
	uint8_t offset;
	/** @brief Channel size in pixel in bits */
	uint8_t size;
	/**
	 * @brief Channel size after linearized with a gamma lookup table.
	 *
	 * If size == lin_size the channel is always linear.
	 */
	uint8_t lin_size;
} gp_pixel_channel;

/**
 * @brief Pixel type flags for various pixel properties.
 */
typedef enum gp_pixel_flags {
	/** @brief Pixel has an alpha channel */
	GP_PIXEL_HAS_ALPHA = 0x10,
	/** @brief Pixel has RGB channels */
	GP_PIXEL_IS_RGB = 0x01,
	/** @brief Pixel is RGB with alpha channel. */
	GP_PIXEL_IS_RGB_ALPHA = GP_PIXEL_IS_RGB | GP_PIXEL_HAS_ALPHA,
	/** @brief Pixel is palette */
	GP_PIXEL_IS_PALETTE = 0x02,
	/** @brief Pixel has CMYK channels */
	GP_PIXEL_IS_CMYK = 0x03,
	/** @brief Pixel is grayscale */
	GP_PIXEL_IS_GRAY = 0x04,
	/** @brief Pixel is grayscale with alpha channel. */
	GP_PIXEL_IS_GRAY_ALPHA = GP_PIXEL_IS_GRAY | GP_PIXEL_HAS_ALPHA,
} gp_pixel_flags;

/**
 * @brief A description of a gp_pixel_type
 * Assumes name with at most 15 chars
 */
struct gp_pixel_type_desc {
	/** @brief An id of the pixel type */
	gp_pixel_type type;
	/** @brief A name e.g. xRGB8888 */
	const char name[16];
	/** @brief A pixel size in bits */
	uint8_t size;
	/** @brief A pixel packing */
	uint8_t pack;
	/** @brief A number of channels */
	uint8_t numchannels;
	/** @brief Bitwise or of gp_pixel_flags */
	gp_pixel_flags flags;
	/** @brief String describing the bit-representaton (as in "RRRRRGGGGGGBBBBB")*/
	const char bitmap[GP_PIXEL_BITS + 1];
	/** @brief An individual channel descriptions */
	const gp_pixel_channel channels[GP_PIXEL_CHANS_MAX];
};

/**
 * @brief Array with description for all pixel types.
 */
extern const gp_pixel_type_desc gp_pixel_types[GP_PIXEL_MAX];

/**
 * @brief An alpha channel mask for each pixel type.
 *
 * Zero for a pixel type that has no alpha channel, bitmask for pixels with
 * alpha.
 */
extern const gp_pixel gp_pixel_alpha_masks[GP_PIXEL_MAX];

#define GP_VALID_PIXELTYPE(type) (((type) > 0) && ((type) < GP_PIXEL_MAX))

#define GP_CHECK_VALID_PIXELTYPE(type) \
	GP_CHECK(GP_VALID_PIXELTYPE(type), "Invalid pixel type %d", (type))

/**
 * @brief Looks up a channel by a name.
 *
 * @param pixel_desc A pixel description.
 * @param chan_name A channel name.
 * @return A pixel channel or NULL when not present.
 */
static inline const gp_pixel_channel *
gp_pixel_desc_channel_by_name(const gp_pixel_type_desc *pixel_desc, char chan_name)
{
	for (uint8_t i = 0; i < pixel_desc->numchannels; i++) {
		if (pixel_desc->channels[i].name[0] == chan_name)
			return &pixel_desc->channels[i];
	}

	return NULL;
}

/**
 * @brief Looks up a channel in pixel by a name and returns its size.
 *
 * @param pixel_desc A pixel description.
 * @param chan_name A channel name, e.g. 'R' for red.
 * @return A pixel channel size or 0 if channel is not present.
 */
static inline uint8_t
gp_pixel_desc_channel_size(const gp_pixel_type_desc *pixel_desc, char chan_name)
{
	const gp_pixel_channel *chan = gp_pixel_desc_channel_by_name(pixel_desc, chan_name);

	if (chan)
		return chan->size;

	return 0;
}

/**
 * @brief Checks if pixel description has alpha channel.
 *
 * @param pixel_desc A pixel description.
 * @return True if description has alpha chanel, false otherwise.
 */
static inline bool
gp_pixel_desc_has_alpha(const gp_pixel_type_desc *pixel_desc)
{
	if (pixel_desc->flags & GP_PIXEL_HAS_ALPHA)
		return true;

	return false;
}

/**
 * @brief Returns pixel type from pixel description.
 *
 * @param pixel_desc A pixel description.
 * @return A pixel_type.
 */
static inline gp_pixel_type
gp_pixel_desc_pixel_type(const gp_pixel_type_desc *pixel_desc)
{
	return pixel_desc->type;
}

/*
 * Convert pixel type to name.
 */
static inline const char *gp_pixel_type_name(gp_pixel_type type)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_types[type].name;
}

/*
 * Returns number of bits per pixel.
 */
static inline uint32_t gp_pixel_size(gp_pixel_type type)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_types[type].size;
}

/**
 * @brief Returns a pixel type description for a pixel type enum.
 *
 * @param type A pixel type.
 * @return A pixel type description structure.
 */
static inline const gp_pixel_type_desc *gp_pixel_desc(gp_pixel_type type)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return &gp_pixel_types[type];
}

/**
 * @brief Returns an alpha channel mask for a pixel type.
 *
 * @param type A pixel type.
 * @return A mask of the alpha channel bits, zero for a pixel type that has no
 *         alpha channel.
 */
static inline gp_pixel gp_pixel_alpha_mask(gp_pixel_type type)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_alpha_masks[type];
}

/**
 * @brief Returns a numbers of pixel channels.
 *
 * @param type A pixel type.
 * @return A number of pixel channels.
 */
static inline unsigned int gp_pixel_channel_count(gp_pixel_type type)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_types[type].numchannels;
}

/**
 * @brief Returns number of bits for a pixel channel.
 *
 * @param type A pixel type.
 * @param channel A channel index.
 * @return Number of bits the channel uses.
 */
static inline uint8_t gp_pixel_channel_bits(gp_pixel_type type, uint8_t channel)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_types[type].channels[channel].size;
}

/**
 * @brief Returns number of bits for a linearized pixel channel.
 *
 * @param type A pixel type.
 * @param channel A channel index.
 * @return Number of bits the channel uses after linearized with a gamma function.
 */
static inline uint8_t gp_pixel_channel_lin_bits(gp_pixel_type type, uint8_t channel)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_types[type].channels[channel].lin_size;
}

/**
 * @brief Returns number of bits for a pixel channel.
 *
 * @param type A pixel type.
 * @param channel A channel index.
 * @return Number of bits the channel uses.
 */
static inline const char *gp_pixel_channel_name(gp_pixel_type type,
                                                uint8_t channel)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_types[type].channels[channel].name;
}

/**
 * @brief Returns true if pixel channel is alpha channel.
 *
 * @param type A pixel type.
 * @param channel A channel index.
 * @return True if channel is alpha channel.
 */
static inline int gp_pixel_channel_is_alpha(gp_pixel_type type,
                                            uint8_t channel)
{
	GP_CHECK_VALID_PIXELTYPE(type);
	return gp_pixel_types[type].channels[channel].name[0] == 'A';
}

/*
 * Print a human-readable representation of a pixel value to a string.
 * Arguments as for snprintf().
 */
void gp_pixel_snprint(char *buf, size_t len, gp_pixel pixel, gp_pixel_type type);

/*
 * Prints human-readable representation of pixel value into the stdout.
 */
void gp_pixel_print(gp_pixel pixel, gp_pixel_type type);

/*
 * Returns pixel type for passed human-readable name (e.g. RGB888).
 */
gp_pixel_type gp_pixel_type_by_name(const char *name);

/**
 * @brief Matches a RGB pixel type againts known pixel types.
 *
 * This is the same as gp_pixel_rgb_lookup() but with masks instead of sizes
 * and offsets.
 *
 * @param rmask A mask for the red channel.
 * @param gmask A mask for the green channel.
 * @param bmask A mask for the blue channel.
 * @param amask A mask for the alpha channel, if set to zero the pixel does not
 *              have alpha channel.
 * @param bits_per_pixel The size of the pixel in bits.
 *
 * @return Either valid #gp_pixel_type or GP_PIXEL_UNKNOWN.
 */
gp_pixel_type gp_pixel_rgb_match(gp_pixel rmask, gp_pixel gmask,
                                 gp_pixel bmask, gp_pixel amask,
			         uint8_t bits_per_pixel);

/**
 * @brief Looks up a RGB pixel type against know pixel types.
 *
 * This is the same as gp_pixel_rgb_match() but with sizes and offsets instead
 * of masks.
 *
 * @param rsize A size of the red channel.
 * @param roff An offset for the red channel.
 * @param gsize A size of the green channel.
 * @param goff An offset for the green channel.
 * @param bsize A size of the blue channel.
 * @param boff An offset for the blue channel.
 * @param asize A size of the alpha channel, if set to zero the pixel does not
 *              have alpha channel.
 * @param aoff An offset for the alpha channel.
 *
 * @param bits_per_pixel The size of the pixel in bits.
 *
 * @return Either valid #gp_pixel_type or GP_PIXEL_UNKNOWN.
 */

/**
 * @brief Maps a pixel type to the closest pixel type with an alpha channel.
 *
 * Which is the pixel type to draw into when the drawing has transparent parts
 * and the result has to end up on a display that has no alpha channel: the
 * display pixel type would lose them, while a deeper one would only have to be
 * dithered down afterwards.
 *
 * A grayscale maps to the gray with alpha of the same channel size, e.g. G2 to
 * GA22. Anything RGB maps to RGBA8888, which is the only RGB pixel type with
 * an alpha channel. A pixel type that has an alpha channel already is returned
 * unchanged.
 *
 * @param pixel_type A pixel type.
 * @return A pixel type with an alpha channel or GP_PIXEL_UNKNOWN if there is
 *         none, which is the case for the palette and CMYK pixel types and for
 *         G16, there being no GA1616.
 */
gp_pixel_type gp_pixel_type_with_alpha(gp_pixel_type pixel_type);

gp_pixel_type gp_pixel_rgb_lookup(uint32_t rsize, uint32_t roff,
                                  uint32_t gsize, uint32_t goff,
			          uint32_t bsize, uint32_t boff,
			          uint32_t asize, uint32_t aoff,
			          uint8_t bits_per_pixel);

/**
 * @brief Function to determine pixel attributes.
 *
 * @param pixel_type A pixel type to check.
 * @param flags Bitwise or of attributes to check.
 * @return True if all flags are present.
 *
 * Example use:
 * @code
 * if (gp_pixel_has_flags(pixel_type, GP_PIXEL_IS_RGB | GP_PIXEL_HAS_ALPHA))
 *	...
 * @endcode
 */
int gp_pixel_has_flags(gp_pixel_type pixel_type, gp_pixel_flags flags);

/**
 * @brief Returns channel mask for a given pixel type and channel name.
 *
 * @param pixel_type A pixel type.
 * @param chan_name A channel name, e.g. "R" or "A".
 *
 * @return A channel mask or zero if channel is not present.
 */
gp_pixel gp_pixel_chan_mask(gp_pixel_type pixel_type, const char *chan_name);

/**
 * @brief Does per-channel saturated addition.
 *
 * The alpha channel is left untouched.
 *
 * @param pixel_type A pixel type.
 * @param pixel A pixel value.
 * @param add An addition in percets of the maximal channel value.
 *
 * @return A pixel value after addition.
 */
gp_pixel gp_pixel_chans_add(gp_pixel_type pixel_type, gp_pixel pixel, int add);

#endif /* CORE_GP_PIXEL_H */
