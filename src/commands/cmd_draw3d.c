/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_draw3d.c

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

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../common/console.h"
#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "cmd_draw3d.h"

// DRAW3D as in version 8 (Draw3D.c of the PicoMite, the 3D engine of the CMM2).
// The limits are the larger of the two.
#define MAX_OBJECTS   128
#define MAX_CAMERAS   6
#define MAX_VERTICES  128      // of one face
#define MAX_ELEMENTS  65535    // vertices, faces
#define COORD_LIMIT   16000    // a projected point, so that int arithmetic holds
#define NO_FILL       -1
#define NOT_DRAWN     32767    // xmin of an object that is not on the screen
// Version 8 allows 0.0005 in 1/distance, which from about 500 on is more than a whole box is deep.
#define DEPTH_TOLERANCE 0.99f

#define FLAG_HIDE    1
#define FLAG_RED     2
#define FLAG_INVERT  4
#define FLAG_LIGHT   8

typedef struct { float w, x, y, z, m; } Quaternion;  // m: the length of (x, y, z)
typedef struct { float x, y, z; } Vector;
typedef struct { float depth; int face; } Depth;

typedef struct {
    int camera;
    float x, y, ct;  // on the surface; ct the distance along the view
} Point;

typedef struct {
    int nv, nf, total, vmax, camera;
    Quaternion *vertices, *rotated, *centroids, *rotated_centroids;
    int *facecount, *facestart, *face_vertex;
    MmGraphicsColour *fill, *line;
    uint8_t *flags;
    Vector *normals;
    float *dots;
    Depth *order;
    float distance, ambient;
    Vector light, current;
    int xmin, xmax, ymin, ymax;
    int nonormals, depthmode;
} Object;

typedef struct {
    bool defined;
    float viewplane, x, y, panx, pany;
} Camera;

static Object *objects[MAX_OBJECTS + 1];
static Camera cameras[MAX_CAMERAS + 1];

static void draw3d_free(int n) {
    Object *o = objects[n];
    if (!o) return;
    void *blocks[] = { o->vertices, o->rotated, o->centroids, o->rotated_centroids, o->facecount,
                       o->facestart, o->face_vertex, o->fill, o->line, o->flags, o->normals,
                       o->dots, o->order, o };
    for (size_t i = 0; i < sizeof(blocks) / sizeof(blocks[0]); i++) free(blocks[i]);
    objects[n] = NULL;
}

void draw3d_reset(void) {
    for (int n = 1; n <= MAX_OBJECTS; n++) draw3d_free(n);
    memset(cameras, 0, sizeof(cameras));
}

static MmSurface *draw3d_surface(void) {
    if (!graphics_current || graphics_current->type == kGraphicsNone) {
        error_throw(kGraphicsInvalidWriteSurface);
    }
    return graphics_current;
}

/** An object, asked for after the last argument: a FUNCTION in one can have closed it. */
static Object *draw3d_object(int n) {
    if (!objects[n]) error_throw_ex(kError, "Object % does not exist", n);
    return objects[n];
}

static int draw3d_number(const char *p) {
    const int n = getint(p, 1, MAX_OBJECTS);
    (void) draw3d_object(n);
    return n;
}

static void draw3d_multiply(const Quaternion *a, const Quaternion *b, Quaternion *out) {
    out->w = a->w * b->w - a->x * b->x - a->y * b->y - a->z * b->z;
    out->x = a->w * b->x + a->x * b->w + a->y * b->z - a->z * b->y;
    out->y = a->w * b->y - a->x * b->z + a->y * b->w + a->z * b->x;
    out->z = a->w * b->z + a->x * b->y - a->y * b->x + a->z * b->w;
    out->m = a->m * b->m;
}

static void draw3d_rotate(const Quaternion *in, const Quaternion *q, Quaternion *out) {
    Quaternion temp;
    const Quaternion inverse = { q->w, -q->x, -q->y, -q->z, q->m };
    draw3d_multiply(q, in, &temp);
    draw3d_multiply(&temp, &inverse, out);
}

/** A point as a direction and a length. */
static Quaternion draw3d_point(float x, float y, float z) {
    const float m = sqrtf(x * x + y * y + z * z);
    if (m == 0.0f) return (Quaternion) { 0, 0, 0, 0, 1 };
    return (Quaternion) { 0, x / m, y / m, z / m, m };
}

