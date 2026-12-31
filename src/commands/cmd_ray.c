/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_ray.c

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

// RAY and RAY( of version 8, after Peter Mather's graphics/Raycaster.c and the CMM2's
// port of it (Ray.c): a first person view of a grid of walls. As on the CMM2 it draws on
// whatever is being written to, and a colour is 1 to 15 for one of the PicoMite's 16
// colours and else a colour as BOX takes it.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/sprite.h"
#include "../common/utility.h"
#include "../core/structs.h"
#include "cmd_ray.h"
#include "cmd_turtle.h"

#define RAY_MAX_MAP       256
#define RAY_MAX_SPRITES   32
#define RAY_MAX_DOORS     8
#define RAY_MAX_WALLDEFS  32     // 0 is empty, 1 to 31 are the wall types
#define RAY_RADIUS        0.25f  // of the viewer, for RAY MOVE
#define RAY_PI            3.14159265358979323846f

typedef struct {
    float x, y;
    MmSurfaceId surface;  // of the sprite
    bool active;
} RaySprite;

typedef struct {
    int x, y;
    float offset;  // 0 is closed, 1 open
    bool active;
} RayDoor;

typedef struct {
    uint32_t fg, bg;
    uint8_t pattern;
    bool door;
} WallDef;

typedef struct {
    float dist;
    int wall, side, x, y;
} RayHit;

static struct {
    bool active;
    uint8_t *map;  // w * h wall types
    int w, h;
    float x, y, angle, fov;
    uint32_t floor_fg, floor_bg, ceil_fg, ceil_bg;
    uint8_t floor_pattern, ceil_pattern;
    float *column_dist;    // of the last RENDER
    uint8_t *column_wall;
    int columns;
    RayHit cast;           // of the last CAST
    RaySprite sprites[RAY_MAX_SPRITES];
    RayDoor doors[RAY_MAX_DOORS];
    WallDef walls[RAY_MAX_WALLDEFS];
} ray;

void ray_reset(void) {
    free(ray.map);
    free(ray.column_dist);
    free(ray.column_wall);
    memset(&ray, 0, sizeof(ray));
}

/** Sets the defaults, if nothing has been set yet. */
static void ray_start(void) {
    if (ray.active) return;
    ray.active = true;
    ray.fov = 60.0f;
    ray.ceil_fg = ray.ceil_bg = 7;
    // Types 1 to 15 are green walls, 16 to 31 brown doors.
    for (int i = 1; i < RAY_MAX_WALLDEFS; i++) {
        WallDef *wd = &ray.walls[i];
        wd->pattern = (uint8_t) ((i - 1) % TURTLE_PATTERNS);
        wd->door = i >= 16;
        wd->fg = wd->door ? 14 : 6;
        wd->bg = wd->door ? 12 : 4;
    }
}

static void ray_need_map(void) {
    if (!ray.map) error_throw_ex(kError, "No map defined");
}

/** Again after the last argument: a FUNCTION in one can have closed the map or made another. */
static void ray_need_map_at(int x, int y) {
    ray_need_map();
    int_check(x, 0, ray.w - 1);
    int_check(y, 0, ray.h - 1);
}

/** A colour as a pixel; dim is for the walls seen from the north or south. */
static uint32_t ray_colour(uint32_t c, bool dim) {
    if (c >= 1 && c <= 15) {
        if (dim && (c & 6)) c -= 2;  // one level of green less
        return (uint32_t) GRAPHICS_RGB121_COLOURS[c];
    }
    if (c == 0) return (uint32_t) GRAPHICS_RGB121_COLOURS[0];
    if (!dim) return c;
    return (c & 0xFF000000) | ((((c >> 16) & 0xFF) * 3 >> 2) << 16)
            | ((((c >> 8) & 0xFF) * 3 >> 2) << 8) | ((c & 0xFF) * 3 >> 2);
}

static float ray_door_offset(int x, int y) {
    for (int i = 0; i < RAY_MAX_DOORS; i++) {
        if (ray.doors[i].active && ray.doors[i].x == x && ray.doors[i].y == y) {
            return ray.doors[i].offset;
        }
    }
    return 0.0f;
}

