//SPDX-License-Identifier: LGPL-2.0-or-later
/*

  Copyright (C) 2020 Richard Palethorpe <richiejp@f-m.fm>
  Copyright (C) 2024 Cyril Hrubis <metan@ucw.cz>

*/

/**
 * @file gp_vec.h
 * @brief Vector a growable and shrinkable array.
 *
 * Vector expects a frequent resizes hence it allocates underlying memory in
 * chunks and the memory usage is slightly bigger than actual size. This makes
 * the vector operations faster and the memory fragmentation is smaller.
 */

#include <stddef.h>
#include <string.h>
#include <core/gp_common.h>
#include <core/gp_compiler.h>

#ifndef GP_VEC_H
#define GP_VEC_H

/**
 * @brief Converts a vector pointer into the header i.e. struct gp_vec.
 *
 * Returns a pointer to the outer gp_vec struct from a pointer to the (start of)
 * its data.
 */
#define GP_VEC(ptr) (GP_CONTAINER_OF(ptr, gp_vec, payload))

/** @brief A growable vector */
typedef struct gp_vec {
	/** @brief No. bytes in one element in the vec */
	size_t unit;
	/** @brief Total capacity in units */
	size_t capacity;
	/** @brief No. of used elements in units */
	size_t length;
	/** @brief Start of the buffer data */
	char payload[];
} gp_vec;

/**
 * @brief Expands vector length; does not touch vector data.
 *
 * This is internal rutine, handle with care!
 *
 * @param self Pointer to the vector structure.
 * @param len How many units should be added to vector length.
 *
 * @return A pointer to a vector data.
 */
GP_WUR gp_vec *gp_vec_expand_(gp_vec *self, size_t len);

/**
 * @brief Shrinks vector length; does not touch vector data.
 *
 * This is internal rutine, handle with care!
 *
 * @param self Pointer to the vector structure.
 * @param len How many units should be removed from vector length.
 *
 * @return A pointer to a vector data.
 */
GP_WUR gp_vec *gp_vec_shrink_(gp_vec *self, size_t len);

/**
 * @brief Allocates an empty vector with a preallocated capacity.
 *
 * At least capacity elements can be appended before the vector has to be
 * reallocated. This saves the first few reallocations for a vector that is
 * known to grow.
 *
 * Note that if you shrink the vector before elements are appended the
 * underlying memory will be reallocated to fit current lenght of the vector
 * and the pre-allocated capacity may be lost.
 *
 * @param len An initial lenght of the vector.
 * @param unit A size of a vector element.
 * @param capacity A minimal number of elements to allocate the space for.
 *
 * @return Returns a pointer to the vector data.
 */
GP_WUR void *gp_vec_new2(size_t len, size_t unit, size_t capacity);

/**
 * @brief Allocates a new vector.
 *
 * @code
 * struct user_struct {
 *       ...
 *       int val;
 *       ...
 * };
 *
 * void func(...)
 * {
 *        struct user_struct *array = gp_vec_new(10, sizeof(struct user_struct));
 *
 *        if (!array)
 *                return;
 *
 *        array[0].val = 123;
 *        ...
 *        array[9].val = 321;
 *
 *        ...
 *
 *        gp_vec_free(array);
 * }
 * @endcode
 *
 * @param len An initial lenght of the vector.
 * @param unit A size of a vector element.
 *
 * @return Returns a pointer to the vector data.
 */
static inline GP_WUR void *gp_vec_new(size_t len, size_t unit)
{
	return gp_vec_new2(len, unit, 0);
}

/**
 * @brief Creates a duplicate of a vector.
 *
 * Creates a new vector with the exact same data.
 *
 * @param self Vector to be duplicated.
 * @return Returns a pointer to a new vector or NULL if allocation has failed.
 */
GP_WUR void *gp_vec_dup(void *self);

/**
 * @brief Frees the vector.
 *
 * @param self A vector. The call is no-op on NULL vector.
 */
void gp_vec_free(void *self);

/**
 * @brief Resize vector.
 *
 * Returns a pointer to the vector, possibly a different from the
 * previous one. May return NULL if vector grows and underlying call to
 * realloc() has failed.
 *
 * @param self A vector.
 * @param len A new vector lenght.
 * @return A (new) pointer to the vector.
 */
