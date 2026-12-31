/*-*****************************************************************************

MMBasic for Linux (MMB4L)

graphics.c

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

#include <assert.h>
#include <stdbool.h>

#include <SDL.h>

#if defined(__ANDROID__)
#include "android.h"
#endif

#include "bitset.h"
#include "cstring.h"
#include "error.h"
#include "events.h"
#include "file_private.h"
#include "fonttbl.h"
#include "graphics.h"
#include "screen_colours.h"
#include "logger.h"
#include "memory.h"
#include "mmb4l.h"
#include "mmgetline.h"
#include "mouse.h"
#include "path.h"
#include "pointer.h"
#include "screen_keyboard.h"
#include "program.h"
#include "sprite.h"
#include "streamio.h"
#include "utility.h"

/** Sprite colours on CMM2. */
const MmGraphicsColour GRAPHICS_CMM2_SPRITE_COLOURS[] = {
    RGB_BLACK,
    RGB_BLUE,
    RGB_GREEN,
    RGB_CYAN,
    RGB_RED,
    RGB_MAGENTA,
    RGB_YELLOW,
    RGB_WHITE,
    RGB_MYRTLE,
    RGB_COBALT,
    RGB_MIDGREEN,
    RGB_CERULEAN,
    RGB_RUST,
    RGB_FUCHSIA,
    RGB_BROWN,
    RGB_LILAC,
};

/** Sprite colours in CMM2 order but adjusted to RGB121. */
const MmGraphicsColour GRAPHICS_CMM2_SPRITE_COLOURS_RGB121[] = {
    RGB_BLACK,
    RGB_BLUE,
    RGB_GREEN,
    RGB_CYAN,
    RGB_RED,
    RGB_MAGENTA_4BIT,
    RGB_YELLOW,
    RGB_WHITE,
    RGB_MYRTLE,
    RGB_COBALT,
    RGB_MIDGREEN,
    RGB_CERULEAN,
    RGB_RUST,
    RGB_FUCHSIA,
    RGB_BROWN_4BIT,
    RGB_LILAC,
};

/** PicoMite RGB121 colours. */
const MmGraphicsColour GRAPHICS_RGB121_COLOURS[] = {
    RGB_BLACK,
    RGB_BLUE,
    RGB_MYRTLE,
    RGB_COBALT,
    RGB_MIDGREEN,
    RGB_CERULEAN,
    RGB_GREEN,
    RGB_CYAN,
    RGB_RED,
    RGB_MAGENTA_4BIT,
    RGB_RUST,
    RGB_FUCHSIA,
    RGB_BROWN_4BIT,
    RGB_LILAC,
    RGB_YELLOW,
    RGB_WHITE,
};

typedef struct {
    uint32_t id;
    uint32_t width;
    uint32_t height;
    uint32_t num_pages;
    uint32_t font;
} ModeDefinition;

static const ModeDefinition CMM2_MODES[] = {
    { 0, 0, 0, 0, 0},
    { 1, 800, 600, 7, 1 },
    { 2, 640, 400, 14, 1 },
    { 3, 320, 200, 58, 7 },
    { 4, 480, 432, 18, 1 },
    { 5, 240, 216, 61, 1 },
    { 6, 256, 240, 61, 1 },
    { 7, 320, 240, 47, 1 },
    { 8, 640, 480, 11, 1 },
    { 9, 1024, 768, 4, 1 },
    { 10, 848, 480, 8, 1 },
    { 11, 1280, 720, 3, 1 },
    { 12, 960, 540, 5, 1 },
    { 13, 400, 300, 29, 1 },
    { 14, 960, 540, 7, 1 },
    { 15, 1280, 1024, 5, 1 },
    { 16, 1920, 1080, 3, 1 },
    { 17, 384, 240, 39, 1 },
    { 18, 1024, 600, 7, 1 },
    { 19, 720, 400, 11, 1 },
};

/** The highest page of the CMM2's modes in the 4-bit and the 1-bit depth, 0 where a mode has it not. */
static const uint8_t CMM2_LAST_PAGE_4_BIT[] =
        { 0, 28, 57, 60, 60, 60, 60, 60, 47, 0, 34, 0, 0, 60, 27, 0, 0, 60, 0, 49 };
static const uint8_t CMM2_LAST_PAGE_1_BIT[] =
        { 0, 60, 60, 60, 60, 60, 60, 60, 60, 60, 60, 55, 60, 60, 60, 37, 20, 60, 60, 60 };

/** The resolutions of the PicoMite with HDMI, and what its modes are in each. */
static const struct {
    uint16_t width, height;  // MODE 1
    const char *name;
    const char *alias;
    uint8_t mode_3;          // MODE 3 has the width and the height divided by this,
    uint8_t mode_2;          // MODE 2, 4 and 5 by this
    uint8_t font;            // of MODE 1
    bool has_mode_4;
} PICOMITE_HDMI_RESOLUTIONS[] = {
    { 640, 480, "640x480", "640", 1, 2, 1, true },
    { 720, 400, "720x400", "720", 1, 2, 1, true },
    { 720, 576, "720x576", NULL, 1, 2, 1, true },
    { 800, 480, "800x480", NULL, 1, 2, 1, false },
    { 800, 600, "800x600", "800", 1, 2, 1, false },
    { 848, 480, "848x480", "848", 1, 2, 1, false },
    { 1024, 600, "1024x600", NULL, 2, 4, 1, false },
    { 1024, 768, "1024x768", "1024", 2, 4, 3, false },
    { 1280, 720, "1280x720", "1280", 2, 4, 3, false },
};

/** The one in use; 640x480 again once another device was there. */
static unsigned graphics_hdmi_resolution = 0;

static const ModeDefinition PICOMITE_VGA_MODES[] = {
    { 0, 0, 0, 0, 0 },
    { 1, 640, 480, 1, 1 },
    { 2, 320, 240, 1, 7 },
};

static bool graphics_initialised = false;
MmSurface graphics_surfaces[GRAPHICS_MAX_SURFACES] = { 0 };
MmSurface* graphics_current = NULL;
MmGraphicsColour graphics_fcolour = RGB_WHITE;
MmGraphicsColour graphics_bcolour = RGB_BLACK;
uint32_t graphics_font = 0x11; // Font 1, scale 1.
unsigned graphics_mode = 0;

/** The colour depth the CMM2's MODE was given: 8, 16 and 32 are 32 bits here. */
static unsigned graphics_cmm2_bits = 8;
static bool graphics_cmm2_mode_is_ours = false;  // set since the program began, not left by the one before

/**
 * The CMM2's mode while MODE n,4 or n,1 shows the PicoMite's display, else 0. Until the next MODE the
 * features are those of a PicoMiteVGA's screen, and graphics_mode is that one's number, 2 or 1.
 */
static unsigned graphics_cmm2_mode = 0;

bool graphics_y_up = false;
bool graphics_legacy = false;
int graphics_legacy_x = 0;
int graphics_legacy_y = 0;

static const MmGraphicsColour LEGACY_COLOURS[] = {
    RGB_BLACK, RGB_BLUE, RGB_GREEN, RGB_CYAN, RGB_RED, RGB_MAGENTA, RGB_YELLOW, RGB_WHITE
};

MmGraphicsColour graphics_get_colour(const char *p, MMINTEGER lowest) {
    if (!graphics_legacy) return getint(p, lowest, RGB_WHITE);
    const int colour = getint(p, lowest < 0 ? -1 : 0, 7);
    return colour < 0 ? -1 : LEGACY_COLOURS[colour];
}

MmGraphicsColour graphics_get_scroll_colour(const char *p, MMINTEGER lowest) {
    const MmGraphicsColour colour = getint(p, lowest, graphics_legacy ? 7 : RGB_WHITE);
    return graphics_legacy && colour >= 0 ? LEGACY_COLOURS[colour] : colour;
}

MmGraphicsColour graphics_colour_at(const MMINTEGER *integers, const MMFLOAT *floats, int n) {
    const MmGraphicsColour colour = floats ? (MmGraphicsColour) floats[n] : integers[n];
    if (!graphics_legacy || colour == -1) return colour;
    if (colour < 0 || colour > 7) ERROR_INVALID_INTEGER_RANGE((int) colour, 0, 7);
    return LEGACY_COLOURS[colour];
}

void graphics_get_legacy_point(const char **p, int *x, int *y) {
    const char *start = *p, *end = NULL;
    if (*start != '(') error_throw_legacy("Expected opening bracket");
    end = getclosebracket(start);
    char *point = GetTempStrMemory();
    if (end - start > MAXSTRLEN) ON_FAILURE_ERROR(kStringTooLong);
    memcpy(point, start + 1, end - start - 1);
    point[end - start - 1] = '\0';
    for (*p = end + 1; **p == ' ';) ++*p;
    const char *q = point;
    getargs(&q, 3, DELIM_COMMA);
    if (argc != 3) ERROR_SYNTAX;
    *x = getinteger(argv[0]);
    *y = getinteger(argv[2]);
}
void (*graphics_frame_task)(uint32_t now_ms) = NULL;
static uint64_t graphics_frame_end = 0;

/**
 * If kGraphicsTypeCmm2 && colour depth== 12 then simulate a three layer CMM2
 * display:
 *   page/surface 1 -- top
 *   page/surface 0
 *   background     -- bottom
 * Pixels in the higher layer overwrite those in the lower levels as defined
 * by the transparency/alpha levels of the individual pixels.use special mode
 */
unsigned graphics_colour_depth = 32;

/**
 * Colour of the background layer to be used if kGraphicsTypeCmm2 && graphics_colour_depth == 12;
 */
MmGraphicsColour graphics_cmm2_background = RGB_BLACK;

static MmResult graphics_api_error() {
    const char* emsg = SDL_GetError();
    if (!emsg) emsg = "none";
    return mmresult_ex(kGraphicsApiError, "Graphics error: %s", emsg);
}

MmResult graphics_init() {
    if (graphics_initialised) return kOk;
    ON_FAILURE_RETURN(events_init());
    for (MmSurfaceId id = 0; id <= GRAPHICS_MAX_ID; ++id) {
        memset(&graphics_surfaces[id], 0, sizeof(MmSurface));
        graphics_surfaces[id].id = id;
    }
    graphics_colour_depth = 12;
    graphics_cmm2_background = RGB_BLACK;
    graphics_frame_end = 0;
    ON_FAILURE_RETURN(sprite_init());
    graphics_initialised = true;
    return kOk;
}

MmResult graphics_term() {
    if (!graphics_initialised) return kOk;
    ON_FAILURE_RETURN(sprite_term());
    ON_FAILURE_RETURN(graphics_surface_destroy_all());
    graphics_fcolour = RGB_WHITE;
    graphics_bcolour = RGB_BLACK;
    graphics_mode = 0;
    graphics_cmm2_mode = 0;
    graphics_initialised = false;
    return kOk;
}

/** The pages PAGE DISPLAY has chosen for the Colour Maximite 2's two layers. */
static MmSurfaceId graphics_display_page[2] = { 0, 1 };
static bool graphics_display_changed = false;

static inline bool graphics_display_is_default(void) {
    return graphics_display_page[0] == 0 && graphics_display_page[1] == 1;
}

static void graphics_reset_display_pages(void) {
    if (graphics_display_is_default()) return;
    graphics_display_page[0] = 0;
    graphics_display_page[1] = 1;
    if (graphics_surface_exists(0)) graphics_surfaces[0].dirty = true;
}

MmResult graphics_reset() {
    graphics_frame_task = NULL;  // an animation of the program before
    graphics_cmm2_mode_is_ours = false;
    mouse_reset();
    pointer_reset();
    screen_colours_reset();
    if (!graphics_initialised) return kOk;

    MmSurfaceId start_id = 0;
    switch (mmb_features.graphics_type) {
        case kGraphicsTypeCmm2:
            start_id = CMM2_MODES[graphics_mode].num_pages;
            break;
        case kGraphicsTypeMmb4l:
            break;
        case kGraphicsTypePicomiteHdmi:
        case kGraphicsTypePicomiteLcd:
        case kGraphicsTypePicomiteVga:
            // 0 - window surface
            // 1 - surface N
            start_id = 2;
            break;
    }

    // Destroy non-display surfaces other than the current surface.
    for (MmSurfaceId id = start_id; id <= GRAPHICS_MAX_ID; ++id) {
        MmSurface *surface = &graphics_surfaces[id];
        if (surface == graphics_current) continue;
        ON_FAILURE_RETURN(graphics_surface_destroy(surface));
    }

    // Destroy the current surface if it is a display surface.
    if (graphics_current && graphics_current->id >= start_id) {
        ON_FAILURE_RETURN(graphics_surface_destroy(graphics_current));
    }

    sprite_static_clear();
    sprite_forget_collisions();

    // The end of the program puts PAGE DISPLAY back and the pages PAGE RESIZE has cut.
    if (mmb_features.graphics_type == kGraphicsTypeCmm2) {
        graphics_reset_display_pages();
        for (MmSurfaceId id = 1; id < start_id; ++id) {
            if (graphics_surface_exists(id) && graphics_surfaces[id].type != kGraphicsWindow) {
                ON_FAILURE_RETURN(graphics_page_resize(id, CMM2_MODES[graphics_mode].width,
                                                       CMM2_MODES[graphics_mode].height));
            }
        }
    }

    graphics_fcolour = mmb_features.foreground;
    graphics_bcolour = mmb_features.background;
    graphics_font = 0x11; // Font 1, scale 1
    if (mmb_features.graphics_type == kGraphicsTypePicomiteHdmi && graphics_mode == 1) {
        graphics_font = (PICOMITE_HDMI_RESOLUTIONS[graphics_hdmi_resolution].font << 4) | 1;
        screen_colours_tile_height((graphics_font >> 4) == 3 ? 24 : 12);
    }

    return kOk;
}

MmSurfaceId graphics_find_window(uint32_t sdl_window_id) {
    for (MmSurfaceId id = 0; id <= GRAPHICS_MAX_ID; ++id) {
        if (graphics_surfaces[id].type == kGraphicsWindow
                && SDL_GetWindowID(graphics_surfaces[id].window) == sdl_window_id) {
            return id;
        }
    }
    return -1;
}

void graphics_window_redraw(MmSurfaceId id) {
    if (!graphics_surface_exists(id) || graphics_surfaces[id].type != kGraphicsWindow) return;
    graphics_surfaces[id].dirty = true;
    if (id == 0) graphics_display_changed = true;
}

/**
 * Refreshes the simulated CMM2 display by clearing it to the background
 * colour and then alpha blending surfaces 0 followed by 1 onto it.
 * This behaviour is specific to CMM2 simulation.
 */
/** Shows what PAGE DISPLAY has chosen; a page smaller than the screen is at the top left. */
static MmResult graphics_refresh_display_pages() {
    MmSurface *window = &graphics_surfaces[0];
    const int layers = graphics_colour_depth == 12 ? 2 : 1;
    bool dirty = graphics_display_changed;
    for (int i = 0; i < layers; i++) {
        const MmSurfaceId id = graphics_display_page[i];
        if (graphics_surface_exists(id)) dirty = dirty || graphics_surfaces[id].dirty;
    }
    if (!dirty) return kOk;

    const uint32_t background = layers == 2 ? graphics_cmm2_background : RGB_BLACK;
    SDL_Renderer *renderer = window->renderer;
    SDL_Texture *texture = window->texture;
    SDL_SetTextureBlendMode(texture, layers == 2 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, (background >> 16) & 0xFF, (background >> 8) & 0xFF,
                           background & 0xFF, SDL_ALPHA_OPAQUE);
    SDL_RenderClear(renderer);

    int output_w = 0;
    int output_h = 0;
    SDL_GetRendererOutputSize(renderer, &output_w, &output_h);
    for (int i = 0; i < layers; i++) {
        const MmSurfaceId id = graphics_display_page[i];
        if (!graphics_surface_exists(id)) continue;
        MmSurface *page = &graphics_surfaces[id];
        const SDL_Rect src = { 0, 0, min(page->width, window->width),
                               min(page->height, window->height) };
        const SDL_Rect dst = { 0, 0, src.w * output_w / window->width,
                               src.h * output_h / window->height };
        SDL_UpdateTexture(texture, &src,
                          screen_colours_apply(page->pixels, page->width, page->height),
                          page->width * 4);
        SDL_RenderCopy(renderer, texture, &src, &dst);
        page->dirty = false;
    }
    pointer_render(window);
    SDL_RenderPresent(renderer);
    if (SDL_GetWindowFlags(window->window) & SDL_WINDOW_HIDDEN) SDL_ShowWindow(window->window);

    graphics_display_changed = false;
    window->dirty = false;
    return kOk;
}

MmResult graphics_snapshot(MmSurface *out) {
    MmSurface *window = NULL;
    if (graphics_current && graphics_current->type == kGraphicsWindow) {
        window = graphics_current;
    } else {
        for (MmSurfaceId id = 0; id <= GRAPHICS_MAX_ID && !window; ++id) {
            if (graphics_surfaces[id].type == kGraphicsWindow) window = &graphics_surfaces[id];
        }
    }
    if (!window) return kGraphicsInvalidReadSurface;

    const int width = window->width;
    const int height = window->height;
    uint32_t *pixels = malloc((size_t) width * height * sizeof(uint32_t));
    if (!pixels) return kOutOfMemory;

    // Surface 0 is what MAP, TILE, PAGE DISPLAY and the CMM2's two layers change on the screen.
    const bool cmm2 = window->id == 0 && mmb_features.graphics_type == kGraphicsTypeCmm2;
    const bool layered = cmm2 && graphics_colour_depth == 12;
    if (cmm2 && (layered || !graphics_display_is_default())) {
        const uint32_t background = layered ? graphics_cmm2_background : RGB_BLACK;
        for (int i = 0; i < width * height; ++i) pixels[i] = background;
        for (int layer = 0; layer < (layered ? 2 : 1); ++layer) {
            const MmSurfaceId id = graphics_display_page[layer];
            if (!graphics_surface_exists(id)) continue;
            const MmSurface *page = &graphics_surfaces[id];
            const uint32_t *source =
                    screen_colours_apply(page->pixels, page->width, page->height);
            for (int y = 0; y < min(height, page->height); ++y) {
                for (int x = 0; x < min(width, page->width); ++x) {
                    const uint32_t over = source[y * page->width + x];
                    const uint32_t alpha = layered ? over >> 24 : 255;
                    uint32_t *under = &pixels[y * width + x];
                    uint32_t mixed = 0xFF000000;
                    for (int shift = 0; shift < 24; shift += 8) {
                        const uint32_t a = (over >> shift) & 0xFF;
                        const uint32_t b = (*under >> shift) & 0xFF;
                        mixed |= ((a * alpha + b * (255 - alpha)) / 255) << shift;
                    }
                    *under = mixed;
                }
            }
        }
    } else {
        const uint32_t *source = window->id == 0
                ? screen_colours_apply(window->pixels, width, height) : window->pixels;
        memcpy(pixels, source, (size_t) width * height * sizeof(uint32_t));
    }

    memset(out, 0, sizeof(*out));
    out->id = window->id;
    out->type = kGraphicsBuffer;
    out->width = width;
    out->height = height;
    out->pixels = pixels;
    return kOk;
}

