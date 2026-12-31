/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_turtle.c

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

#include <math.h>

#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "cmd_turtle.h"

// TURTLE as version 8 has it: heading 0 is up, RIGHT turns clockwise.

#define TURTLE_MAX_COORD    1000000   // what a position is held to when drawn
#define TURTLE_MAX_ARC      3600      // degrees of one ARC
#define TURTLE_MAX_CURSOR   50
#define TURTLE_SAVE_SIDE    (2 * TURTLE_MAX_CURSOR + 8)
#define TURTLE_STACK        16
#define TURTLE_POINTS       128
#define TURTLE_WIDTH        14        // the picture STAMP draws
#define TURTLE_HEIGHT       19

static struct {
    float x, y, heading;
    bool pen_down;
    MmGraphicsColour pen_colour;
    int pen_width;
    bool fill_enabled;
    MmGraphicsColour fill_colour;
    int fill_pattern;
    bool visible;
    int cursor_size;
    MmGraphicsColour cursor_colour;
    int stack_ptr;
    float stack_x[TURTLE_STACK], stack_y[TURTLE_STACK], stack_heading[TURTLE_STACK];
    bool recording;
    int poly_count;
    int poly_x[TURTLE_POINTS], poly_y[TURTLE_POINTS];
} turtle;

// What the cursor covers, so that it can be taken away again.
static struct {
    bool drawn;
    const uint32_t *pixels;           // of the surface it was drawn on
    MmSurface *surface;
    int x, y, w, h;
    uint32_t save[TURTLE_SAVE_SIDE * TURTLE_SAVE_SIDE];
} cursor;

