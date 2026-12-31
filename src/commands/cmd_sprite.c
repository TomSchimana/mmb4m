/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_sprite.c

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

#include "../common/error.h"
#include "../common/image.h"
#include "../common/interrupt.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/sprite.h"
#include "../common/utility.h"

MmResult cmd_blit_compressed(const char *p);
MmResult cmd_blit_framebuffer(const char *p);
MmResult cmd_blit_memory(const char *p);
MmResult cmd_blit_read(const char *p, bool sprite);
MmResult cmd_blit_write(const char *p, bool sprite);

/** SPRITE CLOSE [#]id */
static MmResult cmd_sprite_close(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;

    MmSurfaceId surface_id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &surface_id));
    MmSurface *sprite = &graphics_surfaces[surface_id];

#if defined(SPRITE_DEBUG)
    printf("SPRITE CLOSE #%d (%d)\n", sprite_id_from_surface_id(surface_id), surface_id);
#endif

    return sprite_destroy(sprite);
}

/** SPRITE CLOSE ALL */
static MmResult cmd_sprite_close_all(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    sprite_static_clear();
    interrupt_disable(kInterruptSpriteStatic);
    return sprite_destroy_all();
}

/** SPRITE HIDE [#]id */
static MmResult cmd_sprite_hide(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;

    MmSurfaceId surface_id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &surface_id));
    MmSurface *sprite = &graphics_surfaces[surface_id];

#if defined(SPRITE_DEBUG)
    printf("SPRITE HIDE #%d (%d)\n", sprite_id_from_surface_id(surface_id), surface_id);
#endif

    return sprite_hide(sprite);
}

/** SPRITE INTERRUPT interrupt */
static MmResult cmd_sprite_interrupt(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;
    const char* interrupt_addr = GetIntAddress(argv[0]);
    interrupt_enable(kInterruptSpriteCollision, interrupt_addr);
    return kOk;
}

/** SPRITE HIDE ALL */
static inline MmResult cmd_sprite_hide_all(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return sprite_hide_all();
}

/** SPRITE HIDE SAFE [#]id */
static MmResult cmd_sprite_hide_safe(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;

    MmSurfaceId surface_id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &surface_id));
    MmSurface *sprite = &graphics_surfaces[surface_id];

#if defined(SPRITE_DEBUG)
    printf("SPRITE HIDE SAFE #%d (%d)\n", sprite_id_from_surface_id(surface_id), surface_id);
#endif

    return sprite_hide_safe(sprite);
}

/** SPRITE LOAD file$ [, start_sprite] [, colour_mode] */
static MmResult cmd_sprite_load(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 1 && argc !=3 && argc != 5) return kArgumentCount;

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));

    const MmSurfaceId start_sprite_id = sprite_id_to_surface_id(
            has_arg(2) ? getint(argv[2], 1, sprite_max_id()) : 1);

    uint8_t colour_mode = has_arg(4) ? getint(argv[4], 0, 1) : 0;

    return graphics_load_sprite(filename, start_sprite_id, colour_mode);
}

/** SPRITE LOADARRAY [#]id, w, h, array%() */
static MmResult cmd_sprite_load_array(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 7) return kArgumentCount;

    MmSurfaceId sprite_id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], 0x0, &sprite_id));

    const int width = (int) getint(argv[2], 1, WINDOW_MAX_WIDTH);
    const int height = (int) getint(argv[4], 1, WINDOW_MAX_HEIGHT);
    MMFLOAT* a3float = NULL;
    MMINTEGER* a3int = NULL;
    const int size = parse_number_array(argv[6], &a3float, &a3int, 4, 1, NULL, true) - 1;
    if (size < width * height - 1) return kInvalidArrayDimensions;

    ON_FAILURE_RETURN(graphics_sprite_create(sprite_id, width, height));
    MmSurface *sprite = &graphics_surfaces[sprite_id];

    // Copy data into sprite pixel array.
    uint32_t *q = sprite->pixels;
    for (int i = 0; i < width * height; i++) {
        if (a3float) {
            *q++ = (uint32_t) a3float[i];
        } else {
            *q++ = (uint32_t) a3int[i];
        }
    }
    return kOk;
}

