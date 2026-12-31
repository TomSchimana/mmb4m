/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_blit.c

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

#include "../common/error.h"
#include "../common/flash.h"
#include "../common/graphics.h"
#include "../common/screen_memory.h"
#include "../common/sprite.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"

MmResult framebuffer_merge_lcd(int x, int y, int w, int h, MmGraphicsColour transparent,
                               const char *mode, const char *rate);  // cmd_framebuffer.c

/** On the CMM2 a BLIT buffer is a sprite, read with one command and shown with the other. */
static inline bool blit_is_sprite(void) {
    return mmb_options.simulate == kSimulateCmm2;
}

/** BLIT CLOSE [#]id */
static MmResult cmd_blit_close(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;
    MmSurfaceId blit_id = -1;
    MmResult result = parse_blit_id(p, true, &blit_id);
    if (SUCCEEDED(result)) {
        MmSurface *surface = &graphics_surfaces[blit_id];
        if (surface->type == kGraphicsBuffer) {
            result = graphics_surface_destroy(surface);
        } else {
            result = kGraphicsInvalidSurface;
        }
    }
    return result;
}

/** BLIT CLOSE ALL */
static MmResult cmd_blit_close_all(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    MmResult result = kOk;
    const MmSurfaceId start_id = (mmb_features.graphics_type == kGraphicsTypeMmb4l)
            ? 0
            : CMM2_BLIT_BASE + 1; // 64
    const MmSurfaceId end_id = (mmb_features.graphics_type == kGraphicsTypeMmb4l)
            ? GRAPHICS_MAX_ID
            : CMM2_BLIT_BASE + CMM2_BLIT_COUNT; // 127
    for (MmSurfaceId surface_id = start_id; surface_id <= end_id; ++surface_id) {
        MmSurface *surface = &graphics_surfaces[surface_id];
        if (surface->type == kGraphicsBuffer) {
            MmResult local_result = graphics_surface_destroy(surface);
            if (FAILED(local_result) && SUCCEEDED(result)) result = local_result;
        }
    }
    return result;
}

/** The address of an image in memory; the screen's own is none here, see screen_memory.h. */
static uintptr_t get_image_addr(const char *p) {
    const uintptr_t address = get_peek_addr(p);
    if (screen_memory_has(address)) ERROR_NOT_SUPPORTED_ON_PLATFORM;
    return address;
}

/** BLIT COMPRESSED address, x, y [, transparent] */
MmResult cmd_blit_compressed(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kArgumentCount;
    char *data = (char *) get_image_addr(argv[0]);
    const int x = getint(argv[2], INT32_MIN, INT32_MAX);
    const int y = getint(argv[4], INT32_MIN, INT32_MAX);
    const int transparent = (argc == 7) ? getint(argv[6], -1, 15) : -1;

    const uint16_t *size = (uint16_t *) data;
    const int w = size[0] & 0x7FFF;
    const int h = size[1] & 0x7FFF;
    data += 4;

    return graphics_blit_memory_compressed(graphics_current, data, x, y, w, h, transparent);
}

/** BLIT MEMORY332 address, x, y [, transparent]: an image of 256 colours, on a PicoMite in the HDMI mode 5 only. */
static MmResult cmd_blit_memory332(const char *p) {
    if (mmb_features.graphics_type != kGraphicsTypeMmb4l
            && !(mmb_features.graphics_type == kGraphicsTypePicomiteHdmi && graphics_mode == 5)) {
        return mmresult_ex(kError, "Only available with an RGB332 display");
    }
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kArgumentCount;
    const uint8_t *data = (const uint8_t *) get_image_addr(argv[0]);
    const int x = getint(argv[2], INT32_MIN, INT32_MAX);
    const int y = getint(argv[4], INT32_MIN, INT32_MAX);
    const int transparent = argc == 7 ? getint(argv[6], 0, 255) : -1;
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    uint16_t size[2];
    memcpy(size, data, sizeof(size));
    const int w = size[0] & 0x7FFF, h = size[1] & 0x7FFF;
    if (w > graphics_current->width || h > graphics_current->height) {
        return mmresult_ex(kError, "Invalid dimensions, w=%d, h=%d", w, h);
    }
    return graphics_blit_memory_rgb332(graphics_current, data + 4, x, y, w, h, transparent);
}