/** Follows a ray from the viewer to the wall it hits. */
static RayHit ray_trace(float dx, float dy) {
    int x = (int) ray.x, y = (int) ray.y;
    const float delta_x = dx == 0.0f ? 1e30f : fabsf(1.0f / dx);
    const float delta_y = dy == 0.0f ? 1e30f : fabsf(1.0f / dy);
    const int step_x = dx < 0 ? -1 : 1, step_y = dy < 0 ? -1 : 1;
    float side_x = (dx < 0 ? ray.x - x : x + 1.0f - ray.x) * delta_x;
    float side_y = (dy < 0 ? ray.y - y : y + 1.0f - ray.y) * delta_y;
    RayHit hit = { 0 };
    for (;;) {
        if (side_x < side_y) {
            side_x += delta_x;
            x += step_x;
            hit.side = 0;
        } else {
            side_y += delta_y;
            y += step_y;
            hit.side = 1;
        }
        if (x < 0 || x >= ray.w || y < 0 || y >= ray.h) {
            hit.wall = 1;  // the edge of the map
            break;
        }
        hit.wall = ray.map[y * ray.w + x];
        if (hit.wall == 0) continue;
        if (ray.walls[hit.wall].door) {
            // Does the ray pass through the open part of the door?
            const float open = ray_door_offset(x, y);
            if (open >= 1.0f) continue;
            if (open > 0.0f) {
                float perp = hit.side == 0 ? side_x - delta_x : side_y - delta_y;
                if (perp < 0.001f) perp = 0.001f;
                float at = hit.side == 0 ? ray.y + perp * dy : ray.x + perp * dx;
                at -= floorf(at);
                if (at < open) continue;
            }
        }
        break;
    }
    hit.dist = hit.side == 0 ? side_x - delta_x : side_y - delta_y;
    if (!(hit.dist >= 0.001f)) hit.dist = 0.001f;
    hit.x = x;
    hit.y = y;
    return hit;
}

/** The direction looked in, and the plane of the view at a distance of 1. */
static void ray_camera(float *dir_x, float *dir_y, float *plane_x, float *plane_y) {
    const float angle = ray.angle * (RAY_PI / 180.0f);
    *dir_x = cosf(angle);
    *dir_y = sinf(angle);
    const float length = tanf(ray.fov * 0.5f * (RAY_PI / 180.0f));
    *plane_x = -*dir_y * length;
    *plane_y = *dir_x * length;
}

static void ray_render_floor(MmSurface *surface) {
    const int w = surface->width, h = surface->height, half = h / 2;
    float dir_x, dir_y, plane_x, plane_y;
    ray_camera(&dir_x, &dir_y, &plane_x, &plane_y);
    const uint32_t floor_fg = ray_colour(ray.floor_fg, false);
    const uint32_t floor_bg = ray_colour(ray.floor_bg, false);
    const uint32_t ceil_fg = ray_colour(ray.ceil_fg, false);
    const uint32_t ceil_bg = ray_colour(ray.ceil_bg, false);
    const uint8_t *floor_rows = TURTLE_FILL_PATTERNS[ray.floor_pattern];
    const uint8_t *ceil_rows = TURTLE_FILL_PATTERNS[ray.ceil_pattern];

    // A row below the horizon and its mirror above it see the same places.
    for (int y = half + 1; y < h; y++) {
        const float distance = (float) half / (float) (y - half);
        float x_at = ray.x + distance * (dir_x - plane_x);
        float y_at = ray.y + distance * (dir_y - plane_y);
        const float step_x = distance * 2.0f * plane_x / (float) w;
        const float step_y = distance * 2.0f * plane_y / (float) w;
        uint32_t *floor_row = surface->pixels + (size_t) y * w;
        uint32_t *ceil_row = surface->pixels + (size_t) (h - 1 - y) * w;
        for (int x = 0; x < w; x++) {
            const int tx = (int) (x_at * 16.0f) & 7, ty = (int) (y_at * 16.0f) & 7;
            floor_row[x] = floor_rows[ty] & (0x80 >> tx) ? floor_fg : floor_bg;
            ceil_row[x] = ceil_rows[ty] & (0x80 >> tx) ? ceil_fg : ceil_bg;
            x_at += step_x;
            y_at += step_y;
        }
    }
    // The horizon and the row above it.
    for (int y = max(half - 1, 0); y <= half && y < h; y++) {
        for (int x = 0; x < w; x++) surface->pixels[(size_t) y * w + x] = ceil_fg;
    }
}

