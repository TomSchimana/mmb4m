/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_page.c

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#include "../common/mmb4l.h"
#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "../core/tokentbl.h"
#include "cmd_framebuffer_warp.h"

#include <ctype.h>
#include <string.h>

MmResult cmd_graphics_copy(const char *p);
MmResult cmd_graphics_list(const char *p);
MmResult cmd_graphics_write(const char *p);

/** Whether the screen is the PicoMite's, MODE n,4 or n,1. */
static inline bool is_picomite_screen(void) {
    return mmb_features.has_cmd_framebuffer;
}

/** PAGE COPY src_id TO dst_id [, when] [, transparent] */
static MmResult cmd_page_copy(const char *p) {
    const DelimType delim[] = { tokenTO, ',', 0 };
    const char *all = p;
    getargs(&p, 7, delim);
    if (argc < 3 || argc % 2 == 0) return kArgumentCount;
    const bool wait = has_arg(4) && toupper(*argv[4]) == 'B';
    if (!is_picomite_screen()) {
        if (wait) frame_wait();
        return cmd_graphics_copy(all);
    }
    MmSurfaceId from = -1, to = -1;
    ON_FAILURE_RETURN(parse_read_page(argv[0], &from));
    ON_FAILURE_RETURN(parse_write_page(argv[2], &to));
    if (has_arg(4) && !strchr("IBD", toupper(*argv[4]))) return kSyntax;
    MmGraphicsColour transparent = NO_TRANSPARENCY;
    if (has_arg(6) && (toupper(*argv[6]) == 'T' || *argv[6] == '1')) transparent = RGB_BLACK;
    if (wait) frame_wait();
    return graphics_copy(&graphics_surfaces[from], &graphics_surfaces[to], transparent);
}

/** PAGE WRITE n */
static MmResult cmd_page_write(const char *p) {
    if (!is_picomite_screen()) return cmd_graphics_write(p);
    MmSurfaceId id = -1;
    ON_FAILURE_RETURN(parse_write_page(p, &id));
    return graphics_surface_write(id);
}

/** The pages the display shows, which the others are not: 0, and 1 too in the 12-bit depth. */
static int first_hidden_page(void) {
    return graphics_colour_depth == 12 ? 2 : 1;
}

static MmSurfaceId get_page(const char *p, int first) {
    return graphics_page_surface(getint(p, first, max(first, graphics_page_count() - 1)));
}

/** PAGE DISPLAY n [, layer] */
static MmResult cmd_page_display(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) return kArgumentCount;
    const int layers = first_hidden_page();
    const int layer = argc == 3 ? getint(argv[2], 1, layers) : 1;
    const int page = getint(argv[0], -1, GRAPHICS_MAX_ID);
    if (page == -1 && !CurrentLinePtr) return mmresult_ex(kError, "Only valid in a program");
    if (page != -1 && !graphics_surface_exists(page)) return kGraphicsInvalidReadSurface;
    return graphics_page_display(layer - 1, page);
}

/** PAGE RESIZE page, w, h */
static MmResult cmd_page_resize(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) return kArgumentCount;
    const MmSurfaceId page = get_page(argv[0], first_hidden_page());
    const int width = getint(argv[2], 1, graphics_surfaces[0].width);
    const int height = getint(argv[4], 1, graphics_surfaces[0].height);
    return graphics_page_resize(page, width, height);
}

/** PAGE SCROLL page, x, y [, fill_colour] */
static MmResult cmd_page_scroll(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kArgumentCount;
    MmSurfaceId page_id = -1;
    MmResult result = parse_page(p, &page_id);
    if (SUCCEEDED(result)) {
        MmSurface *page = &graphics_surfaces[page_id];
        const int maxW = page->width;
        const int maxH = page->height;
        int x = getint(argv[2], -maxW / 2 - 1, maxW);
        int y = getint(argv[4], -maxH / 2 - 1, maxH);
        // The default -2 is wrap around.
        MmGraphicsColour colour = (argc == 7) ? graphics_get_scroll_colour(argv[6], -2) : -2;
        result = graphics_scroll(page, x, y, colour);
    }
    return result;
}

