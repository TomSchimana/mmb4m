/*-*****************************************************************************

MMBasic for Linux (MMB4L)

graphics.h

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

#if !defined(MMBASIC_GRAPHICS_H)
#define MMBASIC_GRAPHICS_H

#include <stdbool.h>
#include <stddef.h>

#include "../Configuration.h"
#include "mmcolour.h"
#include "mmresult.h"
#include "options.h"

#define GRAPHICS_NONE            -1
#define GRAPHICS_MAX_SURFACES    256
#define GRAPHICS_MAX_ID          (GRAPHICS_MAX_SURFACES - 1)
#define WINDOW_MAX_X             2048
#define WINDOW_MAX_Y             2048
#define WINDOW_MAX_WIDTH         2048
#define WINDOW_MAX_HEIGHT        2048
#define WINDOW_MAX_SCALE         10
#define GRAPHICS_SURFACE_DEFAULT -2
#define GRAPHICS_SURFACE_N       1
#define GRAPHICS_SURFACE_F       2
#define GRAPHICS_SURFACE_L       3
#define GRAPHICS_SURFACE_F2      4
#define GRAPHICS_SURFACE_T       5
#define GRAPHICS_MAX_LAYER       10
#define GRAPHICS_SURFACE_UNUSED_LAYER  240  // pages 1 to 4 of the CMM2's MODE n,4 and n,1 while they are no framebuffer
#define GRAPHICS_SURFACE_WORLD_BACKUP  254  // the Colour Maximite 2's FRAMEBUFFER BACKUP
#define GRAPHICS_SURFACE_WORLD         255  // and its FRAMEBUFFER
#define GRAPHICS_MAX_COLLISIONS  4
#define MIN_CMM2_MODE            1
#define MAX_CMM2_MODE            19
#define MIN_PICOMITE_HDMI_MODE   1
#define MAX_PICOMITE_HDMI_MODE   5
#define MIN_PICOMITE_VGA_MODE    1
#define MAX_PICOMITE_VGA_MODE    2
#define NO_TRANSPARENCY          -1

#define CMM2_BLIT_BASE   63
#define CMM2_BLIT_COUNT  64

#define CMM2_SPRITE_BASE  127
#define CMM2_SPRITE_COUNT  64

#define GRAPHICS_OFF_SCREEN  10000

typedef enum {
   kGraphicsFlagSurfaceExists = 0x01,
} GraphicsFlags;

typedef enum {
    kGraphicsNone = 0,
    kGraphicsBuffer,
    kGraphicsSprite,
    kGraphicsInactiveSprite,
    kGraphicsWindow
} GraphicsSurfaceType;

typedef enum {
    kAlignLeft = 0,
    kAlignCenter,
    kAlignRight
} TextHAlign;

typedef enum {
    kAlignTop = 0,
    kAlignMiddle,
    kAlignBottom
} TextVAlign;

typedef enum {
    kBlitNormal = 0x0,
    kBlitHorizontalFlip = 0x1,
    kBlitVerticalFlip = 0x2,
    kBlitWithTransparency = 0x4,
    kBlitInvert = 0x8,
} GraphicsBlitType;

typedef enum {
    kOrientNormal = 0,
    kOrientVert,
    kOrientInverted,
    kOrientCounterClock,
    kOrientClockwise
} TextOrientation;

typedef enum {
    kBmpFormat1bpp,
    kBmpFormat4bppRgb121,
    kBmpFormat4bppRgb121Rle4,
    kBmpFormat8bppRgb222,
    kBmpFormat8bppRgb222Rle8,
    kBmpFormat8bppRgb332,
    kBmpFormat8bppRgb332Rle8,
    kBmpFormat16bppRgb555,
    kBmpFormat16bppRgb565,
    kBmpFormat24bpp,
    kBmpFormat32bpp,
    kBmpFormatFewestColours,  // 4, 8 or 24 bits, without loss: bmp_save()
} BmpFormat;

typedef enum {
    kPixelAnd,
    kPixelOr,
    kPixelXor,
} GraphicsPixelOp;

typedef int32_t MmSurfaceId;
typedef void* MmWindowPtr;
typedef void* MmRendererPtr;
typedef void* MmTexturePtr;

typedef struct MmSurfaceStruct {
    MmSurfaceId id;
    GraphicsSurfaceType type;
    bool dirty;
    MmWindowPtr window;
    MmRendererPtr renderer;
    MmTexturePtr texture;
    int height;
    int width;
    uint32_t *pixels;
    const char *interrupt_addr;
    int cursor_x;
    int cursor_y;

    /**
     * Only used for PicoMiteVGA support, it is the colour of a LAYER buffer that should be
     * treated as transparent when blitting/merging it onto the display window.
     */
    MmGraphicsColour transparent;

    // The following fields are only used for type == kGraphicsSprite | kGraphicsInactiveSprite,
    // the first three also by TRIANGLE SAVE's buffer: which pixels are the triangle's, and where.
    uint32_t *background;
    int x;
    int y;
    int next_x;
    int next_y;
    uint8_t layer;

    /** Bitwise OR of GraphicsBlitType flags. */
    unsigned blit_flags;

    /** Is the sprite collided with the surface/screen edge? */
    uint8_t edge_collisions;

    /** Is the sprite collided with another sprite? (256 bits) */
    int sprite_collisions[32 / sizeof(int)];

    /** Which static objects is the sprite collided with? Bit n - 1 for object n. */
    uint64_t static_collisions;

    /**
     * What SPRITE(C, id, n) gives as version 8's devices: the sprites, edges (0xFFFn) and static objects
     * (0xFF80 + n) it has met in the last check, each of the first two only when it begins.
     */
    uint16_t met[132];
    uint8_t met_count;

    /** How far what is under the sprite reaches into it, by side, see sprite_background_hits(). */
    int background_hits[8];
} MmSurface;

