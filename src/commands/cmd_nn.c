/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_nn.c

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

#include "../common/mmb4l.h"

#include <math.h>
#include <stdarg.h>

#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/graphics.h"
#include "../common/image.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/screen_colours.h"
#include "../common/utility.h"
#include "../core/MMBasic.h"
#include "cmd_nn.h"

#include "../third_party/tinymaix/tinymaix.h"  // the last: it makes printf nn_printf

/** The model NN OPEN has read. */
static struct {
    uint8_t *file;          // The file, NULL for no model.
    tm_mdl_t model;
    tm_mat_t in;            // The input, at the start of the model's buffer.
    const tml_head_t *out;  // The output layer.
    int inputs, outputs;    // How many numbers each is.
    double run_ms;          // How long the last RUN took, the network alone.
} nn;

void nn_reset(void) {
    if (nn.model.main_alloc) free(nn.model.buf);
    free(nn.model.subbuf);
    free(nn.file);
    memset(&nn, 0, sizeof(nn));
}

/** What TinyMaix prints for NN STAT. */
void nn_printf(const char *format, ...) {
    char line[STRINGSIZE];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    for (const char *p = line; *p; ++p) {
        if (*p == '\r') continue;
        const char text[] = { *p, '\0' };
        display_puts(*p == '\n' ? "\r\n" : text);
    }
}

static void nn_need_model(void) {
    if (!nn.file) error_throw_ex(kError, "NN OPEN first");
}

static int64_t nn_count(const uint16_t *dims) {
    return (int64_t) dims[1] * dims[2] * dims[3];
}

/** Do 'count' things of 'size' bytes at 'offset', a multiple of that, lie in 'limit' bytes? */
static bool nn_fits(uint64_t offset, int64_t count, int size, uint32_t limit) {
    return offset % size == 0 && offset <= limit && count <= (int64_t) (limit - offset) / size;
}

/** Can this layer be run without reading or writing beside its data? TinyMaix does not look. */
static bool nn_layer_ok(const tml_head_t *h, uint32_t buf_size) {
    const int64_t in = nn_count(h->in_dims), out = nn_count(h->out_dims);
    const int in_c = h->in_dims[3], out_c = h->out_dims[3];
    if (in < 1 || out < 1 || !nn_fits(h->in_oft, in, 1, buf_size) || !nn_fits(h->out_oft, out, 1, buf_size)) {
        return false;
    }
    switch (h->type) {
        case TML_CONV2D:
        case TML_DWCONV2D: {
            const tml_conv2d_dw_t *l = (const tml_conv2d_dw_t *) h;
            if (h->size < sizeof(*l)) return false;
            const int kernel = l->kernel_w * l->kernel_h;
            const int each = l->depth_mul ? 1 : in_c;  // the inputs one output is made of
            if (kernel < 1 || kernel > TM_MAX_KSIZE || out_c > TM_MAX_CSIZE) return false;
            if (kernel * (l->depth_mul ? out_c : in_c) > TM_MAX_KCSIZE) return false;
            if (l->depth_mul > (uint32_t) out_c) return false;
            if (l->depth_mul && (int64_t) in_c * l->depth_mul < out_c) return false;
            if (kernel == 1 && ((h->out_dims[1] - 1) * l->stride_h >= h->in_dims[1]
                                || (h->out_dims[2] - 1) * l->stride_w >= h->in_dims[2])) return false;
            return nn_fits(l->w_oft, (int64_t) out_c * each * kernel, sizeof(wtype_t), h->size)
                    && nn_fits(l->b_oft, out_c, sizeof(btype_t), h->size)
                    && nn_fits(l->ws_oft, out_c, sizeof(sctype_t), h->size);
        }
        case TML_GAP:
            return out_c == in_c;
        case TML_FC: {
            const tml_fc_t *l = (const tml_fc_t *) h;
            return h->size >= sizeof(*l)
                    && nn_fits(l->w_oft, (int64_t) in_c * out_c, sizeof(wtype_t), h->size)
                    && nn_fits(l->b_oft, out_c, sizeof(btype_t), h->size)
                    && nn_fits(l->ws_oft, 1, sizeof(sctype_t), h->size);
        }
        case TML_SOFTMAX:  // It works in floats where its output goes.
            return out_c >= in_c && nn_fits(h->out_oft, in_c, sizeof(float), buf_size);
        case TML_RESHAPE:
            return true;
        case TML_ADD: {
            const tml_add_t *l = (const tml_add_t *) h;
            return h->size >= sizeof(*l) && out >= in && nn_fits(l->in_oft1, in, 1, buf_size);
        }
        default:
            return false;
    }
}