/**
 * SPRITE LOADBMP [#]id, file$ [, x] [, y] [, width] [, height]
 * SPRITE LOADPNG [#]id, file$ [, transparent] [, cutoff] [, x] [, y] [, width] [, height]
 *   - transparent is one of the PicoMite's 16 colours for the transparent pixels; below 0 it is
 *     the one that black pixels get instead.
 *
 * @param  sprite  If false then parse as BLIT LOADBMP, into a buffer.
 */
MmResult cmd_sprite_load_image(const char *p, bool sprite, bool png) {
    getargs(&p, 15, DELIM_COMMA);
    if (argc < 3 || argc > (png ? 15 : 11)) return kArgumentCount;

    MmSurfaceId id = -1;
    ON_FAILURE_RETURN(sprite ? parse_sprite_id(argv[0], 0x0, &id)
                             : parse_blit_id(argv[0], false, &id));
    if (graphics_surface_exists(id)) return kGraphicsSurfaceAlreadyExists;
    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[2], filename, STRINGSIZE));

    ImagePart part = { .width = -1, .height = -1, .cutoff = 30, .transparent = RGB_BLACK,
                       .black = -1 };
    int i = 4;
    if (png) {
        const int colour = has_arg(4) ? getint(argv[4], -15, 15) : 0;
        if (colour < 0) {
            part.black = GRAPHICS_RGB121_COLOURS[-colour];
        } else {
            part.transparent = GRAPHICS_RGB121_COLOURS[colour];
        }
        if (has_arg(6)) part.cutoff = getint(argv[6], 1, 254);
        i = 8;
    }
    if (has_arg(i)) part.x = getint(argv[i], 0, INT32_MAX);
    if (has_arg(i + 2)) part.y = getint(argv[i + 2], 0, INT32_MAX);
    if (has_arg(i + 4)) part.width = getint(argv[i + 4], 1, INT32_MAX);
    if (has_arg(i + 6)) part.height = getint(argv[i + 6], 1, INT32_MAX);
    return image_load_part(id, sprite, filename, png, &part);
}

/** SPRITE COPY [#]id, [#]first_copy, count */
static MmResult cmd_sprite_copy(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) return kArgumentCount;
    MmSurfaceId id = -1, first = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &id));
    ON_FAILURE_RETURN(parse_sprite_id(argv[2], 0x0, &first));
    const int count = getint(argv[4], 1, sprite_id_to_surface_id(sprite_max_id()) + 1 - first);
    return sprite_copy(&graphics_surfaces[id], first, count);
}

/** SPRITE SWAP [#]shown, [#]hidden [, flags]: the flags as for SPRITE SHOW */
static MmResult cmd_sprite_swap(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) return kArgumentCount;
    MmSurfaceId shown = -1, hidden = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &shown));
    ON_FAILURE_RETURN(parse_sprite_id(argv[2], kParseSpriteIdMustExist, &hidden));
    const unsigned flags = has_arg(4) ? getint(argv[4], 0, 7) : 0;
    return sprite_swap(&graphics_surfaces[shown], &graphics_surfaces[hidden], graphics_current,
                       flags ^ kBlitWithTransparency);
}

/**
 * SPRITE TRANSPARENCY [#]id, alpha
 *   - of every pixel that is not transparent: 1 to 15 on the CMM2, with 12-bit colours only,
 *     otherwise 1 to 255.
 */
static MmResult cmd_sprite_transparency(const char *p) {
    const bool cmm2 = mmb_options.simulate == kSimulateCmm2;
    if (cmm2 && graphics_colour_depth != 12) {
        return mmresult_ex(kError, "Invalid for this display mode");
    }
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) return kArgumentCount;
    MmSurfaceId id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &id));
    const uint32_t alpha = cmm2 ? getint(argv[2], 1, 15) * 17 : getint(argv[2], 1, 255);
    if (!graphics_surface_exists(id)) return kGraphicsInvalidSprite;  // SPRITE CLOSE in alpha
    MmSurface *sprite = &graphics_surfaces[id];
    for (size_t i = 0; i < (size_t) sprite->width * sprite->height; ++i) {
        if (sprite->pixels[i] >> 24) {
            sprite->pixels[i] = (sprite->pixels[i] & 0xFFFFFF) | (alpha << 24);
        }
    }
    return kOk;
}

/** SPRITE MOVE */
static MmResult cmd_sprite_move(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    return sprite_move();
}