extern const MmGraphicsColour GRAPHICS_RGB121_COLOURS[];

extern MmSurface graphics_surfaces[];
extern MmSurface *graphics_current;

/**
 * An error unless there is a surface to draw on. Before the drawing, after the last argument:
 * a FUNCTION in one can have written to another surface, or to none.
 */
#define GRAPHICS_NEED_SURFACE() \
    do { if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface); } while (0)
extern MmGraphicsColour graphics_fcolour;
extern MmGraphicsColour graphics_bcolour;
extern uint32_t graphics_font;

/** The current graphics mode, for CMM2, PicoMiteVGA and MMB4W. */
extern unsigned graphics_mode;
extern unsigned graphics_colour_depth;

/**
 * OPTION LEGACY ON: PIXEL, LINE and CIRCLE as on the first Colour Maximite, and colours 0 to 7 for all that
 * draws. The point is where the last one of them ended.
 */
extern bool graphics_legacy;
extern int graphics_legacy_x;
extern int graphics_legacy_y;

/** "(x, y)" at 'p', which is then behind it. */
void graphics_get_legacy_point(const char **p, int *x, int *y);

/** A colour in an argument, from 'lowest', RGB_BLACK or -1 for none. */
MmGraphicsColour graphics_get_colour(const char *p, MMINTEGER lowest);

/** The colour that follows a scroll: from 'lowest', whose negative numbers have a meaning of their own. */
MmGraphicsColour graphics_get_scroll_colour(const char *p, MMINTEGER lowest);

/** Element n of an array of colours, of integers or else of floats. */
MmGraphicsColour graphics_colour_at(const MMINTEGER *integers, const MMFLOAT *floats, int n);

/** Waits for the next frame blanking, 60 times a second: fun_getscanline.c. */
void frame_wait(void);

/** OPTION Y_AXIS UP: y counts from the bottom row of a surface up. */
extern bool graphics_y_up;

/** The row of a surface's pixels, counted from the top, that a y-coordinate is on. */
static inline int graphics_row(const MmSurface *surface, int y) {
    return graphics_y_up ? surface->height - 1 - y : y;
}

/** The topmost row of the 'height' rows of a surface from a y-coordinate on. */
static inline int graphics_top_row(const MmSurface *surface, int y, int height) {
    return graphics_y_up ? surface->height - y - height : y;
}

