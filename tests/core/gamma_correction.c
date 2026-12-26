// SPDX-License-Identifier: GPL-2.1-or-later
/*
 * Copyright (C) 2026 Cyril Hrubis <metan@ucw.cz>
 */

/*

  Tests for the gamma and sRGB correction tables.

 */
#include <math.h>

#include <core/gp_core.h>
#include <core/gp_gamma_correction.h>

#include "tst_test.h"

struct testcase {
	gp_pixel_type pixel_type;
	gp_correction_desc desc;
};

static double to_lin(const gp_correction_desc *desc, double v)
{
	if (desc->corr_type == GP_CORRECTION_TYPE_GAMMA)
		return pow(v, desc->gamma);

	return v <= 0.04045 ? v / 12.92 : pow((v + 0.055)/1.055, 2.4);
}

static double to_enc(const gp_correction_desc *desc, double v)
{
	if (desc->corr_type == GP_CORRECTION_TYPE_GAMMA)
		return pow(v, 1/desc->gamma);

	return v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1/2.4) - 0.055;
}

static int check_table(const gp_gamma_table *table, const gp_correction_desc *desc,
                       double (*fn)(const gp_correction_desc *desc, double v),
                       unsigned int in_bits, unsigned int out_bits)
{
	unsigned int i, in_max = (1<<in_bits) - 1, out_max = (1<<out_bits) - 1;

	if (table->corr_type != desc->corr_type ||
	    table->in_bits != in_bits || table->out_bits != out_bits) {
		tst_msg("Wrong table %s %u -> %u bits, expected %s %u -> %u bits",
		        gp_correction_type_name(table->corr_type),
		        table->in_bits, table->out_bits,
		        gp_correction_type_name(desc->corr_type), in_bits, out_bits);
		return 1;
	}

	for (i = 0; i <= in_max; i++) {
		unsigned int val = out_bits > 8 ? table->u16[i] : table->u8[i];
		double exp = fn(desc, 1.00 * i / in_max) * out_max;

		/* Rounded to nearest, with a tolerance for float rounding */
		if (fabs(val - exp) > 0.51) {
			tst_msg("Wrong %u -> %u bits value [%u] = %u expected %f",
			        in_bits, out_bits, i, val, exp);
			return 1;
		}
	}

	return 0;
}

static int check_gamma(const gp_gamma *gamma, const struct testcase *test)
{
	unsigned int i;

	for (i = 0; i < gp_pixel_types[test->pixel_type].numchannels; i++) {
		unsigned int bits = gp_pixel_channel_bits(test->pixel_type, i);
		unsigned int lin_bits = gp_pixel_channel_lin_bits(test->pixel_type, i);

		if (bits == lin_bits) {
			if (gamma->lin[i] || gamma->enc[i]) {
				tst_msg("Unexpected table for linear channel %u", i);
				return 1;
			}
			continue;
		}

		if (!gamma->lin[i] || !gamma->enc[i]) {
			tst_msg("Missing table for channel %u", i);
			return 1;
		}

		if (check_table(gamma->lin[i], &test->desc, to_lin, bits, lin_bits) ||
		    check_table(gamma->enc[i], &test->desc, to_enc, lin_bits, bits))
			return 1;
	}

	return 0;
}

/*
 * Checks the table values and that the tables are still correct when one of
 * the references has been dropped and when acquired again after a release.
 */
static int test_correction(struct testcase *test)
{
	unsigned int i;

	for (i = 0; i < 2; i++) {
		gp_gamma *a = gp_correction_acquire(test->pixel_type, &test->desc);
		gp_gamma *b = gp_correction_acquire(test->pixel_type, &test->desc);
		int fail;

		if (!a || !b) {
			tst_msg("Failed to acquire correction tables");
			gp_gamma_decref(a);
			gp_gamma_decref(b);
			return TST_FAILED;
		}

		fail = a->lin[0] != b->lin[0] || a->enc[0] != b->enc[0];
		if (fail)
			tst_msg("Correction tables are not shared");

		gp_gamma_incref(a);
		gp_gamma_decref(a);
		gp_gamma_decref(b);

		fail |= check_gamma(a, test);

		gp_gamma_decref(a);

		if (fail)
			return TST_FAILED;
	}

	return TST_PASSED;
}

#define TEST(ptype, ...) \
	{.name = #ptype " " #__VA_ARGS__, \
	 .tst_fn = test_correction, \
	 .data = &(struct testcase){GP_PIXEL_##ptype, {__VA_ARGS__}}, \
	 .flags = TST_CHECK_MALLOC}

const struct tst_suite tst_suite = {
	.suite_name = "Gamma correction",
	.tests = {
		TEST(G8, GP_CORRECTION_TYPE_SRGB, 0),
		TEST(RGB888, GP_CORRECTION_TYPE_SRGB, 0),
		TEST(RGBA8888, GP_CORRECTION_TYPE_SRGB, 0),
		TEST(RGB565, GP_CORRECTION_TYPE_SRGB, 0),
		TEST(G4, GP_CORRECTION_TYPE_SRGB, 0),
		TEST(G8, GP_CORRECTION_TYPE_GAMMA, 2.2),
		TEST(RGB888, GP_CORRECTION_TYPE_GAMMA, 2.2),
		TEST(RGB565, GP_CORRECTION_TYPE_GAMMA, 2.2),
		{.name = NULL},
	}
};