GP_WUR void *gp_vec_resize(void *self, size_t len);

/**
 * @brief Returns vector lenght.
 *
 * Returns 0 for a NULL pointer, i.e. vector that hasn't been allocated yet.
 *
 * @param self A vector.
 * @return A number of elements in the vector.
 */
static inline size_t gp_vec_len(const void *self)
{
	if (!self)
		return 0;

	return GP_VEC(self)->length;
}

/**
 * @brief Returns vector unit size in bytes.
 *
 * Returns 0 for a NULL pointer, i.e. vector that hasn't been allocated yet.
 *
 * @param self A vector.
 * @return A vector unit, i.e. size of a vector element.
 */
static inline size_t gp_vec_unit(const void *self)
{
	if (!self)
		return 0;

	return GP_VEC(self)->unit;
}

/**
 * @brief Returns vector capacity in units.
 *
 * Returns 0 for a NULL pointer, i.e. vector that hasn't been allocated yet.
 *
 * @param self A vector.
 * @return A vector capacity, i.e. how many units it can fit without
 *         reallocating the buffer.
 */
static inline size_t gp_vec_capacity(const void *self)
{
	if (!self)
		return 0;

	return GP_VEC(self)->capacity;
}

/**
 * @brief Returns pointer to the last element in the vector array.
 *
 * @return Pointer to last element in the vector array. NULL on empty vector.
 */
#define GP_VEC_LAST(ptr) ({\
	typeof(ptr) gp_ptr__ = ptr; \
	gp_vec_len(gp_ptr__) ? gp_ptr__ + gp_vec_len(gp_ptr__) - 1 : NULL; \
})

/**
 * @brief Insert a gap into the vec of new elements, reallocating the
 *        underlying memory if more capacity is needed.
 *
 * If more capacity is required, then this will reallocate the gp_vec thus
 * invalidating *self. Therefor the caller should update any pointers it has
 * to the vec data with the return value of this function.
 *
 * Newly allocated capacity, which is not within the gap, will be set to
 * 0xff. The memory within the gap will be zeroed. If allocation fails or i is
 * invalid this will return 0. The offset 'off' should be <= length.
 *
 * Returns a pointer to the vector, possibly a different from the
 * previous one. May return NULL if underlying call to realloc() has
 * failed or if off is outside of the vector.
 *
 * Adds an element at the start of the array.
 * @code
 * int *func(int *array, int prepend)
 * {
 *        int *new = gp_vec_ins(array, 0, 1);
 *        if (!new) {
 *                // The original array is untouched if we fail
 *                gp_vec_free(array);
 *                return NULL;
 *        }
 *
 *        new[0] = prepend;
 *
 *        return new;
 * }
 * @endcode
 *
 * @param self A vector.
 * @param off An offset in the vector.
 * @param len A number of elements to instert.
 *
 * @return A (new) pointer to the vector.
 */
GP_WUR void *gp_vec_ins(void *self, size_t off, size_t len);

/**
 * @brief Expands vector by length elements at the end of the vector.
 *
 * Returns a pointer to the vector, possibly a different from the
 * previous one. May return NULL if underlying call to realloc() has
 * failed.
 *
 * @param self A vector.
 * @param len A number of elements to append.
 * @return A (new) pointer to the vector.
 */
static inline GP_WUR void *gp_vec_expand(void *self, size_t len)
{
	gp_vec *vec = GP_VEC(self);

	if (len < vec->capacity - vec->length) {
		vec->length += len;
		return self;
	}

	vec = gp_vec_expand_(vec, len);
	if (!vec)
		return NULL;

	return vec->payload;
}

/**
 * @brief Deletes a range from the vector.
 *
 * Returns a pointer to the vector, possibly a different from the previous one.
 * May return NULL if to be removed block is outside of the vector.
 *
 * Example how to remove first element from the vector.
 * @code
 * int *func(int *array, int *pop)
 * {
 *        int *new;
 *
 *        // This may access memory that is allocated by the vector but may be
 *        // marked unused hence contain invalid data.
 *        *pop = array[0];
 *        new = gp_vec_del(array, 0, 1);
 *
 *        // If the first element is out of the vector the vector is empty.
 *        if (!new) {
 *		*pop = NULL;
 *		return array;
 *        }
 *
 *        return new;
 * }
 * @endcode
 *
 * @param self A vector.
 * @param off An offset in the vector.
 * @param len A number of elements to delete.
 * @return A (new) pointer to the vector.
 */
