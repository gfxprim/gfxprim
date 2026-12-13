// SPDX-License-Identifier: LGPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/**
 * @file gp_xml_reader.h
 * @brief A pull XML parser.
 *
 * The parser walks the document in order and hands back one item at a time:
 * an element, an attribute or a piece of text. No tree is built, it's up to
 * the caller to recurse into the elements it is interested in.
 *
 * The input buffer is never modified. Names, attribute values and text are
 * decoded and null terminated in buffers owned by the reader. This means that:
 *
 * - The buffer can be read only, e.g. mapped from a file.
 * - The element names, the attribute names and values and the text are valid
 *   only until the next call to the reader, copy them if you need to keep them.
 * - The gp_xml_reader_finish() has to be called to free the reader buffers.
 *
 * Elements are read in a document order, i.e. attributes of an element have
 * to be read before its children. Starting to read children skips any unread
 * attributes and an element whose children were not entered is skipped
 * automatically when the next sibling is requested. The only case where an
 * explicit skip is needed is when the caller breaks out of a children loop,
 * see gp_xml_children_skip().
 *
 * @code
 * GP_XML_CHILD_FOREACH(reader, val) {
 *         if (val->type != GP_XML_ELEM)
 *                 continue;
 *
 *         printf("Element '%s'\n", val->id);
 *
 *         GP_XML_ATTR_FOREACH(reader, val)
 *                 printf("  %s='%s'\n", val->id, val->val_str);
 *
 *         // Children are not entered, the element is skipped
 * }
 * @endcode
 *
 * All the functions that parse XML return zero on success and non-zero on a
 * failure. Once an error has happened all subsequent attempts to parse more
 * return with non-zero exit status immediatelly. This is designed so that we
 * can parse several values without checking each return value and only check
 * if error has happened at the end of the sequence.
 *
 * What is supported and what is not:
 *
 * - Only UTF-8 input is supported, an UTF-8 BOM is skipped, other encodings
 *   are rejected.
 *
 * - Comments, processing instructions, including the XML declaration and the
 *   DOCTYPE are skipped and never returned to the caller.
 *
 * - The DOCTYPE, including the internal subset, is skipped without being
 *   interpreted, entities declared there are never expanded. That is what
 *   keeps the entity expansion attacks out.
 *
 * - The five predefined entities (&amp;lt; &amp;gt; &amp;amp; &amp;apos;
 *   &amp;quot;) and the numeric character references are decoded. Any other
 *   entity reference is left in the text as it is and a warning is printed.
 *
 * - CDATA sections are returned as text, without any decoding. Text that is
 *   split by a comment, a processing instruction or a CDATA section is
 *   returned as several consecutive text items.
 *
 * - Text that consists only of whitespaces is not returned, any other text is
 *   returned as it is, including leading and trailing whitespaces.
 *
 * - There is no namespace resolution, names are returned as they are written,
 *   including the prefix, e.g. "xlink:href". Use gp_xml_local_name() to get
 *   the name without a prefix.
 *
 * - Line ends in text and attribute values are normalized to a newline.
 *
 * - The document has to be well formed, closing tags have to match the
 *   opening tags and an element must not have duplicate attributes. The
 *   duplicates are checked for the first GP_XML_ATTRS_MAX attributes.
 */

#ifndef GP_XML_READER_H
#define GP_XML_READER_H

#include <stddef.h>
#include <string.h>
#include <core/gp_compiler.h>
#include <core/gp_common.h>
#include <utils/gp_parser_common.h>
#include <utils/gp_buf.h>

/** @brief Maximal error message length. */
#define GP_XML_ERR_MAX 128
/** @brief Maximal element nesting depth. */
#define GP_XML_RECURSION_MAX 128
/** @brief Number of attributes per element checked for duplicates. */
#define GP_XML_ATTRS_MAX 64

#define GP_XML_ERR_PRINT gp_parser_err_handler
#define GP_XML_ERR_PRINT_PRIV stderr

/**
 * @brief An XML item type.
 */
enum gp_xml_type {
	/** @brief No item. Returned at the end of a list and on an error. */
	GP_XML_VOID = 0,
	/** @brief An element, the id is set to the element name. */
	GP_XML_ELEM,
	/** @brief An attribute, the id is set to the name, val_str to the value. */
	GP_XML_ATTR,
	/** @brief A text, val_str is set to the text. */
	GP_XML_TEXT,
};