static MmResult graphics_refresh_cmm2_window() {
    if (!graphics_display_is_default()) return graphics_refresh_display_pages();
    if (graphics_colour_depth != 12) return kOk; // Use default window refresh.
    assert(mmb_features.graphics_type == kGraphicsTypeCmm2);
    MmSurface* window = &graphics_surfaces[0];
    MmSurface* page1 = &graphics_surfaces[1];
    assert(window->type == kGraphicsWindow);
    assert(page1->type == kGraphicsBuffer);
    if (!window->dirty && !page1->dirty) return kOk;

    SDL_Renderer *renderer = window->renderer;
    SDL_Texture *texture = window->texture;

    // TODO: Do this on setup instead of each refresh.
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);

    // Clear to the background colour.
    SDL_SetRenderDrawColor(renderer,
                           (graphics_cmm2_background >> 16) & 0b11111111,
                           (graphics_cmm2_background >> 8) & 0b11111111,
                           graphics_cmm2_background & 0b11111111,
                           SDL_ALPHA_OPAQUE);
    SDL_RenderClear(renderer);

    // Blend in pixels from page 0 (which is the "window").
    SDL_UpdateTexture(texture, NULL, window->pixels, window->width * 4);
    SDL_RenderCopy(renderer, texture, NULL, NULL);

    // Blend in pixels from page 1.
    SDL_UpdateTexture(texture, NULL, page1->pixels, page1->width * 4);
    SDL_RenderCopy(renderer, texture, NULL, NULL);

    pointer_render(window);
    SDL_RenderPresent(renderer);
    if (SDL_GetWindowFlags(window->window) & SDL_WINDOW_HIDDEN) SDL_ShowWindow(window->window);

    window->dirty = false;
    page1->dirty = false;

    return kOk;
}

/** Fastest copy between two surfaces of the same size. */
static inline MmResult graphics_copy_internal(MmSurface *src, MmSurface *dst) {
    assert(src);
    assert(src->type != kGraphicsNone);
    assert(src->pixels);
    assert(dst);
    assert(dst->type != kGraphicsNone);
    assert(dst->pixels);
    assert(src->height == dst->height);
    assert(src->width == dst->width);

    if (src != dst) {
        memcpy(dst->pixels, src->pixels, src->width * src->height * sizeof(uint32_t));
        dst->dirty = true;
    }

    return kOk;
}

/**
 * Copies frame buffer N (surface 1) to the display (surface 0).
 */
static MmResult graphics_refresh_picomite_lcd_window() {
    // LOG_FN_ENTRY();

    MmSurface *buffer_N = &graphics_surfaces[GRAPHICS_SURFACE_N];
    if (!buffer_N->dirty) return kOk;
    MmResult result = kOk;
    if (graphics_surface_exists(GRAPHICS_SURFACE_N)) {
        MmSurface *window = &graphics_surfaces[0];
        result = graphics_copy_internal(buffer_N, window);
    }
    if (SUCCEEDED(result)) buffer_N->dirty = false;

    RETURN_RESULT(kOk);
}

/** FRAMEBUFFER MERGE ,R and BLIT MERGE ,R: what is merged and when next. */
static struct {
    bool running;
    int x;
    int y;
    int w;
    int h;
    MmGraphicsColour transparent;
    uint32_t interval;
    uint32_t next;
    uint32_t count;
} graphics_merging = { 0 };

MmResult graphics_merge(MmSurfaceId over, int x, int y, int w, int h,
                        MmGraphicsColour transparent) {
    MmSurface *buffer_N = &graphics_surfaces[GRAPHICS_SURFACE_N];
    MmSurface *buffer_F = &graphics_surfaces[GRAPHICS_SURFACE_F];
    MmSurface *buffer_over = &graphics_surfaces[over];
    // Both first, so that N is left alone when one is missing.
    if (!graphics_surface_exists(GRAPHICS_SURFACE_F) || !graphics_surface_exists(over)) {
        return kGraphicsInvalidReadSurface;
    }
    if (w <= 0 || h <= 0) return kOk;
    ON_FAILURE_RETURN(graphics_blit(x, y, x, y, w, h, buffer_F, buffer_N, 0x0, RGB_BLACK));
    return graphics_blit(x, y, x, y, w, h, buffer_over, buffer_N, kBlitWithTransparency,
                         transparent);
}

void graphics_merge_start(int x, int y, int w, int h, MmGraphicsColour transparent,
                          uint32_t interval_ms) {
    graphics_merging.x = x;
    graphics_merging.y = y;
    graphics_merging.w = w;
    graphics_merging.h = h;
    graphics_merging.transparent = transparent;
    graphics_merging.interval = interval_ms;
    graphics_merging.next = SDL_GetTicks() + interval_ms;
    graphics_merging.running = true;
}

void graphics_merge_stop() {
    graphics_merging.running = false;
}

bool graphics_merge_is_running() {
    return graphics_merging.running;
}

uint32_t graphics_merge_count() {
    return graphics_merging.count;
}

/** The next merge of graphics_merge_start(), if it is due; a missing buffer ends them. */
static void graphics_merge_when_due(uint32_t now) {
    if (!graphics_merging.running || (int32_t) (now - graphics_merging.next) < 0) return;
    graphics_merging.next = now + graphics_merging.interval;
    if (FAILED(graphics_merge(GRAPHICS_SURFACE_L, graphics_merging.x, graphics_merging.y,
                              graphics_merging.w, graphics_merging.h,
                              graphics_merging.transparent))) {
        graphics_merging.running = false;
        return;
    }
    graphics_merging.count++;
}

static inline bool graphics_is_vga_or_hdmi() {
    return mmb_features.graphics_type == kGraphicsTypePicomiteVga
            || mmb_features.graphics_type == kGraphicsTypePicomiteHdmi;
}

MmGraphicsColour graphics_cls_colour(const MmSurface *surface) {
    return graphics_is_vga_or_hdmi()
                    && (surface->id == GRAPHICS_SURFACE_L || surface->id == GRAPHICS_SURFACE_T)
            ? surface->transparent
            : graphics_bcolour;
}

/**
 * Copies frame buffer N (surface 1) to the display (surface 0)
 * and then merges frame buffer L (surface 3) with it, and the top
 * layer T (surface 5) with both, ignoring their transparent pixels.
 * T is seen in modes 2 and 5 only, as on the PicoMite.
 * This behaviour is specific to the PicoMite VGA and HDMI.
 */
static MmResult graphics_refresh_picomite_vga_window() {
    MmSurface *buffer_N = &graphics_surfaces[GRAPHICS_SURFACE_N];
    MmSurface *buffer_L = &graphics_surfaces[GRAPHICS_SURFACE_L];
    MmSurface *buffer_T = &graphics_surfaces[GRAPHICS_SURFACE_T];

    if (!buffer_N->dirty && !buffer_L->dirty && !buffer_T->dirty) return kOk;

    MmSurface *window = &graphics_surfaces[0];
    const uint32_t w = buffer_N->width;
    const uint32_t h = buffer_N->height;
    MmResult result = kOk;

    if (graphics_surface_exists(GRAPHICS_SURFACE_N)) {
        result = graphics_copy_internal(buffer_N, window);
    }

    if (SUCCEEDED(result) && graphics_surface_exists(GRAPHICS_SURFACE_L)) {
        result = graphics_blit(0, 0, 0, 0, w, h, buffer_L, window, kBlitWithTransparency,
                               buffer_L->transparent);
    }

    if (SUCCEEDED(result) && graphics_surface_exists(GRAPHICS_SURFACE_T)
            && (graphics_mode == 2 || graphics_mode == 5)) {
        result = graphics_blit(0, 0, 0, 0, w, h, buffer_T, window, kBlitWithTransparency,
                               buffer_T->transparent);
    }

    if (SUCCEEDED(result)) {
        buffer_N->dirty = false;
        buffer_L->dirty = false;
        buffer_T->dirty = false;
    }

    return result;
}

#define COUNTER_MAX  20
#define FRAME_MS  16

void graphics_refresh_windows() {
    static uint32_t counter = 0;

    uint32_t now = SDL_GetTicks();  // TODO: update to SDL_GetTicks64
    if (now < graphics_frame_end) return;
    graphics_frame_end += FRAME_MS;
    if (graphics_frame_end < now) graphics_frame_end = now + FRAME_MS;  // too far behind, reset
    graphics_merge_when_due(now);
    if (graphics_frame_task) graphics_frame_task(now);
    pointer_refresh();

    for (uint32_t id = 0; id <= GRAPHICS_MAX_ID; ++id) {

        // TODO: Optimise by using linked-list of windows.
        if (graphics_surfaces[id].type != kGraphicsWindow) continue;

        MmSurface* s = &graphics_surfaces[id];
        const SDL_WindowFlags flags = SDL_GetWindowFlags(s->window);

        // For id==0, unconditionally refresh the 'display' surface every COUNTER_MAX frames,
        // or every frame when focused. This polls for hardware state changes that occur
        // independently of dirty-marking (e.g. simulated 'Mite output).
        if (id == 0 && (counter == 0 || (flags & SDL_WINDOW_INPUT_FOCUS))) {
            switch (mmb_features.graphics_type) {
                case kGraphicsTypeCmm2:
                    ON_FAILURE_ERROR(graphics_refresh_cmm2_window());
                    break;
                case kGraphicsTypePicomiteLcd:
                    ON_FAILURE_ERROR(graphics_refresh_picomite_lcd_window());
                    break;
                case kGraphicsTypePicomiteHdmi:
                case kGraphicsTypePicomiteVga:
                    ON_FAILURE_ERROR(graphics_refresh_picomite_vga_window());
                    break;
                default:
                    break;
            }
        }

        // PAGE DISPLAY has put other pages on the screen than the window's own.
        if (id == 0 && mmb_features.graphics_type == kGraphicsTypeCmm2
                && !graphics_display_is_default()) {
            ON_FAILURE_ERROR(graphics_refresh_display_pages());
            continue;
        }

        // s->dirty is intentionally left set if we skip rendering below (no focus,
        // not this window's counter slot) so it will be rendered on the next eligible frame.
        if (!s->dirty) continue;

        // If the window is hidden then show it, bring it to the front and give it input
        // focus.
        if (flags & SDL_WINDOW_HIDDEN) {
            SDL_ShowWindow(s->window);
            SDL_RaiseWindow(s->window);
        }

        // Throttle background windows: each window ID is assigned a slot in the counter
        // cycle (id % COUNTER_MAX) so background updates are staggered across frames,
        // keeping the console responsive when windows are not on top.
        if (!((flags & SDL_WINDOW_INPUT_FOCUS) || counter == id % COUNTER_MAX)) continue;

        // Upload pixels to GPU. Uses streaming texture + LockTexture for better performance
        // than SDL_UpdateTexture. Each surface has its own renderer so RenderPresent is
        // called per-window. pitch may differ from width*4 due to GPU row alignment.
        // The screen shows MAP's and TILE's colours in place of those drawn.
        const uint32_t *source =
                id == 0 ? screen_colours_apply(s->pixels, s->width, s->height) : s->pixels;
        void *pixels;
        int pitch;
        SDL_LockTexture((SDL_Texture *) s->texture, NULL, &pixels, &pitch);
        if (pitch == s->width * 4) {
            memcpy(pixels, source, s->height * pitch);
        } else {
            for (int y = 0; y < s->height; y++) {
                memcpy((uint8_t*)pixels    + y * pitch,      // dest: GPU stride
                    (const uint8_t*)source + y * s->width * 4,  // src: tight stride
                    s->width * 4);                           // copy only real pixels
            }
        }
        SDL_UnlockTexture((SDL_Texture *) s->texture);
        SDL_RenderCopy((SDL_Renderer *) s->renderer, (SDL_Texture *) s->texture, NULL,
                       NULL);
        pointer_render(s);
        SDL_RenderPresent((SDL_Renderer *) s->renderer);

        s->dirty = false;
    }

    counter++;
    counter %= COUNTER_MAX;
}

static inline MmSurface *graphics_surface_from_id(MmSurfaceId id) {
    if (id == -1) return NULL;
    assert(id >= 0 && id <= GRAPHICS_MAX_ID);
    return &graphics_surfaces[id];
}

/** Gets the ID of the next active sprite. */
static MmSurfaceId graphics_next_active_sprite(MmSurfaceId start) {
    assert(start >= 0 && start <= GRAPHICS_MAX_ID);
    for (MmSurfaceId id = start; id <= GRAPHICS_MAX_ID; ++id) {
        if (graphics_surfaces[id].type == kGraphicsSprite) {
            return id;
        }
    }
    return -1;
}

static MmResult graphics_surface_reset(MmSurfaceId id) {
    MmSurface *s = &graphics_surfaces[id];
    memset(s, 0, sizeof(MmSurface));
    s->id = id;
    s->type = kGraphicsNone;
    s->window = NULL;
    s->renderer = NULL;
    s->texture = NULL;
    s->dirty = false;
    s->pixels = NULL;
    s->background = NULL;
    s->height = -1;
    s->width = -1;
    s->interrupt_addr = NULL;
    s->transparent = -1;
    s->background = NULL;
    s->x = GRAPHICS_OFF_SCREEN;
    s->y = GRAPHICS_OFF_SCREEN;
    s->next_x = GRAPHICS_OFF_SCREEN;
    s->next_y = GRAPHICS_OFF_SCREEN;
    s->layer = 0xFF;
    s->blit_flags = 0x0;
    s->edge_collisions = 0x0;
    bitset_reset(s->sprite_collisions, 256);
    s->met_count = 0;
    return kOk;
}

static MmResult graphics_surface_create(MmSurfaceId id, GraphicsSurfaceType type, int width,
                                        int height) {
    if (!graphics_initialised) ON_FAILURE_RETURN(graphics_init());

    if (id < 0 || id > GRAPHICS_MAX_ID) return kGraphicsInvalidId;
    if (graphics_surfaces[id].type != kGraphicsNone) return kGraphicsSurfaceAlreadyExists;
    if (width > WINDOW_MAX_WIDTH || height > WINDOW_MAX_HEIGHT) return kGraphicsSurfaceTooLarge;

    ON_FAILURE_RETURN(graphics_surface_reset(id));

    MmSurface *s = &graphics_surfaces[id];
    s->type = type;
    s->pixels = calloc(width * height, sizeof(uint32_t));
    if (!s->pixels) return kOutOfMemory;
    s->width = width;
    s->height = height;

    return kOk;
}

MmResult graphics_buffer_create(MmSurfaceId id, int width, int height) {
    return graphics_surface_create(id, kGraphicsBuffer, width, height);
}

MmResult graphics_sprite_create(MmSurfaceId id, int width, int height) {
    // For backward compatibility with microcontroller MMBasic we do not allow surface 0 to be a
    // sprite; a return value of 0 has a special meaning for some of the SPRITE() functions.
    if (id == 0) return kGraphicsInvalidSpriteIdZero;

    if (graphics_surface_exists(id)) return kGraphicsSurfaceAlreadyExists;  // and keeps its pixels
    MmResult result = graphics_surface_create(id, kGraphicsInactiveSprite, width, height);
    DIAGNOSTIC_IGNORE_ARRAY_BOUNDS
    MmSurface *s = &graphics_surfaces[id];
    DIAGNOSTIC_RESTORE
    s->blit_flags = kBlitWithTransparency;

    if (SUCCEEDED(result)) {
        s->background = calloc(width * height, sizeof(uint32_t));
        if (!s->background) result = kOutOfMemory;
    }

    if (FAILED(result)) {
        free(s->pixels);
        s->pixels = NULL;
        free(s->background);
        s->background = NULL;
    }

    return result;
}