/** SPRITE NEXT [#]id, x, y */
static MmResult cmd_sprite_next(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) return kArgumentCount;

    MmSurfaceId surface_id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &surface_id));
    MmSurface *sprite = &graphics_surfaces[surface_id];

    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    const int max_x = graphics_current->width - 1, max_y = graphics_current->height - 1;
    const int x = getint(argv[2], 1 - sprite->width, max_x);
    const int y = getint(argv[4], 1 - sprite->height, max_y);
    sprite->next_x = x;
    sprite->next_y = y;

    return kOk;
}

/** SPRITE NOINTERRUPT */
static MmResult cmd_sprite_nointerrupt(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    interrupt_disable(kInterruptSpriteCollision);
    return kOk;
}

/**
 * SPRITE READ [#]id, x, y, width, height [, src_id] 
 *  - <src_id> parameter unsupported on PicoMite{VGA}.
 */
static inline MmResult cmd_sprite_read(const char *p) {
    return cmd_blit_read(p, true);
}

/** SPRITE RESTORE */
static MmResult cmd_sprite_restore(const char *p) {
    return sprite_restore_all();
}

/** The colour that follows a scroll, from 'lowest' on. */
static MmGraphicsColour get_scroll_colour(const char *p, int lowest) {
    switch (mmb_features.graphics_type) {
        case kGraphicsTypePicomiteLcd:
        case kGraphicsTypePicomiteVga: {
            const int colour = getint(p, lowest, 15);
            return colour >= 0 ? GRAPHICS_RGB121_COLOURS[colour] : colour;
        }
        default:
            return graphics_get_scroll_colour(p, lowest);
    }
}

/** SPRITE SCROLL x, y [, colour] */
MmResult cmd_sprite_scroll(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) return kArgumentCount;
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    const int maxW = graphics_current->width;
    const int maxH = graphics_current->height;
    const int x = getint(argv[0], -maxW / 2 - 1, maxW);
    const int y = getint(argv[2], -maxH / 2 - 1, maxH);
    MmGraphicsColour colour = -2; // Background wraps around.
    if (argc == 5) colour = get_scroll_colour(argv[4], -2);
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    // Again, before the sprites are hidden: a FUNCTION in the colour can have changed the surface.
    if (abs(x) > graphics_current->width || abs(y) > graphics_current->height) {
        return mmresult_ex(kError, "Scroll is larger than the surface");
    }
    return sprite_scroll(x, y, colour);
}

/**
 * SPRITE SCROLLR x, y, width, height, delta_x, delta_y [, colour]
 *   - a part of the screen, to the right and up; without a colour, or with -1, it wraps round.
 */
static MmResult cmd_sprite_scroll_area(const char *p) {
    getargs(&p, 13, DELIM_COMMA);
    if (argc != 11 && argc != 13) return kArgumentCount;
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    const int max_w = graphics_current->width, max_h = graphics_current->height;
    const int x = getint(argv[0], 0, max_w - 2);
    const int y = getint(argv[2], 0, max_h - 2);
    const int width = getint(argv[4], 1, max_w - x);
    const int height = getint(argv[6], 1, max_h - y);
    const int dx = getint(argv[8], 1 - width, width - 1);
    const int dy = getint(argv[10], 1 - height, height - 1);
    const MmGraphicsColour colour = argc == 13 ? get_scroll_colour(argv[12], -1) : -1;
    // Again: a FUNCTION in an argument can have changed the surface.
    if (!graphics_current || x + width > graphics_current->width
            || y + height > graphics_current->height) {
        return kGraphicsInvalidWriteSurface;
    }
    return sprite_scroll_area(x, y, width, height, dx, dy, colour == -1 ? -2 : colour);
}

/**
 * SPRITE STATIC [#]object, x, y, width, height
 * SPRITE STATIC [#]object, OFF
 */
static MmResult cmd_sprite_static(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc != 3 && argc != 9) return kArgumentCount;
    const int number = getint(*argv[0] == '#' ? argv[0] + 1 : argv[0], 1, SPRITE_MAX_STATIC);
    SpriteStatic object = { 0 };
    if (argc == 3) {
        if (!checkstring(argv[2], "OFF")) return kSyntax;
    } else {
        object.active = true;
        object.x = getint(argv[2], -32768, 32767);
        object.y = getint(argv[4], -32768, 32767);
        object.width = getint(argv[6], 1, 32767);
        object.height = getint(argv[8], 1, 32767);
    }
    sprite_static_set(number, &object);
    return kOk;
}

