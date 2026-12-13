// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2021-2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_parser_common.h
 * @brief Helpers shared by the text format parsers.
 */

#ifndef GP_PARSER_COMMON_H
#define GP_PARSER_COMMON_H

#include <stddef.h>

/**
 * @brief Utility function for log(n) lookup in a sorted array.
 *
 * The keys we are comparing must be first record in the array elements, i.e.
 * the offset to the key in the array members must be zero.
 *
 * @param arr A pointer to the array.
 * @param memb_size An array member size.
 * @param arr_len Array length.
 * @param key A string key to lookup for.
 *
 * @return An array index or (size_t)-1 if key wasn't found.
 */
size_t gp_parser_lookup(const void *arr, size_t memb_size, size_t arr_len,
                        const char *key);

/**
 * @brief Default parser error print handler, prints a line into a FILE.
 *
 * @param print_priv A FILE pointer.
 * @param line A line to be printed.
 */
void gp_parser_err_handler(void *print_priv, const char *line);

/** @brief Number of lines printed by gp_parser_snippet(), including the error line. */
#define GP_PARSER_SNIPPET_LINES 10

/**
 * @brief Prints a snippet of a text buffer around an offset.
 *
 * Prints a header with a type and the line number followed by a few lines
 * preceding the offset and an arrow that points to the exact position. If the
 * line is too long only a part around the offset is printed.
 *
 * Null bytes and carriage returns inside of the lines are printed as spaces.
 *
 * @param err_print A print handler, called for each line.
 * @param err_print_priv A print handler private pointer.
 * @param buf A text buffer.
 * @param len A text buffer length.
 * @param off An offset to point to.
 * @param type A type of the message, e.g. "Parse error".
 */
void gp_parser_snippet(void (*err_print)(void *err_print_priv, const char *line),
                       void *err_print_priv, const char *buf, size_t len,
                       size_t off, const char *type);

#endif /* GP_PARSER_COMMON_H */