static Vector draw3d_vertex(const Object *o, int index, Vector at) {
    const Quaternion *q = &o->rotated[o->face_vertex[index]];
    return (Vector) { q->x * q->m + at.x, q->y * q->m + at.y, q->z * q->m + at.z };
}

static void draw3d_normalise(Vector *v) {
    const float n = sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
    if (n == 0.0f) return;
    v->x /= n;
    v->y /= n;
    v->z /= n;
}

static float draw3d_dot(Vector a, Vector b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static float draw3d_distance(float x, float y, float z, const Camera *camera) {
    x -= camera->x;
    y -= camera->y;
    return sqrtf(x * x + y * y + z * z);
}

/** Furthest first; faces at one distance stay in their order. */
static int draw3d_compare(const void *a, const void *b) {
    const Depth *x = a, *y = b;
    if (x->depth != y->depth) return x->depth > y->depth ? -1 : 1;
    return x->face - y->face;
}

/** The normals, the dot products and the order the faces are drawn in. */
static void draw3d_prepare(Object *o, Vector at, int depthmode) {
    const Camera *camera = &cameras[o->camera];
    o->distance = 0;
    for (int f = 0; f < o->nf; f++) {
        const int vp = o->facestart[f];
        const Vector p1 = draw3d_vertex(o, vp + 1, at);
        const Vector p2 = draw3d_vertex(o, vp + 2, at);
        const Vector p3 = draw3d_vertex(o, vp, at);
        const Vector u = { p2.x - p1.x, p2.y - p1.y, p2.z - p1.z };
        const Vector v = { p3.x - p1.x, p3.y - p1.y, p3.z - p1.z };
        Vector *normal = &o->normals[f];
        *normal = (Vector) { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
        draw3d_normalise(normal);
        Vector ray = { p1.x - camera->x, p1.y - camera->y, p1.z };
        draw3d_normalise(&ray);
        o->dots[f] = draw3d_dot(ray, *normal);

        float depth = 0;
        if (depthmode == 0) {
            const Quaternion *c = &o->rotated_centroids[f];
            depth = draw3d_distance(c->x * c->m + at.x, c->y * c->m + at.y, c->z * c->m + at.z,
                                    camera);
        } else {
            for (int i = 0; i < o->facecount[f]; i++) {
                const Vector p = draw3d_vertex(o, vp + i, at);
                depth = fmaxf(depth, draw3d_distance(p.x, p.y, p.z, camera));
            }
        }
        o->order[f] = (Depth) { depth, f };
        o->distance += depth;
    }
    o->distance /= o->nf;
    qsort(o->order, o->nf, sizeof(Depth), draw3d_compare);
}

static float draw3d_clamp(float f) {
    return f > COORD_LIMIT ? COORD_LIMIT : f < -COORD_LIMIT ? -COORD_LIMIT : f;
}

/** Where a vertex of a face is on the surface. */
static Point draw3d_project(const Object *o, int index, Vector at, const MmSurface *s) {
    const Camera *camera = &cameras[o->camera];
    const Vector p = draw3d_vertex(o, index, at);
    const float dx = p.x - camera->x;
    const float dy = p.y - camera->y;
    float ct = p.z;
    if (ct > -0.0005f && ct < 0.0005f) ct = ct < 0.0f ? -0.0005f : 0.0005f;
    const float t = -(p.z - camera->viewplane) / ct;

    Point point;
    point.camera = o->camera;
    point.x = draw3d_clamp(p.x + roundf(dx * t) + (s->width >> 1) - camera->x - camera->panx);
    const float y = roundf(p.y + dy * t);
    // Under OPTION Y_AXIS UP a y counts from the bottom, so the picture stays where it was.
    point.y = draw3d_clamp(graphics_y_up
                           ? y + (s->height >> 1) - camera->y - camera->pany
                           : s->height - y - 1 - (s->height >> 1) + camera->y + camera->pany);
    point.x = truncf(point.x);
    point.y = truncf(point.y);
    point.ct = fmaxf(ct, 0.0005f);
    return point;
}

// The depth buffer of the hidden line mode: 1/distance of the nearest face at each pixel.
typedef struct {
    float *depth;
    int minx, miny, maxx, maxy;
} ZBuffer;

static void draw3d_fill_depth(ZBuffer *z, const Point *a, const Point *b, const Point *c) {
    const int x0 = a->x, y0 = a->y, x1 = b->x, y1 = b->y, x2 = c->x, y2 = c->y;
    const int64_t den = (int64_t) (y1 - y2) * (x0 - x2) + (int64_t) (x2 - x1) * (y0 - y2);
    if (den == 0) return;

    const int minx = max(min(min(x0, x1), x2), z->minx);
    const int maxx = min(max(max(x0, x1), x2), z->maxx);
    const int miny = max(min(min(y0, y1), y2), z->miny);
    const int maxy = min(max(max(y0, y1), y2), z->maxy);
    const int width = z->maxx - z->minx + 1;
    const int sign = den > 0 ? 1 : -1;

    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            const int64_t e0 = (int64_t) (y1 - y2) * (x - x2) + (int64_t) (x2 - x1) * (y - y2);
            const int64_t e1 = (int64_t) (y2 - y0) * (x - x2) + (int64_t) (x0 - x2) * (y - y2);
            const int64_t e2 = den - e0 - e1;
            if (e0 * sign < 0 || e1 * sign < 0 || e2 * sign < 0) continue;
            const float iz = (e0 / a->ct + e1 / b->ct + e2 / c->ct) / den;
            float *cell = &z->depth[(size_t) (y - z->miny) * width + x - z->minx];
            if (iz > *cell) *cell = iz;
        }
    }
}