/** SPRITE STATIC CLEAR */
static MmResult cmd_sprite_static_clear(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    sprite_static_clear();
    interrupt_disable(kInterruptSpriteStatic);
    return kOk;
}

/** SPRITE STINTERRUPT interrupt */
static MmResult cmd_sprite_static_interrupt(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;
    interrupt_enable(kInterruptSpriteStatic, GetIntAddress(argv[0]));
    return kOk;
}

/** SPRITE NOSTINTERRUPT */
static MmResult cmd_sprite_static_nointerrupt(const char *p) {
    skipspace(p);
    if (!parse_is_end(p)) return kUnexpectedText;
    interrupt_disable(kInterruptSpriteStatic);
    return kOk;
}

/** SPRITE SET TRANSPARENT rgb121_colour */
static MmResult cmd_sprite_set_transparent(const char *p) {
    uint8_t rgb121_colour = getint(p, 0, 15);
    return sprite_set_transparent_colour(GRAPHICS_RGB121_COLOURS[rgb121_colour]);
}

/**
 * SPRITE SHOW [#]id, x, y, layer [, flags]
 *
 * 'flags' is a bitwise OR of:
 *     0x01 = mirrored left to right.
 *     0x02 = mirrored top to bottom.
 *     0x04 = no transparency, all pixels opaque.
 */
static MmResult cmd_sprite_show(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc != 7 && argc != 9) return kArgumentCount;

    MmSurfaceId surface_id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &surface_id));
    MmSurface *sprite = &graphics_surfaces[surface_id];

    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    const int max_x = graphics_current->width - 1, max_y = graphics_current->height - 1;
    const int x = getint(argv[2], -sprite->width + 1, max_x);
    const int y = getint(argv[4], -sprite->height + 1, max_y);
    const unsigned layer = getint(argv[6], 0, GRAPHICS_MAX_LAYER);
    const int flags = has_arg(8) ? getint(argv[8], 0, 7) : -1;
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    if (!graphics_surface_exists(surface_id)) return kGraphicsInvalidSprite;

#if defined(SPRITE_DEBUG)
    printf("SPRITE SHOW #%d (%d), %d, %d, layer = %d, flags = %x - surface %d\n",
           sprite_id_from_surface_id(surface_id), surface_id, x, y, layer, flags,
           graphics_current->id);
#endif

    // Invert transparency flag to match blit.
    return sprite_show(sprite, graphics_current, x, y, layer,
                       flags == -1 ? -1 : flags ^ kBlitWithTransparency);
}

/**
 * SPRITE SHOW SAFE [#]id, x, y, layer [, flags] [, ontop]
 *
 * 'flags' is a bitwise OR of:
 *     0x01 = mirrored left to right.
 *     0x02 = mirrored top to bottom.
 *     0x04 = no transparency, all pixels opaque.
 */
static MmResult cmd_sprite_show_safe(const char *p) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc != 7 && argc != 9 && argc != 11) return kArgumentCount;

    MmSurfaceId surface_id = -1;
    ON_FAILURE_RETURN(parse_sprite_id(argv[0], kParseSpriteIdMustExist, &surface_id));
    MmSurface *sprite = &graphics_surfaces[surface_id];

    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    const int max_x = graphics_current->width - 1, max_y = graphics_current->height - 1;
    const int x = getint(argv[2], -sprite->width + 1, max_x);
    const int y = getint(argv[4], -sprite->height + 1, max_y);
    const unsigned layer = getint(argv[6], 0, GRAPHICS_MAX_LAYER);
    const int flags = has_arg(8) ? getint(argv[8], 0, 7) : -1;
    const unsigned ontop = has_arg(10) ? getint(argv[10], 0, 1) : 0;
    if (!graphics_current) return kGraphicsInvalidWriteSurface;
    if (!graphics_surface_exists(surface_id)) return kGraphicsInvalidSprite;

#if defined(SPRITE_DEBUG)
    if (surface_id != 128) {
        printf("SPRITE SHOW SAFE #%d (%d), %d, %d, layer = %d, flags = %x, ontop = %d - surface %d\n",
            sprite_id_from_surface_id(surface_id), surface_id, x, y, layer, flags, ontop,
            graphics_current->id);
    }
#endif

    // Invert transparency flag to match blit.
    return sprite_show_safe(sprite, graphics_current, x, y, layer,
                            flags == -1 ? -1 : flags ^ kBlitWithTransparency, ontop ? true : false);
}