/** BLIT FLASH slot, to, x1, y1, x2, y2, w, h [, transparent]: a part of an image from FLASH LOAD IMAGE. */
static MmResult cmd_blit_flash(const char *p) {
    getargs(&p, 17, DELIM_COMMA);
    if (argc != 15 && argc != 17) return kArgumentCount;

    const int slot = getint(argv[0], 1, FLASH_NUM_IMAGE_SLOTS);
    MmSurfaceId dst_id = -1;
    MmResult result = mmb_features.has_cmd_framebuffer ? parse_framebuffer(argv[2], &dst_id)
                                                      : parse_page(argv[2], &dst_id);
    if (FAILED(result)) return result == kGraphicsInvalidSurface ? kGraphicsInvalidWriteSurface : result;
    const MMINTEGER x1 = getinteger(argv[4]), y1 = getinteger(argv[6]);
    const int x2 = getint(argv[8], INT32_MIN, INT32_MAX);
    const int y2 = getint(argv[10], INT32_MIN, INT32_MAX);
    const MMINTEGER w = getinteger(argv[12]), h = getinteger(argv[14]);
    const int transparent = argc == 17 ? getint(argv[16], -1, 15) : -1;
    int width = 0, height = 0;
    const uint8_t *pixels = NULL;
    ON_FAILURE_RETURN(flash_get_image(slot - 1, &width, &height, &pixels));
    if (x1 < 0 || y1 < 0 || x1 > width || y1 > height || w > width - x1 || h > height - y1) {
        return mmresult_ex(kError, "Number out of bounds");
    }
    if (w < 1 || h < 1) return kOk;
    return graphics_draw_rgb121(&graphics_surfaces[dst_id], pixels, (width + 1) / 2, (int) x1,
                                (int) y1, x2, y2, (int) w, (int) h, transparent);
}

/** BLIT FRAMEBUFFER from, to, x1, y1, x2, y2, w, h [, transparent] */
MmResult cmd_blit_framebuffer(const char *p) {
    if (!mmb_features.has_cmd_framebuffer) return kUnsupportedOnCurrentDevice;

    getargs(&p, 17, DELIM_COMMA);
    if (argc < 15) return kArgumentCount;

    MmSurfaceId src_id = -1;
    MmResult result = parse_framebuffer(argv[0], &src_id);
    if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidReadSurface;
    if (FAILED(result)) return result;
    MmSurface *src_surface = &graphics_surfaces[src_id];

    MmSurfaceId dst_id = -1;
    result = parse_framebuffer(argv[2], &dst_id);
    if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidWriteSurface;
    if (FAILED(result)) return result;
    MmSurface *dst_surface = &graphics_surfaces[dst_id];

    if (src_surface == dst_surface) return kGraphicsReadAndWriteSurfaceSame;

    const int x1 = getinteger(argv[4]);
    const int y1 = getinteger(argv[6]);
    const int x2 = getinteger(argv[8]);
    const int y2 = getinteger(argv[10]);
    const int w = getinteger(argv[12]);
    const int h = getinteger(argv[14]);
    int8_t t4bit = (argc == 17) ? getint(argv[16], 0, 15) : -1;

    const unsigned flags = (t4bit == -1) ? 0x0 : 0x4;
    const MmGraphicsColour transparent = (t4bit == -1) ? RGB_BLACK : GRAPHICS_RGB121_COLOURS[t4bit];

    return graphics_blit(x1, y1, x2, y2, w, h, src_surface, dst_surface, flags, transparent);
}

/** BLIT MERGE colour, x, y, w, h [, mode [, update rate]], see FRAMEBUFFER MERGE */
static MmResult cmd_blit_merge(const char *p) {
    if (mmb_features.graphics_type != kGraphicsTypePicomiteLcd) return kUnsupportedOnCurrentDevice;
    getargs(&p, 13, DELIM_COMMA);
    if (argc < 9 || argc % 2 == 0) return kArgumentCount;
    const MmGraphicsColour transparent = GRAPHICS_RGB121_COLOURS[getint(argv[0], 0, 15)];
    const int x = getint(argv[2], INT16_MIN, INT16_MAX);
    const int y = getint(argv[4], INT16_MIN, INT16_MAX);
    const int w = getint(argv[6], INT16_MIN, INT16_MAX);
    const int h = getint(argv[8], INT16_MIN, INT16_MAX);
    return framebuffer_merge_lcd(x, y, w, h, transparent, has_arg(10) ? argv[10] : NULL,
                                 has_arg(12) ? argv[12] : NULL);
}

