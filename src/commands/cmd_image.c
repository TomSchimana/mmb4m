/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_image.c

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
   be displayed on the console at startup (additional copyright messages may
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

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../common/mmb4l.h"
#include "../common/graphics.h"
#include "../common/parse.h"
#include "../common/utility.h"

typedef struct {
    const uint32_t *pixels;  // A copy, as the source and the target can overlap.
    int w, h;
    bool skip_black;
} ImageSource;

/** Reads the source rectangle, and the optional surface and flag from argument 'optional' on. */
static MmResult image_get_source(int argc, char **argv, int optional, ImageSource *image) {
    MmSurface *src = graphics_current;
    if (has_arg(optional)) {
        MmSurfaceId src_id = -1;
        ON_FAILURE_RETURN(parse_read_page(argv[optional], &src_id));
        src = &graphics_surfaces[src_id];
    }
    if (!src) return kGraphicsInvalidReadSurface;
    const int x = getint(argv[0], 0, src->width - 1);
    const int y = getint(argv[2], 0, src->height - 1);
    image->w = getint(argv[4], 1, src->width - x);
    image->h = getint(argv[6], 1, src->height - y);
    image->skip_black = has_arg(optional + 2) && getint(argv[optional + 2], 0, 1) == 1;
    // Again: a FUNCTION in a later argument can have made the source smaller, or closed it.
    if (x + image->w > src->width || y + image->h > src->height) return kGraphicsInvalidReadSurface;
    const int top = graphics_top_row(src, y, image->h);
    uint32_t *pixels = GetTempMemory((size_t) image->w * image->h * sizeof(uint32_t));
    for (int row = 0; row < image->h; ++row) {
        memcpy(pixels + (size_t) row * image->w,
               src->pixels + (size_t) (top + row) * src->width + x, image->w * sizeof(uint32_t));
    }
    image->pixels = pixels;
    return kOk;
}

static inline uint32_t image_pixel(const ImageSource *image, int x, int y) {
    return image->pixels[(size_t) y * image->w + x];
}

static inline void image_put(const ImageSource *image, int x, int y, uint32_t colour) {
    if (image->skip_black && graphics_is_transparent(colour, RGB_BLACK)) return;
    (void) graphics_draw_pixel(graphics_current, x, y, colour);
}

/** The colour between the four pixels around x, y, which has to be on the image. */
static uint32_t image_between(const ImageSource *image, float x, float y) {
    const int left = (int) x, top = (int) y;
    const int right = min(left + 1, image->w - 1), bottom = min(top + 1, image->h - 1);
    const float fx = x - left, fy = y - top;
    const uint32_t c00 = image_pixel(image, left, top), c10 = image_pixel(image, right, top);
    const uint32_t c01 = image_pixel(image, left, bottom);
    const uint32_t c11 = image_pixel(image, right, bottom);
    uint32_t colour = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const float upper = ((c00 >> shift) & 0xFF) * (1 - fx) + ((c10 >> shift) & 0xFF) * fx;
        const float lower = ((c01 >> shift) & 0xFF) * (1 - fx) + ((c11 >> shift) & 0xFF) * fx;
        // A little more than the sum: one just short of a whole number is that number.
        colour |= (uint32_t) (upper * (1 - fy) + lower * fy + 0.001f) << shift;
    }
    return colour ? (colour | 0xFF000000) : RGB_BLACK;
}

/**
 * IMAGE RESIZE x, y, width, height, new_x, new_y, new_width, new_height [, src_id] [, flag]
 *   - as RESIZE_FAST, with the colours between the pixels calculated.
 */
static MmResult cmd_image_resize(const char *p) {
    getargs(&p, 19, DELIM_COMMA);
    if (argc < 15) RETURN_RESULT(kArgumentCount);
    ImageSource image = { 0 };
    const int width = graphics_current->width, height = graphics_current->height;
    ON_FAILURE_RETURN(image_get_source(argc, argv, 16, &image));
    const int dx = getint(argv[8], INT32_MIN / 2, width - 1);
    const int dy = getint(argv[10], INT32_MIN / 2, height - 1);
    const int dw = getint(argv[12], 1, (int64_t) width - dx);
    const int dh = getint(argv[14], 1, (int64_t) height - dy);
    GRAPHICS_NEED_SURFACE();

    const float x_ratio = (float) image.w / dw, y_ratio = (float) image.h / dh;
    for (int y = max(0, -dy); y < dh; ++y) {
        const int row = graphics_y_up ? dh - 1 - y : y;  // Of the new image, from its top.
        for (int x = max(0, -dx); x < dw; ++x) {
            image_put(&image, dx + x, dy + y,
                      image_between(&image, min(x * x_ratio, image.w - 1),
                                    min(row * y_ratio, image.h - 1)));
        }
    }
    return kOk;
}