/**
 * @brief Returns type name.
 *
 * @param type An XML item type.
 * @return A type name.
 */
const char *gp_xml_type_name(enum gp_xml_type type);

/**
 * @brief A gp_xml_reader initializer with default values.
 *
 * @param buf A pointer to a buffer with XML data, does not have to be null
 *            terminated. The buffer is not modified.
 * @param buf_len An XML data buffer length.
 *
 * @return A gp_xml_reader initialized with default values.
 */
#define GP_XML_READER_INIT(buf, buf_len) { \
	.max_depth = GP_XML_RECURSION_MAX, \
	.err_print = GP_XML_ERR_PRINT, \
	.err_print_priv = GP_XML_ERR_PRINT_PRIV, \
	.xml = buf, \
	.len = buf_len, \
}

/**
 * @brief An XML parser state.
 */
typedef struct gp_xml_reader {
	/** @brief A pointer to the XML data. */
	const char *xml;
	/** @brief A length of the XML data. */
	size_t len;
	/** @brief A current offset into the XML data. */
	size_t off;
	/** @brief A number of elements whose children are being read. */
	unsigned int depth;
	/** @brief Maximal depth, must not be larger than GP_XML_RECURSION_MAX. */
	unsigned int max_depth;

	/** @brief Handler to print errors and warnings. */
	void (*err_print)(void *err_print_priv, const char *line);
	void *err_print_priv;

	char err[GP_XML_ERR_MAX];

	/** @brief Private: where are we in the document. */
	int state;
	/** @brief Private: number of attributes of the current element. */
	unsigned int attr_cnt;
	/** @brief Private: offsets of the attribute names for duplicate checks. */
	size_t attrs[GP_XML_ATTRS_MAX];
	/** @brief Private: lengths of the attribute names. */
	size_t attrs_len[GP_XML_ATTRS_MAX];
	/** @brief Private: offsets of the open element names in the xml. */
	size_t open[GP_XML_RECURSION_MAX + 1];
	/** @brief Private: lengths of the open element names. */
	size_t open_len[GP_XML_RECURSION_MAX + 1];
	/** @brief Private: the decoded element name, attribute name and value, or the text. */
	gp_buf str;

	char buf[];
} gp_xml_reader;

/**
 * @brief A parsed XML item.
 */
typedef struct gp_xml_val {
	/**
	 * @brief An item type.
	 *
	 * GP_XML_VOID means that no item was parsed.
	 */
	enum gp_xml_type type;

	/**
	 * @brief An element or an attribute name, NULL for text.
	 *
	 * An element name is valid until the end of the element, an attribute
	 * name until the next call to the reader.
	 */
	const char *id;

	/**
	 * @brief A decoded attribute value or text, NULL for an element.
	 *
	 * Valid until the next call to the reader.
	 */
	const char *val_str;
	/** @brief A val_str length. */
	size_t val_len;

	/**
	 * @brief An index into the names list.
	 *
	 * Set by the _filter functions, (size_t)-1 for text.
	 */
	size_t idx;
} gp_xml_val;

/**
 * @brief Checks if value is valid.
 *
 * @param val A gp_xml_val.
 * @return Zero if value is not valid, non-zero otherwise.
 */
static inline int gp_xml_val_valid(const gp_xml_val *val)
{
	return !!val->type;
}

/**
 * @brief Returns a name without the namespace prefix.
 *
 * @param name An element or attribute name e.g. "xlink:href".
 * @return A pointer after the prefix e.g. "href" or name if there is none.
 */
static inline const char *gp_xml_local_name(const char *name)
{
	const char *colon = strchr(name, ':');

	return colon ? colon + 1 : name;
}

/**
 * @brief Fills the reader error.
 *
 * Once the error is set all parsing functions return immediatelly with type
 * set to GP_XML_VOID.
 *
 * @param self A gp_xml_reader.
 * @param fmt A printf like format string.
 * @param ... A printf like parameters.
 */
void gp_xml_err(gp_xml_reader *self, const char *fmt, ...)
                GP_FMT_PRINTF(2, 3);

/**
 * @brief Prints error stored in the reader.
 *
 * The error takes into consideration the current offset in the buffer and
 * prints a few preceding lines along with the exact position of the error.
 *
 * The error is passed to the err_print() handler.
 *
 * @param self A gp_xml_reader.
 */
void gp_xml_err_print(gp_xml_reader *self);