/** Initialises 'graphics' module. */
MmResult graphics_init();

/**
 * What the screen shows, as a buffer of its own in 'out', whose pixels the caller frees.
 * kGraphicsInvalidReadSurface when there is no window.
 */
MmResult graphics_snapshot(MmSurface *out);

/** Resets graphics state to the default for the currently simulated platform. */
MmResult graphics_reset();

MmSurfaceId graphics_find_window(uint32_t window_id);

/** Has a window drawn again, though none of its pixels has changed. */
void graphics_window_redraw(MmSurfaceId id);

/** What draws on its own while the program runs: called before each redraw, NULL for nothing. */
extern void (*graphics_frame_task)(uint32_t now_ms);

/** Redraws all 'dirty' windows (if the time is right). */
void graphics_refresh_windows();

/**
 * The colour CLS without one fills a surface with: the transparent colour of a PicoMite layer,
 * the background colour of anything else.
 */
MmGraphicsColour graphics_cls_colour(const MmSurface *surface);

/**
 * Merges a rectangle of two PicoMite buffers into buffer N: 'over' on top of F, but for its
 * pixels of the transparent colour.
 *
 * @param  over  GRAPHICS_SURFACE_L or GRAPHICS_SURFACE_F2.
 */
MmResult graphics_merge(MmSurfaceId over, int x, int y, int w, int h,
                        MmGraphicsColour transparent);

/** Merges buffer L over F into N again and again, every 'interval_ms', until graphics_merge_stop(). */
void graphics_merge_start(int x, int y, int w, int h, MmGraphicsColour transparent,
                          uint32_t interval_ms);
void graphics_merge_stop();
bool graphics_merge_is_running();

/** How many merges graphics_merge_start() has made so far. */
uint32_t graphics_merge_count();

/** Terminates 'graphics' module, closes all windows, frees all resources. */
MmResult graphics_term();

/** Creates a graphics "blit" buffer. */
MmResult graphics_buffer_create(MmSurfaceId id, int width, int height);

/** Creates a sprite. */
MmResult graphics_sprite_create(MmSurfaceId id, int width, int height);

/**
 * Creates a window.
 *
 * @param  id      Window/surface id (1 .. GRAPHICS_MAX_ID).
 * @param  width   Initial window width.
 * @param  height  Initial window height.
 * @param  x       Initial window x-coordinate.
 * @param  y       Initial window y-coordinate.
 * @param  scale   Scale factor for window, this is only a suggestion and will be reduced if
 *                 necessary to fit the window on the display.
 * @param  title   Title for the window, may be NULL to use a default title.
 * @param  interrupt_addr  Address of interrupt routine to call if an SDL window event is caught.
 * @param  show    If true then show the window on creation, otherwise keep it hidden.
 */
MmResult graphics_window_create(MmSurfaceId id, int width, int height, int x, int y, int scale,
                                const char *title, const char *interrupt_addr, bool show);

/** Destroys a graphics surface. */
MmResult graphics_surface_destroy(MmSurface *surface);

/** Destroys all graphics surfaces. */
MmResult graphics_surface_destroy_all();

/** Sets the default write surface. */
MmResult graphics_surface_write(MmSurfaceId id);

/** Checks if a surface exists. */
static inline bool graphics_surface_exists(MmSurfaceId id) {
    return id >= 0 && id <= GRAPHICS_MAX_ID && graphics_surfaces[id].type != kGraphicsNone;
}

/**
 * Blits rectangle from one surface to another.
 *
 * @param  src_x, src_y   Top left coordinates on the source surface.
 * @param  dst_x, dst_y   Top left coordinates on the destination surface.
 * @param  width          Width of rectangle to blit.
 * @param  height         Height of rectangle to blit.
 * @param  src_surface    The source surface.
 * @param  dst_surface    The destination surface.
 * @param  flags          Bitwise OR of:
 *                          0x01 = mirrored left to right.
 *                          0x02 = mirrored top to bottom.
 *                          0x04 = don't copy transparent pixels.
 * @param  transparent    Transparent colour, -1 for none.
 */