MmResult graphics_window_create(MmSurfaceId id, int width, int height, int x, int y, int scale,
                                const char *title, const char *interrupt_addr, bool show) {
    MmResult result = graphics_surface_create(id, kGraphicsWindow, width, height);
    // The surface is someone else's: the clean-up at the end would destroy it.
    if (result == kGraphicsSurfaceAlreadyExists) return result;
    MmSurface *s = &graphics_surfaces[id];

    // Reduce scale to fit display.
    // To allow for window decorations and window manager toolbars restict
    // the window dimensions to no more than 85% of the display dimensions.
    float fscale = scale;
    if (SUCCEEDED(result)) {
        SDL_DisplayMode dm;
        if (SUCCEEDED(SDL_GetCurrentDisplayMode(0, &dm))) {
            const float maxW = 0.85 * dm.w;
            const float maxH = 0.85 * dm.h;
            while ((float) width * fscale > maxW || (float) height * fscale > maxH) {
                fscale -= fscale > 2.0 ? 1.0 : 0.05;
                if (fscale < 0.5) return kGraphicsSurfaceTooLarge;
            }
        } else {
            result = graphics_api_error();
        }
    }

    // Determine the title for the window.
    char *title2 = (char *) title;
    if (SUCCEEDED(result) && !title2) {
        title2 = GetTempStrMemory();
        result = graphics_get_default_window_title(id, title2, STRINGSIZE);
    }

    // Create SDL window.
    SDL_Window *window = NULL;
    if (SUCCEEDED(result)) {
        window = SDL_CreateWindow(title2, x == -1 ? (int)SDL_WINDOWPOS_CENTERED : x,
                                  y == -1 ? (int)SDL_WINDOWPOS_CENTERED : y, width * fscale,
                                  height * fscale, show ? SDL_WINDOW_SHOWN : SDL_WINDOW_HIDDEN);
        if (!window) result = graphics_api_error();
    }

    // Create SDL renderer without V-Sync. V-Sync would cause SDL_RenderPresent()
    // to block until the next monitor refresh pulse (~16ms at 60Hz), stalling
    // the main thread and reducing emulation throughput. Instead we manage our
    // own frame timing viagraphics_frame_end, accepting occasional tearing
    // which is imperceptible in practice for an emulator.
    // Note: SDL rendering must occur on the main thread (required by Metal on macOS).
    SDL_Renderer *renderer = NULL;
    if (SUCCEEDED(result)) {
        renderer = SDL_CreateRenderer(window, -1, 0 /* not SDL_RENDER_PRESENTVSYNC */);
        if (!renderer) result = graphics_api_error();
    }

    // Create SDL streaming texture.
    SDL_Texture *texture = NULL;
    if (SUCCEEDED(result)) {
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, width, height);
        if (!texture) result = graphics_api_error();
    }

    if (SUCCEEDED(result)) {
        result = SUCCEEDED(SDL_SetRenderDrawColor(renderer, 0, 0, 0, SDL_ALPHA_OPAQUE))
                ? kOk : graphics_api_error();
    }

    if (SUCCEEDED(result)) {
        result = SUCCEEDED(SDL_RenderClear(renderer)) ? kOk : graphics_api_error();
    }

    if (SUCCEEDED(result)) SDL_RenderPresent(renderer);

    if (SUCCEEDED(result)) {
        s->window = window;
        s->renderer = renderer;
        s->texture = texture;
        s->interrupt_addr = interrupt_addr;
    } else {
        SDL_DestroyTexture((SDL_Texture *) s->texture);
        s->texture = NULL;
        SDL_DestroyRenderer((SDL_Renderer *) s->renderer);
        s->renderer = NULL;
        SDL_DestroyWindow((SDL_Window *) s->window);
        s->window = NULL;
        free(s->pixels);
        s->pixels = NULL;
        free(s->background);
        s->background = NULL;
    }

    return result;
}

/**
 * Event filter that drops queued events belonging to one window.
 *
 * SDL_DestroyWindow() does not empty the queue, so events posted for a window
 * before it was destroyed are still delivered afterwards, carrying an id that
 * no surface answers to any more.
 */
static int graphics_drop_window_events(void *userdata, SDL_Event *event) {
    const Uint32 window_id = *((Uint32 *) userdata);
    return (event->type == SDL_WINDOWEVENT && event->window.windowID == window_id) ? 0 : 1;
}

MmResult graphics_surface_destroy(MmSurface *surface) {
    assert(surface);

    if (surface->type == kGraphicsNone) return kOk;

    screen_keyboard_destroyed(surface);

    // FRAMEBUFFER MERGE ,R needs both; RUN, MODE and FRAMEBUFFER CLOSE come through here.
    if (surface->id == GRAPHICS_SURFACE_F || surface->id == GRAPHICS_SURFACE_L) {
        graphics_merge_stop();
    }

    // TODO: Sprites should remember which surface they are rendered to.
    //       Currently hiding the sprite will "mess things up" if the sprite
    //       is currently rendered to a surface other than 'graphic_current'.
    if (surface->type == kGraphicsSprite) (void) sprite_hide(surface);

    // Read while the window still exists; needed to clear its queued events.
    Uint32 window_id = surface->window ? SDL_GetWindowID((SDL_Window *) surface->window) : 0;

    SDL_DestroyTexture((SDL_Texture *) surface->texture);
    SDL_DestroyRenderer((SDL_Renderer *) surface->renderer);
    SDL_DestroyWindow((SDL_Window *) surface->window);

    if (window_id) {
        SDL_FilterEvents(graphics_drop_window_events, &window_id);
        mouse_window_closed(surface->id);
    }

    free(surface->pixels);
    free(surface->background);

    ON_FAILURE_RETURN(graphics_surface_reset(surface->id));

    if (graphics_current == surface) graphics_current = NULL;

    return kOk;
}

MmResult graphics_surface_destroy_all() {
    // Destroy all surfaces other than the current surface.
    for (MmSurfaceId id = 0; id <= GRAPHICS_MAX_ID; ++id) {
        MmSurface *surface = &graphics_surfaces[id];
        if (surface == graphics_current) continue;
        ON_FAILURE_RETURN(graphics_surface_destroy(surface));
    }

    // Destroy the current surface.
    if (graphics_current) ON_FAILURE_RETURN(graphics_surface_destroy(graphics_current));

    return kOk;
}

MmResult graphics_surface_write(MmSurfaceId id) {
    if (id == GRAPHICS_NONE) {
        if (graphics_current && mmb_features.graphics_type != kGraphicsTypeMmb4l) {
            // On simulated platforms stash the shared cursor location
            graphics_surfaces[0].cursor_x = graphics_current->cursor_x;
            graphics_surfaces[0].cursor_y = graphics_current->cursor_y;
        }
        graphics_current = NULL;
        RETURN_RESULT(kOk);
    }

    if (id == GRAPHICS_SURFACE_DEFAULT) {
        switch (mmb_features.graphics_type) {
            case kGraphicsTypeCmm2:
            case kGraphicsTypeMmb4l:
                id = 0;
                break;
            case kGraphicsTypePicomiteHdmi:
            case kGraphicsTypePicomiteLcd:
            case kGraphicsTypePicomiteVga:
                id = GRAPHICS_SURFACE_N;
                break;
            default:
                RETURN_RESULT(
                    INTERNAL_FAULT_EX("invalid GraphicsType: %d", mmb_features.graphics_type));
        }
    }

    if (!graphics_surface_exists(id)) {
        RETURN_RESULT(kGraphicsInvalidWriteSurface);
    }

    if (mmb_features.graphics_type != kGraphicsTypeMmb4l) {
        // Simulate platforms maintain a single cursor position across surfaces
        // so when we change surface we copy the value from the old surface to
        // the new surface.
        MmSurface *old = graphics_current ? graphics_current: &graphics_surfaces[0];
        graphics_surfaces[id].cursor_x = old->cursor_x;
        graphics_surfaces[id].cursor_y = old->cursor_y;
    }

    graphics_current = &graphics_surfaces[id];

    RETURN_RESULT(kOk);
}

static inline void graphics_set_pixel(MmSurface *surface, int x, int y, MmGraphicsColour colour) {
    surface->pixels[y*surface->width + x] = colour;
}

/** Sets a pixel by its row, which is not turned round by OPTION Y_AXIS. */
static inline void graphics_set_row_pixel(MmSurface *surface, int x, int row, MmGraphicsColour colour) {
    if (x >= 0 && row >= 0 && x < surface->width && row < surface->height) {
        surface->pixels[row * surface->width + x] = colour;
    }
}

static inline void graphics_set_pixel_safe(MmSurface *surface, int x, int y, MmGraphicsColour colour) {
    graphics_set_row_pixel(surface, x, graphics_row(surface, y), colour);
}

MmResult graphics_draw_pixel(MmSurface *surface, int x, int y, MmGraphicsColour colour) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    graphics_set_pixel_safe(surface, x, y, colour);
    surface->dirty = true;
    return kOk;
}

MmResult graphics_get_pixel(MmSurface *surface, int x, int y, MmGraphicsColour *colour) {
    if (!surface) return kGraphicsInvalidReadSurface;
    y = graphics_row(surface, y);
    if (x >= 0 && y >= 0 && x < surface->width && y < surface->height) {
        *colour = surface->pixels[y*surface->width + x];
    } else {
        *colour = -1;
    }
    return kOk;
}

#define RoundUptoInt(a) (((a) + (32 - 1)) & (~(32 - 1)))  // round up to the nearest whole integer

MmResult graphics_draw_filled_circle(int x, int y, int radius, int r,
                                     MmGraphicsColour fill, int ints_per_line, uint32_t *br,
                                     MMFLOAT aspect, MMFLOAT aspect2);

static void graphics_hline(int x0, int x1, int y, int f, int ints_per_line,
                           uint32_t* br) {  // draw a horizontal line
    uint32_t w1, xx1, w0, xx0, x, xn, i;
    const uint32_t a[] = {
        0xFFFFFFFF, 0x7FFFFFFF, 0x3FFFFFFF, 0x1FFFFFFF, 0xFFFFFFF, 0x7FFFFFF, 0x3FFFFFF, 0x1FFFFFF,
        0xFFFFFF,   0x7FFFFF,   0x3FFFFF,   0x1FFFFF,   0xFFFFF,   0x7FFFF,   0x3FFFF,   0x1FFFF,
        0xFFFF,     0x7FFF,     0x3FFF,     0x1FFF,     0xFFF,     0x7FF,     0x3FF,     0x1FF,
        0xFF,       0x7F,       0x3F,       0x1F,       0x0F,      0x07,      0x03,      0x01};
    const uint32_t b[] = {0x80000000, 0xC0000000, 0xe0000000, 0xf0000000, 0xf8000000, 0xfc000000,
                          0xfe000000, 0xff000000, 0xff800000, 0xffC00000, 0xffe00000, 0xfff00000,
                          0xfff80000, 0xfffc0000, 0xfffe0000, 0xffff0000, 0xffff8000, 0xffffC000,
                          0xffffe000, 0xfffff000, 0xfffff800, 0xfffffc00, 0xfffffe00, 0xffffff00,
                          0xffffff80, 0xffffffC0, 0xffffffe0, 0xfffffff0, 0xfffffff8, 0xfffffffc,
                          0xfffffffe, 0xffffffff};
    w0 = y * (ints_per_line);
    xx0 = 0;
    w1 = y * (ints_per_line) + x1 / 32;
    xx1 = (x1 & 0x1F);
    w0 = y * (ints_per_line) + x0 / 32;
    xx0 = (x0 & 0x1F);
    w1 = y * (ints_per_line) + x1 / 32;
    xx1 = (x1 & 0x1F);
    if (w1 == w0) {  // special case both inside same word
        x = (a[xx0] & b[xx1]);
        xn = ~x;
        if (f)
            br[w0] |= x;
        else
            br[w0] &= xn;  // turn on the pixel
    } else {
        if (w1 - w0 > 1) {  // first deal with full words
            for (i = w0 + 1; i < w1; i++) {
                // draw the pixel
                br[i] = 0;
                if (f) br[i] = 0xFFFFFFFF;  // turn on the pixels
            }
        }
        x = ~a[xx0];
        br[w0] &= x;
        x = ~x;
        if (f) br[w0] |= x;  // turn on the pixel
        x = ~b[xx1];
        br[w1] &= x;
        x = ~x;
        if (f) br[w1] |= x;  // turn on the pixel
    }
}

/** Is the place dx, dy from the middle within the angles, whole degrees clockwise from the top ? */
static bool in_sector(int dx, int dy, int from, int to) {
    if (dx == 0 && dy == 0) return true;
    float angle = atan2f((float) dx, (float) -dy) * 57.29577951f;
    if (angle < 0.0f) angle += 360.0f;
    int degrees = (int) angle;
    if (degrees < from) degrees += 360;
    return degrees <= to;
}

// The PicoMite's ARC, a row at a time (2541ccb).
MmResult graphics_draw_arc(MmSurface *surface, int x, int y, int r1, int r2, int arcrad1,
                           int arcrad2, MmGraphicsColour colour) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    const int from = arcrad1 % 360, to = from + (arcrad2 - arcrad1);
    for (int dy = -r2; dy <= r2; ++dy) {
        const int64_t square = (int64_t) dy * dy;
        const int outer = (int) sqrt((double) ((int64_t) r2 * r2 - square));
        const int inner = (int64_t) r1 * r1 > square ? (int) sqrt((double) ((int64_t) r1 * r1 - square)) : 0;
        for (int side = 0; side < 2; ++side) {
            const int last = side ? outer : -inner;
            int start = INT_MIN;
            for (int dx = side ? inner : -outer; dx <= last + 1; ++dx) {
                const bool drawn = dx <= last && in_sector(dx, dy, from, to);
                if (drawn && start == INT_MIN) {
                    start = dx;
                } else if (!drawn && start != INT_MIN) {
                    ON_FAILURE_RETURN(graphics_draw_rectangle(surface, x + start, y + dy, x + dx - 1, y + dy, colour));
                    start = INT_MIN;
                }
            }
        }
    }
    return kOk;
}

typedef struct {
    MmSurface *surface;
    MmGraphicsColour colour;
    int left, right, top, bottom;  // the line's own rectangle: nothing is drawn outside it
    bool steep;                    // x and y change places
} AaLine;

/** Mixes the colour into what is there. */
static void aa_pixel(const AaLine *line, int along, int across, MMFLOAT alpha) {
    const int x = line->steep ? across : along, y = line->steep ? along : across;
    if (x < line->left || x > line->right || y < line->top || y > line->bottom) return;
    MmGraphicsColour below = 0;
    if (FAILED(graphics_get_pixel(line->surface, x, y, &below)) || below < 0) return;
    uint32_t mixed = 0xFF000000;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int from = (below >> shift) & 0xFF, to = (line->colour >> shift) & 0xFF;
        mixed |= (uint32_t) (uint8_t) ((uint8_t) (to * alpha) + (uint8_t) (from * (1.0 - alpha))) << shift;
    }
    if (!(mixed & 0xFFFFFF)) mixed = RGB_BLACK;
    graphics_draw_pixel(line->surface, x, y, mixed);
}

/** A slice of the line: its edges by how much of them it covers, whole between. */
static void aa_slice(const AaLine *line, int along, MMFLOAT across, int width, int solid, MMFLOAT gap) {
    const MMFLOAT part = across - floor(across);
    const int first = (int) floor(across);
    aa_pixel(line, along, first, (1.0 - part) * gap);
    for (int i = 1; i <= solid; ++i) aa_pixel(line, along, first + i, 1.0);
    aa_pixel(line, along, first + width, part * gap);
}

// The PicoMite's LINE AA (2541ccb), after Xiaolin Wu.
MmResult graphics_draw_aa_line(MmSurface *surface, MMFLOAT x0, MMFLOAT y0, MMFLOAT x1, MMFLOAT y1,
                               int width, MmGraphicsColour colour) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    if (x0 == x1 || y0 == y1) {
        return graphics_draw_line(surface, (int) x0, (int) y0, (int) x1, (int) y1, width, colour);
    }
    const MMFLOAT limit = 1000000.0;  // far beyond any screen, and still an int
    if (!(fabs(x0) < limit && fabs(y0) < limit && fabs(x1) < limit && fabs(y1) < limit)) {
        return mmresult_ex(kError, "Number out of bounds");
    }
    const AaLine line = {
        .surface = surface, .colour = colour,
        .left = min((int) x0, (int) x1), .right = max((int) x0, (int) x1),
        .top = min((int) y0, (int) y1), .bottom = max((int) y0, (int) y1),
        .steep = abs((int) (y1 - y0)) >= abs((int) (x1 - x0)) };
    if (line.steep) {
        SWAP(MMFLOAT, x0, y0);
        SWAP(MMFLOAT, x1, y1);
    }
    if (x0 > x1) {
        SWAP(MMFLOAT, x0, x1);
        SWAP(MMFLOAT, y0, y1);
    }
    const MMFLOAT gradient = x1 > x0 ? (y1 - y0) / (x1 - x0) : 1.0;
    width = (int) (width * sqrt(1.0 + gradient * gradient));

    const int first = (int) round(x0), last = (int) round(x1);
    const MMFLOAT start = y0 - (width - 1) * 0.5 + gradient * (first - x0);
    const MMFLOAT end = y1 - (width - 1) * 0.5 + gradient * (last - x1);
    aa_slice(&line, first, start, width, width, 1.0 - (x0 + 0.5 - first));
    aa_slice(&line, last, end, width, width, 1.0 - (x1 + 0.5 - last));
    MMFLOAT across = start + gradient;
    for (int along = first + 1; along <= last; ++along, across += gradient) {
        aa_slice(&line, along, across, width, width - 1, 1.0);
    }
    return kOk;
}

MmResult graphics_draw_bitmap(MmSurface *surface, int x1, int y1, int width, int height, int scale,
                              MmGraphicsColour fcolour, MmGraphicsColour bcolour,
                              const unsigned char* bitmap) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    const int hres = surface->width;
    const int vres = surface->height;
    y1 = graphics_row(surface, y1);  // Of its top row: a bitmap is never upside down.

    if (x1 >= hres
            || y1 >= vres
            || x1 + (width * scale) < 0
            || y1 + (height * scale) < 0) return kOk;

    uint32_t *dst = surface->pixels;
    for (int i = 0; i < height; i++) {             // step thru the bitmap scan line by line
        for (int j = 0; j < scale; j++) {          // repeat lines to scale the bitmap
            const int y = y1 + i * scale + j;
            for (int k = 0; k < width; k++) {      // step through each bit in a scan line
                for (int m = 0; m < scale; m++) {  // repeat pixels to scale in the x axis
                    const int x = x1 + k * scale + m;
                    if (x >= 0 && x < hres && y >= 0 && y < vres) {  // if the coordinates are valid
                        if ((bitmap[((i * width) + k) / 8] >> (((height * width) - ((i * width) + k) - 1) % 8)) & 1) {
                            dst[y * hres + x] = fcolour;
                        } else if (bcolour != -1) {
                            dst[y * hres + x] = bcolour;
                        }
                    }
                }
            }
        }
    }

    surface->dirty = true;

    return kOk;
}

MmResult graphics_draw_box(MmSurface *surface, int x1, int y1, int x2, int y2, int width,
                           MmGraphicsColour colour, MmGraphicsColour fill) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    MmResult result = kOk;

    // Make sure the coordinates are in the right sequence.
    if (x1 > x2) SWAP(int, x1, x2);
    // Not x again: a box drawn upwards had no border.
    if (y1 > y2) SWAP(int, y1, y2);

    width = min(min(width, x2 - x1), y2 - y1);
    if (width > 0) {
        width--;
        result = graphics_draw_rectangle(surface, x1, y1, x2, y1 + width, colour);  // Top border.
        if (SUCCEEDED(result)) result = graphics_draw_rectangle(surface, x1, y2 - width, x2, y2,
                                                                colour);  // Bottom border.
        if (SUCCEEDED(result)) result = graphics_draw_rectangle(surface, x1, y1, x1 + width, y2,
                                                                colour);  // Left border.
        if (SUCCEEDED(result)) result = graphics_draw_rectangle(surface, x2 - width, y1, x2, y2,
                                                                colour);  // Right border.
        width++;
    }

    if (SUCCEEDED(result) && fill >= 0) graphics_draw_rectangle(surface, x1 + width, y1 + width,
                                                                x2 - width, y2 - width, fill);

    return result;
}