/** The sprites, furthest first, each column only where no wall is nearer. */
static void ray_render_sprites(MmSurface *surface) {
    const int w = surface->width, h = surface->height;
    int order[RAY_MAX_SPRITES];
    float distance[RAY_MAX_SPRITES];
    int n = 0;
    for (int i = 0; i < RAY_MAX_SPRITES; i++) {
        if (!ray.sprites[i].active) continue;
        const float dx = ray.sprites[i].x - ray.x, dy = ray.sprites[i].y - ray.y;
        const float d = dx * dx + dy * dy;
        int j = n++;
        for (; j > 0 && distance[j - 1] < d; j--) {
            distance[j] = distance[j - 1];
            order[j] = order[j - 1];
        }
        distance[j] = d;
        order[j] = i;
    }

    float dir_x, dir_y, plane_x, plane_y;
    ray_camera(&dir_x, &dir_y, &plane_x, &plane_y);
    const float inverse = 1.0f / (plane_x * dir_y - dir_x * plane_y);

    for (int s = 0; s < n; s++) {
        const RaySprite *sp = &ray.sprites[order[s]];
        const MmSurface *image = &graphics_surfaces[sp->surface];
        if ((image->type != kGraphicsSprite && image->type != kGraphicsInactiveSprite)
                || image->width < 1 || image->height < 1) {
            continue;  // closed since
        }
        const float sx = sp->x - ray.x, sy = sp->y - ray.y;
        const float tx = inverse * (dir_y * sx - dir_x * sy);
        const float ty = inverse * (-plane_y * sx + plane_x * sy);
        if (!(ty > 0.1f)) continue;  // behind the viewer
        const float centre = (float) (w / 2) * (1.0f + tx / ty);
        if (!(fabsf(centre) < 1e6f)) continue;
        int height = (int) (h / ty);
        if (height < 1) continue;
        if (height > h * 4) height = h * 4;
        const int width = max(height * image->width / image->height, 1);
        const int x0 = (int) centre - width / 2, y0 = h / 2 - height / 2;

        for (int x = max(x0, 0); x < min(x0 + width, w); x++) {
            if (ty >= ray.column_dist[x]) continue;
            const int from_x = (int) min((int64_t) (x - x0) * image->width / width, (int64_t) image->width - 1);
            for (int y = max(y0, 0); y < min(y0 + height, h); y++) {
                const int from_y = (int) min((int64_t) (y - y0) * image->height / height, (int64_t) image->height - 1);
                const uint32_t pixel = image->pixels[(size_t) from_y * image->width + from_x];
                // Left out, as SPRITE SHOW leaves it out.
                if (pixel == (uint32_t) sprite_transparent_colour || pixel >> 24 == 0) continue;
                surface->pixels[(size_t) y * w + x] = pixel;
            }
        }
    }
}

static void ray_render(MmSurface *surface) {
    const int w = surface->width, h = surface->height, half = h / 2;
    if (ray.columns != w) {
        free(ray.column_dist);
        free(ray.column_wall);
        ray.column_dist = (float *) calloc(w, sizeof(float));
        ray.column_wall = (uint8_t *) calloc(w, 1);
        ray.columns = ray.column_dist && ray.column_wall ? w : 0;
        if (!ray.columns) ON_FAILURE_ERROR(kOutOfMemory);
    }

    ray_render_floor(surface);

    float dir_x, dir_y, plane_x, plane_y;
    ray_camera(&dir_x, &dir_y, &plane_x, &plane_y);
    for (int x = 0; x < w; x++) {
        const float camera = 2.0f * x / (float) w - 1.0f;
        const float dx = dir_x + plane_x * camera, dy = dir_y + plane_y * camera;
        const RayHit hit = ray_trace(dx, dy);
        ray.column_dist[x] = hit.dist;
        ray.column_wall[x] = (uint8_t) hit.wall;

        const int line = (int) (h / hit.dist);
        const int start = max(half - line / 2, 0);
        const int end = min(half + line / 2 - 1, h - 1);
        if (start > end) continue;
        float at = hit.side == 0 ? ray.y + hit.dist * dy : ray.x + hit.dist * dx;
        at -= floorf(at);
        const int tex_x = (int) (at * 16.0f) & 7;
        const WallDef *wd = &ray.walls[hit.wall];
        const uint32_t fg = ray_colour(wd->fg, hit.side != 0);
        const uint32_t bg = ray_colour(wd->bg, hit.side != 0);
        const uint8_t *rows = TURTLE_FILL_PATTERNS[wd->pattern];
        const int length = end - start + 1;
        for (int y = start; y <= end; y++) {
            const int tex_y = ((y - start) * 16 / length) & 7;  // twice over the height
            surface->pixels[(size_t) y * w + x] = rows[tex_y] & (0x80 >> tex_x) ? fg : bg;
        }
    }

    ray_render_sprites(surface);
}