/** Three pages of one size: two to read and one, which may be one of them, to write. */
static MmResult get_three_pages(char *const *argv, int first_source, MmSurface **a, MmSurface **b,
                                MmSurface **to) {
    MmSurfaceId ids[3];
    for (int i = 0; i < 3; i++) ids[i] = get_page(argv[2 * i], i < 2 ? first_source : 0);
    for (int i = 0; i < 3; i++) {
        if (!graphics_surface_exists(ids[i])) return kGraphicsInvalidSurface;
    }
    *a = &graphics_surfaces[ids[0]];
    *b = &graphics_surfaces[ids[1]];
    *to = &graphics_surfaces[ids[2]];
    if ((*a)->width != (*to)->width || (*b)->width != (*to)->width
            || (*a)->height != (*to)->height || (*b)->height != (*to)->height) {
        return kGraphicsSurfaceSizeMismatch;
    }
    return kOk;
}

/** PAGE STITCH from_page_1, from_page_2, to_page, offset */
static MmResult cmd_page_stitch(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 7) return kArgumentCount;
    MmSurface *a, *b, *to;
    ON_FAILURE_RETURN(get_three_pages(argv, first_hidden_page(), &a, &b, &to));
    const int w = to->width, h = to->height;
    const int offset = getint(argv[6], 0, w);
    // Again: a FUNCTION in the offset can have resized a page.
    if (a->width != w || b->width != w || to->width != w
            || a->height != h || b->height != h || to->height != h) {
        return kGraphicsSurfaceSizeMismatch;
    }
    uint32_t *row = (uint32_t *) GetTempMemory(w * sizeof(uint32_t));
    for (int y = 0; y < to->height; y++) {
        // Built aside: the page written can be one of those read.
        memcpy(row, a->pixels + (size_t) y * w + offset, (w - offset) * sizeof(uint32_t));
        memcpy(row + w - offset, b->pixels + (size_t) y * w, offset * sizeof(uint32_t));
        memcpy(to->pixels + (size_t) y * w, row, w * sizeof(uint32_t));
    }
    to->dirty = true;
    return kOk;
}

/**
 * PAGE MERGE from_page_1, from_page_2, to_page [, colour]
 *
 * The second page over the first, but for its pixels of the colour. In the 12-bit depth
 * the colour is compared with its transparency, elsewhere by its red, green and blue.
 */
static MmResult cmd_page_merge(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kArgumentCount;
    MmSurface *a, *b, *to;
    ON_FAILURE_RETURN(get_three_pages(argv, first_hidden_page(), &a, &b, &to));
    const int w = to->width, h = to->height;
    const uint32_t given = argc == 7 ? (uint32_t) graphics_get_colour(argv[6], RGB_BLACK) : 0;
    const uint32_t mask = graphics_colour_depth == 12 ? 0xFFFFFFFF : 0xFFFFFF;
    const uint32_t colour = given & mask;
    // Again: a FUNCTION in the colour can have resized a page.
    if (a->width != w || b->width != w || to->width != w
            || a->height != h || b->height != h || to->height != h) {
        return kGraphicsSurfaceSizeMismatch;
    }
    const size_t n = (size_t) w * h;
    for (size_t i = 0; i < n; i++) {
        const uint32_t over = b->pixels[i];
        to->pixels[i] = (over & mask) != colour ? over : a->pixels[i];
    }
    to->dirty = true;
    return kOk;
}