/** Looks through the layers for the output, false if anything in them cannot be. */
static bool nn_check_layers(size_t size) {
    const tm_mdlbin_t *b = nn.model.b;
    const uint8_t *p = b->layers_body, *end = nn.file + size;
    if (!b->layer_cnt || b->output_cnt != 1) return false;
    for (int i = 0; i < b->layer_cnt; ++i) {
        const tml_head_t *h = (const tml_head_t *) p;
        if ((size_t) (end - p) < sizeof(*h) || h->size < sizeof(*h) || h->size % 4 || h->size > (size_t) (end - p)
                || !nn_layer_ok(h, b->buf_size)) return false;
        for (int j = 1; i == 0 && j < 4; ++j) {  // the first layer is run with the model's
            if (h->in_dims[j] != b->in_dims[j]) return false;
        }
        if (h->is_out) {
            if (nn.out) return false;
            nn.out = h;
        }
        p += h->size;
    }
    if (!nn.out) return false;
    nn.inputs = (int) nn_count(b->in_dims);
    nn.outputs = (int) nn_count(nn.out->out_dims);
    // The outputs as floats go behind the output.
    return nn_fits(0, nn.inputs, 1, b->buf_size)
            && (!b->out_deq || nn_fits(TM_ALIGN((uint64_t) nn.out->out_oft + nn.outputs), nn.outputs,
                                       sizeof(float), b->buf_size));
}

/** After each layer: Ctrl-C leaves the RUN there. */
static tm_err_t nn_after_layer(tm_mdl_t *model, tml_head_t *layer) {
    perform_background_tasks();
    return TM_OK;
}

/** NN OPEN file$ */
static void cmd_nn_open(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ON_FAILURE_ERROR(kArgumentCount);
    const char *name = getCstring(argv[0]);
    char path[STRINGSIZE];
    ON_FAILURE_ERROR(parse_filename_of(name, path, STRINGSIZE));
    FILE *file = fopen(path, "rb");
    if (!file) error_throw_ex(kError, "Cannot find $", name);
    tm_mdlbin_t head = { 0 };
    const size_t got = fread(&head, 1, sizeof(head), file);
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    if (got != sizeof(head) || head.magic != TM_MDL_MAGIC || size > INT32_MAX) {
        fclose(file);
        error_throw_ex(kError, "$ is not a TinyMaix model", name);
    }

    nn_reset();
    nn.file = malloc((size_t) size);
    fseek(file, 0, SEEK_SET);
    const bool read = nn.file && fread(nn.file, 1, (size_t) size, file) == (size_t) size;
    fclose(file);
    if (!nn.file) ON_FAILURE_ERROR(kOutOfMemory);
    if (!read) {
        nn_reset();
        error_throw_ex(kError, "Cannot read $", name);
    }
    const tm_err_t result = tm_load(&nn.model, nn.file, NULL, nn_after_layer, &nn.in);
    if (result == TM_OK && nn_check_layers((size_t) size)) return;
    nn_reset();
    if (result == TM_ERR_MDLTYPE) error_throw_ex(kError, "$ is not an INT8 model", name);
    if (result == TM_ERR_OOM) ON_FAILURE_ERROR(kOutOfMemory);
    error_throw_ex(kError, "$ is damaged", name);
}

/** Gives a numeric variable a value. */
static void nn_assign(const char *p, MMFLOAT value) {
    void *var = findvar(p, V_FIND);
    const int type = vartbl[VarIndex].type;
    if (type & T_CONST) ERROR_CANNOT_CHANGE_A_CONSTANT;
    if (type & T_INT) {
        *(MMINTEGER *) var = FloatToInt64(value);
    } else if (type & T_NBR) {
        *(MMFLOAT *) var = value;
    } else {
        ERROR_INVALID_VARIABLE;
    }
}

/** NN INFO width, height, channels, outputs */
static void cmd_nn_info(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 7) ON_FAILURE_ERROR(kArgumentCount);
    // Copies: a FUNCTION in the index of one can close the model.
    const int width = nn.model.b->in_dims[2], height = nn.model.b->in_dims[1];
    const int channels = nn.model.b->in_dims[3], outputs = nn.outputs;
    nn_assign(argv[0], width);
    nn_assign(argv[2], height);
    nn_assign(argv[4], channels);
    nn_assign(argv[6], outputs);
}

/** A whole array of floating point numbers. */
static MMFLOAT *nn_floats(char *arg, int argno, bool written, int *count) {
    MMFLOAT *floats = NULL;
    MMINTEGER *integers = NULL;
    *count = parse_number_array(arg, &floats, &integers, argno, 0, NULL, written);
    if (!floats) error_throw_ex(kError, "Argument % must be a floating point array", argno);
    return floats;
}

/** Input i, as the model takes it: by its scale and zero point, rounded, -128 to 127. */
static void nn_put(int i, double value) {
    const tml_head_t *first = (const tml_head_t *) nn.model.b->layers_body;
    const double q = round(value / first->in_s + first->in_zp);
    nn.in.data[i] = (mtype_t) (!(q > -128.0) ? -128 : q > 127.0 ? 127 : q);
}