static MmSurface *ray_surface(void) {
    if (!graphics_current || graphics_current->type == kGraphicsNone) {
        ON_FAILURE_ERROR_EX(kGraphicsInvalidWriteSurface, NULL);
    }
    return graphics_current;
}

/** A character of a map: 0 to 9, and A to Z for 10 to 35; -1 for any other. */
static int ray_map_char(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    return -1;
}

/** RAY MAP w, h, map%() | map$() */
static void cmd_ray_map(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) error_throw_ex(kError, "$", "Expected: RAY MAP w, h, map%() or map$()");
    const int w = getint(argv[0], 1, RAY_MAX_MAP);
    const int h = getint(argv[2], 1, RAY_MAX_MAP);
    uint8_t cells[RAY_MAX_MAP];

    // An element goes straight to parse_number_array(): its index is worked out once.
    const bool whole = is_whole_array(argv[4]);
    if (!whole && isnamestart(*argv[4]) && FindSubFun(argv[4], kFunction) < 0 && findvar_type(argv[4], V_NOFIND_NULL)
            && (vartbl[VarIndex].type & T_STR)) error_throw_ex(kError, "Argument 3 must be a 1D array");
    const char *data = !whole ? NULL
            : (const char *) findvar(argv[4], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
    const bool strings = data && (vartbl[VarIndex].type & T_STR);
    uint8_t *map = (uint8_t *) GetTempMemory((size_t) w * h);

    if (strings) {
        if (vartbl[VarIndex].dims[0] == 0 || vartbl[VarIndex].dims[1] != 0
                || struct_is_strided(&vartbl[VarIndex])) {
            error_throw_ex(kError, "Argument 3 must be a 1D array");
        }
        if (DimUpper(vartbl[VarIndex].dims[0]) - mmb_options.base + 1 < h) {
            error_throw_ex(kError, "String array too small: need % rows", h);
        }
        // An element would have the rows read from there, past the array's end.
        if (data != (const char *) vartbl[VarIndex].val.s) {
            error_throw_ex(kError, "Argument 3 must be a 1D array");
        }
        const int stride = vartbl[VarIndex].size + 1;
        for (int row = 0; row < h; row++) {
            const char *line = data + (size_t) row * stride;
            if ((uint8_t) *line < w) {
                error_throw_ex(kError, "Row % string too short: need % chars", row, w);
            }
            for (int col = 0; col < w; col++) {
                const int v = ray_map_char(line[1 + col]);
                if (v < 0) {
                    error_throw_ex(kError, "Invalid map character at row %, col %", row, col);
                }
                cells[col] = (uint8_t) min(v, RAY_MAX_WALLDEFS - 1);
            }
            memcpy(map + (size_t) row * w, cells, w);
        }
    } else {
        MMFLOAT *floats = NULL;
        MMINTEGER *ints = NULL;
        const int size = parse_number_array(argv[4], &floats, &ints, 3, 1, NULL, false);
        if (!ints) error_throw_ex(kError, "Argument 3 must be an integer or string array");
        if (size < w * h) error_throw_ex(kError, "Map array too small: need % elements", w * h);
        for (int i = 0; i < w * h; i++) {
            map[i] = (uint8_t) max(0, min(ints[i], RAY_MAX_WALLDEFS - 1));
        }
    }

    uint8_t *copy = (uint8_t *) malloc((size_t) w * h);
    if (!copy) ON_FAILURE_ERROR(kOutOfMemory);
    memcpy(copy, map, (size_t) w * h);
    ray_start();
    free(ray.map);
    ray.map = copy;
    ray.w = w;
    ray.h = h;
}