static MmResult graphics_draw_buffered(MmSurface *surface, int xti, int yti,
                                       MmGraphicsColour colour, int complete) {
    static unsigned char pos = 0;
    static unsigned char movex, movey, movec;
    static short xtilast[8];
    static short ytilast[8];
    static MmGraphicsColour clast[8];
    xtilast[pos] = xti;
    ytilast[pos] = yti;
    clast[pos] = colour;
    if (complete == 1) {
        if (pos == 1) {
            graphics_set_pixel_safe(surface, xtilast[0], ytilast[0], clast[0]);
        } else {
            graphics_draw_line(surface, xtilast[0], ytilast[0], xtilast[pos - 1], ytilast[pos - 1],
                               1, clast[0]);
        }
        pos = 0;
    } else {
        if (pos == 0) {
            movex = movey = movec = 1;
            pos += 1;
        } else {
            if (xti == xtilast[0] && abs(yti - ytilast[pos - 1]) == 1)
                movex = 0;
            else
                movex = 1;
            if (yti == ytilast[0] && abs(xti - xtilast[pos - 1]) == 1)
                movey = 0;
            else
                movey = 1;
            if (colour == clast[0])
                movec = 0;
            else
                movec = 1;
            if (movec == 0 && (movex == 0 || movey == 0) && pos < 6)
                pos += 1;
            else {
                if (pos == 1) {
                    graphics_set_pixel_safe(surface, xtilast[0], ytilast[0], clast[0]);
                } else {
                    graphics_draw_line(surface, xtilast[0], ytilast[0], xtilast[pos - 1],
                                       ytilast[pos - 1], 1, clast[0]);
                }
                movex = movey = movec = 1;
                xtilast[0] = xti;
                ytilast[0] = yti;
                clast[0] = colour;
                pos = 1;
            }
        }
    }

    return kOk;
}

MmResult graphics_draw_filled_circle(int x, int y, int radius, int r,
                                     MmGraphicsColour fill, int ints_per_line, uint32_t* br,
                                     MMFLOAT aspect, MMFLOAT aspect2) {
    int a, b, P;
    int A, B, asp;
    x = (int)((MMFLOAT)r * aspect) + radius;
    y = r + radius;
    a = 0;
    b = radius;
    P = 1 - radius;
    asp = aspect2 * (MMFLOAT)(1 << 10);
    do {
        A = (a * asp) >> 10;
        B = (b * asp) >> 10;
        graphics_hline(x - A - radius, x + A - radius, y + b - radius, fill, ints_per_line, br);
        graphics_hline(x - A - radius, x + A - radius, y - b - radius, fill, ints_per_line, br);
        graphics_hline(x - B - radius, x + B - radius, y + a - radius, fill, ints_per_line, br);
        graphics_hline(x - B - radius, x + B - radius, y - a - radius, fill, ints_per_line, br);
        if (P < 0)
            P += 3 + 2 * a++;
        else
            P += 5 + 2 * (a++ - b--);

    } while (a <= b);

    return kOk;
}

MmResult graphics_draw_circle(MmSurface *surface, int x, int y, int radius, int w,
                              MmGraphicsColour colour, MmGraphicsColour fill, MMFLOAT aspect) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    int a, b, P;
    int A, B;
    int asp;
    MMFLOAT aspect2;
    // Mirrored it is the same, and one wider than any surface would leave the integers and the memory below.
    aspect = fabs(aspect);
    if (radius > 0 && !(aspect * radius <= 1000000.0)) aspect = 1000000.0 / radius;
    if (w > 1) {
        if (fill >= 0) {  // thick border with filled centre
            graphics_draw_circle(surface, x, y, radius, 0, colour, colour, aspect);
            // A border as thick as the radius, or as the half width, leaves no centre.
            aspect2 = ((aspect * (MMFLOAT)radius) - (MMFLOAT)w) / ((MMFLOAT)(radius - w));
            if (radius > w && aspect2 >= 0) graphics_draw_circle(surface, x, y, radius - w, 0, fill, fill, aspect2);
        } else {  // thick border with empty centre
            int r1 = radius - w, r2 = radius, xs = -1, xi = 0, i, j, k, m = 0, ll = radius;
            if (aspect > 1.0) ll = (int)((MMFLOAT)radius * aspect);
            if (((int64_t) ll / 16 + 2) * ((int64_t) r2 * 2 + 1) * 4 > INT_MAX) return kOutOfMemory;
            int ints_per_line = RoundUptoInt((ll * 2) + 1) / 32;
            uint32_t* br = (uint32_t*)GetTempMemory(((ints_per_line + 1) * ((r2 * 2) + 1)) * 4);
            graphics_draw_filled_circle(x, y, r2, r2, 1, ints_per_line, br, aspect, aspect);
            aspect2 = ((aspect * (MMFLOAT)r2) - (MMFLOAT)w) / ((MMFLOAT)r1);
            if (r1 > 0 && aspect2 >= 0) {
                graphics_draw_filled_circle(x, y, r1, r2, 0, ints_per_line, br, aspect, aspect2);
            }
            x = (int)((MMFLOAT)x + (MMFLOAT)r2 * (1.0 - aspect));
            for (j = 0; j < r2 * 2 + 1; j++) {
                for (i = 0; i < ints_per_line; i++) {
                    k = br[i + j * ints_per_line];
                    for (m = 0; m < 32; m++) {
                        if (xs == -1 && (k & 0x80000000)) {
                            xs = m;
                            xi = i;
                        }
                        if (xs != -1 && !(k & 0x80000000)) {
                            graphics_draw_rectangle(surface, x - r2 + xs + xi * 32, y - r2 + j,
                                                    x - r2 + m + i * 32, y - r2 + j, colour);
                            xs = -1;
                        }
                        k <<= 1;
                    }
                }
                if (xs != -1) {
                    graphics_draw_rectangle(surface, x - r2 + xs + xi * 32, y - r2 + j, x - r2 + m + i * 32,
                                            y - r2 + j, colour);
                    xs = -1;
                }
            }
        }

    } else {  // single thickness outline
        int w1 = w, r1 = radius;
        if (fill >= 0) {
            while (radius > 0) {
                a = 0;
                b = radius;
                P = 1 - radius;
                asp = aspect * (MMFLOAT)(1 << 10);

                do {
                    A = (a * asp) >> 10;
                    B = (b * asp) >> 10;
                    if (fill >= 0) {
                        graphics_draw_rectangle(surface, x - A, y + b, x + A, y + b, fill);
                        graphics_draw_rectangle(surface, x - A, y - b, x + A, y - b, fill);
                        graphics_draw_rectangle(surface, x - B, y + a, x + B, y + a, fill);
                        graphics_draw_rectangle(surface, x - B, y - a, x + B, y - a, fill);
                    }
                    if (P < 0)
                        P += 3 + 2 * a++;
                    else
                        P += 5 + 2 * (a++ - b--);

                } while (a <= b);
                if (w == 0) break;
                w--;
                radius--;
            }
        }
        if (colour != fill) {
            const int y0 = y;
            y = graphics_row(surface, y);  // Its upper and lower halves are alike.
            w = w1;
            radius = r1;
            while (radius > 0) {
                a = 0;
                b = radius;
                P = 1 - radius;
                asp = aspect * (MMFLOAT)(1 << 10);
                // fixed in CMM2 263fa2c
                // With an aspect over 1 the points are more than a pixel apart: short rows join them.
                const bool stretched = asp > 1024;
                int last_a = 0, last_b = (b * asp) >> 10, last_row = b;
                do {
                    A = (a * asp) >> 10;
                    B = (b * asp) >> 10;
                    if (w && stretched) {
                        for (int side = -1; side <= 1; side += 2) {
                            graphics_draw_rectangle(surface, x + last_a, y0 + side * b, x + A, y0 + side * b, colour);
                            graphics_draw_rectangle(surface, x - A, y0 + side * b, x - last_a, y0 + side * b, colour);
                            graphics_draw_rectangle(surface, x + B, y0 + side * a, x + last_b, y0 + side * a, colour);
                            graphics_draw_rectangle(surface, x - last_b, y0 + side * a, x - B, y0 + side * a, colour);
                        }
                    } else if (w) {
                        graphics_set_row_pixel(surface, A + x, b + y, colour);
                        graphics_set_row_pixel(surface, B + x, a + y, colour);
                        graphics_set_row_pixel(surface, x - A, b + y, colour);
                        graphics_set_row_pixel(surface, x - B, a + y, colour);
                        graphics_set_row_pixel(surface, B + x, y - a, colour);
                        graphics_set_row_pixel(surface, A + x, y - b, colour);
                        graphics_set_row_pixel(surface, x - A, y - b, colour);
                        graphics_set_row_pixel(surface, x - B, y - a, colour);
                    }
                    last_a = A;
                    last_b = B;
                    last_row = b;
                    if (P < 0)
                        P += 3 + 2 * a++;
                    else
                        P += 5 + 2 * (a++ - b--);

                } while (a <= b);
                // The two arcs stop short of each other at 45 degrees.
                for (int side = -1; w && stretched && side <= 1; side += 2) {
                    graphics_draw_rectangle(surface, x + last_a, y0 + side * last_row, x + last_b, y0 + side * last_row, colour);
                    graphics_draw_rectangle(surface, x - last_b, y0 + side * last_row, x - last_a, y0 + side * last_row, colour);
                }
                if (w == 0) break;
                w--;
                radius--;
            }
        }
    }

    surface->dirty = true;
    return kOk;
}

/** The steps of a line on which its coordinate, from + step * by, is between low and high. */
static void line_steps_inside(double from, double by, double low, double high, double *first, double *last) {
    if (by == 0.0) {
        if (from < low || from > high) *last = -1.0;
        return;
    }
    const double a = (low - from) / by, b = (high - from) / by;
    *first = max(*first, ceil(min(a, b)));
    *last = min(*last, floor(max(a, b)));
}

/**
 * A line that is wider than 1, from the line to one side
 * of it, or with a negative width to both. Only the part on the surface is walked.
 */
static MmResult graphics_draw_wide_line(MmSurface *surface, int x1, int y1, int x2, int y2, int width,
                                        MmGraphicsColour colour) {
    const float side = abs(width);
    const float start = width < 0 ? -(side / 2.0f) : 0.0f;
    const float end = width < 0 ? side / 2.0f : side;
    const double dx = (double) x2 - x1, dy = (double) y2 - y1;
    const double length = sqrt(dx * dx + dy * dy);
    const double nx = length > 0.0 ? dx / length : 1.0;  // a point is a line to the right
    const double ny = length > 0.0 ? dy / length : 0.0;

    double first = 0.0, last = floor(length);
    line_steps_inside(x1, nx, -side - 1.0, surface->width + side + 1.0, &first, &last);
    line_steps_inside(y1, ny, -side - 1.0, surface->height + side + 1.0, &first, &last);
    for (double i = first; i <= last; ++i) {
        const float x = (float) (x1 + i * nx), y = (float) (y1 + i * ny);
        for (float j = start; j <= end; j += 0.25f) {
            graphics_set_pixel_safe(surface, (int) roundf(x - j * (float) ny),
                                    (int) roundf(y + j * (float) nx), colour);
        }
    }
    surface->dirty = true;
    return kOk;
}

MmResult graphics_draw_line(MmSurface *surface, int x1, int y1, int x2, int y2, int width,
                            MmGraphicsColour colour) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    if (width == 0) return kOk;
    if (y1 == y2 && width > 0) {
        return graphics_draw_rectangle(surface, x1, y1, x2, y2 + width - 1, colour);  // horiz line
    }
    if (x1 == x2 && width > 0) {
        return graphics_draw_rectangle(surface, x1, y1, x2 + width - 1, y2, colour);  // vert line
    }
    // fixed in PicoMite 6aa8870
    // A width counts for a slanted line too.
    if (abs(width) > 1) return graphics_draw_wide_line(surface, x1, y1, x2, y2, width, colour);
    int dx, dy, sx, sy, err, e2;
    dx = abs(x2 - x1);
    sx = x1 < x2 ? 1 : -1;
    dy = -abs(y2 - y1);
    sy = y1 < y2 ? 1 : -1;
    err = dx + dy;
    while (1) {
        graphics_draw_buffered(surface, x1, y1, colour, 0);
        e2 = 2 * err;
        if (e2 >= dy) {
            if (x1 == x2) break;
            err += dy;
            x1 += sx;
        }
        if (e2 <= dx) {
            if (y1 == y2) break;
            err += dx;
            y1 += sy;
        }
    }
    graphics_draw_buffered(surface, 0, 0, 0, 1);
    // if (Option.Refresh)Display_Refresh();
    surface->dirty = true;

    return kOk;
}

MmResult graphics_draw_rbox(MmSurface *surface, int x1, int y1, int x2, int y2, int radius,
                            MmGraphicsColour colour, MmGraphicsColour fill) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    // Make sure the coordinates are in the right sequence.
    if (x1 > x2) SWAP(int, x1, x2);
    if (y1 > y2) SWAP(int, y1, y2);

    int f = 1 - radius;
    int ddF_x = 1;
    int ddF_y = -2 * radius;
    int xx = 0;
    int yy = radius;

    while (xx < yy) {
        if (f >= 0) {
            yy -= 1;
            ddF_y += 2;
            f += ddF_y;
        }
        xx += 1;
        ddF_x += 2;
        f += ddF_x;
        graphics_set_pixel_safe(surface, x2 + xx - radius, y2 + yy - radius, colour);  // Bottom Right Corner
        graphics_set_pixel_safe(surface, x2 + yy - radius, y2 + xx - radius, colour);  // ^^^
        graphics_set_pixel_safe(surface, x1 - xx + radius, y2 + yy - radius, colour);  // Bottom Left Corner
        graphics_set_pixel_safe(surface, x1 - yy + radius, y2 + xx - radius, colour);  // ^^^

        graphics_set_pixel_safe(surface, x2 + xx - radius, y1 - yy + radius, colour);  // Top Right Corner
        graphics_set_pixel_safe(surface, x2 + yy - radius, y1 - xx + radius, colour);  // ^^^
        graphics_set_pixel_safe(surface, x1 - xx + radius, y1 - yy + radius, colour);  // Top Left Corner
        graphics_set_pixel_safe(surface, x1 - yy + radius, y1 - xx + radius, colour);  // ^^^
        if (fill >= 0) {
            graphics_draw_line(surface, x2 + xx - radius - 1, y2 + yy - radius, x1 - xx + radius + 1,
                               y2 + yy - radius, 1, fill);
            graphics_draw_line(surface, x2 + yy - radius - 1, y2 + xx - radius, x1 - yy + radius + 1,
                               y2 + xx - radius, 1, fill);
            graphics_draw_line(surface, x2 + xx - radius - 1, y1 - yy + radius, x1 - xx + radius + 1,
                               y1 - yy + radius, 1, fill);
            graphics_draw_line(surface, x2 + yy - radius - 1, y1 - xx + radius, x1 - yy + radius + 1,
                               y1 - xx + radius, 1, fill);
        }
    }
    if (fill >= 0) graphics_draw_rectangle(surface, x1 + 1, y1 + radius, x2 - 1, y2 - radius, fill);
    graphics_draw_rectangle(surface, x1 + radius - 1, y1, x2 - radius + 1, y1, colour);  // top side
    graphics_draw_rectangle(surface, x1 + radius - 1, y2, x2 - radius + 1, y2, colour);  // bottom side
    graphics_draw_rectangle(surface, x1, y1 + radius, x1, y2 - radius, colour);          // left side
    graphics_draw_rectangle(surface, x2, y1 + radius, x2, y2 - radius, colour);          // right side

    return kOk;
}

MmResult graphics_draw_bezier(MmSurface *surface, int n, const int64_t *x, const int64_t *y,
                              MmGraphicsColour colour) {
    // The PicoMite's PlotBezier() (graphics/Draw.c): the Bernstein form in 8.24 fixed point, so
    // that the same pixels are set, stepped three times the diagonal of the control points' box.
    enum { SHIFT = 24, ONE = 1 << SHIFT, HALF = 1 << (SHIFT - 1), MAX_POINTS = 16 };
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    if (n < 2 || n > MAX_POINTS) return kInternalFault;

    int64_t min_x = x[0], max_x = x[0], min_y = y[0], max_y = y[0];
    int64_t binomial[MAX_POINTS] = { 1 };
    for (int i = 1; i < n; ++i) {
        min_x = min(min_x, x[i]);
        max_x = max(max_x, x[i]);
        min_y = min(min_y, y[i]);
        max_y = max(max_y, y[i]);
        binomial[i] = binomial[i - 1] * (n - i) / i;
    }
    const int64_t diagonal = (int64_t) hypot((double) (max_x - min_x), (double) (max_y - min_y));
    const int steps = (int) min(max(diagonal * 3, 10), 2000);

    // Steps in one direction are drawn as one line.
    int prev_x = (int) x[0], prev_y = (int) y[0];
    int start_x = prev_x, start_y = prev_y, line_dx = 0, line_dy = 0;
    graphics_set_pixel_safe(surface, prev_x, prev_y, colour);
    for (int step = 1; step <= steps; ++step) {
        const int64_t t = ((int64_t) step << SHIFT) / steps;
        int64_t t_power[MAX_POINTS] = { ONE }, u_power[MAX_POINTS] = { ONE };
        for (int i = 1; i < n; ++i) {
            t_power[i] = (t_power[i - 1] * t) >> SHIFT;
            u_power[i] = (u_power[i - 1] * (ONE - t)) >> SHIFT;
        }
        int64_t sum_x = 0, sum_y = 0;
        for (int i = 0; i < n; ++i) {
            const int64_t basis = ((u_power[n - 1 - i] * t_power[i]) >> SHIFT) * binomial[i];
            sum_x += basis * x[i];
            sum_y += basis * y[i];
        }
        const int next_x = (int) ((sum_x + HALF) >> SHIFT);
        const int next_y = (int) ((sum_y + HALF) >> SHIFT);
        const int dx = next_x - prev_x, dy = next_y - prev_y;
        if (dx == 0 && dy == 0) continue;
        if (dx != line_dx || dy != line_dy || abs(dx) > 1 || abs(dy) > 1) {
            graphics_draw_line(surface, start_x, start_y, prev_x, prev_y, 1, colour);
            start_x = prev_x;
            start_y = prev_y;
            line_dx = dx;
            line_dy = dy;
        }
        prev_x = next_x;
        prev_y = next_y;
    }
    graphics_draw_line(surface, start_x, start_y, prev_x, prev_y, 1, colour);
    surface->dirty = true;
    return kOk;
}