/** A line of which only the pixels no face is in front of are drawn. */
static void draw3d_edge(MmSurface *s, const ZBuffer *z, const Point *a, const Point *b,
                        MmGraphicsColour colour) {
    int x = a->x, y = a->y;
    const int x1 = b->x, y1 = b->y;
    const int dx = abs(x1 - x), dy = abs(y1 - y);
    const int steps = max(dx, dy);
    const int sx = x < x1 ? 1 : -1;
    const int sy = y < y1 ? 1 : -1;
    const int width = z->maxx - z->minx + 1;
    float iz = 1 / a->ct;
    const float step = steps ? (1 / b->ct - iz) / steps : 0;
    int err = dx - dy;

    for (int i = 0; i <= steps; i++) {
        if (x >= z->minx && x <= z->maxx && y >= z->miny && y <= z->maxy
                && iz >= z->depth[(size_t) (y - z->miny) * width + x - z->minx] * DEPTH_TOLERANCE) {
            graphics_draw_pixel(s, x, y, colour);
        }
        const int e2 = err * 2;
        if (e2 > -dy) {
            err -= dy;
            x += sx;
        }
        if (e2 < dx) {
            err += dx;
            y += sy;
        }
        iz += step;
    }
}

static void draw3d_polygon(MmSurface *s, const Point *points, int n, MmGraphicsColour line,
                           MmGraphicsColour fill) {
    MmResult result = kOk;
    if (fill == NO_FILL) {
        for (int i = 0; SUCCEEDED(result) && i < n; i++) {
            const Point *a = &points[i], *b = &points[(i + 1) % n];
            result = graphics_draw_line(s, a->x, a->y, b->x, b->y, 1, line);
        }
    } else if (n == 3) {
        result = graphics_draw_triangle(s, points[0].x, points[0].y, points[1].x, points[1].y,
                                        points[2].x, points[2].y, line, fill);
    } else {
        float x[MAX_VERTICES + 1], y[MAX_VERTICES + 1];
        for (int i = 0; i <= n; i++) {
            x[i] = points[i % n].x;
            y[i] = points[i % n].y;
        }
        result = graphics_draw_filled_polygon(s, n + 1, x, y, line, fill);
    }
    ON_FAILURE_ERROR(result);
}

/** A colour under the light: each of red, green and blue times the ratio. */
static MmGraphicsColour draw3d_shade(MmGraphicsColour colour, float ratio) {
    MmGraphicsColour out = colour & 0xFF000000;
    for (int shift = 0; shift <= 16; shift += 8) {
        const int c = roundf(((colour >> shift) & 0xFF) * ratio);
        out |= (MmGraphicsColour) min(c, 255) << shift;
    }
    return out;
}