/**
 * @brief Prints a warning.
 *
 * Uses the print handler in the reader to print a warning along with a few
 * lines of context from the XML at the current position.
 *
 * @param self A gp_xml_reader.
 * @param fmt A printf-like error string.
 * @param ... A printf-like parameters.
 */
void gp_xml_warn(gp_xml_reader *self, const char *fmt, ...)
                 GP_FMT_PRINTF(2, 3);

/**
 * @brief Returns true if error was encountered.
 *
 * @param self A gp_xml_reader.
 * @return True if error was encountered false otherwise.
 */
static inline int gp_xml_reader_err(gp_xml_reader *self)
{
	return !!self->err[0];
}

/**
 * @brief Starts parsing a document.
 *
 * Skips the BOM, the XML declaration, the DOCTYPE, comments and processing
 * instructions and returns the root element.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the root element to.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_reader_start(gp_xml_reader *self, gp_xml_val *val);

/**
 * @brief Starts parsing attributes of an element.
 *
 * Must be called right after an element was returned, before its children
 * were entered.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed attribute to.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_attr_first(gp_xml_reader *self, gp_xml_val *val);

/**
 * @brief Parses next attribute of an element.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed attribute to.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_attr_next(gp_xml_reader *self, gp_xml_val *val);

/**
 * @brief A loop over element attributes.
 *
 * @code
 * GP_XML_ATTR_FOREACH(reader, val)
 *         printf("Attribute '%s'='%s'\n", val->id, val->val_str);
 * @endcode
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed attribute to.
 */
#define GP_XML_ATTR_FOREACH(self, val) \
	for (gp_xml_attr_first(self, val); gp_xml_val_valid(val); gp_xml_attr_next(self, val))

/**
 * @brief Starts parsing children of an element.
 *
 * Must be called after an element was returned, any unread attributes are
 * skipped. Returns GP_XML_VOID immediatelly for an empty element.
 *
 * If the returned item is an element and its children are not entered before
 * the next call to gp_xml_child_next() the element is skipped.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed child to.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_child_first(gp_xml_reader *self, gp_xml_val *val);

/**
 * @brief Parses next child of an element.
 *
 * Once all children were read the end tag is consumed and GP_XML_VOID is
 * returned.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed child to.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_child_next(gp_xml_reader *self, gp_xml_val *val);

/**
 * @brief A loop over children of an element.
 *
 * @code
 * GP_XML_CHILD_FOREACH(reader, val) {
 *         switch (val->type) {
 *         case GP_XML_ELEM:
 *                 printf("Element '%s'\n", val->id);
 *         break;
 *         case GP_XML_TEXT:
 *                 printf("Text '%s'\n", val->val_str);
 *         break;
 *         default:
 *         break;
 *         }
 * }
 * @endcode
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed child to.
 */
#define GP_XML_CHILD_FOREACH(self, val) \
	for (gp_xml_child_first(self, val); gp_xml_val_valid(val); gp_xml_child_next(self, val))

/**
 * @brief Skips the rest of the children of an element.
 *
 * Skips everything up to and including the end tag of the element whose
 * children are being read. This is needed only when a children loop is left
 * before it has finished.
 *
 * @param self A gp_xml_reader.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_children_skip(gp_xml_reader *self);

/**
 * @brief A list of element or attribute names.
 *
 * The names must be sorted, as they are looked up with a binary search.
 */
typedef struct gp_xml_names {
	/** @brief A sorted array of names. */
	const char *const *names;
	/** @brief A size of the names array. */
	size_t cnt;
} gp_xml_names;

/**
 * @brief A gp_xml_names initializer.
 *
 * @param arr A sorted array of names.
 */
#define GP_XML_NAMES(arr) {.names = arr, .cnt = GP_ARRAY_SIZE(arr)}

/**
 * @brief Looks up a name in a list.
 *
 * @param names A sorted list of names.
 * @param name A name to look for.
 *
 * @return An index into the list or (size_t)-1 if not found.
 */
static inline size_t gp_xml_names_lookup(const gp_xml_names *names, const char *name)
{
	return gp_parser_lookup(names->names, sizeof(*names->names), names->cnt, name);
}