MmResult graphics_combine_pixels(MmSurface *src, MmSurface *dst, int x, int y, int w, int h,
                                 MmGraphicsColour colour, GraphicsPixelOp op) {
    if (!src || src->type == kGraphicsNone) return kGraphicsInvalidReadSurface;
    if (!dst || dst->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;

    const int64_t right = min((int64_t) x + w, min(src->width, dst->width));
    const int64_t bottom = min((int64_t) y + h, min(src->height, dst->height));
    const uint32_t with = (uint32_t) colour & 0xFFFFFF;
    for (int64_t yy = max(y, 0); yy < bottom; ++yy) {
        const size_t src_row = (size_t) graphics_row(src, (int) yy) * src->width;
        const size_t dst_row = (size_t) graphics_row(dst, (int) yy) * dst->width;
        for (int64_t xx = max(x, 0); xx < right; ++xx) {
            uint32_t pixel = src->pixels[src_row + xx] & 0xFFFFFF;
            switch (op) {
                case kPixelAnd: pixel &= with; break;
                case kPixelOr:  pixel |= with; break;
                case kPixelXor: pixel ^= with; break;
            }
            // As RGB() makes it: black is 0, every other colour opaque.
            dst->pixels[dst_row + xx] = pixel ? (pixel | 0xFF000000) : RGB_BLACK;
        }
    }
    dst->dirty = true;
    return kOk;
}

typedef struct {
    MmSurface *surface;
    uint8_t *seen;     // One bit a pixel, only with a border.
    uint32_t match;    // The border, or without one the colour to replace.
} FillState;

static inline bool graphics_fill_here(const FillState *f, int x, int y) {
    const size_t i = (size_t) y * f->surface->width + x;
    const bool same = (f->surface->pixels[i] & 0xFFFFFF) == f->match;
    return f->seen ? !same && !(f->seen[i >> 3] & (1 << (i & 7))) : same;
}

MmResult graphics_fill(MmSurface *surface, int x, int y, MmGraphicsColour colour,
                       MmGraphicsColour border) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    const int w = surface->width, h = surface->height;
    if (x < 0 || y < 0 || x >= w || y >= h) return kOk;
    y = graphics_row(surface, y);

    // The alpha is left out, as there are two blacks: RGB(BLACK) and RGB(NOTBLACK).
    const uint32_t found = surface->pixels[(size_t) y * w + x] & 0xFFFFFF;
    FillState f = { .surface = surface, .match = found };
    if (border != -1) {
        f.match = (uint32_t) border & 0xFFFFFF;
        if (found == f.match) return kOk;
        f.seen = calloc(((size_t) w * h + 7) / 8, 1);
        if (!f.seen) return kOutOfMemory;
    } else if (found == ((uint32_t) colour & 0xFFFFFF)) {
        return kOk;
    }

    // Each entry is the start of a run still to be painted.
    size_t count = 0, capacity = 1024;
    int (*stack)[2] = malloc(capacity * sizeof(*stack));
    if (!stack) {
        free(f.seen);
        return kOutOfMemory;
    }
    stack[count][0] = x;
    stack[count++][1] = y;

    MmResult result = kOk;
    while (count > 0 && SUCCEEDED(result)) {
        const int sx = stack[--count][0], sy = stack[count][1];
        if (!graphics_fill_here(&f, sx, sy)) continue;
        int x1 = sx, x2 = sx;
        while (x1 > 0 && graphics_fill_here(&f, x1 - 1, sy)) --x1;
        while (x2 < w - 1 && graphics_fill_here(&f, x2 + 1, sy)) ++x2;
        for (int i = x1; i <= x2; ++i) {
            graphics_set_pixel(surface, i, sy, colour);
            if (f.seen) {
                const size_t k = (size_t) sy * w + i;
                f.seen[k >> 3] |= 1 << (k & 7);
            }
        }
        for (int yy = sy - 1; yy <= sy + 1; yy += 2) {
            if (yy < 0 || yy >= h) continue;
            bool in_run = false;
            for (int i = x1; i <= x2; ++i) {
                const bool here = graphics_fill_here(&f, i, yy);
                if (here && !in_run) {
                    if (count == capacity) {
                        int (*bigger)[2] = realloc(stack, 2 * capacity * sizeof(*stack));
                        if (!bigger) {
                            result = kOutOfMemory;
                            break;
                        }
                        stack = bigger;
                        capacity *= 2;
                    }
                    stack[count][0] = i;
                    stack[count++][1] = yy;
                }
                in_run = here;
            }
        }
    }

    free(stack);
    free(f.seen);
    surface->dirty = true;
    return result;
}

MmResult graphics_triangle_save(MmSurface *surface, MmSurfaceId id, int x0, int y0, int x1, int y1,
                                int x2, int y2) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;

    // The part of the triangle's box that is on the surface, one pixel when there is none.
    const int left = min(max(0, min(x0, min(x1, x2))), surface->width - 1);
    const int top = min(max(0, min(y0, min(y1, y2))), surface->height - 1);
    const int right = max(left, min(surface->width - 1, max(x0, max(x1, x2))));
    const int bottom = max(top, min(surface->height - 1, max(y0, max(y1, y2))));
    const int w = right - left + 1, h = bottom - top + 1;
    ON_FAILURE_RETURN(graphics_buffer_create(id, w, h));

    // Drawn here by the same function, so that it covers the pixels TRIANGLE does. In two
    // colours: with one it leaves out the outline.
    MmSurface shape = { .type = kGraphicsBuffer, .width = w, .height = h };
    shape.pixels = calloc((size_t) w * h, sizeof(uint32_t));
    MmSurface *buffer = &graphics_surfaces[id];
    if (!shape.pixels) {
        (void) graphics_surface_destroy(buffer);
        return kOutOfMemory;
    }
    MmResult result = graphics_draw_triangle(&shape, x0 - left, y0 - top, x1 - left, y1 - top,
                                             x2 - left, y2 - top, RGB_WHITE, RGB_RED);
    if (SUCCEEDED(result)) {
        result = graphics_blit(left, top, 0, 0, w, h, surface, buffer, 0x0, NO_TRANSPARENCY);
    }
    if (FAILED(result)) {
        free(shape.pixels);
        (void) graphics_surface_destroy(buffer);
        return result;
    }
    buffer->background = shape.pixels;
    buffer->x = left;
    buffer->y = top;
    return kOk;
}

MmResult graphics_triangle_restore(MmSurface *surface, MmSurfaceId id) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    MmSurface *buffer = &graphics_surfaces[id];
    if (buffer->type != kGraphicsBuffer || !buffer->background) {
        return mmresult_ex(kError, "Buffer was not made by TRIANGLE SAVE");
    }
    for (int y = 0; y < buffer->height; ++y) {
        for (int x = 0; x < buffer->width; ++x) {
            const int i = graphics_row(buffer, y) * buffer->width + x;
            if (!buffer->background[i]) continue;
            graphics_set_pixel_safe(surface, buffer->x + x, buffer->y + y, buffer->pixels[i]);
        }
    }
    surface->dirty = true;
    return graphics_surface_destroy(buffer);
}

MmResult graphics_draw_rectangle(MmSurface *surface, int x1, int y1, int x2, int y2,
                                 MmGraphicsColour colour) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    y1 = graphics_row(surface, y1);
    y2 = graphics_row(surface, y2);

    // Do not draw anything if entire rectangle is off the screen.
    if ((x1 < 0 && x2 < 0) || (y1 < 0 && y2 < 0) ||
        (x1 >= surface->width && x2 >= surface->width) ||
        (y1 >= surface->height && y2 >= surface->height)) {
        return kOk;
    }

    x1 = min(max(0, x1), surface->width - 1);
    x2 = min(max(0, x2), surface->width - 1);
    y1 = min(max(0, y1), surface->height - 1);
    y2 = min(max(0, y2), surface->height - 1);
    if (x1 > x2) SWAP(int, x1, x2);
    if (y1 > y2) SWAP(int, y1, y2);
    for (int y = y1; y <= y2; y++) {
        for (int x = x1; x <= x2; x++) graphics_set_pixel(surface, x, y, colour);
    }
    surface->dirty = true;
    return kOk;
}

MmResult graphics_draw_triangle(MmSurface *surface, int x0, int y0, int x1, int y1, int x2, int y2,
                                MmGraphicsColour colour, MmGraphicsColour fill) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    if (x0 * (y1 - y2) + x1 * (y2 - y0) + x2 * (y0 - y1) == 0) {
        // points are co-linear i.e zero area
        if (y0 > y1) {
            SWAP(int, y0, y1);
            SWAP(int, x0, x1);
        }
        if (y1 > y2) {
            SWAP(int, y2, y1);
            SWAP(int, x2, x1);
        }
        if (y0 > y1) {
            SWAP(int, y0, y1);
            SWAP(int, x0, x1);
        }
        graphics_draw_line(surface, x0, y0, x2, y2, 1, colour);
    }
    else {
        if (fill != -1) {
            // Draw a filled triangle.

            int a, b, y, last;

            if (y0 > y1) {
                SWAP(int, y0, y1);
                SWAP(int, x0, x1);
            }
            if (y1 > y2) {
                SWAP(int, y2, y1);
                SWAP(int, x2, x1);
            }
            if (y0 > y1) {
                SWAP(int, y0, y1);
                SWAP(int, x0, x1);
            }

            if (y1 == y2) {
                last = y1;                                          //Include y1 scanline
            }
            else {
                last = y1 - 1;                                      // Skip it
            }
            for (y = y0; y <= last; y++) {
                if (y1 == y0 || y2 == y0) continue; // Impose sanity.
                a = x0 + (x1 - x0) * (y - y0) / (y1 - y0);
                b = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
                if (a > b)SWAP(int, a, b);
                graphics_draw_rectangle(surface, a, y, b, y, fill);
            }
            while (y <= y2) {
                if (y2 == y1 || y2 == y0) continue; // Impose sanity.
                a = x1 + (x2 - x1) * (y - y1) / (y2 - y1);
                b = x0 + (x2 - x0) * (y - y0) / (y2 - y0);
                if (a > b) SWAP(int, a, b);
                graphics_draw_rectangle(surface, a, y, b, y, fill);
                y = y + 1;
            }
        }

        // Draw the outline.
        if (colour != fill) {
            graphics_draw_line(surface, x0, y0, x1, y1, 1, colour);
            graphics_draw_line(surface, x1, y1, x2, y2, 1, colour);
            graphics_draw_line(surface, x2, y2, x0, y0, 1, colour);
        }
    }

    return kOk;
}

/** The place of a sprite file's character in the 16 colours, 0 for a space and any other. */
static unsigned graphics_sprite_colour_index(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return 0;
}

/**
 * Makes the sprite that SPRITE LOAD fills. One that exists is loaded into if it has the size of the
 * file's; the CMM2 also gives one that is not showing the new size.
 */
static MmResult graphics_sprite_for_file(MmSurfaceId id, int width, int height) {
    MmSurface *s = &graphics_surfaces[id];
    if (s->type != kGraphicsSprite && s->type != kGraphicsInactiveSprite) {
        return graphics_sprite_create(id, width, height);
    }
    if (s->width == width && s->height == height) return kOk;
    if (!mmb_features.has_cmd_page) {
        return mmresult_ex(kError, "Existing buffer is incorrect size");
    }
    if (s->type == kGraphicsSprite) {
        return mmresult_ex(kError, "Sprite %d is showing, at another size",
                           sprite_id_from_surface_id(id));
    }
    ON_FAILURE_RETURN(graphics_surface_destroy(s));
    return graphics_sprite_create(id, width, height);
}

/** Reads the next line of a sprite file that is not a comment, "" at its end. */
static void graphics_sprite_file_line(int fnbr, char *buf) {
    do {
        *buf = '\0';
        if (streamio_eof(fnbr)) return;
        MMgetline(fnbr, buf);
    } while (*buf == '\'');
}

MmResult graphics_load_sprite(const char *filename, MmSurfaceId start_sprite_id, uint8_t colour_mode) {
    // 8 to F of the CMM2, the others are the PicoMite's.
    static const MmGraphicsColour cmm2_colours[] = {
        RGB_BLACK,    RGB_BLUE,   RGB_GREEN,  RGB_CYAN, RGB_RED,  RGB_MAGENTA, RGB_YELLOW, RGB_WHITE,
        RGB_LITEGRAY, RGB_GRAY,   RGB_ORANGE, RGB_PINK, RGB_GOLD, RGB_SALMON,  RGB_BEIGE,  RGB_BROWN,
    };

    char _filename[STRINGSIZE];
    ON_FAILURE_RETURN(path_try_extension(filename, ".spr", _filename, STRINGSIZE));

    int fnbr = streamio_find_free();
    ON_FAILURE_RETURN(streamio_open(_filename, "r", fnbr));

    const bool is_picomite = !mmb_features.has_cmd_page
            && (mmb_features.graphics_type == kGraphicsTypePicomiteLcd
                || mmb_features.graphics_type == kGraphicsTypePicomiteVga);
    const MmGraphicsColour *sprite_colours = colour_mode != 0 ? GRAPHICS_RGB121_COLOURS
            : is_picomite ? GRAPHICS_CMM2_SPRITE_COLOURS_RGB121
            : mmb_features.has_cmd_page ? cmm2_colours
            : GRAPHICS_CMM2_SPRITE_COLOURS;

    char buf[256] = { 0 };
    graphics_sprite_file_line(fnbr, buf);
    for (char *p = buf; *p; ++p) {
        if (*p == ',') *p = ' ';
    }
    int width = 0, number = 0, height = 0;
    const int count = sscanf(buf, "%d %d %d", &width, &number, &height);
    if (count == 2) height = width;
    // A row is one line of the file, so it is no wider than a line can be.
    if (count < 2 || width < 1 || width > MAXSTRLEN || height < 1 || height > 32767 || number < 1) {
        (void) streamio_close(fnbr);
        return mmresult_ex(kError, "Invalid sprite file");
    }

    const MmSurfaceId max_sprite_id = (mmb_features.graphics_type == kGraphicsTypeMmb4l)
            ? GRAPHICS_MAX_ID
            : CMM2_SPRITE_BASE + CMM2_SPRITE_COUNT;
    if (number > max_sprite_id - start_sprite_id) {
        (void) streamio_close(fnbr);
        return kGraphicsTooManySprites;
    }

    for (MmSurfaceId id = start_sprite_id; id < start_sprite_id + number && !streamio_eof(fnbr); ++id) {
        const MmResult result = graphics_sprite_for_file(id, width, height);
        if (FAILED(result)) {
            (void) streamio_close(fnbr);
            return result;
        }
        uint32_t *p = graphics_surfaces[id].pixels;
        for (int y = 0; y < height; ++y) {
            graphics_sprite_file_line(fnbr, buf);
            const int length = strlen(buf);
            for (int x = 0; x < width; ++x) {
                *p++ = sprite_colours[x < length ? graphics_sprite_colour_index(buf[x]) : 0];
            }
        }
    }

    return streamio_close(fnbr);
}

static const char *graphics_blit_flags_to_string(unsigned flags) {
    static char buf[64];
    sprintf(buf, "0x%02X ", flags);
    if (flags & kBlitHorizontalFlip) strcat(buf, "H");
    if (flags & kBlitVerticalFlip) strcat(buf, "V");
    if (flags & kBlitWithTransparency) strcat(buf, "T");
    if (strlen(buf) > 63) {
        buf[63] = '\0';  // Ensure null-termination.
    }
    return buf;
}

// A device without transparency of its own knows a pixel by its red, green and blue:
// RGB(0, 0, 0) is as black as RGB(BLACK), which has no alpha here.
static bool graphics_transparent_by_rgb(MmGraphicsColour transparent) {
    return transparent != NO_TRANSPARENCY && graphics_colour_depth != 12
            && mmb_features.graphics_type != kGraphicsTypeMmb4l;
}

bool graphics_is_transparent(uint32_t pixel, MmGraphicsColour transparent) {
    if (transparent == NO_TRANSPARENCY) return false;
    return pixel == (uint32_t) transparent
            || (graphics_transparent_by_rgb(transparent) && (pixel & 0xFFFFFF) == (transparent & 0xFFFFFF));
}