/** BLIT MEMORY address, x, y [, transparent] */
MmResult cmd_blit_memory(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kArgumentCount;
    char *data = (char *) get_image_addr(argv[0]);
    const int x = getint(argv[2], INT32_MIN, INT32_MAX);
    const int y = getint(argv[4], INT32_MIN, INT32_MAX);
    const int transparent = (argc == 7) ? getint(argv[6], -1, 15) : -1;

    const uint16_t *size = (uint16_t *) data;
    const int w = size[0] & 0x7FFF;
    const int h = size[1] & 0x7FFF;
    const bool compressed = size[0] & 0x8000 || size[1] & 0x8000;
    data += 4;

    return compressed
        ? graphics_blit_memory_compressed(graphics_current, data, x, y, w, h, transparent)
        : graphics_blit_memory_uncompressed(graphics_current, data, x, y, w, h, transparent);
}

/**
 * BLIT READ [#]dst_id, x, y, width, height [, src_id]
 *  - <src_id> parameter unsupported on PicoMite{VGA}.
 *
 * @param  sprite  If true then parse as SPRITE READ instead of BLIT READ.
 */
MmResult cmd_blit_read(const char *p, bool sprite) {
    sprite |= blit_is_sprite();
    getargs(&p, 11, DELIM_COMMA);
    if (argc != 9 && argc != 11) return kArgumentCount;

    if (has_arg(10) && !mmb_features.has_cmd_page && (
               mmb_features.graphics_type == kGraphicsTypePicomiteLcd
            || mmb_features.graphics_type == kGraphicsTypePicomiteVga)) {
        return kUnsupportedParameterOnCurrentDevice;
    }

    MmResult result = kOk;
    MmSurface *dst_surface = NULL;
    {
        MmSurfaceId dst_id = -1;
        result = sprite
            ? parse_sprite_id(argv[0], 0x0, &dst_id)
            : parse_blit_id(argv[0], false, &dst_id);
        if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidWriteSurface;
        if (FAILED(result)) return result;
        dst_surface = &graphics_surfaces[dst_id];
    }

    // if (sprite && dst_surface->type != kGraphicsSprite
    //         && dst_surface->type != kGraphicsInactiveSprite) {
    //     return kGraphicsInvalidSprite;
    // }

    int x = getint(argv[2], 0, WINDOW_MAX_X);
    int y = getint(argv[4], 0, WINDOW_MAX_Y);
    int width = getint(argv[6], 0, WINDOW_MAX_WIDTH);
    int height = getint(argv[8], 0, WINDOW_MAX_HEIGHT);
    if (width < 1 || height < 1) return kOk;

    MmSurface *src_surface = graphics_current;
    if (has_arg(10)) {
        MmSurfaceId src_id = -1;
        result = parse_read_page(argv[10], &src_id);
        if (FAILED(result)) return result;
        src_surface = &graphics_surfaces[src_id];
    }

    if (!src_surface || src_surface->type == kGraphicsNone) return kGraphicsInvalidReadSurface;

    // Not sure we should be doing this.
    if (x < 0) { width += x; x = 0; }
    if (y < 0) { height += y; y = 0; }
    if (x + width > src_surface->width) width = src_surface->width - x;
    if (y + height > src_surface->height) height = src_surface->height - y;
    if (width < 1 || height < 1
            || x < 0 || x + width > src_surface->width
            || y < 0 || y + height > src_surface->height) return kOk;

    // Create destination sprite/buffer if it does not exist.
    if (dst_surface->type == kGraphicsNone) {
        MmResult result = sprite
                ? graphics_sprite_create(dst_surface->id, width, height)
                : graphics_buffer_create(dst_surface->id, width, height);
        if (FAILED(result)) return result;
    } else {
        if (dst_surface->width != width || dst_surface->height != height) {
            return kGraphicsSurfaceSizeMismatch;
        }
    }

    return graphics_blit(x, y, 0, 0, width, height, src_surface, dst_surface, 0x0, RGB_BLACK);
}

/**
 * BLIT RESIZE src_id, dst_id, sx, sy, sw, sh, dx, dy, dw, dh [, transparent]
 *
 * Scales a rectangular source region into a destination rectangle using fast
 * nearest-neighbour sampling.
 */