/** PAGE AND_PIXELS, OR_PIXELS and XOR_PIXELS src_page_1, src_page_2, dst_page */
static MmResult cmd_page_pixels(const char *p, GraphicsPixelOp op) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) return kArgumentCount;
    MmSurface *a, *b, *to;
    ON_FAILURE_RETURN(get_three_pages(argv, 0, &a, &b, &to));
    // Only the 12-bit depth has transparency to combine: elsewhere the pixels stay opaque.
    const uint32_t opaque = graphics_colour_depth == 12 ? 0 : 0xFF000000;
    const size_t n = (size_t) to->width * to->height;
    for (size_t i = 0; i < n; i++) {
        const uint32_t x = a->pixels[i];
        const uint32_t y = b->pixels[i];
        uint32_t c = op == kPixelAnd ? x & y : op == kPixelOr ? x | y : x ^ y;
        // There black is 0, as RGB(BLACK) is, and any other colour is opaque.
        if (opaque && (c & 0xFFFFFF)) c |= opaque;
        else if (opaque) c = 0;
        to->pixels[i] = c;
    }
    to->dirty = true;
    return kOk;
}

void cmd_page(void) {
    if (!mmb_features.has_cmd_page) {
        // Name the devices that have PAGE instead of only refusing.
        error_throw_ex(kError, "Unsupported on current device/platform. "
                       "PAGE needs mmbasic -s CMM2 or -s MMB4W");
        return;
    }

    if (is_picomite_screen()) {
        static const char *const available[] = { "WRITE", "COPY", "SCROLL", "WARPH", "WARPV", "SPAN", "AFFINE" };
        bool found = false;
        for (size_t i = 0; i < sizeof(available) / sizeof(available[0]); i++) {
            found = found || checkstring(cmdline, available[i]);
        }
        if (!found) ON_FAILURE_ERROR(mmresult_ex(kInvalidMode, "Invalid for this screen mode"));
    }

    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "WRITE"))) {
        if (checkstring(p, "FRAMEBUFFER")) {
            result = graphics_surface_exists(GRAPHICS_SURFACE_WORLD)
                    ? graphics_surface_write(GRAPHICS_SURFACE_WORLD)
                    : mmresult_ex(kError, "Framebuffer not created");
        } else {
            result = cmd_page_write(p);
        }
    } else if ((p = checkstring(cmdline, "COPY"))) {
        result = cmd_page_copy(p);
    } else if ((p = checkstring(cmdline, "DISPLAY"))) {
        result = cmd_page_display(p);
    } else if ((p = checkstring(cmdline, "RESIZE"))) {
        result = cmd_page_resize(p);
    } else if ((p = checkstring(cmdline, "SCROLL"))) {
        result = cmd_page_scroll(p);
    } else if ((p = checkstring(cmdline, "STITCH"))) {
        result = cmd_page_stitch(p);
    } else if ((p = checkstring(cmdline, "MERGE"))) {
        result = cmd_page_merge(p);
    } else if ((p = checkstring(cmdline, "AND_PIXELS"))) {
        result = cmd_page_pixels(p, kPixelAnd);
    } else if ((p = checkstring(cmdline, "OR_PIXELS"))) {
        result = cmd_page_pixels(p, kPixelOr);
    } else if ((p = checkstring(cmdline, "XOR_PIXELS"))) {
        result = cmd_page_pixels(p, kPixelXor);
    } else if ((p = checkstring(cmdline, "WARPH"))) {
        result = framebuffer_warp(p, false, true);
    } else if ((p = checkstring(cmdline, "WARPV"))) {
        result = framebuffer_warp(p, true, true);
    } else if ((p = checkstring(cmdline, "SPAN"))) {
        result = framebuffer_span(p, true);
    } else if ((p = checkstring(cmdline, "AFFINE"))) {
        result = framebuffer_affine(p, true);
    } else if ((p = checkstring(cmdline, "LIST"))) {
        result = cmd_graphics_list(p);
    } else {
        ERROR_UNKNOWN_SUBCOMMAND("PAGE");
    }

    ON_FAILURE_ERROR(result);
}