MmResult graphics_blit(int src_x, int src_y, int dst_x, int dst_y, int w, int h,
                       MmSurface *src_surface, MmSurface *dst_surface, unsigned flags,
                       MmGraphicsColour transparent) {
    // LOG_FN_ENTRY(
    //     "src_x=%d, src_y=%d, dst_x=%d, dst_y=%d, w=%d, h=%d, src_id=%d, dst_id=%d, "
    //     "flags=%s, transparent=%d",
    //     src_x, src_y, dst_x, dst_y, w, h, src_surface ? src_surface->id : -1,
    //     dst_surface ? dst_surface->id : -1, graphics_blit_flags_to_string(flags), transparent);

    if (!src_surface || src_surface->type == kGraphicsNone) {
        RETURN_RESULT(kGraphicsInvalidReadSurface);
    }
    if (!dst_surface || dst_surface->type == kGraphicsNone) {
        RETURN_RESULT(kGraphicsInvalidWriteSurface);
    }

    if (flags == 0x0
            && src_x == 0 && src_y == 0 && dst_x == 0 && dst_y == 0
            && src_surface->width == w && dst_surface->width == w
            && src_surface->height == h && dst_surface->height == h) {
        RETURN_RESULT(graphics_copy_internal(src_surface, dst_surface));
    }
    if (w <= 0 || h <= 0) RETURN_RESULT(kOk);
    src_y = graphics_top_row(src_surface, src_y, h);
    dst_y = graphics_top_row(dst_surface, dst_y, h);

    // I'm not entirely convinced by this jiggery-pokery as it was arrived at
    // through trial, error and unit testing rather than real understanding.
    if (flags & kBlitHorizontalFlip) {
        if ((src_x > 0) && (src_x + w > src_surface->width)) {
            dst_x += src_x;
        } else if ((dst_x > 0) && (dst_x + w > dst_surface->width)) {
            src_x += dst_x + w - dst_surface->width;
        }
    } else {
        if (src_x < 0) dst_x -= src_x;
    }

    // Likewise ...
    if (flags & kBlitVerticalFlip) {
        if ((src_y > 0) && (src_y + h > src_surface->height)) {
            dst_y += src_y;
        } else if ((dst_y > 0) && (dst_y + h > dst_surface->height)) {
            src_y += dst_y + h - dst_surface->height;
        }
    } else {
        if (src_y < 0) dst_y -= src_y;
    }

    if (src_x < 0) {
        w = max(0, w + src_x);
        src_x = 0;
    }
    if (w >= src_surface->width - src_x) w = max(0, src_surface->width - src_x);

    if (src_y < 0) {
        h = max(0, h + src_y);
        src_y = 0;
    }
    if (h >= src_surface->height - src_y) h = max(0, src_surface->height - src_y);

    if (dst_x < 0) {
        w = max(0, w + dst_x);
        if (!(flags & kBlitHorizontalFlip)) {
            // Likewise ...
            src_x -= dst_x;
        }
        dst_x = 0;
    }
    if (w >= dst_surface->width - dst_x) w = max(0, dst_surface->width - dst_x);

    if (dst_y < 0) {
        h = max(0, h + dst_y);
        if (!(flags & kBlitVerticalFlip)) {
            // Likewise ...
            src_y -= dst_y;
        }
        dst_y = 0;
    }
    if (h >= dst_surface->height - dst_y) h = max(0, dst_surface->height - dst_y);

    // LOG_DEBUG(
    //     "src_x=%d, src_y=%d, dst_x=%d, dst_y=%d, w=%d, h=%d, src_id=%d, dst_id=%d, "
    //     "flags=%s, transparent=%d",
    //     src_x, src_y, dst_x, dst_y, w, h, src_surface ? src_surface->id : -1,
    //     dst_surface ? dst_surface->id : -1, graphics_blit_flags_to_string(flags), transparent);

    if (w == 0 || h == 0) RETURN_RESULT(kOk);

    // If source and destination surfaces overlap then copy source surface to temporary surface.
    MmSurface tmp_surface = { .width = w, .height = h, .pixels = NULL };
    if (src_surface == dst_surface) {
        tmp_surface.pixels = GetTempMemory(w * h * sizeof(uint32_t));
        if (!tmp_surface.pixels) RETURN_RESULT(kOutOfMemory);
        uint32_t *src = src_surface->pixels + (src_y * src_surface->width) + src_x;
        uint32_t *dst = tmp_surface.pixels;
        for (int i = 0; i < h; ++i) {
            memcpy(dst, src, w << 2);
            src += src_surface->width;
            dst += tmp_surface.width;
        }
        src_surface = &tmp_surface;
        src_x = 0;
        src_y = 0;
    }

    uint32_t *src = src_surface->pixels + (src_y * src_surface->width) + src_x;
    uint32_t *dst = dst_surface->pixels;
    int pdelta = 0; // Added to dst after writing each pixel.
    int ldelta = 0; // Added to dst after writing each line.

    dst_surface->dirty = true;

    switch (flags & 0x3) {
        case kBlitNormal: {
            dst += (dst_y * dst_surface->width) + dst_x;
            if (flags & kBlitWithTransparency || flags & kBlitInvert) {
                pdelta = 1;
                ldelta = dst_surface->width - w;
            } else {
                // Optimised using memcpy.
                for (int i = 0; i < h; ++i) {
                    memcpy(dst, src, w << 2);
                    src += src_surface->width;
                    dst += dst_surface->width;
                }
                // Set height == width == 0 to skip copying by later code.
                w = 0;
                h = 0;
            }
            break;
        }

        case kBlitHorizontalFlip:
        {
            dst += (dst_y * dst_surface->width) + dst_x + w - 1;
            pdelta = -1;
            ldelta = dst_surface->width + w;
            break;
        }

        case kBlitVerticalFlip:
        {
            // TODO: could be optimised using memcpy.
            dst += ((dst_y + h - 1) * dst_surface->width) + dst_x;
            pdelta = 1;
            ldelta = -(dst_surface->width + w);
            break;
        }

        case kBlitHorizontalFlip | kBlitVerticalFlip:
        {
            dst += ((dst_y + h - 1) * dst_surface->width) + dst_x + w - 1;
            pdelta = -1;
            ldelta = -(dst_surface->width - w);
            break;
        }

        default:
            RETURN_RESULT(INTERNAL_FAULT);
    }

    // printf("src_surface->pixels: %p\n", src_surface->pixels);
    // printf("src:                 %p\n", src);
    // printf("dst_surface->pixels: %p\n", dst_surface->pixels);
    // printf("dst:                 %p\n", dst);
    // printf("pdelta:              %d\n", pdelta);
    // printf("ldelta:              %d\n", ldelta);

    const bool by_rgb = graphics_transparent_by_rgb(transparent);
    for (int i = 0; i < h; ++i) {
        for (int j = 0; j < w; ++j) {
            if ((flags & kBlitWithTransparency)
                    && (*src == (uint32_t) transparent
                        || (by_rgb && (*src & 0xFFFFFF) == (transparent & 0xFFFFFF)))) {
                src++;
            } else {
                if (flags & kBlitInvert) {
                    // Currently this implements behaviour specific to flashing the cursor that
                    // might better be handled with a distinct flag from more general inversion.
                    if (*src == graphics_fcolour) {
                        *dst = graphics_bcolour;
                    } else if (*src == graphics_bcolour) {
                        *dst = graphics_fcolour;
                    } else {
                        *dst = *src ^ 0xFFFFFF;
                    }
                    src++;
                } else {
                    *dst = *src++;
                }
            }
            dst += pdelta;
        }
        src += src_surface->width - w;
        dst += ldelta;
    }

    if (tmp_surface.pixels) ClearSpecificTempMemory(tmp_surface.pixels);
    RETURN_RESULT(kOk);
}

MmResult graphics_blit_memory_compressed(MmSurface *surface, char *data, int x, int y, int w, int h,
                                         int transparent) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    unsigned count = 0;
    int colour = -1;
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx) {
            if (count == 0) {
                count = *data & 0x0F;
                colour = *data >> 4;
                data++;
            }
            if (colour != transparent) {
                graphics_set_pixel_safe(surface, xx, yy, GRAPHICS_RGB121_COLOURS[colour]);
            }
            count--;
        }
    }

    surface->dirty = true;

    return kOk;
}

MmResult graphics_blit_memory_rgb332(MmSurface *surface, const uint8_t *data, int x, int y, int w, int h,
                                     int transparent) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    unsigned count = 0;
    int value = 0;
    for (int64_t yy = y; yy < (int64_t) y + h; ++yy) {
        for (int64_t xx = x; xx < (int64_t) x + w; ++xx) {
            if (count == 0) {
                count = *data++;
                value = *data++;
                if (count == 0) return mmresult_ex(kError, "Invalid image data");
            }
            count--;
            if (value == transparent || xx < 0 || yy < 0 || xx >= surface->width || yy >= surface->height) continue;
            surface->pixels[yy * surface->width + xx] = (uint32_t) graphics_rgb332_colour(value);
        }
    }
    surface->dirty = true;
    return kOk;
}

MmGraphicsColour graphics_rgb332_colour(int n) {
    return n == 0 ? RGB_BLACK : RGB((n >> 5) * 255 / 7, ((n >> 2) & 7) * 255 / 7, (n & 3) * 85, 0xFF);
}

MmResult graphics_blit_memory_uncompressed(MmSurface *surface, char *data, int x, int y, int w,
                                           int h, int transparent) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    unsigned count = 0;
    int colour;
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx) {
            switch (count) {
                case 0:
                    count = 2;
                    colour = *data & 0xF;
                    break;
                case 1:
                    colour = *data >> 4;
                    data++;
                    break;
                default:
                    return INTERNAL_FAULT;
            }
            if (colour != transparent) {
                graphics_set_pixel_safe(surface, xx, yy, GRAPHICS_RGB121_COLOURS[colour]);
            }
            count--;
        }
    }

    surface->dirty = true;

    return kOk;
}

MmResult graphics_draw_rgb121(MmSurface *surface, const uint8_t *image, int stride, int src_x,
                              int src_y, int x, int y, int w, int h, int transparent) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;
    if (x <= -w || y <= -h) return kOk;
    const int first_x = max(0, -x), last_x = (int) min((int64_t) surface->width - x, w);
    const int first_y = max(0, -y), last_y = (int) min((int64_t) surface->height - y, h);
    for (int yy = first_y; yy < last_y; ++yy) {
        const uint8_t *src = image + (size_t) (src_y + yy) * stride;
        uint32_t *dst = surface->pixels + (size_t) graphics_row(surface, y + yy) * surface->width;
        for (int xx = first_x; xx < last_x; ++xx) {
            const int i = src_x + xx;
            const int colour = i & 1 ? src[i / 2] >> 4 : src[i / 2] & 0xF;
            if (colour != transparent) dst[x + xx] = GRAPHICS_RGB121_COLOURS[colour];
        }
    }
    surface->dirty = true;
    return kOk;
}

MmResult graphics_blit_resize(MmSurface *src, int src_x, int src_y,
                              int src_w, int src_h, MmSurface *dst,
                              int dst_x, int dst_y, int dst_w, int dst_h,
                              MmGraphicsColour transparent) {
    CHECK_PARAM(src != NULL && dst != NULL);
    CHECK_PARAM(src_w >= 1 && src_h >= 1);
    CHECK_PARAM(dst_w >= 1 && dst_h >= 1);
    CHECK_PARAM(src_x >= 0 && src_y >= 0);
    CHECK_PARAM(src_x + src_w <= src->width && src_y + src_h <= src->height);

    const int start_x = dst_x < 0 ? 0 : dst_x;
    const int start_y = dst_y < 0 ? 0 : dst_y;
    int end_x = dst_x + dst_w;
    int end_y = dst_y + dst_h;
    if (end_x > dst->width) end_x = dst->width;
    if (end_y > dst->height) end_y = dst->height;

    // If the destination rectangle is outside the surface or has zero width
    // or height then this is a no-op.
    if (start_x >= end_x || start_y >= end_y) return kOk;

    // The rows of the source from here on are counted from the top.
    const int src_top = graphics_top_row(src, src_y, src_h);
    const int dst_top = graphics_top_row(dst, dst_y, dst_h);
    const int first_y = max(dst_top, 0), last_y = min(dst_top + dst_h, dst->height);

    // If src and dst are the same surfaces and the rectangles overlap then
    // create and use a temporary buffer to avoid conflict.
    uint32_t *src_copy = NULL;
    if (src == dst) {
        if (start_x < src_x + src_w && end_x > src_x && start_y < src_y + src_h && end_y > src_y) {
            // Guard against src_w * src_h overflowing 32-bit integer.
            CHECK_PARAM(src_w <= INT32_MAX / src_h);
            src_copy = (uint32_t *)malloc(sizeof(uint32_t) * src_w * src_h);
            if (!src_copy) return kOutOfSystemMemory;
            for (int y = 0; y < src_h; y++) {
                memcpy(&src_copy[y * src_w], &src->pixels[(src_top + y) * src->width + src_x],
                       sizeof(uint32_t) * src_w);
            }
        }
    }

    // fixed in PicoMite f9fc53c
    // Pixel k of the destination rectangle shows pixel k * src_w / dst_w of
    // the source, rounded down (likewise down the rectangle). The place is
    // kept exactly, as a whole part and a remainder out of dst_w that
    // carries: a 16.16 step is itself rounded down, and the error added up
    // until every block edge came a pixel late. It never leaves the source
    // rectangle, so no clamp is needed.
    const int x_whole = src_w / dst_w, y_whole = src_h / dst_h;
    const int64_t x_rem = src_w % dst_w, y_rem = src_h % dst_h;
    int64_t t = ((int64_t)start_x - dst_x) * src_w;
    const int sx0 = (int)(t / dst_w);
    const int64_t x_part0 = t % dst_w;
    t = ((int64_t)first_y - dst_top) * src_h;
    int sy = (int)(t / dst_h);
    int64_t y_part = t % dst_h;
    const bool by_rgb = graphics_transparent_by_rgb(transparent);

    for (int y = first_y; y < last_y; y++, sy += y_whole, y_part += y_rem) {
        if (y_part >= dst_h) {
            y_part -= dst_h;
            sy++;
        }

        int sx = sx0;
        int64_t x_part = x_part0;
        for (int x = start_x; x < end_x; x++, sx += x_whole, x_part += x_rem) {
            if (x_part >= dst_w) {
                x_part -= dst_w;
                sx++;
            }

            uint32_t pix = src_copy ? src_copy[sy * src_w + sx]
                                    : src->pixels[(src_top + sy) * src->width + (src_x + sx)];

            if (transparent != NO_TRANSPARENCY
                    && (pix == (uint32_t)transparent
                        || (by_rgb && (pix & 0xFFFFFF) == (transparent & 0xFFFFFF)))) continue;

            dst->pixels[y * dst->width + x] = pix;
        }
    }

    if (src_copy) free(src_copy);
    return kOk;
}

MmResult graphics_cls(MmSurface *surface, MmGraphicsColour colour) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    if (graphics_mode == 1) screen_colours_tiles_reset();
    surface->cursor_x = 0;
    surface->cursor_y = 0;
    return graphics_draw_rectangle(surface, 0, 0, surface->width - 1, surface->height - 1, colour);
}

MmResult graphics_copy(MmSurface *src, MmSurface *dst, MmGraphicsColour transparent) {
    assert(src);
    assert(dst);

    if (!src || src->type == kGraphicsNone) return kGraphicsInvalidReadSurface;
    if (!dst || dst->type == kGraphicsNone) return kGraphicsInvalidWriteSurface;

    // Anything non-trivial is delegated to graphics_blit().
    if (transparent != -1 || src->width != dst->width || src->height != dst->height) {
        return graphics_blit(0, 0, 0, 0, src->width, src->height, src, dst,
                             (transparent == -1) ? kBlitNormal : kBlitWithTransparency,
                             transparent);
    }

    return graphics_copy_internal(src, dst);
}

