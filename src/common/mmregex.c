/*-*****************************************************************************

MMBasic for Linux (MMB4L)

mmregex.c

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.
Copyright 2026 Thomas Schimana.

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

// The pattern is compiled into a small program which is then run with
// backtracking. Each pair of instruction and text position is tried once only,
// which bounds the time and ends loops that match nothing, such as (a*)*.

#include "mmregex.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "utility.h"

#define MAX_PROGRAM  8192
#define MAX_REPEAT   32767

typedef enum {
    kOpChar, kOpAny, kOpClass, kOpBegin, kOpEnd, kOpBoundary, kOpNotBoundary,
    kOpSplit,  // try x, then y
    kOpJump,   // go to x
    kOpMatch
} RegexOp;

typedef struct {
    uint8_t op;
    uint8_t ch;
    int x, y;                // Offsets from this instruction.
    uint8_t set[32];         // kOpClass: one bit per byte value.
} RegexInst;

typedef struct {
    RegexInst *prog;
    int size;
    const unsigned char *p;
    bool invalid;
    bool too_long;
} RegexCompiler;

static int emit(RegexCompiler *rc, RegexOp op, int x, int y) {
    if (rc->size == MAX_PROGRAM) {
        rc->too_long = true;
        return MAX_PROGRAM - 1;
    }
    RegexInst *inst = &rc->prog[rc->size];
    memset(inst, 0, sizeof(*inst));
    inst->op = op;
    inst->x = x;
    inst->y = y;
    return rc->size++;
}

/** Makes room for one instruction at 'at'; what follows moves up, its offsets stay true. */
static void insert(RegexCompiler *rc, int at, RegexOp op, int x, int y) {
    emit(rc, op, x, y);
    if (rc->too_long) return;
    const RegexInst inst = rc->prog[rc->size - 1];
    memmove(&rc->prog[at + 1], &rc->prog[at], (size_t) (rc->size - 1 - at) * sizeof(RegexInst));
    rc->prog[at] = inst;
}

static void set_add(uint8_t *set, int c) { set[c >> 3] |= (uint8_t) (1 << (c & 7)); }
static bool set_has(const uint8_t *set, int c) { return (set[c >> 3] >> (c & 7)) & 1; }

static bool is_word(int c) { return c < 0x80 && (isalnum(c) || c == '_'); }

/** Adds the class of \d \D \w \W \s \S to a set, false if c is none of them. */
static bool set_add_class(uint8_t *set, int c) {
    const int lower = tolower(c);
    if (lower != 'd' && lower != 'w' && lower != 's') return false;
    for (int i = 0; i < 256; i++) {
        const bool in = lower == 'd' ? (i >= '0' && i <= '9')
                : lower == 'w' ? is_word(i)
                : (i == ' ' || (i >= 9 && i <= 13));
        if (in == (c == lower)) set_add(set, i);
    }
    return true;
}