/** RAY CAMERA x, y, angle [, fov] */
static void cmd_ray_camera(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 5 && argc != 7) error_throw_ex(kError, "Expected: RAY CAMERA x, y, angle [, fov]");
    const float x = (float) getnumber(argv[0]);
    const float y = (float) getnumber(argv[2]);
    const float angle = (float) getnumber(argv[4]);
    const float fov = argc == 7 ? (float) getnumber(argv[6]) : 0.0f;
    ray_start();
    ray.x = x;
    ray.y = y;
    ray.angle = angle;
    if (argc == 7) ray.fov = fov < 10.0f ? 10.0f : fov > 170.0f ? 170.0f : fov;
}

static uint32_t ray_colour_arg(const char *p) {
    return (uint32_t) getint(p, 0, 0xFFFFFFFF);
}

/** RAY COLOUR floor, ceiling [, floor_bg, ceiling_bg, floor_pattern, ceiling_pattern] */
static void cmd_ray_colour(const char *p) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc != 3 && argc != 11) {
        error_throw_ex(kError, "Expected: RAY COLOUR floor, ceiling [, floor_bg, ceiling_bg, floor_pat, ceiling_pat]");
    }
    const uint32_t floor_fg = ray_colour_arg(argv[0]), ceil_fg = ray_colour_arg(argv[2]);
    uint32_t floor_bg = floor_fg, ceil_bg = ceil_fg;
    int floor_pattern = 0, ceil_pattern = 0;
    if (argc == 11) {
        floor_bg = ray_colour_arg(argv[4]);
        ceil_bg = ray_colour_arg(argv[6]);
        floor_pattern = getint(argv[8], 0, TURTLE_PATTERNS - 1);
        ceil_pattern = getint(argv[10], 0, TURTLE_PATTERNS - 1);
    }
    ray_start();
    ray.floor_fg = floor_fg;
    ray.floor_bg = floor_bg;
    ray.ceil_fg = ceil_fg;
    ray.ceil_bg = ceil_bg;
    ray.floor_pattern = (uint8_t) floor_pattern;
    ray.ceil_pattern = (uint8_t) ceil_pattern;
}

/** A wall type: a number, or a character as in a map. */
static int ray_wall_type(const char *arg, int low) {
    MMFLOAT f = 0;
    MMINTEGER i = 0;
    char *s = NULL;
    int type = T_NOTYPE;
    evaluate(arg, &f, &i, &s, &type, 0);
    MMINTEGER v;
    if (type & T_STR) {
        if (*s != 1) error_throw_ex(kError, "Expected single character for wall type");
        v = ray_map_char(s[1]);
        if (v < 0) error_throw_ex(kError, "Invalid wall type character");
    } else {
        v = type & T_INT ? i : (MMINTEGER) f;
    }
    if (v < low || v >= RAY_MAX_WALLDEFS) {
        error_throw_ex(kError, "% is invalid (valid is % to %)", (int) v, low, RAY_MAX_WALLDEFS - 1);
    }
    return (int) v;
}

/** RAY DEFINE type, fg, bg, pattern [, door] */
static void cmd_ray_define(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc != 7 && argc != 9) error_throw_ex(kError, "Expected: RAY DEFINE type, fg, bg, pattern [, door]");
    const int type = ray_wall_type(argv[0], 1);
    const uint32_t fg = ray_colour_arg(argv[2]), bg = ray_colour_arg(argv[4]);
    const int pattern = getint(argv[6], 0, TURTLE_PATTERNS - 1);
    const int door = argc == 9 ? getint(argv[8], 0, 1) : 0;
    ray_start();
    ray.walls[type] = (WallDef) { fg, bg, (uint8_t) pattern, door != 0 };
}

/** RAY CELL x, y, type */
static void cmd_ray_cell(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) error_throw_ex(kError, "Expected: RAY CELL x, y, value");
    ray_need_map();
    const int x = getint(argv[0], 0, ray.w - 1);
    const int y = getint(argv[2], 0, ray.h - 1);
    const int type = ray_wall_type(argv[4], 0);
    ray_need_map_at(x, y);
    ray.map[y * ray.w + x] = (uint8_t) type;
}

/** RAY CAST angle */
static void cmd_ray_cast(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) error_throw_ex(kError, "Expected: RAY CAST angle");
    const float angle = (float) getnumber(argv[0]) * (RAY_PI / 180.0f);
    ray_need_map();
    ray.cast = ray_trace(cosf(angle), sinf(angle));
}