MmResult graphics_blit(int src_x, int src_y, int dst_x, int dst_y, int width, int height,
                       MmSurface *src_surface, MmSurface *dst_surface, unsigned flags,
                       MmGraphicsColour transparent);

/**
 * Blits 4-bit colour compressed "sprite" from memory.
 *
 * @param  surface      The surface to write to.
 * @param  data         Sprite data is read from here.
 * @param  x, y         Top left coordinates on the write surface.
 * @param  w, h         Width and height of sprite.
 * @param  transparent  4-bit colour to treat as transparent, -1 for no transparency.
 */
MmResult graphics_blit_memory_compressed(MmSurface *surface, char *data, int x, int y, int w, int h,
                                         int transparent);

/** The colour of a number of the PicoMite HDMI's 256, RGB332, at full brightness. */
MmGraphicsColour graphics_rgb332_colour(int n);

/** Draws runs of a count, 1 to 255, and an RGB332 number, which is not drawn if it is 'transparent'. */
MmResult graphics_blit_memory_rgb332(MmSurface *surface, const uint8_t *data, int x, int y, int w, int h,
                                     int transparent);

/**
 * Blits 4-bit colour uncompressed "sprite" from memory.
 *
 * @param  surface      The surface to write to.
 * @param  data         Sprite data is read from here.
 * @param  x, y         Top left coordinates on the write surface.
 * @param  w, h         Width and height of sprite.
 * @param  transparent  4-bit colour to treat as transparent, -1 for no transparency.
 */
MmResult graphics_blit_memory_uncompressed(MmSurface *surface, char *data, int x, int y, int w,
                                           int h, int transparent);

/**
 * Draws a rectangle of an image in the PicoMite's 16 colours, see flash_get_image().
 *
 * @param  surface       The surface to write to.
 * @param  image         The image.
 * @param  stride        The bytes in a row of the image.
 * @param  src_x, src_y  Top left coordinates on the image, the rectangle has to be on it.
 * @param  x, y          Top left coordinates on the surface.
 * @param  w, h          Width and height.
 * @param  transparent   The one of the 16 colours that is left out, -1 for none.
 */
MmResult graphics_draw_rgb121(MmSurface *surface, const uint8_t *image, int stride, int src_x,
                              int src_y, int x, int y, int w, int h, int transparent);

/**
 * Blits (copies) a rectangular region from a source surface to a destination
 * surface, scaling the image to fit the target dimensions (using fast nearest
 * neighbour sampling) and optionally applying transparency.
 *
 * The source rectangle defined by (src_x, src_y, src_w, src_h) is scaled to
 * fill the destination rectangle defined by (dst_x, dst_y, dst_w, dst_h). If
 * a transparent colour is specified, pixels matching that colour in the source
 * are not copied.
 *
 * The source and destination surfaces may be the same. If the source and
 * destination rectangles overlap, a temporary internal surface is used
 * automatically to ensure correct output.
 *
 * @param src    Pointer to the source surface to copy from.
 * @param src_x  X coordinate of the top-left corner of the source rectangle,
 *               in pixels.
 * @param src_y  Y coordinate of the top-left corner of the source rectangle,
 *               in pixels.
 * @param src_w  Width of the source rectangle, in pixels.
 * @param src_h  Height of the source rectangle, in pixels.
 * @param dst    Pointer to the destination surface to copy into. May be the
 *               same as src.
 * @param dst_x  X coordinate of the top-left corner of the destination
 *               rectangle, in pixels.
 * @param dst_y  Y coordinate of the top-left corner of the destination
 *               rectangle, in pixels.
 * @param dst_w  Width of the destination rectangle, in pixels. If different
 *               from src_w, the image will be scaled horizontally to fit.
 * @param dst_h  Height of the destination rectangle, in pixels. If different
 *               from src_h, the image will be scaled vertically to fit.
 * @param transparent  Colour value treated as transparent during the blit.
 *               Pixels in the source that match this colour are skipped and
 *               leave the destination unchanged. Pass NO_TRANSPARENCY to
 *               disable transparency.
 *
 * @return  kOk on success, or a non-zero error code on failure (e.g. if
 *          either surface pointer is NULL, or the rectangles fall outside
 *          surface bounds).
 */