/** The pixels of a picture that column or row i of n is made of: those it covers, or the nearest one. */
static void nn_covers(int i, int n, int size, int *from, int *to) {
    if (size >= n) {
        *from = (int) ((int64_t) i * size / n);
        *to = (int) ((int64_t) (i + 1) * size / n);
    } else {
        *from = (int) ((2 * (int64_t) i + 1) * size / (2 * n));
        *to = *from + 1;
    }
}

/** A picture scaled to the model's input: red, green and blue or the brightness, 0 to 1. */
static void nn_put_picture(const uint32_t *pixels, int width, int height) {
    const uint16_t *dims = nn.model.b->in_dims;
    const int h = dims[1], w = dims[2], c = dims[3];
    for (int y = 0, i = 0; y < h; ++y) {
        int y0, y1;
        nn_covers(y, h, height, &y0, &y1);
        for (int x = 0; x < w; ++x) {
            int x0, x1;
            nn_covers(x, w, width, &x0, &x1);
            uint64_t sum[3] = { 0 };
            for (int sy = y0; sy < y1; ++sy) {
                for (int sx = x0; sx < x1; ++sx) {
                    const uint32_t colour = pixels[(size_t) sy * width + sx];
                    sum[0] += (colour >> 16) & 0xFF;
                    sum[1] += (colour >> 8) & 0xFF;
                    sum[2] += colour & 0xFF;
                }
            }
            const double full = 255.0 * (y1 - y0) * (x1 - x0);
            if (c == 3) {
                for (int k = 0; k < 3; ++k) nn_put(i++, sum[k] / full);
            } else {
                nn_put(i++, (0.299 * sum[0] + 0.587 * sum[1] + 0.114 * sum[2]) / full);
            }
        }
    }
}

static void nn_need_channels(void) {
    nn_need_model();  // again: a FUNCTION in an argument can have closed it
    const int c = nn.model.b->in_dims[3];
    if (c != 1 && c != 3) {
        error_throw_ex(kError, "SCREEN and PICTURE need a model whose input has 1 or 3 channels");
    }
}

/** NN RUN SCREEN x, y, w, h: what lies beside the screen is black. */
static void nn_input_from_screen(int64_t x, int64_t y, int w, int h) {
    nn_need_channels();
    const MmSurface *surface = graphics_current;
    if (!surface || surface->type == kGraphicsNone) ON_FAILURE_ERROR(kGraphicsInvalidReadSurface);
    const uint32_t *shown = screen_colours_apply(surface->pixels, surface->width, surface->height);
    uint32_t *area = GetTempMemory((size_t) w * h * sizeof(uint32_t));
    for (int row = 0; row < h; ++row) {
        for (int column = 0; column < w; ++column) {
            const int64_t sx = x + column, sy = y + row;
            if (sx < 0 || sy < 0 || sx >= surface->width || sy >= surface->height) continue;
            area[(size_t) row * w + column] = shown[sy * surface->width + sx];
        }
    }
    nn_put_picture(area, w, h);
}

/** NN RUN PICTURE file$, the name worked out */
static void nn_input_from_picture(const char *name) {
    nn_need_channels();
    char path[STRINGSIZE];
    ON_FAILURE_ERROR(parse_filename_of(name, path, STRINGSIZE));
    MmSurface picture = { 0 };
    const MmResult result = image_load_picture(path, &picture);
    if (result == kImageInvalidFormat) error_throw_ex(kError, "$ is neither a JPEG nor a PNG", name);
    ON_FAILURE_ERROR(result);
    nn_put_picture(picture.pixels, picture.width, picture.height);
    free(picture.pixels);
}