MmResult cmd_blit_resize(const char *p) {
    getargs(&p, 21, DELIM_COMMA);
    if (argc != 19 && argc != 21) RETURN_RESULT(kSyntax);
    if (mmb_features.graphics_type == kGraphicsTypeCmm2 && !mmb_features.has_cmd_framebuffer) {
        return mmresult_ex(kInvalidMode, "Invalid for this screen mode");
    }

    MmSurface *src_surface = NULL;
    {
        MmSurfaceId src_id = -1;
        MmResult result = mmb_features.has_cmd_framebuffer ? parse_framebuffer(argv[0], &src_id)
                                                          : parse_page(argv[0], &src_id);
        if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidReadSurface;
        ON_FAILURE_RETURN(result);
        src_surface = &graphics_surfaces[src_id];
    }

    MmSurface *dst_surface = NULL;
    {
        MmSurfaceId dst_id = -1;
        MmResult result = mmb_features.has_cmd_framebuffer ? parse_framebuffer(argv[2], &dst_id)
                                                          : parse_page(argv[2], &dst_id);
        if (result == kGraphicsInvalidSurface && dst_id == GRAPHICS_SURFACE_F2
                && (mmb_features.graphics_type == kGraphicsTypePicomiteVga
                        || mmb_features.graphics_type == kGraphicsTypePicomiteHdmi)) {
            // On the PicoMite 2 is the display until it is created, and only here no error.
            dst_id = GRAPHICS_SURFACE_N;
            result = kOk;
        }
        if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidWriteSurface;
        ON_FAILURE_RETURN(result);
        dst_surface = &graphics_surfaces[dst_id];
    }

    const int sx = getint(argv[4], 0, src_surface->width - 1);
    const int sy = getint(argv[6], 0, src_surface->height - 1);
    const int sw = getint(argv[8], 1, src_surface->width - sx);
    const int sh = getint(argv[10], 1, src_surface->height - sy);
    // As on the PicoMite the picture may reach past the edges, and one without a size is none.
    const int far = 1 << 24;
    const int dx = getint(argv[12], -far, far);
    const int dy = getint(argv[14], -far, far);
    const int dw = getint(argv[16], -far, far);
    const int dh = getint(argv[18], -far, far);
    if (dw < 1 || dh < 1) return kOk;
    MmGraphicsColour transparent = NO_TRANSPARENCY;
    if (has_arg(20)) {
        if (mmb_features.uses_4bit_colour) {
            const int t4bit = getint(argv[20], -1, 15);
            if (t4bit != -1) transparent = GRAPHICS_RGB121_COLOURS[t4bit];
        } else {
            transparent = getint(argv[20], -1, UINT32_MAX);
        }
    }

    return graphics_blit_resize(src_surface, sx, sy, sw, sh,
                                dst_surface, dx, dy, dw, dh,
                                transparent);
}

/**
 * BLIT WRITE [#]src_id, x, y [, flags]
 *
 * 'flags' is a Bitwise AND of:
 *     0x01 = mirrored left to right.
 *     0x02 = mirrored top to bottom.
 *     0x04 = don't copy transparent pixels
 * Where 0x0 is the default when unspecified.
 *
 * @param  sprite  If true then parse as SPRITE WRITE instead of BLIT WRITE,
 *                 in which case the default for flags is 0x04.
 */
MmResult cmd_blit_write(const char *p, bool sprite) {
    const unsigned default_flags = sprite ? 0x04 : 0x0;
    sprite |= blit_is_sprite();
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) return kArgumentCount;

    MmSurface *src_surface = NULL;
    {
        MmSurfaceId src_id = -1;
        MmResult result = sprite
                ? parse_sprite_id(argv[0], kParseSpriteIdMustExist, &src_id)
                : parse_blit_id(argv[0], true, &src_id);
        if (result == kGraphicsInvalidSurface) result = kGraphicsInvalidReadSurface;
        if (FAILED(result)) return result;
        src_surface = &graphics_surfaces[src_id];
    }

    const int x = getint(argv[2], -src_surface->width + 1, WINDOW_MAX_X);
    const int y = getint(argv[4], -src_surface->height + 1, WINDOW_MAX_Y);

    const unsigned flags = has_arg(6)
            ? getint(argv[6], 0, 7)
            : default_flags;

    MmSurface *dst_surface = graphics_current;
    const MmGraphicsColour transparent_colour = sprite ? sprite_transparent_colour : RGB_BLACK;
    return graphics_blit(0, 0, x, y, src_surface->width, src_surface->height, src_surface,
                         dst_surface, flags, transparent_colour);
}