static void draw3d_box_add(Object *o, const Point *p) {
    o->xmin = min(o->xmin, (int) p->x);
    o->xmax = max(o->xmax, (int) p->x);
    o->ymin = min(o->ymin, (int) p->y);
    o->ymax = max(o->ymax, (int) p->y);
}

static void draw3d_box_clear(Object *o) {
    o->xmin = o->ymin = NOT_DRAWN;
    o->xmax = o->ymax = -NOT_DRAWN;
}

/** Blanks where the object was drawn last, if it is on the screen. */
static void draw3d_hide(Object *o) {
    if (o->xmin == NOT_DRAWN) return;
    MmSurface *s = draw3d_surface();
    ON_FAILURE_ERROR(graphics_draw_rectangle(s, o->xmin, o->ymin, o->xmax, o->ymax, RGB_BLACK));
    draw3d_box_clear(o);
}

static bool draw3d_visible(const Object *o, int f, int nonormals) {
    const float dot = (o->flags[f] & FLAG_INVERT) ? -o->dots[f] : o->dots[f];
    return nonormals || dot < 0;
}

/** Fills the depth buffer from the faces that show; false if none is on the surface. */
static bool draw3d_build_depth(Object *o, Vector at, int nonormals, const MmSurface *s,
                               ZBuffer *z) {
    Point points[MAX_VERTICES];
    *z = (ZBuffer) { NULL, s->width, s->height, -1, -1 };
    for (int pass = 0; pass < 2; pass++) {
        for (int f = 0; f < o->nf; f++) {
            if ((o->flags[f] & FLAG_HIDE) || !draw3d_visible(o, f, nonormals)) continue;
            const int n = o->facecount[f];
            for (int i = 0; i < n; i++) points[i] = draw3d_project(o, o->facestart[f] + i, at, s);
            if (pass == 0) {
                for (int i = 0; i < n; i++) {
                    z->minx = min(z->minx, (int) points[i].x);
                    z->maxx = max(z->maxx, (int) points[i].x);
                    z->miny = min(z->miny, (int) points[i].y);
                    z->maxy = max(z->maxy, (int) points[i].y);
                }
            } else {
                for (int i = 1; i < n - 1; i++) {
                    draw3d_fill_depth(z, &points[0], &points[i], &points[i + 1]);
                }
            }
        }
        if (pass == 0) {
            z->minx = max(z->minx, 0);
            z->miny = max(z->miny, 0);
            z->maxx = min(z->maxx, s->width - 1);
            z->maxy = min(z->maxy, s->height - 1);
            if (z->maxx < z->minx || z->maxy < z->miny) return false;
            z->depth = calloc((size_t) (z->maxx - z->minx + 1) * (z->maxy - z->miny + 1),
                              sizeof(float));
            if (!z->depth) error_throw(kOutOfMemory);
        }
    }
    return true;
}

/** @param  clear  SHOW: blanks the last drawing and remembers where this one is. */
static void draw3d_display(Object *o, Vector at, bool clear, int nonormals, int depthmode) {
    MmSurface *s = draw3d_surface();
    if (!cameras[o->camera].defined) error_throw_ex(kError, "Camera position not defined");
    if (clear) draw3d_hide(o);
    draw3d_box_clear(o);
    draw3d_prepare(o, at, depthmode);

    ZBuffer z = { 0 };
    const bool hidden_lines = depthmode == 2 && draw3d_build_depth(o, at, nonormals, s, &z);

    Point points[MAX_VERTICES];
    for (int i = 0; i < o->nf; i++) {
        const int f = o->order[i].face;
        if (!draw3d_visible(o, f, nonormals)) continue;
        const int n = o->facecount[f];
        const int vp = o->facestart[f];
        for (int v = 0; v < n; v++) {
            points[v] = draw3d_project(o, vp + v, at, s);
            if (clear) draw3d_box_add(o, &points[v]);
        }
        const int flags = o->flags[f];
        if (flags & FLAG_HIDE) continue;

        MmGraphicsColour line = o->line[f];
        MmGraphicsColour fill = o->fill[f];
        if (flags & FLAG_RED) fill = RGB_RED;
        if (flags & FLAG_LIGHT) {
            const Vector p = draw3d_vertex(o, vp + 1, at);
            Vector ray = { p.x - o->light.x, p.y - o->light.y, p.z - o->light.z };
            draw3d_normalise(&ray);
            const float ratio = fabsf(draw3d_dot(ray, o->normals[f])) * o->ambient + o->ambient;
            line = draw3d_shade(line, ratio);
            if (fill != NO_FILL) fill = draw3d_shade(fill, ratio);
        }

        if (hidden_lines && fill == NO_FILL) {
            for (int v = 0; v < n; v++) {
                draw3d_edge(s, &z, &points[v], &points[(v + 1) % n], line);
            }
        } else {
            draw3d_polygon(s, points, n, line, fill);
        }
    }
    free(z.depth);

    o->current = at;
    o->nonormals = nonormals;
    o->depthmode = depthmode;
}