// 8 x 8 fill patterns, a bit per pixel.
const uint8_t TURTLE_FILL_PATTERNS[TURTLE_PATTERNS][8] = {
    {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, // 0: Solid
    {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55}, // 1: Checkerboard
    {0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88}, // 2: Vertical lines
    {0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00}, // 3: Horizontal lines
    {0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81}, // 4: Diagonal cross
    {0x11, 0x22, 0x44, 0x88, 0x11, 0x22, 0x44, 0x88}, // 5: Diagonal stripes
    {0xC3, 0xC3, 0x3C, 0x3C, 0xC3, 0xC3, 0x3C, 0x3C}, // 6: Crosshatch
    {0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01}, // 7: Diagonal fine
    {0x99, 0x66, 0x99, 0x66, 0x99, 0x66, 0x99, 0x66}, // 8: Dense checkerboard
    {0x92, 0x49, 0x24, 0x92, 0x49, 0x24, 0x92, 0x49}, // 9: Diagonal right medium
    {0x49, 0x92, 0x24, 0x49, 0x92, 0x24, 0x49, 0x92}, // 10: Diagonal left medium
    {0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}, // 11: Vertical lines medium
    {0xFF, 0xFF, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00}, // 12: Horizontal lines medium
    {0xF0, 0xF0, 0xF0, 0xF0, 0x0F, 0x0F, 0x0F, 0x0F}, // 13: Large checkerboard
    {0xAA, 0x00, 0xAA, 0x00, 0xAA, 0x00, 0xAA, 0x00}, // 14: Dotted vertical
    {0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00}, // 15: Horizontal stripes tight
    {0x81, 0x81, 0x81, 0xFF, 0x81, 0x81, 0x81, 0xFF}, // 16: Grid
    {0x88, 0x55, 0x22, 0x55, 0x88, 0x55, 0x22, 0x55}, // 17: Weave pattern
    {0x18, 0x3C, 0x7E, 0xFF, 0xFF, 0x7E, 0x3C, 0x18}, // 18: Diamond
    {0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xFF}, // 19: Gradient diagonal
    {0x01, 0x03, 0x07, 0x0F, 0x1F, 0x3F, 0x7F, 0xFF}, // 20: Gradient diagonal reverse
    {0xFF, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0xFF}, // 21: Border/frame
    {0xC0, 0xC0, 0xC0, 0xC0, 0x03, 0x03, 0x03, 0x03}, // 22: Vertical split
    {0x66, 0x99, 0x99, 0x66, 0x66, 0x99, 0x99, 0x66}, // 23: Woven
    {0x55, 0x00, 0x55, 0x00, 0x55, 0x00, 0x55, 0x00}, // 24: Sparse dots
    {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80}, // 25: Diagonal very fine
    {0x10, 0x38, 0x7C, 0xFE, 0x7C, 0x38, 0x10, 0x00}, // 26: Arrow up
    {0xDB, 0xDB, 0xDB, 0x00, 0xDB, 0xDB, 0xDB, 0x00}, // 27: Dense dots
    {0xE7, 0xC3, 0x81, 0x00, 0x81, 0xC3, 0xE7, 0xFF}, // 28: Chevron
    {0x18, 0x24, 0x42, 0x81, 0x81, 0x42, 0x24, 0x18}, // 29: Diamond hollow
    {0x3C, 0x42, 0x81, 0x81, 0x81, 0x81, 0x42, 0x3C}, // 30: Circle
    {0x7E, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7E}, // 31: Circle filled
};

// STAMP: 0 leaves the pixel, 1 green, 2 mid green, 3 myrtle.
static const char STAMP[TURTLE_HEIGHT][TURTLE_WIDTH + 1] = {
    "00000011000000",
    "00000111100000",
    "00001311310000",
    "00001111110000",
    "00000111100000",
    "01102222220110",
    "11122222222111",
    "11222233222211",
    "10222233222201",
    "00223322332200",
    "00223322332200",
    "00222233222200",
    "00222233222200",
    "00222222222200",
    "01122222222110",
    "01102222220110",
    "01100011000110",
    "00100010000100",
    "00100010000100",
};

// Where a heading leads, rounded as version 8 does it: the radians in single precision.
static double degrees_sin(float degrees) {
    const float radians = degrees * M_PI / 180.0;
    return sin(radians);
}

static double degrees_cos(float degrees) {
    const float radians = degrees * M_PI / 180.0;
    return cos(radians);
}

static float normalise_heading(MMFLOAT heading) {
    MMFLOAT h = fmod(heading, 360.0);
    if (h < 0) h += 360.0;
    const float result = (float) h;
    return (result >= 0 && result < 360.0f) ? result : 0.0f;
}

/** A position as a pixel coordinate, however far away it is. */
static int to_pixel(float v) {
    if (!(v > -TURTLE_MAX_COORD)) return -TURTLE_MAX_COORD;
    if (v > TURTLE_MAX_COORD) return TURTLE_MAX_COORD;
    return (int) v;
}

/** Shortens a line to the part near any surface, false if there is none. */
static bool clip_line(int *x1, int *y1, int *x2, int *y2) {
    const int lo = -10000, hi = 20000;
    if (*x1 >= lo && *x1 <= hi && *y1 >= lo && *y1 <= hi
            && *x2 >= lo && *x2 <= hi && *y2 >= lo && *y2 <= hi) return true;
    const double x = *x1, y = *y1, dx = (double) *x2 - x, dy = (double) *y2 - y;
    const double p[4] = { -dx, dx, -dy, dy };
    const double q[4] = { x - lo, hi - x, y - lo, hi - y };
    double t0 = 0, t1 = 1;
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0) {
            if (q[i] < 0) return false;
        } else {
            const double r = q[i] / p[i];
            if (p[i] < 0) {
                if (r > t0) t0 = r;
            } else if (r < t1) {
                t1 = r;
            }
        }
    }
    if (t0 > t1) return false;
    *x1 = (int) lround(x + t0 * dx);
    *y1 = (int) lround(y + t0 * dy);
    *x2 = (int) lround(x + t1 * dx);
    *y2 = (int) lround(y + t1 * dy);
    return true;
}

/**
 * A line as the PicoMite's DrawLine has it: a positive width grows from the line
 * to the right or downwards if it is level or upright, a negative one is centred.
 */