MmResult graphics_blit_resize(MmSurface *src, int src_x, int src_y, int src_w, int src_h,
                              MmSurface *dst, int dst_x, int dst_y, int dst_w, int dst_h,
                              MmGraphicsColour transparent);

/**
 * Combines the pixels of a rectangle with a colour, bit by bit in red, green and blue.
 *
 * @param  src     The surface to read from.
 * @param  dst     The surface to write to, at the same coordinates.
 * @param  x, y    Top left coordinates.
 * @param  w, h    Width and height.
 * @param  colour  The colour.
 * @param  op      And, or, exclusive or.
 */
MmResult graphics_combine_pixels(MmSurface *src, MmSurface *dst, int x, int y, int w, int h,
                                 MmGraphicsColour colour, GraphicsPixelOp op);

/**
 * Clears a graphics surface.
 *
 * @param  surface  The surface to clear.
 * @param  colour   The colout to clear with.
 */
MmResult graphics_cls(MmSurface *surface, MmGraphicsColour colour);

/**
 * Copies the entirety of one surface to another.
 *
 * The source will be copied to the top left corner of the destination.
 * The size of the surfaces does not have to match.
 *
 * @param  src          The surface to copy from.
 * @param  dst          The surface to copy to.
 * @param  transparent  Colour on the source surface to treat as transparent, -1 for none.
 */
MmResult graphics_copy(MmSurface *src, MmSurface *dst, MmGraphicsColour transparent);

/**
 * Draws an anti-aliased straight line.
 *
 * @param  x1, y1  Start coordinates.
 * @param  x2, y2  End coordinates.
 * @param  width   Width of the line; valid for horizontal, vertical AND diagonal lines.
 * @param  colour  Colour of the line.
 */
MmResult graphics_draw_aa_line(MmSurface *surface, MMFLOAT x1, MMFLOAT y1, MMFLOAT x2,
                               MMFLOAT y2, int width, MmGraphicsColour colour);

/**
 * Draws an arc of a circle of a given colour and width between two radials (defined in degrees).
 *
 * @param  surface  The surface to draw on.
 * @param  x        The x-coordinate of the center of the arc.
 * @param  y        The y-coordinate of the center of the arc.
 * @param  r1       The inner radius of the arc.
 * @param  r2       The outer radius of the arc.
 * @param  arcrad1  The start radial of the arc in degrees.
 * @param  arcrad2  The end radial of the arc in degrees.
 * @param  colour   The colour of the arc.
 */
MmResult graphics_draw_arc(MmSurface *surface, int x, int y, int r1, int r2, int arcrad1,
                           int arcrad2, MmGraphicsColour colour);

/**
 * Draws a monochrome bitmap.
 *
 * @param  surface  Surface to draw on.
 * @param  x, y     Top left coordinates to start drawing from.
 * @param  width    Width of bitmap.
 * @param  height   Height of bitmap.
 * @param  scale    Integer scaling to apply.
 * @param  fcolour  Foreground colour.
 * @param  bcolour  Background colour.
 * @param  bitmap   Pointer to the bitmap data.
 */
MmResult graphics_draw_bitmap(MmSurface *surface, int x, int y, int width, int height, int scale,
                              MmGraphicsColour fcolour, MmGraphicsColour bcolour,
                              const unsigned char* bitmap);

/**
 * Draws a Bezier curve.
 *
 * @param  n       Number of control points, 2 to 16.
 * @param  x, y    Coordinates of the control points.
 * @param  colour  Colour of the curve.
 */
MmResult graphics_draw_bezier(MmSurface *surface, int n, const int64_t *x, const int64_t *y,
                              MmGraphicsColour colour);

/**
 * Draws a box.
 *
 * @param  x1, y1  Start coordinates.
 * @param  x2, y2  End coordinates.
 * @param  width   The line width of the sides of the box (can be zero).
 * @param  colour  Colour to use for sides of the box.
 * @param  fill    Colour to fill the box (-1 for no fill).
 */
