@ include header.t
/*
 * Copyright (C) 2011-2024 Cyril Hrubis <metan@ucw.cz>
 * Copyright (C) 2011      Tomas Gavenciak <gavento@ucw.cz>
 */

/**
 * @file gp_convert.gen.h
 * @brief Macros and functions for conversions between pixel types.
 */
@
@ # RGB -> CMYK requires special handling
@ def rgb_to_cmyk(in_pix, out_pix):
@     R = in_pix.chans['R']
@     G = in_pix.chans['G']
@     B = in_pix.chans['B']
@     C = out_pix.chans['C']
@     M = out_pix.chans['M']
@     Y = out_pix.chans['Y']
@     K = out_pix.chans['K']
@     max_size = max(R.size, G.size, B.size)
@     max_val = 2 ** max_size - 1
	gp_pixel gp_r = GP_SCALE_VAL_{{ R.size }}_{{ max_size }}(GP_GET_BITS({{ R.off }}+o1, {{ R.size }}, p1)); \
	gp_pixel gp_g = GP_SCALE_VAL_{{ G.size }}_{{ max_size }}(GP_GET_BITS({{ G.off }}+o1, {{ G.size }}, p1)); \
	gp_pixel gp_b = GP_SCALE_VAL_{{ B.size }}_{{ max_size }}(GP_GET_BITS({{ B.off }}+o1, {{ B.size }}, p1)); \
	gp_pixel gp_k = GP_MAX3(gp_r, gp_g, gp_b); \
	GP_SET_BITS({{ C.off }}+o2, {{ C.size }}, p2, GP_SCALE_VAL_{{ max_size }}_{{ C.size }}((gp_k - gp_r))); \
	GP_SET_BITS({{ M.off }}+o2, {{ M.size }}, p2, GP_SCALE_VAL_{{ max_size }}_{{ M.size }}((gp_k - gp_g))); \
	GP_SET_BITS({{ Y.off }}+o2, {{ Y.size }}, p2, GP_SCALE_VAL_{{ max_size }}_{{ Y.size }}((gp_k - gp_b))); \
	GP_SET_BITS({{ K.off }}+o2, {{ K.size }}, p2, GP_SCALE_VAL_{{ max_size }}_{{ K.size }}({{ max_val }} - gp_k)); \
@ end
@
@ # Rounds to the nearest value of
@ # out_max * (K_max - K) * (C_max - C) / (K_max * C_max)
@ #
@ # When the three channel sizes are equal the value is
@ # (K_max - K) * (C_max - C) / max, divided by GP_DIV_ROUND_MAX().
@ def cmyk_chan_to_rgb_chan(pt_cmyk, c_cmyk, c_rgb):
@     K = pt_cmyk.chans['K']
@     if K.size == c_cmyk.size == c_rgb.size:
@         n = K.size
(GP_DIV_ROUND_MAX((({{ K.C_max }} - GP_GET_BITS({{ K.off }}+o1, {{ K.size }}, p1)) * \
 ({{ c_cmyk.C_max }} - GP_GET_BITS({{ c_cmyk.off }}+o1, {{ c_cmyk.size }}, p1))), {{ n }})) \