/** The elements of an integer array, at least 'need' of them. */
static const MMINTEGER *draw3d_array(char *arg, int argno, int need, int *size) {
    MMFLOAT *floats = NULL;
    MMINTEGER *ints = NULL;
    const int n = parse_number_array(arg, &floats, &ints, argno, 1, NULL, false);
    if (!ints) error_throw_ex(kError, "Argument % must be an integer array", argno);
    if (n < need) error_throw_ex(kError, "Argument % is too small", argno);
    if (size) *size = n;
    return ints;
}

static void *draw3d_alloc(int n, size_t size) {
    void *p = calloc(n, size);
    if (!p) error_throw(kOutOfMemory);
    return p;
}

/** DRAW3D CREATE n, nv, nf, camera, vertex!(), facecount%(), faces%(), colours%()
 *                [, line%()] [, fill%()] */
static void draw3d_create(const char *p) {
    getargs(&p, 19, DELIM_COMMA);
    if (argc < 15) error_throw(kArgumentCount);  // fixed in PicoMite 7523390
    const int n = getint(argv[0], 1, MAX_OBJECTS);
    if (objects[n]) error_throw_ex(kError, "Object already exists");
    const int nv = getint(argv[2], INT32_MIN, MAX_ELEMENTS);
    if (nv < 3) error_throw_ex(kError, "3D object must have a minimum of 3 vertices");
    const int nf = getint(argv[4], INT32_MIN, MAX_ELEMENTS);
    if (nf < 1) error_throw_ex(kError, "3D object must have a minimum of 1 face");
    const int camera = getint(argv[6], 1, MAX_CAMERAS);

    MMFLOAT *vertex = NULL;
    MMINTEGER *unused = NULL;
    DIMTYPE dims[MAXDIM] = { 0 };
    const int size = parse_number_array(argv[8], &vertex, &unused, 5, 2, dims, false);
    if (!vertex || size / 3 < nv || DimUpper(dims[0]) - mmb_options.base + 1 != 3) {
        error_throw_ex(kError, "Vertex array must be (2, n) with n at least the vertex count");
    }

    // All arrays first: a FUNCTION in the index of one can change what is in another.
    int nfaces = 0, ncolours = 0;
    const MMINTEGER *facecount = draw3d_array(argv[10], 6, nf, NULL);
    const MMINTEGER *faces = draw3d_array(argv[12], 7, 0, &nfaces);
    const MMINTEGER *colours = draw3d_array(argv[14], 8, 0, &ncolours);
    const MMINTEGER *line = has_arg(16) ? draw3d_array(argv[16], 9, nf, NULL) : NULL;
    const MMINTEGER *fill = argc == 19 ? draw3d_array(argv[18], 10, nf, NULL) : NULL;
    if (objects[n]) error_throw_ex(kError, "Object already exists");

    // Everything is checked before the object is made, as an error does not come back.
    int total = 0, vmax = 0;
    for (int f = 0; f < nf; f++) {
        const MMINTEGER c = facecount[f];
        const int face = f + mmb_options.base;
        if (c < 3) error_throw_ex(kError, "Vertex count less than 3 for face %", face);
        if (c > MAX_VERTICES) {
            error_throw_ex(kError, "Vertex count more than % for face %", MAX_VERTICES, face);
        }
        total += c;
        vmax = max(vmax, (int) c);
    }
    if (nfaces < total) error_throw_ex(kError, "Argument % is too small", 7);
    for (int i = 0; i < total; i++) {
        if (faces[i] < 0 || faces[i] >= nv) {
            error_throw_ex(kError, "Vertex % does not exist (face/vertex array element %)",
                           (int) faces[i], i + mmb_options.base);
        }
    }
    for (int f = 0; f < nf; f++) {
        const MMINTEGER l = line ? line[f] - mmb_options.base : 0;
        if (line && (l < 0 || l >= ncolours)) {
            error_throw_ex(kError, "Edge colour Index %", (int) l);
        }
        const MMINTEGER c = fill ? fill[f] - mmb_options.base : 0;
        if (fill && (c < 0 || c >= ncolours)) {
            error_throw_ex(kError, "Fill colour Index %", (int) c);
        }
    }

    Object *o = draw3d_alloc(1, sizeof(Object));
    objects[n] = o;
    o->nv = nv;
    o->nf = nf;
    o->total = total;
    o->vmax = vmax;
    o->camera = camera;
    o->vertices = draw3d_alloc(nv, sizeof(Quaternion));
    o->rotated = draw3d_alloc(nv, sizeof(Quaternion));
    o->centroids = draw3d_alloc(nf, sizeof(Quaternion));
    o->rotated_centroids = draw3d_alloc(nf, sizeof(Quaternion));
    o->facecount = draw3d_alloc(nf, sizeof(int));
    o->facestart = draw3d_alloc(nf, sizeof(int));
    o->face_vertex = draw3d_alloc(total, sizeof(int));
    o->fill = draw3d_alloc(nf, sizeof(MmGraphicsColour));
    o->line = draw3d_alloc(nf, sizeof(MmGraphicsColour));
    o->flags = draw3d_alloc(nf, sizeof(uint8_t));
    o->normals = draw3d_alloc(nf, sizeof(Vector));
    o->dots = draw3d_alloc(nf, sizeof(float));
    o->order = draw3d_alloc(nf, sizeof(Depth));
    o->current = (Vector) { -32767, -32767, -32767 };
    draw3d_box_clear(o);

    for (int v = 0; v < nv; v++) {
        o->vertices[v] = draw3d_point(vertex[3 * v], vertex[3 * v + 1], vertex[3 * v + 2]);
        o->rotated[v] = o->vertices[v];
    }
    for (int i = 0; i < total; i++) o->face_vertex[i] = faces[i];
    for (int f = 0, start = 0; f < nf; start += facecount[f], f++) {
        o->facecount[f] = facecount[f];
        o->facestart[f] = start;
        o->line[f] = line ? (uint32_t) colours[line[f] - mmb_options.base] : graphics_fcolour;
        o->fill[f] = NO_FILL;
        if (fill) {
            const MMINTEGER c = colours[fill[f] - mmb_options.base];
            if (c != NO_FILL) o->fill[f] = (uint32_t) c;
        }
        float x = 0, y = 0, z = 0;
        for (int i = 0; i < facecount[f]; i++) {
            const Quaternion *q = &o->vertices[o->face_vertex[start + i]];
            x += q->x * q->m;
            y += q->y * q->m;
            z += q->z * q->m;
        }
        o->centroids[f] = draw3d_point(x / facecount[f], y / facecount[f], z / facecount[f]);
        o->rotated_centroids[f] = o->centroids[f];
    }
}