static void line(int x1, int y1, int x2, int y2, int w, MmGraphicsColour colour) {
    MmSurface *s = graphics_current;
    if (!clip_line(&x1, &y1, &x2, &y2)) return;
    if (w > 0 && y1 == y2) {
        ON_FAILURE_ERROR(graphics_draw_rectangle(s, x1, y1, x2, y2 + w - 1, colour));
    } else if (w > 0 && x1 == x2) {
        ON_FAILURE_ERROR(graphics_draw_rectangle(s, x1, y1, x2 + w - 1, y2, colour));
    } else if (w == 1 || w == -1) {
        ON_FAILURE_ERROR(graphics_draw_line(s, x1, y1, x2, y2, 1, colour));
    } else {
        const float dx = x2 - x1, dy = y2 - y1;
        const float length = sqrtf(dx * dx + dy * dy);
        if (length == 0) return;
        const float nx = dx / length, ny = dy / length;
        const float start = w < 0 ? w / 2.0f : 0.0f;
        const float end = w < 0 ? -w / 2.0f : w;
        for (int i = 0; i <= length; ++i) {
            for (float j = start; j <= end; j += 0.25f) {
                graphics_draw_pixel(s, (int) roundf(x1 + i * nx - j * ny),
                                    (int) roundf(y1 + i * ny + j * nx), colour);
            }
        }
    }
}

/** A line of the pen, centred on the way it goes. */
static void pen_line(int x1, int y1, int x2, int y2) {
    line(x1, y1, x2, y2, -turtle.pen_width, turtle.pen_colour);
}

static void circle(int x, int y, int radius, int width, MmGraphicsColour colour,
                   MmGraphicsColour fill) {
    ON_FAILURE_ERROR(graphics_draw_circle(graphics_current, x, y, radius, width, colour, fill, 1.0));
}

static void pattern_span(int x1, int x2, int y, MmGraphicsColour colour, int pattern) {
    if (x1 < 0) x1 = 0;
    if (x2 >= graphics_current->width) x2 = graphics_current->width - 1;
    const uint8_t row = TURTLE_FILL_PATTERNS[pattern][y & 7];
    for (int x = x1; x <= x2; ++x) {
        if (row & (1 << (x & 7))) graphics_draw_pixel(graphics_current, x, y, colour);
    }
}

/** Fills a polygon, solid for pattern 0. */
static void fill_polygon(const int *x, const int *y, int count, MmGraphicsColour colour,
                         int pattern) {
    int min_y = y[0], max_y = y[0];
    for (int i = 1; i < count; ++i) {
        if (y[i] < min_y) min_y = y[i];
        if (y[i] > max_y) max_y = y[i];
    }
    if (min_y < 0) min_y = 0;
    if (max_y >= graphics_current->height) max_y = graphics_current->height - 1;

    for (int scan = min_y; scan <= max_y; ++scan) {
        int at[TURTLE_POINTS];
        int n = 0;
        for (int i = 0; i < count; ++i) {
            const int next = (i + 1) % count;
            if ((y[i] <= scan && y[next] > scan) || (y[next] <= scan && y[i] > scan)) {
                const int v = x[i] + (int) ((int64_t) (scan - y[i]) * (x[next] - x[i])
                                            / (y[next] - y[i]));
                int j = n++;
                for (; j > 0 && at[j - 1] > v; --j) at[j] = at[j - 1];
                at[j] = v;
            }
        }
        for (int i = 0; i < n - 1; i += 2) {
            if (pattern) {
                pattern_span(at[i], at[i + 1], scan, colour, pattern);
            } else {
                line(at[i], scan, at[i + 1], scan, 1, colour);
            }
        }
    }
}

/** The fill pattern for shapes of straight sides, which have the first eight. */
static int polygon_pattern(void) {
    return turtle.fill_pattern < 8 ? turtle.fill_pattern : 0;
}

// The cursor.

static void cursor_hide(void) {
    GRAPHICS_NEED_SURFACE();
    if (!cursor.drawn) return;
    cursor.drawn = false;
    MmSurface *s = cursor.surface;
    if (s->type == kGraphicsNone || s->pixels != cursor.pixels) return;  // it is gone
    for (int j = 0, i = 0; j < cursor.h; ++j) {
        for (int k = 0; k < cursor.w; ++k, ++i) {
            graphics_draw_pixel(s, cursor.x + k, cursor.y + j, cursor.save[i]);
        }
    }
}