MmResult graphics_draw_char(MmSurface *surface,  int *x, int *y, uint32_t font,
                            MmGraphicsColour fcolour, MmGraphicsColour bcolour, char c,
                            TextOrientation orientation) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    if (graphics_y_up) {
        // Text looks the same whichever way y counts: only the point it hangs at is another.
        *y = graphics_row(surface, *y);
        graphics_y_up = false;
        const MmResult result = graphics_draw_char(surface, x, y, font, fcolour, bcolour, c,
                                                   orientation);
        graphics_y_up = true;
        *y = graphics_row(surface, *y);
        return result;
    }

    const uint32_t font_id = font >> 4;
    if (FontTable[font_id] == NULL) return kInvalidFont;

    unsigned char *p, *fp, *np = NULL, *rotated = NULL;
    int BitNumber, BitPos, newx, newy, modx, mody, scale = font & 0b1111;
    MmResult result = kOk;

    uint32_t PrintPixelMode = 0; // Currently always 0.
    switch (PrintPixelMode) {
        case 0:
            break;
        case 1:
            bcolour = -1;
            break;
        case 2:
            SWAP(int64_t, fcolour, bcolour);
            break;
        case 5:
            fcolour = bcolour;
            bcolour = -1;
            break;
        default:
            return INTERNAL_FAULT;
    }

    // To get the +, - and = chars for font 6 we fudge them by scaling up font 1.
    if (font_id == 6 && (c == '-' || c == '+' || c == '=')) {
        fp = (unsigned char *) FontTable[1];
        scale = scale * 4;
    }
    else {
        fp = (unsigned char *) FontTable[font_id];
    }

    int height = fp[1];
    int width = fp[0];
    modx = mody = 0;
    if (orientation > kOrientVert) {
        np = rotated = (unsigned char *)GetTempMemory(width * height);
        if (orientation == kOrientInverted) {
            modx -= width * scale - 1;
            mody -= height * scale - 1;
        } else if (orientation == kOrientCounterClock) {
            mody -= width * scale;
        } else if (orientation == kOrientClockwise) {
            modx -= height * scale - 1;
        }
    }

    if (c >= fp[2] && c < fp[2] + fp[3]) {
        p = fp + 4 + (int)(((c - fp[2]) * height * width) / 8);

        if (orientation > kOrientVert) {                             // non-standard orientation
            if (orientation == kOrientInverted) {
                for (int y = 0; y < height; y++) {
                    newy = height - y - 1;
                    for (int x = 0; x < width; x++) {
                        newx = width - x - 1;
                        if ((p[((y * width) + x) / 8] >> (((height * width) - ((y * width) + x) - 1) % 8)) & 1) {
                            BitNumber = ((newy * width) + newx);
                            BitPos = 128 >> (BitNumber % 8);
                            np[BitNumber / 8] |= BitPos;
                        }
                    }
                }
            }
            else if (orientation == kOrientCounterClock) {
                for (int y = 0; y < height; y++) {
                    newx = y;
                    for (int x = 0; x < width; x++) {
                        newy = width - x - 1;
                        if ((p[((y * width) + x) / 8] >> (((height * width) - ((y * width) + x) - 1) % 8)) & 1) {
                            BitNumber = ((newy * height) + newx);
                            BitPos = 128 >> (BitNumber % 8);
                            np[BitNumber / 8] |= BitPos;
                        }
                    }
                }
            }
            else if (orientation == kOrientClockwise) {
                for (int y = 0; y < height; y++) {
                    newx = height - y - 1;
                    for (int x = 0; x < width; x++) {
                        newy = x;
                        if ((p[((y * width) + x) / 8] >> (((height * width) - ((y * width) + x) - 1) % 8)) & 1) {
                            BitNumber = ((newy * height) + newx);
                            BitPos = 128 >> (BitNumber % 8);
                            np[BitNumber / 8] |= BitPos;
                        }
                    }
                }
            }
        }
        else np = p;

        if (orientation < kOrientCounterClock) {
            result = graphics_draw_bitmap(surface, *x + modx, *y + mody, width, height, scale,
                                          fcolour, bcolour, np);
        } else {
            result = graphics_draw_bitmap(surface, *x + modx, *y + mody, height, width, scale,
                                          fcolour, bcolour, np);
        }
    }
    else {
        if (orientation < kOrientCounterClock) {
            result = graphics_draw_rectangle(surface, *x + modx, *y + mody,
                                             *x + modx + (width * scale),
                                             *y + mody + (height * scale), bcolour);
        } else {
            result = graphics_draw_rectangle(surface, *x + modx, *y + mody,
                                             *x + modx + (height * scale),
                                             *y + mody + (width * scale), bcolour);
        }
    }

    // One statement can draw many characters: GUI REDRAW ALL.
    if (orientation > kOrientVert) ClearSpecificTempMemory(rotated);

    if (FAILED(result)) return result;

    // To get the . and degree symbols for font 6 we draw a small circle.
    if (font_id == 6) {
        if (orientation > kOrientVert) {
            if (orientation == kOrientInverted) {
                if (c == '.') {
                    result = graphics_draw_circle(surface, *x + modx + (width * scale) / 2,
                                                 *y + mody + 7 * scale, 4 * scale, 0, fcolour,
                                                 fcolour, 1.0);
                } else if (c == 0x60) {
                    result = graphics_draw_circle(surface, *x + modx + (width * scale) / 2,
                                                  *y + mody + (height * scale) - 9 * scale,
                                                  6 * scale, 2 * scale, fcolour, -1, 1.0);
                }
            } else if (orientation == kOrientCounterClock) {
                if (c == '.') {
                    result = graphics_draw_circle(surface, *x + modx + (height * scale) - 7 * scale,
                                                  *y + mody + (width * scale) / 2, 4 * scale, 0,
                                                  fcolour, fcolour, 1.0);
                } else if (c == 0x60) {
                    result = graphics_draw_circle(surface, *x + modx + 9 * scale,
                                                  *y + mody + (width * scale) / 2, 6 * scale,
                                                  2 * scale, fcolour, -1, 1.0);
                }
            } else if (orientation == kOrientClockwise) {
                if (c == '.') {
                    result = graphics_draw_circle(surface, *x + modx + 7 * scale,
                                                  *y + mody + (width * scale) / 2, 4 * scale, 0,
                                                  fcolour, fcolour, 1.0);
                } else if (c == 0x60) {
                    result = graphics_draw_circle(surface, *x + modx + (height * scale) - 9 * scale,
                                                  *y + mody + (width * scale) / 2, 6 * scale,
                                                  2 * scale, fcolour, -1, 1.0);
                }
            }
        }
        else {
            if (c == '.') {
                result = graphics_draw_circle(surface, *x + modx + (width * scale) / 2,
                                              *y + mody + (height * scale) - 7 * scale, 4 * scale,
                                              0, fcolour, fcolour, 1.0);
            } else if (c == 0x60) {
                result = graphics_draw_circle(surface, *x + modx + (width * scale) / 2,
                                              *y + mody + 9 * scale, 6 * scale, 2 * scale, fcolour,
                                              -1, 1.0);
            }
        }
    }

    switch (orientation) {
        case kOrientNormal:
            *x += width * scale;
            break;
        case kOrientVert:
            *y += height * scale;
            break;
        case kOrientInverted:
            *x -= width * scale;
            break;
        case kOrientCounterClock:
            *y -= width * scale;
            break;
        case kOrientClockwise:
            *y += width * scale;
            break;
        default:
            return INTERNAL_FAULT_EX("invalid TextOrientation: %d", orientation);
    }

    return result;
}

GraphicsTextEnd graphics_text_end = { 0, 0 };

MmResult graphics_draw_string(MmSurface *surface, int x, int y, uint32_t font, TextHAlign jh,
                              TextVAlign jv, TextOrientation jo, MmGraphicsColour fcolour,
                              MmGraphicsColour bcolour, const char *s) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    if (graphics_y_up) {
        // As in graphics_draw_char().
        y = graphics_row(surface, y);
        graphics_y_up = false;
        const MmResult result = graphics_draw_string(surface, x, y, font, jh, jv, jo, fcolour,
                                                     bcolour, s);
        graphics_y_up = true;
        return result;
    }

    switch (jo) {
        case kOrientNormal:
            if (jh == kAlignCenter) x -= (strlen(s) * font_width(font)) / 2;
            if (jh == kAlignRight)  x -= (strlen(s) * font_width(font));
            if (jv == kAlignMiddle) y -= font_height(font) / 2;
            if (jv == kAlignBottom) y -= font_height(font);
            break;
        case kOrientVert:
            if (jh == kAlignCenter) x -= font_width(font) / 2;
            if (jh == kAlignRight)  x -= font_width(font);
            if (jv == kAlignMiddle) y -= (strlen(s) * font_height(font)) / 2;
            if (jv == kAlignBottom) y -= (strlen(s) * font_height(font));
            break;
        case kOrientInverted:
            if (jh == kAlignCenter) x += (strlen(s) * font_width(font)) / 2;
            if (jh == kAlignRight)  x += (strlen(s) * font_width(font));
            if (jv == kAlignMiddle) y += font_height(font) / 2;
            if (jv == kAlignBottom) y += font_height(font);
            break;
        case kOrientCounterClock:
            if (jh == kAlignCenter) x -= font_height(font) / 2;
            if (jh == kAlignRight)  x -= font_height(font);
            if (jv == kAlignMiddle) y += (strlen(s) * font_width(font)) / 2;
            if (jv == kAlignBottom) y += (strlen(s) * font_width(font));
            break;
        case kOrientClockwise:
            if (jh == kAlignCenter) x += font_height(font) / 2;
            if (jh == kAlignRight)  x += font_height(font);
            if (jv == kAlignMiddle) y -= (strlen(s) * font_width(font)) / 2;
            if (jv == kAlignBottom) y -= (strlen(s) * font_width(font));
            break;
        default:
            return INTERNAL_FAULT_EX("invalid TextOrientation: %d", jo);
    }

    MmResult result = kOk;
    while (*s && SUCCEEDED(result)) {
        result = graphics_draw_char(surface, &x, &y, font, fcolour, bcolour, *s++, jo);
    }

    graphics_text_end.x = x;
    graphics_text_end.y = y;
    return result;
}

MmResult graphics_set_font(uint32_t font_id, int scale) {
    if (font_id > FONT_TABLE_SIZE) {
        return kInvalidFont;
    } else if (!FontTable[font_id]) {
        return kInvalidFont;
    } else if (scale > 15) {
        return kInvalidFontScaling;
    }
    graphics_font = (font_id << 4) | scale;
    return kOk;
}

static MmResult graphics_destroy_surfaces_0_to_63() {
    MmResult result = kOk;
    for (MmSurfaceId id = 0; id < 64 && SUCCEEDED(result); ++id) {
        result = graphics_surface_destroy(&graphics_surfaces[id]);
    }
    return result;
}

static inline MmResult graphics_scroll_down(MmSurface *surface, int y, MmGraphicsColour fill) {
    assert(y > 0);
    const size_t width_in_bytes = surface->width * sizeof(uint32_t);

    uint32_t *buffer = NULL;
    if (fill == -2) {
        buffer = malloc(y * width_in_bytes);
        if (!buffer) return kOutOfMemory;
        memcpy(buffer,
               surface->pixels + (surface->height - y) * surface->width,
               y * width_in_bytes);
    }

    memmove(surface->pixels + y * surface->width,
            surface->pixels,
            (surface->height - y) * width_in_bytes);

    if (fill >= 0) {
        const uint32_t *limit = surface->pixels + y * surface->width;
        for (uint32_t *p = surface->pixels; p < limit; ++p) *p = fill;
    } else if (fill == -2) {
        memcpy(surface->pixels, buffer, y * width_in_bytes);
        free(buffer);
    }

    return kOk;
}

static inline MmResult graphics_scroll_up(MmSurface *surface, int y, MmGraphicsColour fill) {
    assert(y > 0);
    const size_t width_in_bytes = surface->width * sizeof(uint32_t);

    uint32_t *buffer = NULL;
    if (fill == -2) {
        buffer = malloc(y * width_in_bytes);
        if (!buffer) return kOutOfMemory;
        memcpy(buffer, surface->pixels, y * width_in_bytes);
    }

    memmove(surface->pixels,
            surface->pixels + y * surface->width,
            (surface->height - y) * width_in_bytes);

    if (fill >= 0) {
        const uint32_t *limit = surface->pixels + surface->height * surface->width;
        for (uint32_t *p = surface->pixels + (surface->height - y) * surface->width;
             p < limit;
             ++p) *p = fill;
    } else if (fill == -2) {
        memcpy(surface->pixels + (surface->height - y) * surface->width,
               buffer,
               y * width_in_bytes);
        free(buffer);
    }

    return kOk;
}

static inline MmResult graphics_scroll_left(MmSurface *surface, int x, MmGraphicsColour fill) {
    assert(x > 0);
    const size_t width_in_bytes = surface->width * sizeof(uint32_t);

    uint32_t *buffer = NULL;
    if (fill == -2) {
        buffer = malloc(x * sizeof(uint32_t));
        if (!buffer) return kOutOfMemory;
    }

    uint32_t *p = surface->pixels;
    const size_t num_bytes_to_scroll = x * sizeof(uint32_t);
    const size_t num_bytes_to_move = width_in_bytes - num_bytes_to_scroll;

    for (int y = 0; y < surface->height; ++y) {
        if (fill == -2) memcpy(buffer, p, num_bytes_to_scroll);
        memmove(p, p + x, num_bytes_to_move);
        if (fill >= 0) {
            const uint32_t *limit = p + surface->width;
            for (uint32_t *p2 = p + surface->width - x; p2 < limit; ++p2) *p2 = fill;
        } else if (fill == -2) {
            memcpy(p + surface->width - x, buffer, num_bytes_to_scroll);
        }
        p += surface->width;
    }

    if (fill == -2) free(buffer);
    return kOk;
}

static inline MmResult graphics_scroll_right(MmSurface *surface, int x, MmGraphicsColour fill) {
    assert(x > 0);
    const size_t width_in_bytes = surface->width * sizeof(uint32_t);

    uint32_t *buffer = NULL;
    if (fill == -2) {
        buffer = malloc(x * sizeof(uint32_t));
        if (!buffer) return kOutOfMemory;
    }

    uint32_t *p = surface->pixels;
    const size_t num_bytes_to_scroll = x * sizeof(uint32_t);
    const size_t num_bytes_to_move = width_in_bytes - num_bytes_to_scroll;

    for (int y = 0; y < surface->height; ++y) {
        if (fill == -2) memcpy(buffer, p + surface->width - x, num_bytes_to_scroll);
        memmove(p + x, p, num_bytes_to_move);
        if (fill >= 0) {
            const uint32_t *limit = p + x;
            for (uint32_t *p2 = p; p2 < limit; ++p2) *p2 = fill;
        } else if (fill == -2) {
            memcpy(p, buffer, num_bytes_to_scroll);
        }
        p += surface->width;
    }

    if (fill == -2) free(buffer);
    return kOk;
}

MmResult graphics_scroll(MmSurface *surface, int x, int y, MmGraphicsColour fill) {
    if (!surface || surface->type == kGraphicsNone) return kGraphicsInvalidSurface;
    // Again: a FUNCTION in a later argument can have changed the surface or its size.
    if (abs(x) > surface->width || abs(y) > surface->height) {
        return mmresult_ex(kError, "Scroll is larger than the surface");
    }

    MmResult result = kOk;

    if (x != 0) {
        result = (x > 0)
                ? graphics_scroll_right(surface, x, fill)
                : graphics_scroll_left(surface, -x, fill);
    }

    if (y != 0 && SUCCEEDED(result)) {
        result = (y > 0)
                ? graphics_scroll_up(surface, y, fill)
                : graphics_scroll_down(surface, -y, fill);
    }

    if (SUCCEEDED(result)) surface->dirty = true;
    return result;
}

MmResult graphics_get_default_window_title(MmSurfaceId id, char *title, size_t title_sz) {
    if (mmb_features.graphics_type == kGraphicsTypeMmb4l) {
        snprintf_nowarn(title, title_sz, "MMBasic - Window %d", id);
    } else {
        char device[256];
        ON_FAILURE_RETURN(options_get_string_value(&mmb_options, kOptionSimulate, device));
        if (mmb_features.has_cmd_mode) {
            (void) snprintf_nowarn(title, title_sz, "%s - Mode %d", device, graphics_mode_number());
        } else {
            (void) snprintf_nowarn(title, title_sz, "%s", device);
        }
    }
    if (*CurrentFile) {
        (void) cstring_cat(title, ": ", title_sz);
        (void) cstring_cat(title, CurrentFile, title_sz);
    }
    return kOk;
}

unsigned graphics_mode_number(void) {
    return graphics_cmm2_mode ? graphics_cmm2_mode : graphics_mode;
}

int graphics_page_count(void) {
    if (graphics_cmm2_mode) {
        return 1 + (graphics_cmm2_bits == 4 ? CMM2_LAST_PAGE_4_BIT
                                            : CMM2_LAST_PAGE_1_BIT)[graphics_cmm2_mode];
    }
    return mmb_features.graphics_type == kGraphicsTypeCmm2
            ? (int) CMM2_MODES[graphics_mode].num_pages : 0;
}

MmSurfaceId graphics_page_surface(int page) {
    if (!graphics_cmm2_mode) return page;
    static const MmSurfaceId framebuffers[] = { GRAPHICS_SURFACE_N, GRAPHICS_SURFACE_L, GRAPHICS_SURFACE_F,
                                                GRAPHICS_SURFACE_F2, GRAPHICS_SURFACE_T };
    if (page < 5 && graphics_surface_exists(framebuffers[page])) return framebuffers[page];
    // The memory of L, F, 2 and T is there before FRAMEBUFFER makes them, and not shown.
    const MmSurfaceId id = page < 5 ? GRAPHICS_SURFACE_UNUSED_LAYER + page : page + 1;
    // There may be sixty: one is made when it is first used.
    if (page < graphics_page_count() && !graphics_surface_exists(id)) {
        (void) graphics_buffer_create(id, graphics_surfaces[0].width, graphics_surfaces[0].height);
    }
    return id;
}

MmResult graphics_page_display(int layer, MmSurfaceId page) {
    graphics_display_page[layer] = page;
    graphics_display_changed = true;
    if (graphics_display_is_default() && graphics_surface_exists(0)) {
        graphics_surfaces[0].dirty = true;
    }
    return kOk;
}

MmResult graphics_page_resize(MmSurfaceId page, int width, int height) {
    if (!graphics_surface_exists(page)) return kGraphicsInvalidSurface;
    MmSurface *s = &graphics_surfaces[page];
    if (s->width == width && s->height == height) return kOk;
    // A window's texture keeps the size it was made with.
    if (s->type == kGraphicsWindow) return kGraphicsInvalidSurface;
    uint32_t *pixels = calloc((size_t) width * height, sizeof(uint32_t));
    if (!pixels) return kOutOfMemory;
    for (int y = 0; y < min(height, s->height); y++) {
        memcpy(pixels + (size_t) y * width, s->pixels + (size_t) y * s->width,
               min(width, s->width) * sizeof(uint32_t));
    }
    free(s->pixels);
    s->pixels = pixels;
    s->width = width;
    s->height = height;
    s->dirty = true;
    return kOk;
}

static MmResult graphics_set_mode_cmm2(unsigned mode, unsigned colour_depth,
                                       MmGraphicsColour background) {
    if (mode < MIN_CMM2_MODE || mode > MAX_CMM2_MODE) return kInvalidMode;
    const ModeDefinition *mode_def = &CMM2_MODES[mode];
    graphics_mode = mode;
    graphics_reset_display_pages();

    MmResult result = graphics_destroy_surfaces_0_to_63();
    if (SUCCEEDED(result)) {
        // Create window for page 0.
        result = graphics_window_create(0, mode_def->width, mode_def->height, -1, -1,
                                        mmb_options.auto_scale ? 10 : 1, NULL, NULL, false);
    }
    if (SUCCEEDED(result)) {
        // Create buffers for remaining pages.
        for (MmSurfaceId id = 1; id < (MmSurfaceId) mode_def->num_pages && SUCCEEDED(result); ++id) {
            result = graphics_buffer_create(id, mode_def->width, mode_def->height);
        }
    }
    if (SUCCEEDED(result)) {
        result = graphics_surface_write(0);
    }
    if (SUCCEEDED(result)) {
        graphics_fcolour = mmb_features.foreground;
        graphics_bcolour = mmb_features.background;
        graphics_colour_depth = colour_depth;
        graphics_cmm2_background = background;
        graphics_cmm2_mode_is_ours = true;
        result = graphics_set_font(mode_def->font, 1);
    }
    return result;
}

static MmResult graphics_set_mode_picomite_lcd(unsigned mode) {
    if (mode != 1) return kInvalidMode;
    graphics_mode = mode;

    ON_FAILURE_RETURN(graphics_destroy_surfaces_0_to_63());
    ON_FAILURE_RETURN(graphics_window_create(0, mmb_features.hres, mmb_features.vres, -1, -1,
                                             mmb_options.auto_scale ? 10 : 1, NULL, NULL, false));
    ON_FAILURE_RETURN(graphics_buffer_create(GRAPHICS_SURFACE_N, mmb_features.hres,
                                             mmb_features.vres));
    ON_FAILURE_RETURN(graphics_surface_write(GRAPHICS_SURFACE_N));

    graphics_fcolour = mmb_features.foreground;
    graphics_bcolour = mmb_features.background;
    graphics_colour_depth = 32;
    graphics_cmm2_background = RGB_BLACK;

    return graphics_set_font(1, 1);
}