MmResult graphics_draw_box(MmSurface *surface, int x1, int y1, int x2, int y2, int width,
                           MmGraphicsColour colour, MmGraphicsColour fill);

/**
 * Draws a single character of text.
 *
 * @param  surface      Surface to draw on.
 * @param  x, y         Top left coordinates to start drawing from.
 * @param  font         Font.
 * @param  fcolour      Foreground colour.
 * @param  bcolour      Background colour.
 * @param  c            The character to draw.
 * @param  orientation  Orientation / rotation.
 */
MmResult graphics_draw_char(MmSurface *surface,  int *x, int *y, uint32_t font,
                            MmGraphicsColour fcolour, MmGraphicsColour bcolour, char c,
                            TextOrientation orientation);

/**
 * Draws a circle or elipse.
 *
 * @param  x, y    Coordinates of the center of the circle.
 * @param  radius  Radius of the circle.
 * @param  width   Width of the line drawing the circle.
 * @param  colour  Colour to use for the circle.
 * @param  fill    Colour to use for the fill or -1 if no fill.
 * @param  aspect  Ratio of the x and y axis (a MMFLOAT). 1.0 gives a prefect circle.
 */
MmResult graphics_draw_circle(MmSurface *surface, int x, int y, int radius, int width,
                              MmGraphicsColour colour, MmGraphicsColour fill, MMFLOAT aspect);

/**
 * Draws a filled polygon.
 *
 * @param  n   Number of points (vertices + 1).
 * @param  px  X-coordinates, px[0] == px[n - 1].
 * @param  py  Y-coordinates, py[0] == py[n - 1]
 * @param  c   Line colour.
 * @param  f   Fill colour.
 */
MmResult graphics_draw_filled_polygon(MmSurface *surface, int n, float *px, float *py,
                                      MmGraphicsColour c, MmGraphicsColour f);

/**
 * Draws a straight line.
 *
 * @param  x1, y1  Start coordinates.
 * @param  x2, y2  End coordinates.
 * @param  width   Width of the line; currently only for horizontal and vertical lines.
 * @param  colour  Colour of the line.
 */
MmResult graphics_draw_line(MmSurface *surface, int x1, int y1, int x2, int y2, int width,
                            MmGraphicsColour colour);

/**
 * Draws a single pixel.
 *
 * @param  x, y    Coordinates of the pixel.
 * @param  colour  Colour of the pixel.
 */
MmResult graphics_draw_pixel(MmSurface *surface, int x, int y, MmGraphicsColour colour);

/**
 * Draws multiple connected lines.
 *
 * @param  n      Number of points.
 * @param  px     Array of x-coordinates.
 * @param  py     Array of y-coordinates.
 * @param  c      Colour for the line segments.
 */
MmResult graphics_draw_polyline(MmSurface *surface, int n, float *px, float *py,
                                MmGraphicsColour c);

/**
 * Draws a box with rounded corners.
 *
 * @param  x1, y1  Start coordinates.
 * @param  x2, y2  End coordinates.
 * @param  radius  The radius (in pixels) of the arc forming the corners.
 * @param  colour  Colour to use for sides of the box.
 * @param  fill    Colour to fill the box (-1 for no fill).
 */
MmResult graphics_draw_rbox(MmSurface *surface, int x1, int y1, int x2, int y2, int radius,
                            MmGraphicsColour colour, MmGraphicsColour fill);

/**
 * Draws a filled rectangle.
 *
 * @param  x1, y1  Start coordinates.
 * @param  x2, y2  End coordinates.
 * @param  colour  Colour to draw/fill the rectangle.
 */
MmResult graphics_draw_rectangle(MmSurface *surface, int x1, int y1, int x2, int y2,
                                 MmGraphicsColour colour);

/** Where the last text of graphics_draw_string() ended: the place of a character after it. */
typedef struct {
    int x;
    int y;
} GraphicsTextEnd;

extern GraphicsTextEnd graphics_text_end;