/** DRAW3D CAMERA n, viewplane [, x] [, y] [, panx] [, pany] */
static void draw3d_camera(const char *p) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc < 3) error_throw(kArgumentCount);
    const int n = getint(argv[0], 1, MAX_CAMERAS);
    Camera camera = { .defined = true, .viewplane = getnumber(argv[2]) };
    const float x = has_arg(4) ? getnumber(argv[4]) : 0;
    const float y = has_arg(6) ? getnumber(argv[6]) : 0;
    if (x > 32766 || x < -32766 || y > 32766 || y < -32766) {
        error_throw_ex(kError, "Valid is -32766 to 32766");
    }
    camera.x = x;
    camera.y = y;
    if (has_arg(8)) camera.panx = getint(argv[8], -32766 - (int) x, 32766 - (int) x);
    if (has_arg(10)) camera.pany = getint(argv[10], -32766 - (int) y, 32766 - (int) y);
    cameras[n] = camera;
}

/** DRAW3D SHOW|WRITE n, x, y, z [, nonormals] [, depthmode] */
static void draw3d_show(const char *p, bool clear) {
    getargs(&p, 11, DELIM_COMMA);
    if (argc < 7) error_throw(kArgumentCount);
    const int n = getint(argv[0], 1, MAX_OBJECTS);
    const int x = getint(argv[2], -32766, 32766);
    const int y = getint(argv[4], -32766, 32766);
    const int z = getint(argv[6], INT32_MIN, INT32_MAX);
    const Vector at = { x, y, z };
    const int nonormals = has_arg(8) ? getint(argv[8], 0, 1) : 0;
    const int depthmode = has_arg(10) ? getint(argv[10], 0, 2) : 0;
    if (!objects[n]) error_throw_ex(kError, "Object % does not exist", n);
    draw3d_display(objects[n], at, clear, nonormals, depthmode);
}

