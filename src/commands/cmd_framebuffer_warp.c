/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_framebuffer_warp.c

Copyright 2021-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holders nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

4. The name MMBasic be used when referring to the interpreter in any
   documentation and promotional material and the original copyright message
   be displayed  on the console at startup (additional copyright messages may
   be added).

5. All advertising materials mentioning features or use of this software must
   display the following acknowledgement: This product includes software
   developed by Geoff Graham, Peter Mather and Thomas Hugo Williams.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

*******************************************************************************/

// FRAMEBUFFER WARPH, WARPV, SPAN and AFFINE of version 8, after Peter Mather's
// graphics/Warp.c, for surfaces of 32 bits a pixel. A colour is compared by its
// RGB, as the CMM2's port compares it. The Colour Maximite 2 also has the PAGE
// forms, between pages that PAGE RESIZE can have given different sizes.

#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "../core/maths.h"
#include "../core/tokentbl.h"
#include "cmd_framebuffer_warp.h"

#define WARP_WRAP   (-2)             // edge: wrap round (none given)
#define WARP_LEAVE  (-1)             // edge: leave the destination's pixel
#define WARP_NONE   (-1)             // fill and transparent: none given
#define WARP_ALPHA  (-2)             // transparent: the pixels of alpha 0, the CMM2's 12-bit modes
#define WARP_RGB332 ((int64_t) 1 << 32)  // transparent: the low byte is a colour of the CMM2's 8-bit modes
#define WARP_FAR    (1 << 24)        // first, left and width go no further than this either way
#define AFF_POS     ((int64_t) 1 << 60)
#define AFF_STEP    ((int64_t) 1 << 35)

typedef struct {
    const MmSurface *src_surface;
    const uint32_t *src;
    MmSurface *dst;
    int sw, sh;               // the source
    int w, h;                 // the destination
    int argc;
} Buffers;

/** The Colour Maximite 2's FRAMEBUFFER names its buffers N, the screen, and F. */
static MmResult get_cmm2_buffer(const char *p, MmSurfaceId *id) {
    skipspace(p);
    const char *letter = checkstring(p, "N") ? "N" : checkstring(p, "F") ? "F" : NULL;
    if (!letter) letter = getCstring(p);
    if (strcasecmp(letter, "N") == 0) {
        *id = 0;
    } else if (strcasecmp(letter, "F") != 0) {
        return kSyntax;
    } else if (graphics_surface_exists(GRAPHICS_SURFACE_WORLD)) {
        *id = GRAPHICS_SURFACE_WORLD;
    } else {
        return mmresult_ex(kError, "Framebuffer not created");
    }
    return kOk;
}