static void cursor_show(void) {
    if (!turtle.visible || cursor.drawn || !graphics_current) return;
    MmSurface *s = graphics_current;
    const int cx = to_pixel(turtle.x), cy = to_pixel(turtle.y);
    const float size = turtle.cursor_size;
    int px[3], py[3];
    for (int i = 0; i < 3; ++i) {
        const float angle = turtle.heading + (i == 0 ? 0 : (i == 1 ? 150 : -150));
        const double length = i == 0 ? size : size * 0.6;
        px[i] = cx + (int) (length * degrees_sin(angle));
        py[i] = cy - (int) (length * degrees_cos(angle));
    }

    int x1 = px[0], x2 = px[0], y1 = py[0], y2 = py[0];
    for (int i = 1; i < 3; ++i) {
        if (px[i] < x1) x1 = px[i];
        if (px[i] > x2) x2 = px[i];
        if (py[i] < y1) y1 = py[i];
        if (py[i] > y2) y2 = py[i];
    }
    x1 = x1 - 2 < 0 ? 0 : x1 - 2;
    y1 = y1 - 2 < 0 ? 0 : y1 - 2;
    x2 = x2 + 2 >= s->width ? s->width - 1 : x2 + 2;
    y2 = y2 + 2 >= s->height ? s->height - 1 : y2 + 2;
    if (x1 > x2 || y1 > y2) return;  // off the surface

    cursor.surface = s;
    cursor.pixels = s->pixels;
    cursor.x = x1;
    cursor.y = y1;
    cursor.w = x2 - x1 + 1;
    cursor.h = y2 - y1 + 1;
    for (int y = y1, i = 0; y <= y2; ++y) {
        for (int x = x1; x <= x2; ++x, ++i) {
            MmGraphicsColour colour = 0;
            ON_FAILURE_ERROR(graphics_get_pixel(s, x, y, &colour));
            cursor.save[i] = (uint32_t) colour;
        }
    }
    for (int i = 0; i < 3; ++i) {
        line(px[i], py[i], px[(i + 1) % 3], py[(i + 1) % 3], 1, turtle.cursor_colour);
    }
    cursor.drawn = true;
}

// Moving.

static void record(void) {
    if (turtle.recording && turtle.poly_count < TURTLE_POINTS - 1) {
        turtle.poly_x[turtle.poly_count] = to_pixel(turtle.x);
        turtle.poly_y[turtle.poly_count] = to_pixel(turtle.y);
        turtle.poly_count++;
    }
}

static void move_to(float x, float y) {
    const float old_x = turtle.x, old_y = turtle.y;
    turtle.x = x;
    turtle.y = y;
    if (turtle.pen_down) pen_line(to_pixel(old_x), to_pixel(old_y), to_pixel(x), to_pixel(y));
    record();
}

static void forward(float distance) {
    if (fabsf(distance) < 0.001f) return;
    move_to(turtle.x + distance * degrees_sin(turtle.heading),
            turtle.y - distance * degrees_cos(turtle.heading));
}

static void arc(float radius, MMFLOAT angle) {
    if (!(fabs(angle) <= TURTLE_MAX_ARC)) {
        error_throw_ex(kError, "Angle is out of range, maximum is %", TURTLE_MAX_ARC);
    }
    int segments = (int) (fabs(angle) / 5.0) + 1;
    if (segments < 4) segments = 4;
    const float step = angle / segments;
    // fixed in CMM2 8.00.00RC7 76a3e1c: forwards both ways, a positive angle to the right
    const float distance = 2.0 * radius * sin((fabs(step) * M_PI / 180.0) / 2.0);
    for (int i = 0; i < segments; ++i) {
        forward(distance);
        turtle.heading = normalise_heading(turtle.heading + step);
    }
}