/**
 * @brief Starts parsing attributes of an element with a names list.
 *
 * Only attributes in the names list are returned and val->idx is set to the
 * index in the list. Attributes that are not in the list are skipped, if
 * ign is not NULL a warning is printed for attributes that are in neither of
 * the lists.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed attribute to.
 * @param names A list of attributes to return.
 * @param ign A list of attributes to skip silently.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_attr_first_filter(gp_xml_reader *self, gp_xml_val *val,
                             const gp_xml_names *names, const gp_xml_names *ign);

/**
 * @brief Parses next attribute of an element with a names list.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed attribute to.
 * @param names A list of attributes to return.
 * @param ign A list of attributes to skip silently.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_attr_next_filter(gp_xml_reader *self, gp_xml_val *val,
                            const gp_xml_names *names, const gp_xml_names *ign);

/**
 * @brief A loop over element attributes with a names list.
 *
 * @code
 * enum rect_attrs {
 *         RECT_HEIGHT,
 *         RECT_WIDTH,
 *         RECT_X,
 *         RECT_Y,
 * };
 *
 * static const char *const rect_attr_names[] = {
 *         [RECT_HEIGHT] = "height",
 *         [RECT_WIDTH] = "width",
 *         [RECT_X] = "x",
 *         [RECT_Y] = "y",
 * };
 *
 * static const gp_xml_names rect_attrs = GP_XML_NAMES(rect_attr_names);
 *
 * GP_XML_ATTR_FOREACH_FILTER(reader, val, &rect_attrs, NULL) {
 *         switch (val->idx) {
 *         case RECT_X:
 *                 x = strtod(val->val_str, NULL);
 *         break;
 *         ...
 *         }
 * }
 * @endcode
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed attribute to.
 * @param names A list of attributes to return.
 * @param ign A list of attributes to skip silently.
 */
#define GP_XML_ATTR_FOREACH_FILTER(self, val, names, ign) \
	for (gp_xml_attr_first_filter(self, val, names, ign); \
	     gp_xml_val_valid(val); \
	     gp_xml_attr_next_filter(self, val, names, ign))

/**
 * @brief Starts parsing children of an element with a names list.
 *
 * Only elements in the names list are returned and val->idx is set to the
 * index in the list. Elements that are not in the list are skipped, if ign is
 * not NULL a warning is printed for elements that are in neither of the
 * lists. Text is always returned with val->idx set to (size_t)-1.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed child to.
 * @param names A list of elements to return.
 * @param ign A list of elements to skip silently.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_child_first_filter(gp_xml_reader *self, gp_xml_val *val,
                              const gp_xml_names *names, const gp_xml_names *ign);

/**
 * @brief Parses next child of an element with a names list.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed child to.
 * @param names A list of elements to return.
 * @param ign A list of elements to skip silently.
 *
 * @return Zero on success, non-zero otherwise.
 */
int gp_xml_child_next_filter(gp_xml_reader *self, gp_xml_val *val,
                             const gp_xml_names *names, const gp_xml_names *ign);

/**
 * @brief A loop over children of an element with a names list.
 *
 * @param self A gp_xml_reader.
 * @param val A gp_xml_val to store the parsed child to.
 * @param names A list of elements to return.
 * @param ign A list of elements to skip silently.
 */
#define GP_XML_CHILD_FOREACH_FILTER(self, val, names, ign) \
	for (gp_xml_child_first_filter(self, val, names, ign); \
	     gp_xml_val_valid(val); \
	     gp_xml_child_next_filter(self, val, names, ign))

/**
 * @brief Loads a file into a gp_xml_reader buffer.
 *
 * The reader has to be later freed by gp_xml_reader_free().
 *
 * @param path A path to a file.
 * @return A gp_xml_reader or NULL in a case of a failure.
 */
gp_xml_reader *gp_xml_reader_load(const char *path);

/**
 * @brief Frees a gp_xml_reader buffer.
 *
 * Frees the reader buffers as well, the gp_xml_reader_finish() does not have
 * to be called before.
 *
 * @param self A gp_xml_reader allocated by gp_xml_reader_load() function.
 */
void gp_xml_reader_free(gp_xml_reader *self);

/**
 * @brief Prints errors and warnings at the end of parsing.
 *
 * Prints the error if there was one. Otherwise skips trailing comments,
 * processing instructions and whitespaces after the root element and prints
 * a warning if the root element wasn't fully read or if there is anything
 * else left in the buffer.
 *
 * Frees the buffers the strings are decoded into, has to be called once the
 * parsing is done, even after an error.
 *
 * @param self A gp_xml_reader.
 */
void gp_xml_reader_finish(gp_xml_reader *self);

#endif /* GP_XML_READER_H */