/** DRAW3D DIAGNOSE n, x, y, z [, sort] */
static void draw3d_diagnose(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc < 7) error_throw(kArgumentCount);
    const int n = draw3d_number(argv[0]);
    const int x = getint(argv[2], -32766, 32766);
    const int y = getint(argv[4], -32766, 32766);
    const int z = getint(argv[6], INT32_MIN, INT32_MAX);
    const Vector at = { x, y, z };
    const int sort = has_arg(8) ? getint(argv[8], 0, 1) : 1;
    Object *o = draw3d_object(n);
    if (!cameras[o->camera].defined) error_throw_ex(kError, "Camera position not defined");
    draw3d_prepare(o, at, 0);
    for (int i = 0; i < o->nf; i++) {
        const int f = sort ? o->order[i].face : i;
        char distance[STRINGSIZE], dot[STRINGSIZE], out[3 * STRINGSIZE];
        FloatToStr(distance, o->order[i].depth, 0, STR_AUTO_PRECISION, ' ');
        FloatToStr(dot, o->dots[f], 0, STR_AUTO_PRECISION, ' ');
        snprintf(out, sizeof(out), "Face %d at distance %s dot product is %s so the face is %s\r\n",
                 f, distance, dot, o->dots[f] > 0 ? "Hidden" : "Showing");
        console_puts(out);
    }
}

/** DRAW3D LIGHT n, x, y, z, ambient */
static void draw3d_light(const char *p) {
    getargs(&p, 9, DELIM_COMMA);
    if (argc != 9) error_throw(kArgumentCount);
    const int n = draw3d_number(argv[0]);
    const int x = getint(argv[2], -32766, 32766);
    const int y = getint(argv[4], -32766, 32766);
    const int z = getint(argv[6], -32766, 32766);
    const int ambient = getint(argv[8], 0, 100);
    Object *o = draw3d_object(n);
    o->light.x = x;
    o->light.y = y;
    o->light.z = z;
    o->ambient = ambient / 100.0f;
}

/** DRAW3D SET FLAGS n, flags, face, count [, face, count ...] */
static void draw3d_set_flags(const char *p) {
    getargs(&p, ((MAX_ARG_COUNT - 1) * 2) - 1, DELIM_COMMA);
    if ((argc & 3) != 3 || argc < 7) error_throw(kSyntax);
    const int n = draw3d_number(argv[0]);
    const int flags = getint(argv[2], 0, 255);
    for (int i = 4; i < argc; i += 4) {
        const int face = getint(argv[i], 0, draw3d_object(n)->nf - 1);
        const int count = getint(argv[i + 2], 1, draw3d_object(n)->nf - face);
        Object *o = draw3d_object(n);
        int_check((MMINTEGER) face + count, 1, o->nf);
        memset(o->flags + face, flags, count);
    }
}