/** Is there a wall where the viewer would be? */
static bool ray_blocked(float x, float y) {
    if (!(x - RAY_RADIUS >= 0 && x + RAY_RADIUS < ray.w
            && y - RAY_RADIUS >= 0 && y + RAY_RADIUS < ray.h)) {
        return true;
    }
    for (int i = 0; i < 4; i++) {
        const int cx = (int) (i & 1 ? x + RAY_RADIUS : x - RAY_RADIUS);
        const int cy = (int) (i & 2 ? y + RAY_RADIUS : y - RAY_RADIUS);
        const int type = ray.map[cy * ray.w + cx];
        if (type && !(ray.walls[type].door && ray_door_offset(cx, cy) >= 1.0f)) return true;
    }
    return false;
}

/** RAY MOVE speed [, strafe]: forwards and sideways, sliding along a wall in the way. */
static void cmd_ray_move(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) error_throw_ex(kError, "Expected: RAY MOVE speed [, strafe]");
    ray_need_map();
    const float speed = (float) getnumber(argv[0]);
    const float strafe = argc == 3 ? (float) getnumber(argv[2]) : 0.0f;
    const float angle = ray.angle * (RAY_PI / 180.0f);
    const float x = ray.x + cosf(angle) * speed - sinf(angle) * strafe;
    const float y = ray.y + sinf(angle) * speed + cosf(angle) * strafe;
    if (!ray_blocked(x, y)) {
        ray.x = x;
        ray.y = y;
    } else if (!ray_blocked(x, ray.y)) {
        ray.x = x;
    } else if (!ray_blocked(ray.x, y)) {
        ray.y = y;
    }
}

/** RAY TURN degrees */
static void cmd_ray_turn(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) error_throw_ex(kError, "Expected: RAY TURN degrees");
    if (!ray.active) error_throw_ex(kError, "Raycaster not initialised");
    const float degrees = (float) getnumber(argv[0]);
    ray.angle = fmodf(ray.angle + degrees, 360.0f);
    if (ray.angle < 0.0f) ray.angle += 360.0f;
}

/** RAY SPRITE id, sprite, x, y | REMOVE id | CLEAR */
static void cmd_ray_sprite(const char *p) {
    const char *q;
    if (checkstring(p, "CLEAR")) {
        memset(ray.sprites, 0, sizeof(ray.sprites));
    } else if ((q = checkstring(p, "REMOVE"))) {
        ray.sprites[getint(q, 0, RAY_MAX_SPRITES - 1)].active = false;
    } else {
        getargs(&p, 7, DELIM_COMMA);
        if (argc != 7) error_throw_ex(kError, "Expected: RAY SPRITE id, spritenum, x, y");
        const int id = getint(argv[0], 0, RAY_MAX_SPRITES - 1);
        MmSurfaceId surface = -1;
        ON_FAILURE_ERROR(parse_sprite_id(argv[2], kParseSpriteIdMustExist, &surface));
        const float x = (float) getnumber(argv[4]), y = (float) getnumber(argv[6]);
        ray_start();
        ray.sprites[id] = (RaySprite) { x, y, surface, true };
    }
}

static void ray_pixel(MmSurface *surface, int x, int y, uint32_t colour) {
    if (x >= 0 && x < surface->width && y >= 0 && y < surface->height) {
        surface->pixels[(size_t) y * surface->width + x] = colour;
    }
}