/**
 * SPRITE WRITE [#]id, x, y [, flags]
 *
 * 'flags' is a Bitwise AND of:
 *     0x01 = mirrored left to right.
 *     0x02 = mirrored top to bottom.
 *     0x04 = don't copy transparent pixels
 * Where 0x04 is the default when unspecified.
 */
static inline MmResult cmd_sprite_write(const char *p) {
    return cmd_blit_write(p, true);
}

void cmd_sprite(void) {
    MmResult result = kOk;
    const char *p;
    if ((p = checkstring(cmdline, "CLOSE ALL"))) {
        result = cmd_sprite_close_all(p);
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        result = cmd_sprite_close(p);
    } else if ((p = checkstring(cmdline, "COMPRESSED"))) {
        result = cmd_blit_compressed(p);
    } else if ((p = checkstring(cmdline, "FRAMEBUFFER"))) {
        result = cmd_blit_framebuffer(p);
    } else if ((p = checkstring(cmdline, "LOAD"))) {
        result = cmd_sprite_load(p);
    } else if ((p = checkstring(cmdline, "LOADARRAY"))) {
        result = cmd_sprite_load_array(p);
    } else if ((p = checkstring(cmdline, "LOADBMP"))) {
        result = cmd_sprite_load_image(p, true, false);
    } else if ((p = checkstring(cmdline, "LOADPNG"))) {
        result = cmd_sprite_load_image(p, true, true);
    } else if ((p = checkstring(cmdline, "COPY"))) {
        result = cmd_sprite_copy(p);
    } else if ((p = checkstring(cmdline, "SWAP"))) {
        result = cmd_sprite_swap(p);
    } else if ((p = checkstring(cmdline, "TRANSPARENCY"))) {
        result = cmd_sprite_transparency(p);
    } else if ((p = checkstring(cmdline, "HIDE ALL"))) {
        result = cmd_sprite_hide_all(p);
    } else if ((p = checkstring(cmdline, "HIDE SAFE"))) {
        result = cmd_sprite_hide_safe(p);
    } else if ((p = checkstring(cmdline, "HIDE"))) {
        result = cmd_sprite_hide(p);
    } else if ((p = checkstring(cmdline, "INTERRUPT"))) {
        result = cmd_sprite_interrupt(p);
    } else if ((p = checkstring(cmdline, "MEMORY"))) {
        result = cmd_blit_memory(p);
    } else if ((p = checkstring(cmdline, "MOVE"))) {
        result = cmd_sprite_move(p);
    } else if ((p = checkstring(cmdline, "NEXT"))) {
        result = cmd_sprite_next(p);
    } else if ((p = checkstring(cmdline, "NOINTERRUPT"))) {
        result = cmd_sprite_nointerrupt(p);
    } else if ((p = checkstring(cmdline, "READ"))) {
        result = cmd_sprite_read(p);
    } else if ((p = checkstring(cmdline, "RESTORE"))) {
        result = cmd_sprite_restore(p);
    } else if ((p = checkstring(cmdline, "SCROLL"))) {
        result = cmd_sprite_scroll(p);
    } else if ((p = checkstring(cmdline, "SET TRANSPARENT"))) {
        result = cmd_sprite_set_transparent(p);
    } else if ((p = checkstring(cmdline, "SHOW SAFE"))) {
        result = cmd_sprite_show_safe(p);
    } else if ((p = checkstring(cmdline, "SHOW"))) {
        result = cmd_sprite_show(p);
    } else if ((p = checkstring(cmdline, "WRITE"))) {
        result = cmd_sprite_write(p);
    } else if ((p = checkstring(cmdline, "SCROLLR"))) {
        result = cmd_sprite_scroll_area(p);
    } else if ((p = checkstring(cmdline, "STATIC CLEAR"))) {
        result = cmd_sprite_static_clear(p);
    } else if ((p = checkstring(cmdline, "STATIC"))) {
        result = cmd_sprite_static(p);
    } else if ((p = checkstring(cmdline, "STINTERRUPT"))) {
        result = cmd_sprite_static_interrupt(p);
    } else if ((p = checkstring(cmdline, "NOSTINTERRUPT"))) {
        result = cmd_sprite_static_nointerrupt(p);
    } else {
        ERROR_UNKNOWN_SUBCOMMAND("SPRITE");
    }

    ON_FAILURE_ERROR(result);
}