/** A cubic curve, its points given as distance and angle from the turtle. */
static void bezier(const float *distance, const float *angle) {
    float x[4], y[4];
    x[0] = turtle.x;
    y[0] = turtle.y;
    for (int i = 0; i < 3; ++i) {
        x[i + 1] = x[0] + distance[i] * degrees_sin(turtle.heading + angle[i]);
        y[i + 1] = y[0] - distance[i] * degrees_cos(turtle.heading + angle[i]);
    }

    const int segments = 20;
    float previous_x = x[0], previous_y = y[0];
    for (int i = 1; i <= segments; ++i) {
        const float t = (float) i / segments, u = 1.0f - t;
        const float next_x = u * u * u * x[0] + 3 * u * u * t * x[1] + 3 * u * t * t * x[2]
                             + t * t * t * x[3];
        const float next_y = u * u * u * y[0] + 3 * u * u * t * y[1] + 3 * u * t * t * y[2]
                             + t * t * t * y[3];
        if (turtle.pen_down) {
            pen_line(to_pixel(previous_x), to_pixel(previous_y), to_pixel(next_x),
                     to_pixel(next_y));
        }
        previous_x = next_x;
        previous_y = next_y;
    }
    turtle.x = x[3];
    turtle.y = y[3];
    turtle.heading = normalise_heading(turtle.heading + angle[2]);
}

// Shapes.

/** A pie slice; its angles are counted from the heading, 0 to the right, anticlockwise. */
static void wedge(float radius, MMFLOAT start, MMFLOAT end) {
    const int cx = to_pixel(turtle.x), cy = to_pixel(turtle.y);
    int x[TURTLE_POINTS], y[TURTLE_POINTS];
    x[0] = cx;
    y[0] = cy;
    int count = 1;

    const MMFLOAT steps = fabs(end - start) / 5.0;
    const int segments = steps < TURTLE_POINTS - 3 ? (int) steps + 1 : TURTLE_POINTS - 2;
    const float from = turtle.heading + start, to = turtle.heading + end;
    for (int i = 0; i <= segments; ++i) {
        const float a = from + (to - from) * i / segments;
        x[count] = cx + to_pixel(radius * degrees_cos(a));
        y[count] = cy - to_pixel(radius * degrees_sin(a));
        ++count;
    }

    if (turtle.fill_enabled) fill_polygon(x, y, count, turtle.fill_colour, 0);
    if (turtle.pen_down) {
        for (int i = 1; i < count - 1; ++i) pen_line(x[i], y[i], x[i + 1], y[i + 1]);
        line(cx, cy, x[1], y[1], turtle.pen_width, turtle.pen_colour);
        pen_line(cx, cy, x[count - 1], y[count - 1]);
    }
}

/** A rectangle round the turtle, turned to its heading. */
static void turned_rectangle(int width, int height) {
    const float wx = width / 2.0f * degrees_sin(turtle.heading);
    const float wy = width / 2.0f * degrees_cos(turtle.heading);
    const float hx = height / 2.0f * degrees_sin(turtle.heading + 90);
    const float hy = height / 2.0f * degrees_cos(turtle.heading + 90);
    const float cx[4] = { -wx - hx, wx - hx, wx + hx, -wx + hx };
    const float cy[4] = { wy + hy, -wy + hy, -wy - hy, wy - hy };
    int x[4], y[4];
    for (int i = 0; i < 4; ++i) {
        x[i] = to_pixel(turtle.x + cx[i] + 0.5f);
        y[i] = to_pixel(turtle.y + cy[i] + 0.5f);
    }

    if (turtle.fill_enabled) fill_polygon(x, y, 4, turtle.fill_colour, polygon_pattern());
    if (turtle.pen_down) {
        for (int i = 0; i < 4; ++i) {
            line(x[i], y[i], x[(i + 1) % 4], y[(i + 1) % 4], turtle.pen_width, turtle.pen_colour);
        }
    }
}

/** A level rectangle round the turtle. */
static void level_rectangle(int w, int h) {
    const int x = to_pixel(turtle.x) - w / 2, y = to_pixel(turtle.y) - h / 2;
    const int x1 = x + w - 1, y1 = y + h - 1;
    if (turtle.fill_enabled) {
        const int pattern = polygon_pattern();
        if (pattern) {
            for (int row = y < 0 ? 0 : y; row <= y1 && row < graphics_current->height; ++row) {
                pattern_span(x, x1, row, turtle.fill_colour, pattern);
            }
        } else {
            ON_FAILURE_ERROR(graphics_draw_rectangle(graphics_current, x, y, x1, y1,
                                                     turtle.fill_colour));
        }
    }
    if (turtle.pen_down) {
        line(x, y, x1, y, 1, turtle.pen_colour);
        line(x, y1, x1, y1, 1, turtle.pen_colour);
        line(x, y, x, y1, 1, turtle.pen_colour);
        line(x1, y, x1, y1, 1, turtle.pen_colour);
    }
}