@     else:
@         div = K.max * c_cmyk.max
(({{ c_rgb.C_max }} * ({{ K.C_max }} - GP_GET_BITS({{ K.off }}+o1, {{ K.size }}, p1)) * \
 ({{ c_cmyk.C_max }} - GP_GET_BITS({{ c_cmyk.off }}+o1, {{ c_cmyk.size }}, p1)) + {{ div // 2 }}) / {{ div }}) \
@     end
@
@ def pixel_type_to_type(pt1, pt2):
/*
 * Converts {{ pt1.name }} -> {{ pt2.name }}
 *
 * macro reads p1 ({{ pt1.name }} at bit-offset o1)
 * and writes to p2 ({{ pt2.name }} at bit-offset o2)
 * the relevant part of p2 is assumed to be cleared (zero)
 */
#define GP_PIXEL_{{ pt1.name }}_TO_{{ pt2.name }}_OFFSET(p1, o1, p2, o2) do { \
@     # special cases
@     if pt1.is_rgb() and pt2.is_cmyk():
@         rgb_to_cmyk(pt1, pt2)
@     else:
@         for c2 in pt2.chanslist:
@             # case 1: just copy a channel
@             if c2[0] in pt1.chans.keys():
@                 c1 = pt1.chans[c2[0]]
        /* {{ c2[0] }}:={{ c1[0] }} */ GP_SET_BITS({{ c2.off }}+o2, {{ c2.size }}, p2,\
                GP_SCALE_VAL_{{ c1.size }}_{{ c2.size }}(GP_GET_BITS({{ c1.off }}+o1, {{ c1.size }}, p1))); \
@             # case 2: set A to full opacity (not present in source)
@             elif c2[0]=='A':
        /* A:={{ c2.C_max }} */GP_SET_BITS({{ c2.off }}+o2, {{ c2.size }}, p2, {{ c2.C_max }}); \
@             # case 3: calculate V as average of RGB
@             elif c2[0]=='V' and pt1.is_rgb():
	/* V:=RGB_avg */ GP_SET_BITS({{ c2.off }}+o2, {{ c2.size }}, p2, ( \
@                 for c1 in [pt1.chans['R'], pt1.chans['G'], pt1.chans['B']]:
                /* {{ c1.name }} */ GP_SCALE_VAL_{{ c1.size }}_{{ c2.size }}(GP_GET_BITS({{ c1.off }}+o1, {{ c1.size }}, p1)) + \
@                 end
        0)/3);\
@             # case 4: set each RGB to V -#}
@             elif c2[0] in 'RGB' and pt1.is_gray():
@                 c1 = pt1.chans['V']
        /* {{ c2[0] }}:=V */ GP_SET_BITS({{ c2.off }}+o2, {{ c2.size }}, p2,\
                GP_SCALE_VAL_{{ c1.size }}_{{ c2.size }}(GP_GET_BITS({{ c1.off }}+o1, {{ c1.size }}, p1))); \
@             # case 5: CMYK to RGB
@             elif c2[0] in 'RGB' and pt1.is_cmyk():
@                 K = pt1.chans['K']
@                 if c2[0] == 'R':
@                     V = pt1.chans['C']
@                 elif c2[0] == 'G':
@                     V = pt1.chans['M']
@                 else:
@                     V = pt1.chans['Y']
@                 end
	GP_SET_BITS({{ c2.off }}+o2, {{ c2.size }}, p2,\
                    {@ cmyk_chan_to_rgb_chan(pt1, V, c2) @}
		    ); \
@             # case 6: CMYK to V
@             elif c2[0] == 'V' and pt1.is_cmyk():
	GP_SET_BITS({{ c2.off }}+o2, {{ c2.size }}, p2, (\
                    {@ cmyk_chan_to_rgb_chan(pt1, pt1.chans['C'], c2) @}
                    + {@ cmyk_chan_to_rgb_chan(pt1, pt1.chans['M'], c2) @}
                    + {@ cmyk_chan_to_rgb_chan(pt1, pt1.chans['Y'], c2) @}
		    )/3); \
@             # case 7: invalid mapping
@             else:
GP_ABORT("{{'Channel conversion ' + pt1.name + ' to ' + pt2.name + ' not supported.'}}"); \
@     end
} while (0)

/* a version without offsets */
#define GP_PIXEL_{{ pt1.name }}_TO_{{ pt2.name }}(p1, p2) \
        GP_PIXEL_{{ pt1.name }}_TO_{{ pt2.name }}_OFFSET(p1, 0, p2, 0)

@ end

#include <core/gp_clamp.h>
#include <core/gp_get_set_bits.h>
#include <core/gp_pixmap.h>
#include <core/gp_pixel.h>

@
@ # Loop around "central" pixel types
@
@ for pt in [pixeltypes_dict['RGB888'], pixeltypes_dict['RGBA8888'], pixeltypes_dict['G8']]:
@     for i in pixeltypes:
@         if not i.is_unknown() and not i.is_palette():
@             pixel_type_to_type(pt, i)
@             if i.name not in ['RGB888', 'RGBA8888', 'G8']:
@                 pixel_type_to_type(i, pt)
@     end

/**
 * @brief Convert {{ pt.name }} to any other pixel type.
 *
 * Does not work on palette types at all (yet)
 *
 * @param pixel A pixel value.
 * @param type A pixel type to convert the value to.
 *
 * @return A converted pixel value.
 */
gp_pixel gp_{{ pt.name }}_to_pixel(gp_pixel pixel, gp_pixel_type type);

/**
 * @brief Converts to {{ pt.name }} from any other pixel type.
 *
 * Does not work on palette types at all (yet)
 *
 * @param pixel A pixel value.
 * @param type A pixel type for the value.
 *
 * @return A converted pixel value.
 */
gp_pixel gp_pixel_to_{{ pt.name }}(gp_pixel pixel, gp_pixel_type type);

@ end

/* Experimental macros testing generated scripts */
@ pixel_type_to_type(pixeltypes_dict['RGB565_LE'], pixeltypes_dict['RGB888'])
@ pixel_type_to_type(pixeltypes_dict['RGB565_BE'], pixeltypes_dict['RGB888'])
@ pixel_type_to_type(pixeltypes_dict['RGBA8888'], pixeltypes_dict['G2_UB'])