/**
 * Draws a string of text.
 *
 * @param  surface  Surface to draw on.
 * @param  x        x-coordinate.
 * @param  y        y-coordinate.
 * @param  font     Font.
 * @param  jh       Horizontal alignment.
 * @param  jv       Vertical alignment.
 * @param  jo       Orientation / rotation.
 * @param  fcolour  Foreground colour.
 * @param  bcolour  Background colour.
 * @param  s        The string to draw.
 */
MmResult graphics_draw_string(MmSurface *surface, int x, int y, uint32_t font, TextHAlign jh,
                              TextVAlign jv, TextOrientation jo, MmGraphicsColour fcolour,
                              MmGraphicsColour bcolour, const char *s);

/**
 * Draws a triangle.
 *
 * @param  x0, y0  Coordinates of the 0th vertex.
 * @param  x1, y1  Coordinates of the 1st vertex.
 * @param  x2, y2  Coordinates of the 2nd vertex.
 * @param  colour  Colour to use for sides of the triangle.
 * @param  fill    Colour to fill the box (-1 for no fill).
 */
MmResult graphics_draw_triangle(MmSurface *surface, int x0, int y0, int x1, int y1, int x2, int y2,
                                MmGraphicsColour colour, MmGraphicsColour fill);

/**
 * Fills an area from a point outwards, to its four neighbours.
 *
 * @param  x, y    Where to start, has to be on the surface.
 * @param  colour  Colour to fill with.
 * @param  border  Colour to stop at, or -1 to replace the colour found at the start.
 */
MmResult graphics_fill(MmSurface *surface, int x, int y, MmGraphicsColour colour,
                       MmGraphicsColour border);

/**
 * Keeps the pixels a triangle would cover in a new buffer.
 *
 * @param  id  The buffer to create, an error if there is one already.
 */
MmResult graphics_triangle_save(MmSurface *surface, MmSurfaceId id, int x0, int y0, int x1, int y1,
                                int x2, int y2);

/** Puts back what graphics_triangle_save() kept and destroys the buffer. */
MmResult graphics_triangle_restore(MmSurface *surface, MmSurfaceId id);

/**
 * Gets the default title to use for a new window.
 *
 * @param      id        Window id (or MODE if currently simulating other MMBasic platform).
 * @param[out] title     Pointer to buffer that on exit will contain the title.
 * @param[in]  title_sz  Size of the buffer.
 */
MmResult graphics_get_default_window_title(MmSurfaceId id, char *title, size_t title_sz);

/**
 * Gets the colour value of a single pixel.
 *
 * @param       surface  Surface to get the pixel from.
 * @param       x        x-coordinate of pixel.
 * @param       y        y-coordinate of pixel.
 * @param[out]  colour   On exit the colour of the pixel,
 *                       or -1 if the coordinates are outside the graphics surface.
 */
MmResult graphics_get_pixel(MmSurface *surface, int x, int y, MmGraphicsColour *colour);

/**
 * Loads a Colour Maximite sprite file.
 *
 * @param  filename         Name of file to load the sprite(s) from.
 * @param  start_sprite_id  ID for the first sprite.
 * @param  colour_mode      0 to use the original CMM1/CMM2 colour mapping,
 *                          1 to use the PicoMite RGB121 colour mapping.
 */
MmResult graphics_load_sprite(const char *filename, MmSurfaceId start_sprite_id,
                              uint8_t colour_mode);

/** Whether the Colour Maximite 2's colour depth is 8 bits, the one MAP works in. */
bool graphics_cmm2_is_8_bit(void);

/** Is it a PicoMite that is simulated, OPTION PICOMITE on the Colour Maximite 2 too? */
bool graphics_is_picomite(void);

/** What the CMM2 has in its MODE n,4 and n,1, set again after features_init(). */
void graphics_cmm2_set_features(void);

/** The colour depth the CMM2's MODE was given: 1, 4, 8, 12, 16 or 32. */
unsigned graphics_cmm2_get_bits(void);

/** Whether a pixel is the transparent colour, which NO_TRANSPARENCY never is. */
bool graphics_is_transparent(uint32_t pixel, MmGraphicsColour transparent);