static MmResult get_buffers(const char *from, const char *to, bool may_be_same, bool pages,
                            Buffers *b) {
    MmSurfaceId src_id = -1;
    MmSurfaceId dst_id = -1;
    if (!pages) {
        if (mmb_features.graphics_type == kGraphicsTypePicomiteLcd) {
            return kUnsupportedOnCurrentDevice;
        }
        if (mmb_features.has_cmd_framebuffer && graphics_mode == 1) {
            return mmresult_ex(kInvalidMode, "Not available in mode 1");
        }
    }
    if (!pages && mmb_features.has_cmd_framebuffer) {
        if (parse_framebuffer(from, &src_id) == kSyntax) return kSyntax;
        if (parse_framebuffer(to, &dst_id) == kSyntax) return kSyntax;
    } else if (!pages) {
        ON_FAILURE_RETURN(get_cmm2_buffer(from, &src_id));
        ON_FAILURE_RETURN(get_cmm2_buffer(to, &dst_id));
    } else {
        ON_FAILURE_RETURN(parse_read_page(from, &src_id));
        ON_FAILURE_RETURN(parse_write_page(to, &dst_id));
    }
    const MmSurface *src = &graphics_surfaces[src_id];
    MmSurface *dst = &graphics_surfaces[dst_id];
    if (src->type == kGraphicsNone) return kGraphicsInvalidReadSurface;
    if (dst->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    if (!pages && mmb_features.has_cmd_framebuffer
            && (src->width != dst->width || src->height != dst->height)) {
        return kGraphicsSurfaceSizeMismatch;
    }
    if (src == dst && !may_be_same) {
        return mmresult_ex(kError, pages ? "Same page" : "Same framebuffer");
    }
    b->src_surface = src;
    b->src = src->pixels;
    b->sw = src->width;
    b->sh = src->height;
    b->dst = dst;
    b->w = dst->width;
    b->h = dst->height;
    return kOk;
}

/** Again after the last argument: a FUNCTION in one can have closed or resized the surfaces. */
static MmResult get_buffers_again(Buffers *b) {
    const MmSurface *src = b->src_surface;
    if (src->type == kGraphicsNone) return kGraphicsInvalidReadSurface;
    if (b->dst->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    if (src->width != b->sw || src->height != b->sh || b->dst->width != b->w
            || b->dst->height != b->h) {
        return kGraphicsSurfaceSizeMismatch;
    }
    b->src = src->pixels;
    return kOk;
}

/** The PAGE form's first separator is TO, or a comma for it as PAGE COPY takes it. */
#define WARP_GETARGS(p, n, pages) \
    const DelimType warp_delim[] = { pages ? tokenTO : ',', ',', 0 }; \
    getargs(&p, n, warp_delim)

/** An edge or fill colour, or -1. */
static int64_t get_edge(const char *p) {
    return graphics_get_colour(p, -1);
}

static int64_t get_trans(const char *p) {
    if (mmb_features.has_cmd_framebuffer) return framebuffer_transparent(p) & 0xFFFFFF;
    if (graphics_cmm2_is_8_bit()) return WARP_RGB332 | getint(p, 0, 255);
    const int64_t colour = graphics_get_colour(p, RGB_BLACK);
    return graphics_colour_depth == 12 ? WARP_ALPHA : colour & 0xFFFFFF;
}

static inline bool is_transparent(uint32_t pixel, int64_t trans) {
    if (trans == WARP_ALPHA) return (pixel >> 24) == 0;
    if (trans & WARP_RGB332) {
        return (((pixel >> 16) & 0xE0) | ((pixel >> 11) & 0x1C) | ((pixel >> 6) & 0x03)) == (trans & 0xFF);
    }
    return (pixel & 0xFFFFFF) == trans;
}

/** Copies w pixels, those of the transparent colour (WARP_NONE: none) excepted. */
static void copy_pixels(uint32_t *d, const uint32_t *s, int w, int64_t trans) {
    if (w <= 0) return;
    if (trans == WARP_NONE) {
        memcpy(d, s, w * sizeof(uint32_t));
        return;
    }
    for (int i = 0; i < w; i++) {
        if (!is_transparent(s[i], trans)) d[i] = s[i];
    }
}

static void fill_pixels(uint32_t *d, int w, uint32_t colour) {
    for (int i = 0; i < w; i++) d[i] = colour;
}

typedef struct {
    Buffers b;
    int n, step, first;       // the bands
    const int *offsets;       // each band's offset
    const int *rows;          // WARPH: each band's first source row, -1 to leave it; or NULL
    int64_t edge, trans;
} Warp;

/** WARPH: the destination's pixel x is the source's x - its band's offset. */
static void warp_h(const Warp *a) {
    const int w = a->b.w;
    const int sw = a->b.sw;
    for (int band = 0; band < a->n; band++) {
        const int y0 = a->first + band * a->step;
        const int y1 = min(y0 + a->step, a->b.h);
        const int row = a->rows ? a->rows[band] : 0;
        const int o = a->offsets[band];
        if (row < 0) continue;
        for (int y = y0; y < y1; y++) {
            // With rows, the band's next source rows, round to the top.
            const int sy = a->rows ? (row + y - y0) % a->b.sh : y;
            uint32_t *d = a->b.dst->pixels + (size_t) y * w;
            const uint32_t *s = a->b.src + (size_t) sy * sw;
            if (a->edge == WARP_WRAP) {  // o is 0 to sw - 1
                for (int x = 0, sx = o ? sw - o : 0; x < w; sx = 0) {
                    const int k = min(sw - sx, w - x);
                    copy_pixels(d + x, s + sx, k, a->trans);
                    x += k;
                }
                continue;
            }
            int x0 = o > 0 ? o : 0;             // the destination's pixels that have a
            int x1 = o + sw < w ? o + sw : w;   // source pixel
            if (x1 <= x0) {
                x0 = x1 = w;
            } else {
                copy_pixels(d + x0, s + x0 - o, x1 - x0, a->trans);
            }
            if (a->edge >= 0) {
                fill_pixels(d, min(x0, w), a->edge);
                fill_pixels(d + x1, w - x1, a->edge);
            }
        }
    }
}

/** WARPV: the destination's pixel y is the source's y + its band's offset. */
static void warp_v(const Warp *a) {
    const int w = a->b.w;
    const int sh = a->b.sh;
    for (int y = 0; y < a->b.h; y++) {
        uint32_t *d = a->b.dst->pixels + (size_t) y * w;
        for (int band = 0, x = a->first; band < a->n; band++, x += a->step) {
            const int end = min(x + a->step, w);
            int sy = y + a->offsets[band];
            if (a->edge == WARP_WRAP) {
                sy %= sh;
            } else if (sy < 0 || sy >= sh) {
                if (a->edge >= 0) fill_pixels(d + x, end - x, a->edge);
                continue;
            }
            const uint32_t *s = a->b.src + (size_t) sy * a->b.sw;
            for (int i = x; i < end; i++) {
                if (a->trans == WARP_NONE || !is_transparent(s[i], a->trans)) d[i] = s[i];
            }
        }
    }
}

MmResult framebuffer_warp(const char *p, bool vertical, bool pages) {
    WARP_GETARGS(p, 17, pages);
    if (argc < 5 || (vertical && argc > 15)) return kArgumentCount;  // empty ones at the end are none

    Warp a = { 0 };
    ON_FAILURE_RETURN(get_buffers(argv[0], argv[2], false, pages, &a.b));
    const int bands = vertical ? a.b.w : a.b.h;  // what the bands divide
    const int size = vertical ? a.b.sh : a.b.sw; // what the offsets move along
    const int limit = vertical ? a.b.h : a.b.w;  // and what they move on the destination

    DIMTYPE dims[MAXDIM];
    int64_t *offsets = NULL;
    a.n = parseintegerarray(argv[4], &offsets, 3, 1, dims, false);
    a.step = has_arg(6) ? getint(argv[6], 1, bands) : 1;
    a.first = has_arg(8) ? getint(argv[8], 0, bands - 1) : 0;
    const int64_t phase = has_arg(10) ? getinteger(argv[10]) : 0;
    a.edge = has_arg(12) ? get_edge(argv[12]) : WARP_WRAP;
    a.trans = has_arg(14) ? get_trans(argv[14]) : WARP_NONE;

    // Every element must start on the buffer.
    if ((int64_t) (a.n - 1) * a.step + a.first >= bands) {
        return mmresult_ex(kError, "Array has %d elements, step %d from %s %d fits %d", a.n, a.step,
                           vertical ? "column" : "row", a.first,
                           (bands - a.first + a.step - 1) / a.step);
    }

    // A source of another size has to hold every column or row the bands cover.
    const int covered = (int) min((int64_t) a.first + (int64_t) a.n * a.step, (int64_t) bands);
    if (vertical && covered > a.b.sw) {
        return mmresult_ex(kError, "Columns %d to %d are not all in the source (%d wide)",
                           a.first, covered - 1, a.b.sw);
    }
    if (!vertical && !has_arg(16) && covered > a.b.sh) {
        return mmresult_ex(kError, "Rows %d to %d are not all in the source (%d high)",
                           a.first, covered - 1, a.b.sh);
    }

    int64_t *rows = NULL;
    if (has_arg(16)) {
        const int m = parseintegerarray(argv[16], &rows, 9, 1, dims, false);
        if (m != a.n) {
            return mmresult_ex(kError, "Row array has %d elements, offset array has %d", m, a.n);
        }
        for (int i = 0; i < a.n; i++) {
            if (rows[i] < -1 || rows[i] >= a.b.sh) {
                return mmresult_ex(kError, "Row array element %d is %lld: rows are -1 to %d",
                                   i + mmb_options.base, (long long) rows[i], a.b.sh - 1);
            }
        }
    }

    ON_FAILURE_RETURN(get_buffers_again(&a.b));

    // Band i takes element (i + phase) MOD n. An offset is reduced to 0 to
    // size - 1 when wrapping and else cut to -size to size.
    int *values = (int *) GetTempMemory(a.n * 2 * sizeof(int));
    int element = (int) (phase % a.n);
    if (element < 0) element += a.n;
    for (int i = 0; i < a.n; i++, element = (element + 1) % a.n) {
        int64_t o = offsets[element];
        if (a.edge == WARP_WRAP) {
            o %= size;
            if (o < 0) o += size;
        } else {
            const int64_t lo = vertical ? -limit : -size;
            const int64_t hi = vertical ? size : limit;
            o = o > hi ? hi : o < lo ? lo : o;
        }
        values[i] = (int) o;
        if (rows) values[a.n + i] = (int) rows[element];
    }
    a.offsets = values;
    a.rows = rows ? values + a.n : NULL;

    if (vertical) {
        warp_v(&a);
    } else {
        warp_h(&a);
    }
    a.b.dst->dirty = true;
    return kOk;
}

MmResult framebuffer_span(const char *p, bool pages) {
    WARP_GETARGS(p, 17, pages);
    if (argc < 7) return kArgumentCount;

    Buffers b = { 0 };
    ON_FAILURE_RETURN(get_buffers(argv[0], argv[2], true, pages, &b));

    DIMTYPE dims[MAXDIM];
    int64_t *left = NULL;
    int64_t *right = NULL;
    const int n = parseintegerarray(argv[4], &left, 3, 1, dims, false);
    const int m = parseintegerarray(argv[6], &right, 4, 1, dims, false);
    if (m != n) {
        return mmresult_ex(kError, "Right array has %d elements, left array has %d", m, n);
    }
    const int step = has_arg(8) ? getint(argv[8], 1, b.h) : 1;
    const int first = has_arg(10) ? getint(argv[10], -WARP_FAR, WARP_FAR) : 0;
    const int64_t fill = has_arg(12) ? get_edge(argv[12]) : WARP_NONE;
    const int64_t trans = has_arg(14) ? get_trans(argv[14]) : WARP_NONE;
    const bool outside = has_arg(16) ? getint(argv[16], 0, 1) : false;
    ON_FAILURE_RETURN(get_buffers_again(&b));

    const int w = b.w;
    for (int band = 0; band < n; band++) {
        const int64_t y0 = first + (int64_t) band * step;
        if (y0 >= b.h) break;
        if (y0 + step <= 0) continue;
        const int64_t l = left[band];
        const int64_t r = right[band];
        const int lo = l < 0 ? 0 : l > w ? w : (int) l;          // the span is lo to hi - 1
        int hi = r < 0 ? 0 : r >= w ? w : (int) r + 1;
        if (hi < lo) hi = lo;
        const int end = y0 + step > b.h ? b.h : (int) (y0 + step);
        for (int y = y0 < 0 ? 0 : (int) y0; y < end; y++) {
            uint32_t *d = b.dst->pixels + (size_t) y * w;
            // A place that a smaller source does not have is left as it is, and on one
            // buffer there is nothing to copy, only the fill to draw.
            const uint32_t *s =
                    y < b.sh && b.src != b.dst->pixels ? b.src + (size_t) y * b.sw : NULL;
            if (!outside) {
                if (s) copy_pixels(d + lo, s + lo, min(hi, b.sw) - lo, trans);
                if (fill >= 0) {
                    fill_pixels(d, lo, fill);
                    fill_pixels(d + hi, w - hi, fill);
                }
            } else {
                if (s) {
                    copy_pixels(d, s, min(lo, b.sw), trans);
                    copy_pixels(d + hi, s + hi, min(w, b.sw) - hi, trans);
                }
                if (fill >= 0) fill_pixels(d + lo, hi - lo, fill);
            }
        }
    }
    b.dst->dirty = true;
    return kOk;
}

/** 0 to m - 1. */
static int64_t modulo(int64_t a, int64_t m) {
    a %= m;
    return a < 0 ? a + m : a;
}

/** a / b rounded down, for b > 0. */
static int64_t floor_div(int64_t a, int64_t b) {
    const int64_t q = a / b;
    return a % b < 0 ? q - 1 : q;
}

static int64_t clamp(int64_t a, int64_t m) {
    return a > m ? m : a < -m ? -m : a;
}

/** Cuts the columns *i0 to *i1 - 1 down to those i for which f + i * d is 0 to m - 1. */
static void cut_to_inside(int64_t f, int64_t d, int64_t m, int64_t *i0, int64_t *i1) {
    if (d == 0) {
        if (f < 0 || f >= m) *i1 = *i0;
        return;
    }
    const int64_t lo = d > 0 ? -floor_div(f, d) : -floor_div(m - 1 - f, -d);
    const int64_t hi = d > 0 ? floor_div(m - 1 - f, d) : floor_div(f, -d);
    if (lo > *i0) *i0 = lo;
    if (hi + 1 < *i1) *i1 = hi + 1;
}

/**
 * Column i of row j of band b shows the source's pixel at
 * (u - j * dv + i * du, v + j * du + i * dv) / 65536, rounded down.
 */
MmResult framebuffer_affine(const char *p, bool pages) {
    WARP_GETARGS(p, 23, pages);
    if (argc < 11) return kArgumentCount;

    Buffers b = { 0 };
    ON_FAILURE_RETURN(get_buffers(argv[0], argv[2], false, pages, &b));

    DIMTYPE dims[MAXDIM];
    int64_t *q[4] = { NULL };  // u, v, du, dv
    int n = 0;
    for (int i = 0; i < 4; i++) {
        const int m = parseintegerarray(argv[4 + 2 * i], &q[i], 3 + i, 1, dims, false);
        if (i == 0) {
            n = m;
        } else if (m != n) {
            return mmresult_ex(kError, "Array %d has %d elements, array 1 has %d", i + 1, m, n);
        }
    }
    const int step = has_arg(12) ? getint(argv[12], 1, b.h) : 1;
    const int first = has_arg(14) ? getint(argv[14], -WARP_FAR, WARP_FAR) : 0;
    const int left = has_arg(16) ? getint(argv[16], -WARP_FAR, WARP_FAR) : 0;
    const int width = has_arg(18) ? getint(argv[18], 1, WARP_FAR) : b.w;
    const int64_t edge = has_arg(20) ? get_edge(argv[20]) : WARP_WRAP;
    const int64_t trans = has_arg(22) ? get_trans(argv[22]) : WARP_NONE;
    ON_FAILURE_RETURN(get_buffers_again(&b));

    const bool wrap = edge == WARP_WRAP;
    const int64_t mw = (int64_t) b.sw << 16;
    const int64_t mh = (int64_t) b.sh << 16;
    const int64_t ia = left < 0 ? -(int64_t) left : 0;  // the window's columns on the buffer
    const int64_t ib = min((int64_t) width, (int64_t) b.w - left);
    if (ia >= ib) return kOk;

    for (int band = 0; band < n; band++) {
        const int64_t y0 = first + (int64_t) band * step;
        if (y0 >= b.h) break;
        if (y0 + step <= 0) continue;
        int64_t u = q[0][band], v = q[1][band], du = q[2][band], dv = q[3][band];
        int64_t u_down = dv, v_down = du;  // the steps down the band
        if (wrap) {
            u = modulo(u, mw);
            v = modulo(v, mh);
            u_down = modulo(dv, mw);
            v_down = modulo(du, mh);
            du = modulo(du, mw);
            dv = modulo(dv, mh);
        } else {
            // Limited so that no sum here can overflow.
            u = clamp(u, AFF_POS);
            v = clamp(v, AFF_POS);
            du = v_down = clamp(du, AFF_STEP);
            dv = u_down = clamp(dv, AFF_STEP);
        }
        const int end = y0 + step > b.h ? (int) (b.h - y0) : step;
        for (int j = y0 < 0 ? (int) -y0 : 0; j < end; j++) {
            uint32_t *d = b.dst->pixels + (size_t) (y0 + j) * b.w;
            int64_t U = u - j * u_down;  // the row's column 0
            int64_t V = v + j * v_down;
            int64_t i0 = ia, i1 = ib;
            if (wrap) {
                U = modulo(U + i0 * du, mw);
                V = modulo(V + i0 * dv, mh);
            } else {
                cut_to_inside(U, du, mw, &i0, &i1);
                cut_to_inside(V, dv, mh, &i0, &i1);
                if (i0 >= i1) i0 = i1 = ia;  // none of the row is in the source
                if (edge >= 0) {
                    fill_pixels(d + left + ia, i0 - ia, edge);
                    fill_pixels(d + left + i1, ib - i1, edge);
                }
                U += i0 * du;
                V += i0 * dv;
            }
            for (int64_t i = i0; i < i1; i++) {
                const uint32_t c = b.src[(size_t) (V >> 16) * b.sw + (U >> 16)];
                if (trans == WARP_NONE || !is_transparent(c, trans)) d[left + i] = c;
                U += du;
                V += dv;
                if (wrap) {
                    if (U >= mw) U -= mw;
                    if (V >= mh) V -= mh;
                }
            }
        }
    }
    b.dst->dirty = true;
    return kOk;
}