GP_WUR void *gp_vec_del(void *self, size_t off, size_t len);

/**
 * @brief Shrinks vector by length elements at the end of the vector.
 *
 * Returns a pointer to the vector, possibly a different from the previous one.
 *
 * @param self A vector.
 * @param len A number of elemements to remove.
 * @return A (new) pointer to the vector.
 */
GP_WUR void *gp_vec_shrink(void *self, size_t len);

/**
 * @brief Truncates a vector, keeps its capacity.
 *
 * Unlike gp_vec_shrink() and gp_vec_resize() this does not reallocate the
 * vector buffer, which is useful for buffers that are reused several times.
 *
 * @param self A vector, may be NULL.
 * @param len A new length, less or equal to the current one, the vector is
 *            left as it is otherwise.
 */
static inline void gp_vec_truncate(void *self, size_t len)
{
	gp_vec *vec;

	if (!self)
		return;

	vec = GP_VEC(self);

	if (len > vec->length)
		return;

	memset(vec->payload + len * vec->unit, 0xff,
	       (vec->length - len) * vec->unit);

	vec->length = len;
}

/**
 * @brief Moves last object in vector to idx and shrinks the vector by one.
 *
 * This is fast operation to remove an object from the middle of the vector by
 * replacing it by last element in vector and then shrinking it.
 *
 * @param self A vector.
 * @param idx An index into the vector to be removed.
 *
 * @return A (new) pointer to the vector or NULL in a case of a failure.
 */
GP_WUR void *gp_vec_move_shrink(void *self, size_t idx);

/**
 * @brief A vector iterator.
 *
 * A ready made iterator for the vector data.
 *
 * @param self A vector.
 * @param type A C type of the vector data.
 * @param iterator The iterator variable name.
 *
 * For a vector of integers it's used as:
 * @code
 * GP_VEC_FOREACH(int_vec, int, i)
 *         printf("%i\n", *i);
 * @endcode
 *
 * And for a vector of strings:
 * @code
 * GP_VEC_FOREACH(strs, char*, str)
 *         printf("%s\n", *str);
 * @endcode
 */
#define GP_VEC_FOREACH(self, type, iterator) \
	for (type *iterator = (self); iterator < (self) + gp_vec_len(self); iterator++)

/**
 * @brief Expands a vector by one element at the end.
 *
 * A NULL vector, i.e. one that hasn't been allocated yet, is allocated with
 * the unit as the size of an element.
 *
 * The common case, where the element fits into the capacity the vector
 * already has, is done inline and only a vector that has to grow ends up in
 * gp_vec_expand().
 *
 * The new element is not initialized.
 *
 * @param self A vector or NULL.
 * @param unit A size of an element, used only if self is NULL.
 * @return A vector one element longer or NULL on a failure, the vector is
 *         left as it was then.
 */
GP_WUR static inline void *gp_vec_append(void *self, size_t unit)
{
	gp_vec *vec;

	if (!self)
		return gp_vec_new(1, unit);

	vec = GP_VEC(self);

	/* The same condition gp_vec_expand_() grows the capacity on. */
	if (vec->length + 1 >= vec->capacity)
		return gp_vec_expand(self, 1);

	vec->length++;

	return self;
}

/**
 * @brief Appends single element to a vector.
 *
 * A NULL vector, i.e. one that hasn't been allocated yet, is allocated with
 * the size of the element @p vec points to as the unit.
 *
 * @param vec A vector.
 * @param val A value to be appended.
 * @return NULL on a failure, the vector is left as it was then.
 */
#define GP_VEC_APPEND(vec, val) ({ \
	typeof(vec) gp_ret_tmp = gp_vec_append(vec, sizeof(*(vec))); \
	if (gp_ret_tmp) { \
		gp_ret_tmp[gp_vec_len(gp_ret_tmp)-1] = val; \
		vec = gp_ret_tmp; \
	} \
	gp_ret_tmp; \
})

#endif	/* GP_VEC_H */