/** DRAW3D ROTATE q!(), n [, n ...] */
static void draw3d_rotate_objects(const char *p) {
    getargs(&p, (MAX_ARG_COUNT * 2) - 1, DELIM_COMMA);
    if (argc < 3) error_throw(kArgumentCount);
    MMFLOAT *q = NULL;
    MMINTEGER *unused = NULL;
    if (parse_number_array(argv[0], &q, &unused, 1, 1, NULL, false) != 5 || !q) {
        error_throw_ex(kError, "Argument 1 must be a 5 element floating point array");
    }
    const Quaternion rotation = { q[0], q[1], q[2], q[3], q[4] };
    for (int i = 2; i < argc; i += 2) {
        Object *o = objects[draw3d_number(argv[i])];
        for (int v = 0; v < o->nv; v++) {
            draw3d_rotate(&o->vertices[v], &rotation, &o->rotated[v]);
        }
        for (int f = 0; f < o->nf; f++) {
            draw3d_rotate(&o->centroids[f], &rotation, &o->rotated_centroids[f]);
        }
    }
}

typedef enum { kReset, kHide, kRestore, kClose } ListCommand;

/** DRAW3D RESET|HIDE|RESTORE|CLOSE n [, n ...] */
static void draw3d_list(const char *p, ListCommand command) {
    getargs(&p, (MAX_ARG_COUNT * 2) - 1, DELIM_COMMA);
    if (argc < 1) error_throw(kArgumentCount);
    for (int i = 0; i < argc; i += 2) {
        const int n = draw3d_number(argv[i]);
        Object *o = objects[n];
        switch (command) {
            case kReset:  // As in version 8: the rotation so far becomes the starting point.
                memcpy(o->vertices, o->rotated, o->nv * sizeof(Quaternion));
                memcpy(o->centroids, o->rotated_centroids, o->nf * sizeof(Quaternion));
                break;
            case kHide:
                draw3d_hide(o);
                break;
            case kRestore:
                if (o->xmin != NOT_DRAWN) error_throw_ex(kError, "Object % is not hidden", n);
                draw3d_display(o, o->current, true, o->nonormals, o->depthmode);
                break;
            case kClose:
                draw3d_hide(o);
                draw3d_free(n);
                break;
        }
    }
}

void cmd_draw3d(void) {
    const char *p;
    if ((p = checkstring(cmdline, "CREATE"))) {
        draw3d_create(p);
    } else if ((p = checkstring(cmdline, "CAMERA"))) {
        draw3d_camera(p);
    } else if ((p = checkstring(cmdline, "SHOW"))) {
        draw3d_show(p, true);
    } else if ((p = checkstring(cmdline, "WRITE"))) {
        draw3d_show(p, false);
    } else if ((p = checkstring(cmdline, "ROTATE"))) {
        draw3d_rotate_objects(p);
    } else if ((p = checkstring(cmdline, "RESET"))) {
        draw3d_list(p, kReset);
    } else if ((p = checkstring(cmdline, "LIGHT"))) {
        draw3d_light(p);
    } else if ((p = checkstring(cmdline, "SET FLAGS"))) {
        draw3d_set_flags(p);
    } else if ((p = checkstring(cmdline, "HIDE ALL"))) {
        for (int n = 1; n <= MAX_OBJECTS; n++) {
            if (objects[n]) draw3d_hide(objects[n]);
        }
    } else if ((p = checkstring(cmdline, "HIDE"))) {
        draw3d_list(p, kHide);
    } else if ((p = checkstring(cmdline, "RESTORE"))) {
        draw3d_list(p, kRestore);
    } else if ((p = checkstring(cmdline, "CLOSE ALL"))) {
        draw3d_reset();
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        draw3d_list(p, kClose);
    } else if ((p = checkstring(cmdline, "DIAGNOSE"))) {
        draw3d_diagnose(p);
    } else {
        error_throw(kSyntax);
    }
}

/** DRAW3D(XMIN|XMAX|YMIN|YMAX|X|Y|Z|DISTANCE n) */
void fun_draw3d(void) {
    static const char *names[] = { "XMIN", "XMAX", "YMIN", "YMAX", "DISTANCE", "X", "Y", "Z" };
    for (int i = 0; i < 8; i++) {
        const char *p = checkstring(ep, names[i]);
        if (!p) continue;
        const Object *o = objects[draw3d_number(p)];
        const MMFLOAT values[] = { o->xmin, o->xmax, o->ymin, o->ymax, o->distance,
                                   o->current.x, o->current.y, o->current.z };
        fret = values[i];
        targ = T_NBR;
        return;
    }
    error_throw(kSyntax);
}