/** RAY MINIMAP x, y, size: the map from above, its longer side size pixels. */
static void cmd_ray_minimap(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) error_throw_ex(kError, "Expected: RAY MINIMAP x, y, size");
    ray_need_map();
    MmSurface *surface = ray_surface();
    const int mx = getint(argv[0], 0, surface->width - 1);
    const int my = getint(argv[2], 0, surface->height - 1);
    const int size = getint(argv[4], 4, 256);
    ray_need_map();
    const int w = max(ray.w >= ray.h ? size : (size * ray.w + ray.h - 1) / ray.h, 1);
    const int h = max(ray.w >= ray.h ? (size * ray.h + ray.w - 1) / ray.w : size, 1);

    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const int cx = x * ray.w / w, cy = y * ray.h / h;
            const int type = ray.map[cy * ray.w + cx];
            uint32_t colour = type ? ray.walls[type].fg : 0;
            if (type && ray.walls[type].door) {
                const float open = ray_door_offset(cx, cy);
                if (open >= 1.0f) colour = 0;
                else if (open > 0.0f) colour = 14;
            }
            ray_pixel(surface, mx + x, my + y, ray_colour(colour, false));
        }
    }
    const uint32_t border = ray_colour(2, false);
    for (int x = 0; x < w; x++) {
        ray_pixel(surface, mx + x, my, border);
        ray_pixel(surface, mx + x, my + h - 1, border);
    }
    for (int y = 0; y < h; y++) {
        ray_pixel(surface, mx, my + y, border);
        ray_pixel(surface, mx + w - 1, my + y, border);
    }
    // The sprites, then the viewer with the direction looked in.
    for (int i = 0; i < RAY_MAX_SPRITES; i++) {
        if (!ray.sprites[i].active) continue;
        const float x = ray.sprites[i].x * w / ray.w, y = ray.sprites[i].y * h / ray.h;
        if (x >= 0 && x < w && y >= 0 && y < h) {
            ray_pixel(surface, mx + (int) x, my + (int) y, ray_colour(9, false));
        }
    }
    const float x = ray.x * w / ray.w, y = ray.y * h / ray.h;
    if (x >= 0 && x < w && y >= 0 && y < h) {
        const float angle = ray.angle * (RAY_PI / 180.0f);
        for (int i = 0; i <= 2; i++) {
            const int px = (int) x + (int) (cosf(angle) * i);
            const int py = (int) y + (int) (sinf(angle) * i);
            if (px >= 0 && px < w && py >= 0 && py < h) {
                ray_pixel(surface, mx + px, my + py, ray_colour(15, false));
            }
        }
    }
    surface->dirty = true;
}

/** RAY DOOR x, y, offset | CLOSE x, y | CLEAR */
static void cmd_ray_door(const char *p) {
    const char *q;
    if (checkstring(p, "CLEAR")) {
        memset(ray.doors, 0, sizeof(ray.doors));
        return;
    }
    const bool close = (q = checkstring(p, "CLOSE")) != NULL;
    if (close) p = q;
    getargs(&p, 5, DELIM_COMMA);
    if (argc != (close ? 3 : 5)) {
        error_throw_ex(kError, close ? "Expected: RAY DOOR CLOSE x, y" : "Expected: RAY DOOR x, y, offset");
    }
    ray_need_map();
    const int x = getint(argv[0], 0, ray.w - 1);
    const int y = getint(argv[2], 0, ray.h - 1);
    float offset = close ? 0.0f : (float) getnumber(argv[4]);
    offset = !(offset > 0.0f) ? 0.0f : offset > 1.0f ? 1.0f : offset;

    RayDoor *door = NULL;
    for (int i = 0; i < RAY_MAX_DOORS && !door; i++) {
        if (ray.doors[i].active && ray.doors[i].x == x && ray.doors[i].y == y) door = &ray.doors[i];
    }
    if (close) {
        if (door) door->active = false;
        return;
    }
    for (int i = 0; i < RAY_MAX_DOORS && !door; i++) {
        if (!ray.doors[i].active) door = &ray.doors[i];
    }
    if (!door) error_throw_ex(kError, "Maximum % active doors exceeded", RAY_MAX_DOORS);
    *door = (RayDoor) { x, y, offset, true };
}

void cmd_ray(void) {
    const char *p;
    if ((p = checkstring(cmdline, "MAP"))) {
        cmd_ray_map(p);
    } else if ((p = checkstring(cmdline, "CAMERA"))) {
        cmd_ray_camera(p);
    } else if ((p = checkstring(cmdline, "COLOUR")) || (p = checkstring(cmdline, "COLOR"))) {
        cmd_ray_colour(p);
    } else if ((p = checkstring(cmdline, "DEFINE"))) {
        cmd_ray_define(p);
    } else if ((p = checkstring(cmdline, "MOVE"))) {
        cmd_ray_move(p);
    } else if ((p = checkstring(cmdline, "TURN"))) {
        cmd_ray_turn(p);
    } else if ((p = checkstring(cmdline, "CELL"))) {
        cmd_ray_cell(p);
    } else if ((p = checkstring(cmdline, "CAST"))) {
        cmd_ray_cast(p);
    } else if ((p = checkstring(cmdline, "DOOR"))) {
        cmd_ray_door(p);
    } else if ((p = checkstring(cmdline, "SPRITE"))) {
        cmd_ray_sprite(p);
    } else if ((p = checkstring(cmdline, "MINIMAP"))) {
        cmd_ray_minimap(p);
    } else if (checkstring(cmdline, "RENDER")) {
        ray_need_map();
        MmSurface *surface = ray_surface();
        ray_render(surface);
        surface->dirty = true;
    } else if (checkstring(cmdline, "CLOSE")) {
        ray_reset();
    } else {
        ERROR_SYNTAX;
    }
}

