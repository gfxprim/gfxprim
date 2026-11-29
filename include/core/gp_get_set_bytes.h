// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2025 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_get_set_bytes.h
 * @brief Helper macros to get and set bytes.
 */
#ifndef CORE_GP_GET_SET_BYTES_H
#define CORE_GP_GET_SET_BYTES_H

#include <stdint.h>
#include <core/gp_byte_order.h>

/*
 * The pixels are read and written through bit-precise integers when the
 * compiler has them.
 *
 * A pixel store through uint8_t may alias any object as far as the compiler
 * knows and a store through uint32_t any unsigned int, which includes the
 * gp_pixmap fields, so the compiler reads the fields and computes the pixel
 * address again after each pixel. A bit-precise integer is neither a
 * character type nor compatible with any other integer type, so a store
 * through it cannot change the fields.
 *
 * All accesses to the pixels, other than ones through a character type, such
 * as memcpy(), have to go through these types, since accessing an object
 * through an incompatible type is undefined.
 */
#if defined(__BITINT_MAXWIDTH__) && !defined(__cplusplus)
/** @brief An 8 bit unsigned integer to access the pixels with. */
__extension__ typedef unsigned _BitInt(8) gp_px8;
/** @brief A 16 bit unsigned integer to access the pixels with. */
__extension__ typedef unsigned _BitInt(16) gp_px16;
/** @brief A 32 bit unsigned integer to access the pixels with. */
__extension__ typedef unsigned _BitInt(32) gp_px32;
#else
typedef uint8_t gp_px8;
typedef uint16_t gp_px16;
typedef uint32_t gp_px32;
#endif

/**
 * @brief Swaps 2 lower bytes in a pixel if pixel is in foreign endianity.
 *
 * @param v A pixel value.
 */
#define GP_SWAP_BYTES2(v) (   \
	(((v) & 0xff00)>>8) | \
	(((v) & 0x00ff)<<8)   \
)

/**
 * @brief Swaps 3 lower bytes in a pixel if pixel is in foreign endianity.
 *
 * @param v A pixel value.
 */
#define GP_SWAP_BYTES3(v) (      \
	 ((v) & 0x00ff00)      | \
	(((v) & 0x0000ff)<<16) | \
	(((v) & 0xff0000)>>16)   \
)

/**
 * @brief Swaps 4 lower bytes in a pixel if pixel is in foreign endianity.
 *
 * @param v A pixel value.
 */
#define GP_SWAP_BYTES4(v) (        \
	(((v) & 0xff000000)>>24) | \
	(((v) & 0x00ff0000)>>8)  | \
	(((v) & 0x0000ff00)<<8)  | \
	(((v) & 0x000000ff)<<24)   \
)

/**
 * @brief Align safe get byte.
 *
 * Reads a byte from a buffer.
 *
 * @param src A pointer to a starting byte of the buffer.
 */
#define GP_GET_BYTES1(src) ((uint32_t)*((gp_px8 *)(src)))

/**
 * @brief Align safe set byte.
 *
 * Writes a byte into a buffer buffer.
 *
 * @param dst A pointer to a starting byte of the buffer.
 * @param byte A value to be written.
 */
#define GP_SET_BYTES1(dst, byte) *((gp_px8 *)(dst)) = (byte)

/**
 * @brief Little endian align usafe get bytes.
 *
 * Reads two bytes from a buffer in a little endian order.
 *
 * @param src A pointer to a starting byte of the buffer.
 */
#if __BYTE_ORDER == __LITTLE_ENDIAN
# define GP_GET_BYTES2_LE(src) ((uint32_t)*((gp_px16 *)(src)))
#else
# define GP_GET_BYTES2_LE(src) GP_SWAP_BYTES2((uint32_t)*((gp_px16 *)(src)))
#endif

/**
 * @brief Little endian align usafe set bytes.
 *
 * Writes two bytes from to a buffer in a little endian order.
 *
 * @param dst A pointer to a starting byte of the buffer.
 * @param bytes A value to be written.
 */
#if __BYTE_ORDER == __LITTLE_ENDIAN
# define GP_SET_BYTES2_LE(dst, bytes) *((gp_px16 *)(dst)) = (bytes)
#else
# define GP_SET_BYTES2_LE(dst, bytes) *((gp_px16 *)(dst)) = GP_SWAP_BYTES2(bytes)
#endif

/**
 * @brief Big endian align usafe get bytes.
 *
 * Reads two bytes from a buffer in a big endian order.
 *
 * @param src A pointer to a starting byte of the buffer.
 */
#if __BYTE_ORDER == __BIG_ENDIAN
# define GP_GET_BYTES2_BE(src) ((uint32_t)*((gp_px16 *)(src)))
#else
# define GP_GET_BYTES2_BE(src) GP_SWAP_BYTES2((uint32_t)*((gp_px16 *)(src)))
#endif

/**
 * @brief Big endian align usafe set bytes.
 *
 * Writes two bytes from to a buffer in a big endian order.
 *
 * @param dst A pointer to a starting byte of the buffer.
 * @param bytes A value to be written.
 */
#if __BYTE_ORDER == __BIG_ENDIAN
# define GP_SET_BYTES2_BE(dst, bytes) *((gp_px16 *)(dst)) = (bytes)
#else
# define GP_SET_BYTES2_BE(dst, bytes) *((gp_px16 *)(dst)) = GP_SWAP_BYTES2(bytes)
#endif

/**
 * @brief Big endian align usafe get bytes.
 *
 * Reads two bytes from a buffer in a big endian order.
 *
 * @param src A pointer to a starting byte of the buffer.
 */
#if __BYTE_ORDER == __BIG_ENDIAN
# define GP_GET_BYTES4_BE(src) ((uint32_t)*((gp_px32 *)(src)))
#else
# define GP_GET_BYTES4_BE(src) GP_SWAP_BYTES4((uint32_t)*((gp_px32 *)(src)))
#endif

/**
 * @brief Big endian align usafe set bytes.
 *
 * Writes four bytes from to a buffer in a big endian order.
 *
 * @param dst A pointer to a starting byte of the buffer.
 * @param bytes A value to be written.
 */
#if __BYTE_ORDER == __BIG_ENDIAN
# define GP_SET_BYTES4_BE(dst, bytes) *((gp_px32 *)(dst)) = (bytes)
#else
# define GP_SET_BYTES4_BE(dst, bytes) *((gp_px32 *)(dst)) = GP_SWAP_BYTES4(bytes)
#endif

/**
 * @brief Little endian align usafe get bytes.
 *
 * Reads two bytes from a buffer in a little endian order.
 *
 * @param src A pointer to a starting byte of the buffer.
 */
#if __BYTE_ORDER == __LITTLE_ENDIAN
# define GP_GET_BYTES4_LE(src) ((uint32_t)*((gp_px32 *)(src)))
#else
# define GP_GET_BYTES4_LE(src) GP_SWAP_BYTES4((uint32_t)*((gp_px32 *)(src)))
#endif

/**
 * @brief Little endian align usafe set bytes.
 *
 * Writes four bytes from to a buffer in a little endian order.
 *
 * @param dst A pointer to a starting byte of the buffer.
 * @param bytes A value to be written.
 */
#if __BYTE_ORDER == __LITTLE_ENDIAN
# define GP_SET_BYTES4_LE(dst, bytes) *((gp_px32 *)(dst)) = (bytes)
#else
# define GP_SET_BYTES4_LE(dst, bytes) *((gp_px32 *)(dst)) = GP_SWAP_BYTES4(bytes)
#endif

#endif /* CORE_GP_GET_SET_BYTES_H */