static int hex_digit(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = tolower(c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/** Reads the character after a backslash that stands for one byte: \xHH or itself. */
static int escaped_char(RegexCompiler *rc) {
    const int c = *rc->p++;
    if (c == 'x' && hex_digit(rc->p[0]) >= 0 && hex_digit(rc->p[1]) >= 0) {
        const int value = hex_digit(rc->p[0]) * 16 + hex_digit(rc->p[1]);
        rc->p += 2;
        return value;
    }
    return c;
}

/** [...], from after the opening bracket. */
static void compile_set(RegexCompiler *rc) {
    const int at = emit(rc, kOpClass, 0, 0);
    uint8_t *set = rc->prog[at].set;
    const bool inverted = *rc->p == '^';
    if (inverted) rc->p++;
    while (*rc->p && *rc->p != ']') {
        int from = *rc->p++;
        if (from == '\\') {
            if (!*rc->p) break;
            if (set_add_class(set, *rc->p)) {
                rc->p++;
                continue;
            }
            from = escaped_char(rc);
        }
        int to = from;
        if (rc->p[0] == '-' && rc->p[1] && rc->p[1] != ']') {
            rc->p++;
            to = *rc->p++;
            if (to == '\\') {
                if (!*rc->p) break;
                to = escaped_char(rc);
            }
        }
        for (int c = from; c <= to; c++) set_add(set, c);
    }
    if (*rc->p != ']') {
        rc->invalid = true;
        return;
    }
    rc->p++;
    if (inverted) {
        for (int i = 0; i < 32; i++) set[i] = (uint8_t) ~set[i];
    }
}

static void compile_alternatives(RegexCompiler *rc, int depth);

/** Reads {n}, {n,}, {,m} or {n,m}; false, with nothing read, if it is not one. max is -1 for no limit. */
static bool read_braces(RegexCompiler *rc, int *min, int *max) {
    const unsigned char *p = rc->p + 1;
    long n[2] = { -1, -1 };
    bool comma = false;
    for (int i = 0; i < 2; i++) {
        while (isdigit(*p)) {
            if (n[i] < 0) n[i] = 0;
            n[i] = n[i] * 10 + (*p++ - '0');
            if (n[i] > MAX_REPEAT) return false;
        }
        if (i == 0 && *p == ',') {
            comma = true;
            p++;
        } else {
            break;
        }
    }
    if (*p != '}' || (n[0] < 0 && n[1] < 0)) return false;
    *min = n[0] < 0 ? 0 : (int) n[0];
    *max = comma ? (int) n[1] : *min;
    if (*max >= 0 && *max < *min) return false;
    rc->p = p + 1;
    return true;
}

/** Repeats the instructions from 'at' to the end min to max times. */
static void repeat(RegexCompiler *rc, int at, int min, int max) {
    const int n = rc->size - at;
    if (min == 0 && max == 0) {
        rc->size = at;
        return;
    }
    const int copies = max < 0 ? (min == 0 ? 1 : min) : max;
    if ((int64_t) copies * (n + 2) > MAX_PROGRAM) {
        rc->too_long = true;
        return;
    }
    RegexInst *body = (RegexInst *) malloc((size_t) (n + 1) * sizeof(RegexInst));
    if (!body) {
        rc->too_long = true;
        return;
    }
    memcpy(body, &rc->prog[at], (size_t) n * sizeof(RegexInst));
    rc->size = at;
    for (int i = 0; i < copies && !rc->too_long; i++) {
        const bool optional = i >= min;
        // An optional copy left out leaves out those after it too: they are optional as well.
        if (optional) emit(rc, kOpSplit, 1, max < 0 ? n + 2 : (copies - i) * (n + 1));
        for (int k = 0; k < n; k++) {
            const int to = emit(rc, kOpMatch, 0, 0);
            rc->prog[to] = body[k];
        }
        if (max < 0 && i == copies - 1) {
            if (optional) emit(rc, kOpJump, -(n + 1), 0);  // *: back to the split
            else emit(rc, kOpSplit, -n, 1);                // +: the last copy again, or on
        }
    }
    free(body);
}

static void compile_sequence(RegexCompiler *rc, int depth) {
    int atom = -1;  // Where the last thing that can be repeated starts.
    while (*rc->p && *rc->p != '|' && *rc->p != ')' && !rc->invalid && !rc->too_long) {
        const int c = *rc->p;
        int min = 1, max = 1;
        bool repeated = true;
        if (c == '*') { min = 0; max = -1; rc->p++; }
        else if (c == '+') { min = 1; max = -1; rc->p++; }
        else if (c == '?') { min = 0; max = 1; rc->p++; }
        else repeated = c == '{' && atom >= 0 && read_braces(rc, &min, &max);
        if (repeated) {
            if (atom < 0) rc->invalid = true;  // Nothing to repeat.
            else repeat(rc, atom, min, max);
            continue;
        }

        rc->p++;
        const int at = rc->size;
        atom = at;
        switch (c) {
            case '.': emit(rc, kOpAny, 0, 0); break;
            case '^': emit(rc, kOpBegin, 0, 0); break;
            case '$': emit(rc, kOpEnd, 0, 0); break;
            case '[': compile_set(rc); break;
            case '(':
                compile_alternatives(rc, depth + 1);
                if (*rc->p == ')') rc->p++;
                else rc->invalid = true;
                break;
            case '\\': {
                const int e = *rc->p;
                if (!e) {
                    rc->invalid = true;
                } else if (e == 'b' || e == '<' || e == '>') {
                    rc->p++;
                    emit(rc, kOpBoundary, 0, 0);
                } else if (e == 'B') {
                    rc->p++;
                    emit(rc, kOpNotBoundary, 0, 0);
                } else {
                    const int to = emit(rc, kOpClass, 0, 0);
                    if (set_add_class(rc->prog[to].set, e)) {
                        rc->p++;
                    } else {
                        rc->prog[to].op = kOpChar;
                        rc->prog[to].ch = (uint8_t) escaped_char(rc);
                    }
                }
                break;
            }
            default: {
                const int to = emit(rc, kOpChar, 0, 0);
                rc->prog[to].ch = (uint8_t) c;
                break;
            }
        }
    }
}

static void compile_alternatives(RegexCompiler *rc, int depth) {
    if (depth > 100) {
        rc->too_long = true;
        return;
    }
    const int at = rc->size;
    compile_sequence(rc, depth);
    if (*rc->p == '|' && !rc->invalid && !rc->too_long) {
        rc->p++;
        // split(first, rest) first jump(end) rest
        insert(rc, at, kOpSplit, 1, 0);
        const int jump = emit(rc, kOpJump, 0, 0);
        rc->prog[at].y = rc->size - at;
        compile_alternatives(rc, depth + 1);
        rc->prog[jump].x = rc->size - jump;
    }
}

typedef struct {
    int pc;
    size_t pos;
} RegexState;

MmResult mmregex_search(const char *pattern, const char *text, size_t len, size_t start,
                        ptrdiff_t *match, size_t *match_len) {
    *match = -1;
    *match_len = 0;
    if (start > len) return kOk;

    RegexCompiler rc = { 0 };
    rc.p = (const unsigned char *) pattern;
    rc.prog = (RegexInst *) malloc(MAX_PROGRAM * sizeof(RegexInst));
    if (!rc.prog) return kOutOfMemory;
    compile_alternatives(&rc, 0);
    if (*rc.p == ')') rc.invalid = true;
    emit(&rc, kOpMatch, 0, 0);
    if (rc.too_long || rc.invalid) {
        free(rc.prog);
        return rc.too_long ? mmresult_ex(kError, "Regular expression too long") : kOk;
    }

    // A state that failed from one starting point fails from every later one
    // too, so what was visited is kept from start to start.
    const size_t width = len - start + 1;
    uint8_t *visited = (uint8_t *) calloc((width * (size_t) rc.size + 7) / 8, 1);
    size_t capacity = 256, depth = 0;
    RegexState *stack = (RegexState *) malloc(capacity * sizeof(RegexState));
    MmResult result = visited && stack ? kOk : kOutOfMemory;

    const unsigned char *s = (const unsigned char *) text;
    for (size_t from = start; from <= len && *match < 0 && SUCCEEDED(result); from++) {
        depth = 0;
        stack[depth++] = (RegexState) { 0, from };
        while (depth > 0 && *match < 0) {
            RegexState st = stack[--depth];
            for (;;) {
                const size_t bit = (st.pos - start) * (size_t) rc.size + (size_t) st.pc;
                if (visited[bit >> 3] & (1 << (bit & 7))) break;
                visited[bit >> 3] |= (uint8_t) (1 << (bit & 7));

                const RegexInst *inst = &rc.prog[st.pc];
                const bool more = st.pos < len;
                bool ok = true;
                switch (inst->op) {
                    case kOpChar:  ok = more && s[st.pos] == inst->ch; break;
                    case kOpAny:   ok = more && s[st.pos] != '\n' && s[st.pos] != '\r'; break;
                    case kOpClass: ok = more && set_has(inst->set, s[st.pos]); break;
                    case kOpBegin: ok = st.pos == start; break;
                    case kOpEnd:   ok = st.pos == len; break;
                    case kOpBoundary:
                    case kOpNotBoundary: {
                        const bool before = st.pos > 0 && is_word(s[st.pos - 1]);
                        const bool after = more && is_word(s[st.pos]);
                        ok = (before != after) == (inst->op == kOpBoundary);
                        break;
                    }
                    default: break;
                }
                if (!ok) break;
                if (inst->op == kOpMatch) {
                    *match = (ptrdiff_t) from;
                    *match_len = st.pos - from;
                    break;
                }
                if (inst->op == kOpSplit) {
                    if (depth == capacity) {
                        RegexState *grown = (RegexState *) realloc(stack, 2 * capacity * sizeof(RegexState));
                        if (!grown) {
                            result = kOutOfMemory;
                            depth = 0;
                            break;
                        }
                        stack = grown;
                        capacity *= 2;
                    }
                    stack[depth++] = (RegexState) { st.pc + inst->y, st.pos };
                    st.pc += inst->x;
                } else if (inst->op == kOpJump) {
                    st.pc += inst->x;
                } else {
                    if (inst->op <= kOpClass) st.pos++;
                    st.pc++;
                }
            }
        }
    }

    free(stack);
    free(visited);
    free(rc.prog);
    return result;
}