static void filled_circle(int radius) {
    const int cx = to_pixel(turtle.x), cy = to_pixel(turtle.y);
    if (turtle.fill_enabled) {
        const int pattern = turtle.fill_pattern < TURTLE_PATTERNS ? turtle.fill_pattern : 0;
        if (pattern) {
            for (int dy = -radius; dy <= radius; ++dy) {
                const int dx = (int) sqrt((double) radius * radius - (double) dy * dy);
                pattern_span(cx - dx, cx + dx, cy + dy, turtle.fill_colour, pattern);
            }
        } else {
            circle(cx, cy, radius, 0, turtle.fill_colour, turtle.fill_colour);
        }
    }
    if (turtle.pen_down) circle(cx, cy, radius, 1, turtle.pen_colour, -1);
}

/** The picture of a turtle, turned to the quarter nearest the heading. */
static void stamp(void) {
    const float h = turtle.heading;
    const int quarter = (h > 45 && h <= 135) ? 1
            : (h > 135 && h <= 225) ? 2
            : (h > 225 && h <= 315) ? 3 : 0;
    const int w = (quarter & 1) ? TURTLE_HEIGHT : TURTLE_WIDTH;
    const int rows = (quarter & 1) ? TURTLE_WIDTH : TURTLE_HEIGHT;
    const int x0 = to_pixel(turtle.x) - w / 2, y0 = to_pixel(turtle.y) - rows / 2;
    static const MmGraphicsColour colours[] = {
        RGB_GREEN, RGB(0, 128, 0, 0xFF), RGB(0, 64, 0, 0xFF)
    };
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < w; ++i) {
            const int column = quarter == 0 ? i
                    : quarter == 1 ? j
                    : quarter == 2 ? TURTLE_WIDTH - 1 - i : TURTLE_WIDTH - 1 - j;
            const int row = quarter == 0 ? j
                    : quarter == 1 ? TURTLE_HEIGHT - 1 - i
                    : quarter == 2 ? TURTLE_HEIGHT - 1 - j : i;
            const char c = STAMP[row][column];
            if (c != '0') graphics_draw_pixel(graphics_current, x0 + i, y0 + j, colours[c - '1']);
        }
    }
}

static void reset(bool show, bool clear) {
    cursor_hide();
    if (clear) ON_FAILURE_ERROR(graphics_cls(graphics_current, RGB_BLACK));
    turtle.x = graphics_current->width / 2;
    turtle.y = graphics_current->height / 2;
    turtle.heading = 0;
    turtle.pen_down = true;
    turtle.pen_colour = RGB_WHITE;
    turtle.pen_width = 1;
    turtle.fill_enabled = false;
    turtle.fill_colour = RGB_WHITE;
    turtle.fill_pattern = 0;
    turtle.visible = show;
    turtle.cursor_size = 10;
    turtle.cursor_colour = RGB_GREEN;
    turtle.stack_ptr = 0;
    turtle.recording = false;
    turtle.poly_count = 0;
}

/** What follows the first of these words the command line starts with, else NULL. */
static const char *keyword(const char *words) {
    char word[32];
    while (*words) {
        const size_t n = strcspn(words, "|");
        memcpy(word, words, n);
        word[n] = '\0';
        const char *p = parse_check_string(cmdline, word);
        if (p) return p;
        words += n + (words[n] == '|');
    }
    return NULL;
}

/** The arguments of a form that takes exactly n numbers. */
static void numbers(const char *p, int n, MMFLOAT *out) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc != 2 * n - 1) ERROR_ARGUMENT_COUNT;
    for (int i = 0; i < n; ++i) out[i] = getnumber(argv[2 * i]);
}

/** A form without anything after its word. */
static void no_argument(const char *p) {
    if (!parse_is_end(p)) ERROR_SYNTAX;
}

static MmGraphicsColour colour_argument(const char *p) {
    return graphics_get_colour(p, RGB_BLACK);
}