/** NN RUN in(), out() | SCREEN x, y, w, h, out() | PICTURE file$, out() */
static void cmd_nn_run(const char *p) {
    // The arrays and all arguments first: a FUNCTION in one can RUN the model itself, open another
    // or close it, and the input is the model's own memory.
    const char *q;
    int count;
    MMFLOAT *to;
    if ((q = checkstring(p, "SCREEN"))) {
        getargs(&q, 9, DELIM_COMMA);
        if (argc != 9) ON_FAILURE_ERROR(kArgumentCount);
        const MMINTEGER x = getinteger(argv[0]), y = getinteger(argv[2]);
        const int w = getint(argv[4], 1, 4096), h = getint(argv[6], 1, 4096);
        to = nn_floats(argv[8], 5, true, &count);
        nn_input_from_screen(x, y, w, h);
    } else if ((q = checkstring(p, "PICTURE"))) {
        getargs(&q, 3, DELIM_COMMA);
        if (argc != 3) ON_FAILURE_ERROR(kArgumentCount);
        const char *name = getCstring(argv[0]);
        to = nn_floats(argv[2], 2, true, &count);
        nn_input_from_picture(name);
    } else {
        getargs(&p, 3, DELIM_COMMA);
        if (argc != 3) ON_FAILURE_ERROR(kArgumentCount);
        int inputs;
        const MMFLOAT *in = nn_floats(argv[0], 1, false, &inputs);
        to = nn_floats(argv[2], 2, true, &count);
        nn_need_model();
        if (inputs != nn.inputs) {
            error_throw_ex(kError, "The model's input is % numbers; the array has %", nn.inputs, inputs);
        }
        for (int i = 0; i < inputs; ++i) nn_put(i, in[i]);
    }
    if (count != nn.outputs) {
        error_throw_ex(kError, "The model has % outputs; the array has %", nn.outputs, count);
    }

    tm_mat_t result[1];
    const int64_t start = mmtime_now_ns();
    const tm_err_t error = tm_run(&nn.model, &nn.in, result);
    nn.run_ms = (double) (mmtime_now_ns() - start) / 1e6;
    if (error != TM_OK) error_throw_ex(kError, "The model failed: TinyMaix's error %", (int) error);
    for (int i = 0; i < count; ++i) {
        to[i] = nn.model.b->out_deq
                ? result[0].dataf[i]
                : (double) nn.out->out_s * ((double) result[0].data[i] - (double) nn.out->out_zp);
    }
}

/** NN READ file$, array() [, FLOAT | DOUBLE | BYTE [, offset]]: numbers from a file. */
static void cmd_nn_read(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 3 && argc != 5 && argc != 7) ON_FAILURE_ERROR(kArgumentCount);
    const char *name = getCstring(argv[0]);
    char path[STRINGSIZE];
    ON_FAILURE_ERROR(parse_filename_of(name, path, STRINGSIZE));
    MMFLOAT *floats = NULL;
    MMINTEGER *integers = NULL;
    const int count = parse_number_array(argv[2], &floats, &integers, 2, 0, NULL, true);
    int size = sizeof(float);
    if (argc >= 5 && *argv[4]) {
        if (checkstring(argv[4], "FLOAT")) {
            size = sizeof(float);
        } else if (checkstring(argv[4], "DOUBLE")) {
            size = sizeof(double);
        } else if (checkstring(argv[4], "BYTE")) {
            size = 1;
        } else {
            error_throw_ex(kError, "The type is FLOAT, DOUBLE or BYTE");
        }
    }
    const MMINTEGER offset = argc == 7 ? getinteger(argv[6]) : 0;
    if (offset < 0) error_throw_ex(kError, "The offset cannot be negative");

    uint8_t *bytes = GetTempMemory((size_t) count * size);
    FILE *file = fopen(path, "rb");
    if (!file) error_throw_ex(kError, "Cannot find $", name);
    const bool read = fseeko(file, (off_t) offset, SEEK_SET) == 0
            && fread(bytes, (size_t) size, (size_t) count, file) == (size_t) count;
    fclose(file);
    if (!read) error_throw_ex(kError, "$ is too short", name);
    for (int i = 0; i < count; ++i) {
        double value = bytes[i];  // of BYTE
        if (size == sizeof(float)) {
            float f;
            memcpy(&f, bytes + (size_t) i * size, sizeof(f));
            value = f;
        } else if (size == sizeof(double)) {
            memcpy(&value, bytes + (size_t) i * size, sizeof(value));
        }
        if (floats) {
            floats[i] = value;
        } else {
            integers[i] = FloatToInt64(value);
        }
    }
}

/** NN OPEN | INFO | RUN | READ | STAT | TIME | CLOSE: the CMM2's neural networks, INT8 models of TinyMaix. */
void cmd_nn(void) {
    const char *p;
    if ((p = checkstring(cmdline, "OPEN"))) {
        cmd_nn_open(p);
        return;
    }
    if ((p = checkstring(cmdline, "CLOSE"))) {
        checkend(p);
        nn_reset();
        return;
    }
    nn_need_model();
    if ((p = checkstring(cmdline, "INFO"))) {
        cmd_nn_info(p);
    } else if ((p = checkstring(cmdline, "RUN"))) {
        cmd_nn_run(p);
    } else if ((p = checkstring(cmdline, "READ"))) {
        cmd_nn_read(p);
    } else if ((p = checkstring(cmdline, "STAT"))) {
        checkend(p);
        (void) tm_stat(nn.model.b);
    } else if ((p = checkstring(cmdline, "TIME"))) {
        nn_assign(p, nn.run_ms);
    } else {
        error_throw_ex(kError, "Unknown command: OPEN, INFO, RUN, READ, STAT, TIME or CLOSE");
    }
}