/** The CMM2's MODE: with 4 bits or 1 the display is a PicoMite's, until the next one. */
MmResult graphics_set_mode_cmm2_bits(unsigned mode, unsigned bits, MmGraphicsColour background);

/** Whether the program has the CMM2's display in this mode and colour depth, of 8 bits or more, already. */
bool graphics_cmm2_is_mode(unsigned mode, unsigned bits);

/** MODE to the mode the CMM2's display has: the pages keep what is on them. */
MmResult graphics_cmm2_mode_again(MmGraphicsColour background);

/** The number of the screen mode as MODE has it. */
unsigned graphics_mode_number(void);

/** The surface of a page of the CMM2: in MODE n,4 and n,1 pages 0 to 4 are N, L, F, 2 and T. */
MmSurfaceId graphics_page_surface(int page);

/** The pages the current mode of the Colour Maximite 2 has, numbered from 0. */
int graphics_page_count(void);

/**
 * PAGE DISPLAY: shows a page in place of page 0, or in the 12-bit depth of page 0 (layer 0)
 * or page 1 (layer 1). Page -1 leaves the display black until the next one.
 */
MmResult graphics_page_display(int layer, MmSurfaceId page);

/** PAGE RESIZE: the page's contents stay at its top left, what is new is black. */
MmResult graphics_page_resize(MmSurfaceId page, int width, int height);

/**
 * Scrolls surface.
 *
 * @param  surface  The surface.
 * @param  x        Horizontal scroll increment.
 * @param  y        Vertical scroll increment.
 * @param  fill     Colour to fill space left by pixels that have scrolled off screen.
 */
MmResult graphics_scroll(MmSurface *surface, int x, int y, MmGraphicsColour fill);

/**
 * Sets the default graphics font.
 *
 * @param  font_id  The font Id.
 * @param  scale    Scaling factor 1-15.
 */
MmResult graphics_set_font(uint32_t font_id, int scale);

/**
 * Sets the current graphics mode.
 *
 * @param  mode          The graphics mode.
 * @param  colour_depth  If == 12 then simulate a three layer CMM2 display:
 *                         page/surface 1 -- top
 *                         page/surface 0
 *                         background     -- bottom
 *                       Pixels in the higher layer overwrite those in the lower levels as defined
 *                       by the transparency/alpha levels of the individual pixels.
 * @param  background    Background colour when transparency == true.
 */
MmResult graphics_set_mode(unsigned mode, unsigned colour_depth, MmGraphicsColour background);

/** Whether the PicoMite with HDMI has the mode in the resolution in use; mode 4 is only in some. */
bool graphics_hdmi_has_mode(unsigned mode);

/** The number of a resolution of the PicoMite with HDMI, such as 1280x720 or 1280, or -1. */
int graphics_hdmi_find_resolution(const char *p);

/** The number of the resolution in use. */
int graphics_hdmi_get_resolution(void);

/** Back to 640x480 for the next time, when another device takes over. */
void graphics_hdmi_forget_resolution(void);

/** Changes to that resolution and to mode 1, on the PicoMite with HDMI. */
MmResult graphics_hdmi_set_resolution(int n);

/**
 * Gets a human-readable type for a given surface.
 *
 * @param  surface  The surface.
 * @param  out      The human-readable type is returned in this buffer.
 * @param  out_sz   Size of the \p out buffer.
 */
MmResult graphics_type_as_string(MmSurface *surface, char *out, size_t out_sz);

/**
 * Sets the interrupt handler for a window.
 *
 * @param  window          The window.
 * @param  interrupt_addr  Address of interrupt routine to call if an SDL window event is caught,
 *                         or NULL to disable.
 */
MmResult graphics_window_set_interrupt(MmSurface *window, const char *interrupt_addr);

/**
 * Sets the title of a window.
 *
 * @param  window  The window.
 * @param  title   The new title.
 */
MmResult graphics_window_set_title(MmSurface *window, const char *title);

#endif // #if !defined(MMBASIC_GRAPHICS_H)