/**
 * TURTLE command [arguments]
 *   - the commands of version 8, see docs/graphics.md.
 */
void cmd_turtle(void) {
    if (!graphics_current) error_throw(kGraphicsInvalidWriteSurface);
    if (!mmb_turtle_started) {
        // The CMM2 sets the turtle up with RUN, before the program draws anything.
        cursor.drawn = false;
        reset(false, mmb_options.simulate != kSimulateCmm2);
        mmb_turtle_started = true;
    }

    const char *p;
    MMFLOAT v[6];
    if ((p = keyword("FORWARD|FD"))) {
        const float distance = getnumber(p);
        cursor_hide();
        forward(distance);
    } else if ((p = keyword("BACK|BACKWARD|BK"))) {
        const float distance = getnumber(p);
        cursor_hide();
        forward(-distance);
    } else if ((p = keyword("RIGHT|TURN RIGHT|RT"))) {
        const MMFLOAT angle = parse_is_end(p) ? 90 : getnumber(p);
        cursor_hide();
        turtle.heading = normalise_heading(turtle.heading + angle);
    } else if ((p = keyword("LEFT|TURN LEFT|LT"))) {
        const MMFLOAT angle = parse_is_end(p) ? 90 : getnumber(p);
        cursor_hide();
        turtle.heading = normalise_heading(turtle.heading - angle);
    } else if ((p = keyword("PEN UP|PENUP|PU"))) {
        no_argument(p);
        turtle.pen_down = false;
    } else if ((p = keyword("PEN DOWN|PENDOWN|PD"))) {
        no_argument(p);
        turtle.pen_down = true;
    } else if ((p = keyword("PEN COLOUR|PEN COLOR|PENCOLOR|PENCOLOUR|PC"))) {
        turtle.pen_colour = colour_argument(p);
    } else if ((p = keyword("PEN WIDTH|PENWIDTH|PW"))) {
        turtle.pen_width = getint(p, 1, 50);
    } else if ((p = keyword("SET XY|SETXY|MOVE"))) {
        numbers(p, 2, v);
        cursor_hide();
        move_to(v[0], v[1]);
    } else if ((p = keyword("SET X|SETX"))) {
        const float x = getnumber(p);
        cursor_hide();
        move_to(x, turtle.y);
    } else if ((p = keyword("SET Y|SETY"))) {
        const float y = getnumber(p);
        cursor_hide();
        move_to(turtle.x, y);
    } else if ((p = keyword("SET HEADING|HEADING|SETHEADING|SETH"))) {
        const MMFLOAT heading = getnumber(p);
        cursor_hide();
        turtle.heading = normalise_heading(heading);
    } else if ((p = keyword("HOME"))) {
        no_argument(p);
        cursor_hide();
        move_to(graphics_current->width / 2, graphics_current->height / 2);
    } else if ((p = keyword("RESET"))) {
        reset(parse_is_end(p) ? false : getint(p, 0, 1), true);
    } else if ((p = keyword("ARCL|ARCLEFT|ARC LEFT"))) {
        numbers(p, 2, v);
        cursor_hide();
        arc(v[0], -v[1]);
    } else if ((p = keyword("ARCR|ARCRIGHT|ARC RIGHT"))) {
        numbers(p, 2, v);
        cursor_hide();
        arc(v[0], v[1]);
    } else if ((p = keyword("ARC"))) {  // after ARC LEFT and ARC RIGHT, which it would take
        numbers(p, 2, v);
        cursor_hide();
        arc(v[0], v[1]);
    } else if ((p = keyword("BEZIER"))) {
        numbers(p, 6, v);
        const float distance[3] = { v[0], v[2], v[4] };
        const float angle[3] = { v[1], v[3], v[5] };
        cursor_hide();
        bezier(distance, angle);
    } else if ((p = keyword("CIRCLE"))) {
        const int radius = getint(p, 2, graphics_current->width / 2);
        cursor_hide();
        circle(to_pixel(turtle.x), to_pixel(turtle.y), radius, 1, turtle.pen_colour, -1);
    } else if ((p = keyword("DOT"))) {
        const int size = parse_is_end(p) ? 5 : getint(p, 1, graphics_current->width / 2);
        cursor_hide();
        circle(to_pixel(turtle.x), to_pixel(turtle.y), size, 0, turtle.pen_colour,
               turtle.pen_colour);
    } else if ((p = keyword("FCIRCLE"))) {
        const int radius = getint(p, 2, graphics_current->width / 2);
        cursor_hide();
        filled_circle(radius);
    } else if ((p = keyword("FRECTANGLE|FRECT|ARECTANGLE|ARECT"))) {
        const bool turned = keyword("ARECTANGLE|ARECT") != NULL;
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) ERROR_ARGUMENT_COUNT;
        const int height = graphics_current->height;
        const int w = getint(argv[0], 1, graphics_current->width);
        const int h = getint(argv[2], 1, height);
        cursor_hide();
        if (turned) {
            turned_rectangle(w, h);
        } else {
            level_rectangle(w, h);
        }
    } else if ((p = keyword("WEDGE"))) {
        numbers(p, 3, v);
        cursor_hide();
        wedge(v[0], v[1], v[2]);
    } else if ((p = keyword("FILL COLOUR|FILL COLOR|FILLCOLOR|FILLCOLOUR|FC"))) {
        turtle.fill_colour = colour_argument(p);
        turtle.fill_enabled = true;
    } else if ((p = keyword("FILL PATTERN|FILLPATTERN|FP"))) {
        turtle.fill_pattern = getint(p, 0, TURTLE_PATTERNS);
    } else if ((p = keyword("NOFILL|NO FILL"))) {
        no_argument(p);
        turtle.fill_enabled = false;
    } else if ((p = keyword("BEGIN FILL|BEGIN_FILL|BF"))) {
        no_argument(p);
        turtle.poly_count = 0;
        turtle.recording = true;
        record();
    } else if ((p = keyword("END FILL|END_FILL|EF"))) {
        no_argument(p);
        cursor_hide();
        turtle.recording = false;
        if (turtle.poly_count > 2) {
            const int n = turtle.poly_count;
            fill_polygon(turtle.poly_x, turtle.poly_y, n, turtle.fill_colour, polygon_pattern());
            if (turtle.pen_down) {
                for (int i = 0; i < n; ++i) {
                    pen_line(turtle.poly_x[i], turtle.poly_y[i], turtle.poly_x[(i + 1) % n],
                             turtle.poly_y[(i + 1) % n]);
                }
            }
        }
        turtle.poly_count = 0;
    } else if ((p = keyword("PUSH"))) {
        no_argument(p);
        if (turtle.stack_ptr < TURTLE_STACK) {
            turtle.stack_x[turtle.stack_ptr] = turtle.x;
            turtle.stack_y[turtle.stack_ptr] = turtle.y;
            turtle.stack_heading[turtle.stack_ptr] = turtle.heading;
            turtle.stack_ptr++;
        }
    } else if ((p = keyword("POP"))) {
        no_argument(p);
        if (turtle.stack_ptr > 0) {
            turtle.stack_ptr--;
            cursor_hide();
            move_to(turtle.stack_x[turtle.stack_ptr], turtle.stack_y[turtle.stack_ptr]);
            turtle.heading = turtle.stack_heading[turtle.stack_ptr];
        }
    } else if ((p = keyword("SHOW TURTLE|SHOWTURTLE|ST"))) {
        no_argument(p);
        turtle.visible = true;
    } else if ((p = keyword("HIDE TURTLE|HIDETURTLE|HT"))) {
        no_argument(p);
        cursor_hide();
        turtle.visible = false;
    } else if ((p = keyword("CURSOR SIZE|CURSORSIZE|CS"))) {
        const int size = getint(p, 5, TURTLE_MAX_CURSOR);
        cursor_hide();
        turtle.cursor_size = size;
    } else if ((p = keyword("CURSOR COLOUR|CURSOR COLOR|CURSORCOLOR|CURSORCOLOUR|CC"))) {
        const MmGraphicsColour colour = colour_argument(p);
        cursor_hide();
        turtle.cursor_colour = colour;
    } else if ((p = keyword("STAMP"))) {
        no_argument(p);
        cursor_hide();
        stamp();
    } else {
        ERROR_SYNTAX;
    }
    cursor_show();
}