/**
 * IMAGE RESIZE_FAST x, y, width, height, new_x, new_y, new_width, new_height [, src_id] [, flag]
 */
static MmResult cmd_image_resize_fast(const char *p) {
    getargs(&p, 19, DELIM_COMMA);
    if (argc < 15) RETURN_RESULT(kArgumentCount);

    MmSurfaceId src_id = -1;
    if (has_arg(16) && mmb_features.has_cmd_page) {
        ON_FAILURE_RETURN(parse_read_page(argv[16], &src_id));
    } else if (has_arg(16)) {
        src_id = getint(argv[16], 0, GRAPHICS_MAX_ID);
        if (!graphics_surface_exists(src_id)) return kGraphicsInvalidReadSurface;
    }
    MmSurface *src_surface = (src_id == -1) ? graphics_current : &graphics_surfaces[src_id];
    MmSurface *dst_surface = graphics_current;
    if (!src_surface) return kGraphicsInvalidReadSurface;
    if (!dst_surface) return kGraphicsInvalidWriteSurface;

    const int sx = getint(argv[0], 0, src_surface->width - 1);
    const int sy = getint(argv[2], 0, src_surface->height - 1);
    const int sw = getint(argv[4], 1, src_surface->width - sx);
    const int sh = getint(argv[6], 1, src_surface->height - sy);
    const int dx = getint(argv[8], INT32_MIN, dst_surface->width - 1);
    const int dy = getint(argv[10], INT32_MIN, dst_surface->height - 1);
    const int dw = getint(argv[12], 1, dst_surface->width - dx);
    const int dh = getint(argv[14], 1, dst_surface->height - dy);
    const MmGraphicsColour transparent = (has_arg(18) && (getint(argv[18], 0, 1) == 1))
            ? (MmGraphicsColour) RGB_BLACK
            : NO_TRANSPARENCY;

    return graphics_blit_resize(src_surface, sx, sy, sw, sh,
                                dst_surface, dx, dy, dw, dh,
                                transparent);
}

/**
 * IMAGE ROTATE x, y, width, height, new_x, new_y, angle [, src_id] [, flag]
 *   - clockwise in degrees, within the width and height; the colours between the pixels are
 *     calculated, and what is not the image becomes black.
 */
static MmResult cmd_image_rotate(const char *p) {
    getargs(&p, 17, DELIM_COMMA);
    if (argc < 13) RETURN_RESULT(kArgumentCount);
    ImageSource image = { 0 };
    const int width = graphics_current->width, height = graphics_current->height;
    ON_FAILURE_RETURN(image_get_source(argc, argv, 14, &image));
    const int dx = getint(argv[8], INT32_MIN / 2, width - 1);
    const int dy = getint(argv[10], INT32_MIN / 2, height - 1);
    const double angle = getnumber(argv[12]) * M_PI / 180.0;
    GRAPHICS_NEED_SURFACE();
    const float cosine = (float) cos(angle), sine = (float) sin(angle);

    const float x_mid = (image.w - 1) / 2.0f, y_mid = (image.h - 1) / 2.0f;
    const float x_max = image.w - 1, y_max = image.h - 1;
    const float spare = 0.001f;  // What the sine of 90 degrees and the like is off by.
    for (int y = 0; y < image.h; ++y) {
        for (int x = 0; x < image.w; ++x) {
            const float sx = cosine * (x - x_mid) + sine * (y - y_mid) + x_mid;
            const float sy = cosine * (y - y_mid) - sine * (x - x_mid) + y_mid;
            const bool inside = sx > -spare && sy > -spare && sx < x_max + spare
                    && sy < y_max + spare;
            image_put(&image, dx + x, dy + y,
                      inside ? image_between(&image, min(max(sx, 0), x_max),
                                             min(max(sy, 0), y_max))
                             : (uint32_t) RGB_BLACK);
        }
    }
    return kOk;
}

/**
 * IMAGE ROTATE_FAST x, y, width, height, new_x, new_y, angle [, src_id] [, flag]
 *   - each pixel is the nearest one, and what is not the image is left as it is.
 */
static MmResult cmd_image_rotate_fast(const char *p) {
    getargs(&p, 17, DELIM_COMMA);
    if (argc < 13) RETURN_RESULT(kArgumentCount);
    ImageSource image = { 0 };
    const int width = graphics_current->width, height = graphics_current->height;
    ON_FAILURE_RETURN(image_get_source(argc, argv, 14, &image));
    const int dx = getint(argv[8], INT32_MIN / 2, width - 1);
    const int dy = getint(argv[10], INT32_MIN / 2, height - 1);
    const double angle = -getnumber(argv[12]) * M_PI / 180.0;
    GRAPHICS_NEED_SURFACE();
    const int sine = (int) lround(sin(angle) * 65536.0);
    const int cosine = (int) lround(cos(angle) * 65536.0);

    // Twice the distance from the middle, which can be between two pixels.
    for (int y = 0; y < image.h; ++y) {
        const int64_t y2 = 2 * y - (image.h - 1);
        for (int x = 0; x < image.w; ++x) {
            const int64_t x2 = 2 * x - (image.w - 1);
            const int sx = (int) ((cosine * x2 - sine * y2) >> 17) + image.w / 2;
            const int sy = (int) ((sine * x2 + cosine * y2) >> 17) + image.h / 2;
            if (sx < 0 || sy < 0 || sx >= image.w || sy >= image.h) continue;
            image_put(&image, dx + x, dy + y, image_pixel(&image, sx, sy));
        }
    }
    return kOk;
}

