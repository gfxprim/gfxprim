#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.1-or-later
#
# Generates the JPEG 2000 test images in valid/, lossless, from the pattern
# below, the jp2 test computes the expected pixels with the same function.
#
# Needs opj_compress from openjpeg, run from this directory.
#

import os
import subprocess
import tempfile

W = 16
H = 12


def pat(x, y, c):
    """ Sample value 0-255 of the component c at x, y, must match jp2.c """
    return (x * x * 7 + y * y * 11 + x * y * 5 + x * 29 + y * 47 + c * 83) & 0xff


def pnm(path, magic, maxval, ncomp, sample):
    with open(path, 'wb') as f:
        f.write(b'%s\n%i %i\n%i\n' % (magic, W, H, maxval))
        size = 2 if maxval > 255 else 1
        for y in range(H):
            for x in range(W):
                for c in range(ncomp):
                    f.write(sample(x, y, c).to_bytes(size, 'big'))


def raw(path, ncomp, sample):
    """ opj_compress reads raw images planar, a component after component """
    with open(path, 'wb') as f:
        f.write(bytes(sample(x, y, c) for c in range(ncomp) for y in range(H)
                      for x in range(W)))


# The size hint test images, different color in each quarter
SW = 99
SH = 75
QUARTERS = [[200, 40, 90], [20, 220, 60], [30, 70, 210], [240, 230, 20]]


def quarter(x, y, w, h):
    return 2 * (2 * y >= h) + (2 * x >= w)


def quarters(path, sizes, sample):
    """ Planar raw image, sizes are the component sizes """
    with open(path, 'wb') as f:
        for c, (w, h) in enumerate(sizes):
            f.write(bytes(sample(quarter(x, y, w, h), c)
                          for y in range(h) for x in range(w)))


def box(name, data):
    return (len(data) + 8).to_bytes(4, 'big') + name + data


def add_palette(path, palette):
    """ Adds an RGB palette to the JP2 header of a single component image """
    with open(path, 'rb') as f:
        data = f.read()

    boxes = box(b'pclr', len(palette).to_bytes(2, 'big') + b'\3\7\7\7' +
                b''.join(bytes(c) for c in palette))
    boxes += box(b'cmap', b''.join(bytes([0, 0, 1, c]) for c in range(3)))

    i = data.index(b'jp2h') - 4
    size = int.from_bytes(data[i:i + 4], 'big')

    with open(path, 'wb') as f:
        f.write(data[:i] + (size + len(boxes)).to_bytes(4, 'big') +
                data[i + 4:i + size] + boxes + data[i + size:])


def compress(src, dst, *opts, nres=3):
    subprocess.run(['opj_compress', '-i', src, '-o', dst, '-n', str(nres), *opts],
                   check=True, stdout=subprocess.DEVNULL)


def patch_colr(path, enumcs):
    """ Rewrites the enumerated color space in the JP2 colr box """
    with open(path, 'r+b') as f:
        data = f.read()
        i = data.find(b'colr')
        if i < 0 or data[i + 4] != 1:
            raise RuntimeError('No enumerated colr box in ' + path)
        f.seek(i + 7)
        f.write(enumcs.to_bytes(4, 'big'))


with tempfile.TemporaryDirectory() as tmp:
    ppm = os.path.join(tmp, 'rgb.ppm')
    pnm(ppm, b'P6', 255, 3, pat)

    pgm = os.path.join(tmp, 'gray.pgm')
    pnm(pgm, b'P5', 255, 1, pat)

    # PGM with maxval 15 would be encoded with 8 bits, raw keeps 4
    gray4 = os.path.join(tmp, 'gray4.raw')
    raw(gray4, 1, lambda x, y, c: pat(x, y, c) >> 4)

    # The low byte is the pattern of the next component, it's dropped on load
    pgm16 = os.path.join(tmp, 'gray16.pgm')
    pnm(pgm16, b'P5', 65535, 1,
        lambda x, y, c: pat(x, y, c) << 8 | pat(x, y, c + 1))

    cmyk = os.path.join(tmp, 'cmyk.raw')
    raw(cmyk, 4, pat)

    compress(ppm, 'valid/rgb.jp2')
    compress(ppm, 'valid/rgb.j2k')
    compress(ppm, 'valid/sub.jp2', '-s', '2,2')
    compress(pgm, 'valid/gray.jp2')
    compress(gray4, 'valid/gray4.jp2', '-F', '%i,%i,1,4,u' % (W, H))
    compress(pgm16, 'valid/gray16.jp2')

    # The pattern samples are Y, Cb, Cr
    compress(ppm, 'valid/sycc.jp2')
    patch_colr('valid/sycc.jp2', 18)

    compress(cmyk, 'valid/cmyk.jp2', '-F', '%i,%i,4,8,u' % (W, H))
    patch_colr('valid/cmyk.jp2', 12)

    rgb = os.path.join(tmp, 'quarters.raw')
    quarters(rgb, 3 * [(SW, SH)], lambda q, c: QUARTERS[q][c])
    fmt = '%i,%i,3,8,u' % (SW, SH)

    compress(rgb, 'valid/hint.jp2', '-F', fmt, nres=4)
    compress(rgb, 'valid/hint.j2k', '-F', fmt, nres=4)
    compress(rgb, 'valid/hint_1res.jp2', '-F', fmt, nres=1)
    compress(rgb, 'valid/hint_offset.jp2', '-F', fmt, '-d', '1,1', nres=4)

    # G and B are stored in half of the size, opj_compress needs it to be even
    rgb420 = os.path.join(tmp, 'quarters420.raw')
    quarters(rgb420, [(100, 76), (50, 38), (50, 38)], lambda q, c: QUARTERS[q][c])
    compress(rgb420, 'valid/hint_420.jp2', '-F', '100,76,3,8,u@1x1:2x2:2x2', nres=4)
    patch_colr('valid/hint_420.jp2', 16)

    index = os.path.join(tmp, 'index.raw')
    quarters(index, [(SW, SH)], lambda q, c: q)
    compress(index, 'valid/hint_palette.jp2', '-F', '%i,%i,1,8,u' % (SW, SH), nres=4)
    patch_colr('valid/hint_palette.jp2', 16)
    add_palette('valid/hint_palette.jp2', QUARTERS)