/**
 * BLIT x1, y1, x2, y2, width, height [, src_id] [, flags]
 *  - <src_id> parameter unsupported on PicoMite{VGA}.
 *  - <flags> parameter unsupported on PicoMite{VGA}.
 */
static MmResult cmd_blit_default(const char *p) {
    if (!graphics_current) return kGraphicsInvalidWriteSurface;

    getargs(&p, 15, DELIM_COMMA);
    if (argc < 11 || argc > 15) return kArgumentCount;
    const int x1 = getinteger(argv[0]);
    const int y1 = getinteger(argv[2]);
    const int x2 = getinteger(argv[4]);
    const int y2 = getinteger(argv[6]);
    const int width = getinteger(argv[8]);
    const int height = getinteger(argv[10]);
    MmSurface *src_surface = graphics_current;
    if (has_arg(12)) {
        if (!mmb_features.has_cmd_page
                && (mmb_features.graphics_type == kGraphicsTypePicomiteLcd
                    || mmb_features.graphics_type == kGraphicsTypePicomiteVga)) {
            return kUnsupportedParameterOnCurrentDevice;
        }
        MmSurfaceId src_id = -1;
        MmResult result = parse_read_page(argv[12], &src_id);
        if (FAILED(result)) return result;
        src_surface = &graphics_surfaces[src_id];
    }
    const unsigned flags = (argc == 15) ? getint(argv[14], 0, 7) : 0x0;
    MmSurface* dst_surface = graphics_current;
    return graphics_blit(x1, y1, x2, y2, width, height, src_surface, dst_surface, flags, RGB_BLACK);
}

MmResult cmd_sprite_load_image(const char *p, bool sprite, bool png);

// On the CMM2 BLIT is another name of SPRITE; these are SPRITE's own.
static const char *const blit_sprite_forms[] = {
    "CLOSE ALL", "CLOSE", "COPY", "HIDE", "INTERRUPT", "LOADARRAY", "LOADPNG", "MOVE", "NEXT", "NOINTERRUPT",
    "NOSTINTERRUPT", "RESTORE", "SCROLLR", "SCROLL", "SET TRANSPARENT", "SHOW", "STATIC",
    "STINTERRUPT", "SWAP", "TRANSPARENCY", NULL
};

void cmd_blit(void) {
    MmResult result = kOk;
    const char *p;
    if (blit_is_sprite()) {
        for (const char *const *name = blit_sprite_forms; *name; ++name) {
            if (checkstring(cmdline, *name)) {
                cmd_sprite();
                return;
            }
        }
    }
    if ((p = checkstring(cmdline, "LOADBMP")) || (p = checkstring(cmdline, "LOAD"))) {
        ON_FAILURE_ERROR(cmd_sprite_load_image(p, blit_is_sprite(), false));
        return;
    }
    if ((p = checkstring(cmdline, "CLOSE ALL"))) {
        result = cmd_blit_close_all(p);
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        result = cmd_blit_close(p);
    } else if ((p = checkstring(cmdline, "COMPRESSED"))) {
        result = cmd_blit_compressed(p);
    } else if ((p = checkstring(cmdline, "FLASH"))) {
        result = cmd_blit_flash(p);
    } else if ((p = checkstring(cmdline, "FRAMEBUFFER"))) {
        result = cmd_blit_framebuffer(p);
    } else if ((p = checkstring(cmdline, "MEMORY332"))) {
        result = cmd_blit_memory332(p);
    } else if ((p = checkstring(cmdline, "MEMORY"))) {
        result = cmd_blit_memory(p);
    } else if ((p = checkstring(cmdline, "MERGE"))) {
        result = cmd_blit_merge(p);
    } else if ((p = checkstring(cmdline, "READ"))) {
        result = cmd_blit_read(p, false);
    } else if ((p = checkstring(cmdline, "RESIZE"))) {
        result = cmd_blit_resize(p);
    } else if ((p = checkstring(cmdline, "WRITE"))) {
        result = cmd_blit_write(p, false);
    } else {
        result = cmd_blit_default(cmdline);
    }
    ON_FAILURE_ERROR(result);
}