/**
 * IMAGE WARP_H x, y, width, height, x1, y1, height1, x2, y2, height2 [, src_id] [, flag]
 *   - into a trapezoid whose left and right sides are upright.
 * IMAGE WARP_V x, y, width, height, x1, y1, width1, x2, y2, width2 [, src_id] [, flag]
 *   - into one whose top and bottom are level.
 */
static MmResult cmd_image_warp(const char *p, bool vertical) {
    getargs(&p, 23, DELIM_COMMA);
    if (argc < 19) RETURN_RESULT(kArgumentCount);
    ImageSource image = { 0 };
    // 'along' runs from the first side to the second, 'across' on each of them.
    const int along_max = vertical ? graphics_current->height : graphics_current->width;
    const int across_max = vertical ? graphics_current->width : graphics_current->height;
    ON_FAILURE_RETURN(image_get_source(argc, argv, 20, &image));
    const int first = vertical ? 10 : 8, second = vertical ? 16 : 14;
    const int along1 = getint(argv[first], 0, along_max - 1);
    const int across1 = getint(argv[vertical ? 8 : 10], 0, across_max - 1);
    const int size1 = getint(argv[12], 1, across_max - across1);
    const int along2 = getint(argv[second], along1 + 1, along_max - 1);
    const int across2 = getint(argv[vertical ? 14 : 16], 0, across_max - 1);
    const int size2 = getint(argv[18], 1, across_max - across2);
    GRAPHICS_NEED_SURFACE();

    const int src_along = vertical ? image.h : image.w;
    const int src_across = vertical ? image.w : image.h;
    const int steps = along2 - along1;
    const float along_ratio = (float) src_along / (steps + 1);
    for (int i = 0; i < steps; ++i) {
        const float part = (steps > 1) ? (float) i / (steps - 1) : 0.0f;
        const int start = across1 - (int) (part * (across1 - across2));
        const int size = size1 - (int) (part * (size1 - size2));
        // Where a side is shorter the image is further away: it is passed over faster.
        const int src_i = min((int) (i * ((float) size2 / size) * along_ratio), src_along - 1);
        const int step = (int) ((float) src_across / size * 65536.0f);
        for (int j = 0; j < size; ++j) {
            const int src_j = min((int) (((int64_t) j * step) >> 16), src_across - 1);
            if (vertical) {
                image_put(&image, start + j, along1 + i, image_pixel(&image, src_j, src_i));
            } else {
                image_put(&image, along1 + i, start + j, image_pixel(&image, src_i, src_j));
            }
        }
    }
    return kOk;
}

void cmd_image(void) {
    // The CMM2 has none of this in MODE n,4 and n,1.
    if (mmb_features.has_cmd_page && mmb_features.has_cmd_framebuffer) {
        ON_FAILURE_ERROR(mmresult_ex(kInvalidMode, "Invalid for this screen mode"));
    }
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);

    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "RESIZE"))) {
        result = cmd_image_resize(p);
    } else if ((p = checkstring(cmdline, "RESIZE_FAST"))) {
        result = cmd_image_resize_fast(p);
    } else if ((p = checkstring(cmdline, "RESIZE FAST"))) {
        result = cmd_image_resize_fast(p);
    } else if ((p = checkstring(cmdline, "ROTATE"))) {
        result = cmd_image_rotate(p);
    } else if ((p = checkstring(cmdline, "ROTATE_FAST"))) {
        result = cmd_image_rotate_fast(p);
    } else if ((p = checkstring(cmdline, "ROTATE FAST"))) {
        result = cmd_image_rotate_fast(p);
    } else if ((p = checkstring(cmdline, "WARP_H"))) {
        result = cmd_image_warp(p, false);
    } else if ((p = checkstring(cmdline, "WARP H"))) {
        result = cmd_image_warp(p, false);
    } else if ((p = checkstring(cmdline, "WARP_V"))) {
        result = cmd_image_warp(p, true);
    } else if ((p = checkstring(cmdline, "WARP V"))) {
        result = cmd_image_warp(p, true);
    } else {
        ERROR_UNKNOWN_SUBCOMMAND("IMAGE");
        result = kSyntax;
    }
    ON_FAILURE_ERROR(result);
}