bool graphics_hdmi_has_mode(unsigned mode) {
    return mode != 4 || PICOMITE_HDMI_RESOLUTIONS[graphics_hdmi_resolution].has_mode_4;
}

int graphics_hdmi_find_resolution(const char *p) {
    for (size_t n = 0; n < sizeof(PICOMITE_HDMI_RESOLUTIONS) / sizeof(PICOMITE_HDMI_RESOLUTIONS[0]); ++n) {
        const char *alias = PICOMITE_HDMI_RESOLUTIONS[n].alias;
        if (checkstring(p, (char *) PICOMITE_HDMI_RESOLUTIONS[n].name)
                || (alias && checkstring(p, (char *) alias))) return (int) n;
    }
    return -1;
}

int graphics_hdmi_get_resolution(void) {
    return (int) graphics_hdmi_resolution;
}

void graphics_hdmi_forget_resolution(void) {
    graphics_hdmi_resolution = 0;
}

MmResult graphics_hdmi_set_resolution(int n) {
    graphics_hdmi_resolution = (unsigned) n;
    return graphics_set_mode(MIN_PICOMITE_HDMI_MODE, 32, RGB_BLACK);
}

static MmResult graphics_set_mode_picomite_hdmi(unsigned mode) {
    if (mode < MIN_PICOMITE_HDMI_MODE || mode > MAX_PICOMITE_HDMI_MODE) return kInvalidMode;
    if (!graphics_hdmi_has_mode(mode)) return mmresult_ex(kError, "Mode not available in this resolution");
    const unsigned n = graphics_hdmi_resolution;
    const unsigned divisor = mode == 1 ? 1 : mode == 3 ? PICOMITE_HDMI_RESOLUTIONS[n].mode_3
                                                       : PICOMITE_HDMI_RESOLUTIONS[n].mode_2;
    const uint32_t width = PICOMITE_HDMI_RESOLUTIONS[n].width / divisor;
    const uint32_t height = PICOMITE_HDMI_RESOLUTIONS[n].height / divisor;
    const uint32_t font = mode == 1 ? PICOMITE_HDMI_RESOLUTIONS[n].font : mode == 3 ? 1 : 7;
    graphics_mode = mode;

    MmResult result = graphics_destroy_surfaces_0_to_63();
    if (SUCCEEDED(result)) {
        result = graphics_window_create(0, width, height, -1, -1,
                                        mmb_options.auto_scale ? 10 : 1, NULL, NULL, false);
    }
    if (SUCCEEDED(result)) {
        result = graphics_buffer_create(GRAPHICS_SURFACE_N, width, height);
    }
    if (SUCCEEDED(result)) {
        result = graphics_surface_write(GRAPHICS_SURFACE_N);
    }
    if (SUCCEEDED(result)) {
        graphics_fcolour = mmb_features.foreground;
        graphics_bcolour = mmb_features.background;
        graphics_colour_depth = 32;
        graphics_cmm2_background = RGB_BLACK;
        result = graphics_set_font(font, 1);
        if (mode == 1) screen_colours_tile_height(font == 3 ? 24 : 12);
    }
    return result;
}

static MmResult graphics_set_mode_picomite_vga_size(unsigned mode, const ModeDefinition *mode_def);

static MmResult graphics_set_mode_picomite_vga(unsigned mode) {
    if (mode < MIN_PICOMITE_VGA_MODE || mode > MAX_PICOMITE_VGA_MODE) return kInvalidMode;
    return graphics_set_mode_picomite_vga_size(mode, &PICOMITE_VGA_MODES[mode]);
}

static MmResult graphics_set_mode_picomite_vga_size(unsigned mode, const ModeDefinition *mode_def) {
    graphics_mode = mode;

    MmResult result = graphics_destroy_surfaces_0_to_63();
    if (SUCCEEDED(result)) {
        result = graphics_window_create(0, mode_def->width, mode_def->height, -1, -1,
                                        mmb_options.auto_scale ? 10 : 1, NULL, NULL, false);
    }
    if (SUCCEEDED(result)) {
        result = graphics_buffer_create(GRAPHICS_SURFACE_N, mode_def->width, mode_def->height);
    }
    if (SUCCEEDED(result)) {
        result = graphics_surface_write(GRAPHICS_SURFACE_N);
    }
    if (SUCCEEDED(result)) {
        graphics_fcolour = mmb_features.foreground;
        graphics_bcolour = mmb_features.background;
        graphics_colour_depth = 32;
        graphics_cmm2_background = RGB_BLACK;
        result = graphics_set_font(mode_def->font, 1);
    }

    return result;
}

static MmResult graphics_set_mode_mmb4l(unsigned mode) {
    if (mode != 1) return kInvalidMode;
    graphics_mode = mode;
    // Keeps all existing surfaces and properties untouched.
    return kOk;
}

void graphics_cmm2_set_features(void) {
    if (!graphics_cmm2_mode || mmb_features.graphics_type != kGraphicsTypeCmm2) return;
    mmb_features.graphics_type = kGraphicsTypePicomiteVga;
    mmb_features.has_cmd_framebuffer = true;
    mmb_features.uses_4bit_colour = true;
}

/** MODE n,4 and MODE n,1 of the CMM2: the PicoMite's display with 16 colours, or with two in each tile. */
static MmResult graphics_set_mode_cmm2_as_picomite(unsigned mode, unsigned bits) {
    ON_FAILURE_RETURN(graphics_set_mode_picomite_vga_size(bits == 4 ? 2 : 1, &CMM2_MODES[mode]));
    graphics_cmm2_mode = mode;
    graphics_cmm2_set_features();
    return kOk;
}

bool graphics_cmm2_is_8_bit(void) {
    return graphics_cmm2_bits == 8;
}

unsigned graphics_cmm2_get_bits(void) {
    return graphics_cmm2_bits;
}

MmResult graphics_set_mode_cmm2_bits(unsigned mode, unsigned bits, MmGraphicsColour background) {
    if (bits != graphics_cmm2_bits && graphics_surface_exists(GRAPHICS_SURFACE_WORLD)) {
        return mmresult_ex(kError, "Colour mismatch with framebuffer");
    }
    // All of it before the mode there is goes.
    if (mode < MIN_CMM2_MODE || mode > MAX_CMM2_MODE) return kInvalidMode;
    if (bits != 1 && bits != 4 && bits != 8 && bits != 12 && bits != 16 && bits != 32) {
        return kGraphicsInvalidColourDepth;
    }
    if (bits < 8 && !(bits == 4 ? CMM2_LAST_PAGE_4_BIT : CMM2_LAST_PAGE_1_BIT)[mode]) {
        return mmresult_ex(kGraphicsInvalidColourDepth, "Mode %d is not available in %d-bit colour", mode, bits);
    }
    if (bits != 12 && bits >= 8) background = RGB_BLACK;  // only 12 bits have one, the CMM2 takes any
    const unsigned old_bits = graphics_cmm2_bits;
    graphics_cmm2_bits = bits;
    const MmResult result = graphics_set_mode(mode, bits == 8 || bits == 16 ? 32 : bits, background);
    if (FAILED(result)) graphics_cmm2_bits = old_bits;
    return result;
}

bool graphics_cmm2_is_mode(unsigned mode, unsigned bits) {
    return graphics_cmm2_mode_is_ours && mmb_features.graphics_type == kGraphicsTypeCmm2
            && !graphics_cmm2_mode && bits >= 8
            && graphics_mode == mode && graphics_cmm2_bits == bits && graphics_surface_exists(0);
}

MmResult graphics_cmm2_mode_again(MmGraphicsColour background) {
    const ModeDefinition *mode_def = &CMM2_MODES[graphics_mode];
    for (MmSurfaceId id = 1; id < (MmSurfaceId) mode_def->num_pages; ++id) {
        if (graphics_surface_exists(id)) {
            ON_FAILURE_RETURN(graphics_page_resize(id, mode_def->width, mode_def->height));
        }
    }
    if (graphics_cmm2_bits == 12 && background != graphics_cmm2_background) {
        graphics_cmm2_background = background;
        graphics_surfaces[0].dirty = true;
    }
    graphics_fcolour = mmb_features.foreground;
    graphics_bcolour = mmb_features.background;
    return graphics_set_font(mode_def->font, 1);
}

MmResult graphics_set_mode(unsigned mode, unsigned colour_depth, MmGraphicsColour background) {
    screen_colours_reset();
    if (graphics_cmm2_mode) {
        for (int page = 1; page < 5; page++) {
            ON_FAILURE_RETURN(graphics_surface_destroy(&graphics_surfaces[GRAPHICS_SURFACE_UNUSED_LAYER + page]));
        }
        mmb_features.graphics_type = kGraphicsTypeCmm2;
        mmb_features.has_cmd_framebuffer = false;
        mmb_features.uses_4bit_colour = false;
        graphics_cmm2_mode = 0;
    }
    switch (colour_depth) {
        case 1:
        case 4:
        case 12:
            if (mmb_features.graphics_type != kGraphicsTypeCmm2) return kGraphicsInvalidColourDepth;
            break;
        case 32:
            if (background != RGB_BLACK) return kInvalidValue;
            break;
        default:
            return kGraphicsInvalidColourDepth;
    }

    MmResult result = kOk;
    switch (mmb_features.graphics_type) {
        case kGraphicsTypeCmm2:
            result = colour_depth < 8 ? graphics_set_mode_cmm2_as_picomite(mode, colour_depth)
                                      : graphics_set_mode_cmm2(mode, colour_depth, background);
            break;
        case kGraphicsTypeMmb4l:
            result = graphics_set_mode_mmb4l(mode);
            break;
        case kGraphicsTypePicomiteHdmi:
            result = graphics_set_mode_picomite_hdmi(mode);
            break;
        case kGraphicsTypePicomiteLcd:
            result = graphics_set_mode_picomite_lcd(mode);
            break;
        case kGraphicsTypePicomiteVga:
            result = graphics_set_mode_picomite_vga(mode);
            break;
        default:
            return INTERNAL_FAULT_EX("invalid GraphicsType: %d", mmb_features.graphics_type);
    }

    screen_keyboard_forget();
    if (SUCCEEDED(result) && mmb_features.graphics_type != kGraphicsTypeMmb4l) {
        mouse_centre(graphics_surfaces[0].width, graphics_surfaces[0].height);
        pointer_mode_changed(graphics_surfaces[0].width, graphics_surfaces[0].height);
    }

#if defined(__ANDROID__)
    if (SUCCEEDED(result)) {
        android_show_keyboard();
    }
#endif

    return result;
}

static MmResult graphics_draw_filled_polygon_internal(MmSurface *surface, int n, float *px,
                                                      float *py, MmGraphicsColour c,
                                                      MmGraphicsColour f) {
    // Based on public-domain fill algorithm in C by Darel Rex Finley, 2007
    // http://alienryderflex.com/polygon_fill/

    int y_max = 0, y_min = 1000000;
    for (int i = 0; i < n; ++i) {
        y_max = max(y_max, py[i]);
        y_min = min(y_min, py[i]);
    }

    float *nodeX=GetMemory(n * sizeof(float));  // x-coords of polygon intercepts
    int nodes;                                  // size of nodeX
    MmResult result = kOk;

    // Loop through the rows of the image.
    for (int y = y_min, j = 0; SUCCEEDED(result) && y <= y_max; ++y) {

        // Build a list of polygon intercepts/nodes on the current line.
        nodes = 0;
        j = n - 1;
        for (int i = 0; i < n; i++) {
            if ((py[i] < (float)y && py[j] >= (float)y) ||
                (py[j] < (float)y && py[i] >= (float)y)) {

                // intercept found; record it
                nodeX[nodes++] = roundf(px[i] + ((float)y - py[i]) / (py[j] - py[i]) * (px[j] - px[i]));
            }
            j = i;
        }

        // Sort the nodes via simple insertion sort.
        for (int i = 1; i < nodes; i++) {
            float temp = nodeX[i];
            for (j = i; j > 0 && temp < nodeX[j-1]; j--) {
                nodeX[j] = nodeX[j-1];
            }
            nodeX[j] = temp;
        }

        // Fill the pixels between node pairs.
        for (int i = 0; SUCCEEDED(result) && i < nodes; i += 2) {
            result = graphics_draw_line(graphics_current, nodeX[i], y, nodeX[i + 1], y, 1, f);
        }
    }

    // Draw the outline.
    if (SUCCEEDED(result)) result = graphics_draw_polyline(graphics_current, n, px, py, c);

    FreeMemory((void *)nodeX);

    return result;
}

MmResult graphics_draw_filled_polygon(MmSurface *surface, int n, float *px, float *py,
                                      MmGraphicsColour c, MmGraphicsColour f) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    assert(f >= 0);
    assert(px[0] == px[n - 1]);
    assert(py[0] == py[n - 1]);

    MmResult result = kOk;
    if (n > 5) {
        result = graphics_draw_filled_polygon_internal(surface, n, px, py, c, f);
    } else if (n == 5) {
        // Despite n == 5, this is the quadrilateral case.
        result = graphics_draw_triangle(graphics_current, px[0], py[0], px[1], py[1], px[2], py[2],
                                        f, f);
        if (SUCCEEDED(result)) result = graphics_draw_triangle(graphics_current, px[0], py[0],
                                                               px[2], py[2], px[3], py[3], f, f);
        if (SUCCEEDED(result) && f != c) {
            for (int i = 0; SUCCEEDED(result) && i < 4; ++i) {
                result = graphics_draw_line(graphics_current, px[i], py[i], px[i + 1], py[i + 1], 1,
                                            c);
            }
        }
    } else if (n == 4) {
        // And this is the triangle case.
        result = graphics_draw_triangle(graphics_current, px[0], py[0], px[1], py[1], px[2], py[2],
                                        c, f);
    } else if (n == 3) {
        // Three vertices of which the last is the first: a line.
        result = graphics_draw_polyline(graphics_current, n, px, py, c);
    } else {
        result = INTERNAL_FAULT;
    }

    return result;
}

MmResult graphics_draw_polyline(MmSurface *surface, int n, float *px, float *py,
                                MmGraphicsColour c) {
    if (!surface) return kGraphicsInvalidWriteSurface;
    MmResult result = kOk;
    for (int i = 0; SUCCEEDED(result) && i < n - 1; ++i) {
        result = graphics_draw_line(graphics_current, roundf(px[i]), roundf(py[i]),
                                    roundf(px[i + 1]), roundf(py[i + 1]), 1, c);
    }
    return result;
}

MmResult graphics_type_as_string(MmSurface *surface, char *out, size_t out_sz) {
    assert(surface);
    assert(out);

    MmResult result = kOk;
    const MmSurfaceId id = surface->id;
    switch (surface->type) {
        case kGraphicsNone:
            (void) snprintf(out, out_sz, "None");
            break;
        case kGraphicsBuffer:
            if (mmb_features.has_cmd_framebuffer && id == GRAPHICS_SURFACE_N) {
                (void) snprintf(out, out_sz, "Buffer N");
            } else if (mmb_features.has_cmd_framebuffer && id == GRAPHICS_SURFACE_F) {
                (void) snprintf(out, out_sz, "Buffer F");
            } else if (mmb_features.has_cmd_framebuffer && id == GRAPHICS_SURFACE_F2) {
                (void) snprintf(out, out_sz, "Buffer 2");
            } else if (mmb_features.has_cmd_framebuffer && id == GRAPHICS_SURFACE_L) {
                (void) snprintf(out, out_sz, "Buffer L");
            } else if (mmb_features.has_cmd_framebuffer && id == GRAPHICS_SURFACE_T) {
                (void) snprintf(out, out_sz, "Buffer T");
            } else if (mmb_features.graphics_type == kGraphicsTypeCmm2 && id <= CMM2_BLIT_BASE) {
                (void) snprintf(out, out_sz, "Page %d", surface->id);
            } else if (mmb_features.graphics_type != kGraphicsTypeMmb4l
                    && id > CMM2_BLIT_BASE && id <= CMM2_BLIT_BASE + CMM2_BLIT_COUNT) {
                (void) snprintf(out, out_sz, "Buffer %d", surface->id - CMM2_BLIT_BASE);
            } else {
                (void) snprintf(out, out_sz, "Buffer");
            }
            break;
        case kGraphicsSprite:
            if (mmb_features.graphics_type != kGraphicsTypeMmb4l
                    && sprite_id_is_in_range(sprite_id_from_surface_id(id)))
            {
                (void) snprintf(out, out_sz, "Sprite #%d (Active)", sprite_id_from_surface_id(id));
            } else {
                (void) snprintf(out, out_sz, "Sprite (Active)");
            }
            break;
        case kGraphicsInactiveSprite:
            if (mmb_features.graphics_type != kGraphicsTypeMmb4l
                    && sprite_id_is_in_range(sprite_id_from_surface_id(id)))
            {
                (void) snprintf(out, out_sz, "Sprite #%d (Inactive)",
                                sprite_id_from_surface_id(id));
            } else {
                (void) snprintf(out, out_sz, "Sprite (Inactive)");
            }
            break;
        case kGraphicsWindow:
            if (mmb_features.graphics_type == kGraphicsTypeCmm2 && id <= CMM2_BLIT_BASE) {
                (void) snprintf(out, out_sz, "Page %d", surface->id);
            } else if (mmb_features.has_cmd_framebuffer && id == 0) {
                (void) snprintf(out, out_sz, "Display");
            } else {
                (void) snprintf(out, out_sz, "Window");
            }
            break;
        default:
            result = INTERNAL_FAULT_EX("invalid GraphicsSurfaceType: %d", surface->type);
            break;
    }
    return result;
}

MmResult graphics_window_set_interrupt(MmSurface *window, const char *interrupt_addr) {
    if (!window || window->type != kGraphicsWindow) return kGraphicsInvalidWindow;
    window->interrupt_addr = interrupt_addr;
    return kOk;
}

MmResult graphics_window_set_title(MmSurface *window, const char *title) {
    if (!window || window->type != kGraphicsWindow) return kGraphicsInvalidWindow;
    SDL_SetWindowTitle(window->window, title); // Has void return.
    return kOk;
}