/** The column of RAY(DIST and RAY(WALL. */
static int ray_column(const char *p) {
    const MMINTEGER column = getinteger(p);  // first: a RAY RENDER in it can change the columns
    int_check(column, 0, ray.columns > 0 ? ray.columns - 1 : 0);
    return (int) column;
}

static void ray_number(float value) {
    fret = (MMFLOAT) value;
    targ = T_NBR;
}

void fun_ray(void) {
    targ = T_INT;
    const char *p;
    if (checkstring(ep, "MAPW")) {
        iret = ray.w;
    } else if (checkstring(ep, "MAPH")) {
        iret = ray.h;
    } else if (checkstring(ep, "CAMX")) {
        ray_number(ray.x);
    } else if (checkstring(ep, "CAMY")) {
        ray_number(ray.y);
    } else if (checkstring(ep, "CAMA")) {
        ray_number(ray.angle);
    } else if ((p = checkstring(ep, "DIST"))) {
        const int column = ray_column(p);
        ray_number(ray.columns ? ray.column_dist[column] : 0.0f);
    } else if ((p = checkstring(ep, "WALL"))) {
        const int column = ray_column(p);
        iret = ray.columns ? ray.column_wall[column] : 0;
        targ = T_INT;  // after the arguments: working one out as a float changes it
    } else if (checkstring(ep, "CASTDIST")) {
        ray_number(ray.cast.dist);
    } else if (checkstring(ep, "CASTWALL")) {
        iret = ray.cast.wall;
    } else if (checkstring(ep, "CASTSIDE")) {
        iret = ray.cast.side;
    } else if (checkstring(ep, "CASTX")) {
        iret = ray.cast.x;
    } else if (checkstring(ep, "CASTY")) {
        iret = ray.cast.y;
    } else if ((p = checkstring(ep, "CELL"))) {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) error_throw_ex(kError, "Expected: RAY(CELL x, y)");
        iret = 0;
        if (ray.map) {
            const int x = getint(argv[0], 0, ray.w - 1);
            const int y = getint(argv[2], 0, ray.h - 1);
            iret = ray.map && x < ray.w && y < ray.h ? ray.map[y * ray.w + x] : 0;
            targ = T_INT;
        }
    } else if ((p = checkstring(ep, "DOOR"))) {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) error_throw_ex(kError, "Expected: RAY(DOOR x, y)");
        float open = -1.0f;
        if (ray.map) {
            const int x = getint(argv[0], 0, ray.w - 1);
            const int y = getint(argv[2], 0, ray.h - 1);
            for (int i = 0; i < RAY_MAX_DOORS; i++) {
                const RayDoor *door = &ray.doors[i];
                if (door->active && door->x == x && door->y == y) open = door->offset;
            }
        }
        ray_number(open);
    } else if ((p = checkstring(ep, "DEFINE"))) {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) error_throw_ex(kError, "Expected: RAY(DEFINE type, property)");
        const int type = ray_wall_type(argv[0], 1);
        const int property = getint(argv[2], 0, 3);
        const WallDef *wd = &ray.walls[type];
        iret = property == 0 ? wd->fg : property == 1 ? wd->bg
                : property == 2 ? wd->pattern : wd->door;
        targ = T_INT;
    } else if (checkstring(ep, "SPRITES")) {
        iret = 0;
        for (int i = 0; i < RAY_MAX_SPRITES; i++) iret += ray.sprites[i].active;
    } else if ((p = checkstring(ep, "SPRITEX"))) {
        const RaySprite *sp = &ray.sprites[getint(p, 0, RAY_MAX_SPRITES - 1)];
        ray_number(sp->active ? sp->x : 0.0f);
    } else if ((p = checkstring(ep, "SPRITEY"))) {
        const RaySprite *sp = &ray.sprites[getint(p, 0, RAY_MAX_SPRITES - 1)];
        ray_number(sp->active ? sp->y : 0.0f);
    } else {
        ERROR_SYNTAX;
    }
}
