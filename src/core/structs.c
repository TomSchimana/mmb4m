/*-*****************************************************************************

MMBasic for Linux (MMB4L)

structs.c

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

#include "structs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "commandtbl.h"
#include "funtbl.h"
#include "tokentbl.h"
#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"

int struct_type_count = 0;

static StructType types[MAX_STRUCT_TYPES];
#define MAX_STRUCT_SIZE  0x40000000  // so that no size leaves an int
static int layout_base = 0;  // The OPTION BASE the types are laid out for.

static bool struct_is_aligned(const StructMember *m) {
    return m->type != T_STR;
}

/** Bytes of one element of a member. */
static int struct_element_size(const StructMember *m) {
    if (m->type == T_STR) return m->size + 1;
    if (m->type == T_STRUCT) return types[m->size].size;
    return 8;
}

/**
 * Works out offsets and sizes: numbers and structures at a multiple of 8,
 * strings right behind the member before. The number of elements of an array
 * in a structure depends on OPTION BASE, which a program sets as it runs.
 */
static MmResult struct_layout(void) {
    layout_base = -1;  // until it is done
    for (int i = 0; i < struct_type_count; i++) {
        StructType *t = &types[i];
        t->size = 0;
        t->aligned = false;
        for (int k = 0; k < t->member_count; k++) {
            StructMember *m = &t->members[k];
            m->elements = 1;
            for (int d = 0; d < MAXDIM && m->dims[d] != 0; d++) {
                const int64_t n = (int64_t) m->elements * (DimUpper(m->dims[d]) + 1 - mmb_options.base);
                if (n < 1) return kInvalidArrayDimensions;  // a(0) under OPTION BASE 1
                if (n > MAX_STRUCT_SIZE) return kOutOfMemory;
                m->elements = (int) n;
            }
            if (struct_is_aligned(m)) t->size = (t->size + 7) & ~7;
            m->offset = t->size;
            const int64_t size = t->size + (int64_t) m->elements * struct_element_size(m);
            if (size > MAX_STRUCT_SIZE) return kOutOfMemory;
            t->size = (int) size;
            if (m->type & (T_INT | T_NBR) || (m->type == T_STRUCT && types[m->size].aligned)) {
                t->aligned = true;
            }
        }
        if (t->aligned) t->size = (t->size + 7) & ~7;
        struct_sizes[i] = t->size;
    }
    layout_base = mmb_options.base;
    return kOk;
}

const StructType *struct_type(int index) {
    if (layout_base != mmb_options.base) ON_FAILURE_ERROR_EX(struct_layout(), NULL);
    return &types[index];
}

uint32_t struct_type_sum(int index) {
    const StructType *t = struct_type(index);
    uint32_t sum = 2166136261u;
    for (int i = 0; i < t->member_count; i++) {
        const StructMember *m = &t->members[i];
        for (const char *c = m->name; *c; c++) sum = (sum ^ (unsigned char) *c) * 16777619u;
        const uint32_t what[] = { m->type, m->type == T_STRUCT ? struct_type_sum(m->size) : m->size,
                                  (uint32_t) m->offset, (uint32_t) m->elements };
        for (size_t k = 0; k < sizeof(what) / sizeof(what[0]); k++) sum = (sum ^ what[k]) * 16777619u;
    }
    return sum;
}

int struct_type_find(const char *name) {
    for (int i = 0; i < struct_type_count; i++) {
        if (cstring_casecmp(types[i].name, name) == 0) return i;
    }
    return -1;
}

/** Reads a name in upper case; what follows it, or NULL if there is none or it is too long. */
static const char *struct_read_name(const char *p, char *name) {
    skipspace(p);
    if (!isnamestart(*p)) return NULL;
    size_t n = 0;
    while (isalnum((unsigned char) *p) || *p == '_') {
        if (n == MAXVARLEN) return NULL;
        name[n++] = toupper(*p++);
    }
    name[n] = '\0';
    return p;
}

const char *struct_check_type(const char *p, int *type) {
    char name[MAXVARLEN + 1];
    const char *after = struct_read_name(p, name);
    if (!after || isnameend(*after)) return NULL;
    const int index = struct_type_find(name);
    if (index < 0) return NULL;
    (void) struct_type(index);  // laid out for the OPTION BASE of now, before a variable is made
    skipspace(after);
    *type = T_STRUCT | T_IMPLIED | STRUCT_TYPE_BITS(index);
    return after;
}

//
// Reading the TYPE blocks.
//

/** The text of a tokenised statement: a member may have the name of a command or function, Line or Time. */
static void struct_statement_text(const char *p, char *buf, size_t size) {
    size_t n = 0;
    skipspace(p);
    const char *word = NULL;
    if ((unsigned char) p[0] >= C_BASETOKEN && (unsigned char) p[1] >= C_BASETOKEN) {
        const CommandToken cmd = commandtbl_decode(p);
        p += sizeof(CommandToken);
        if (cmd != cmdLET) word = commandtbl[cmd].name;
    }
    while (n < size - 2) {
        if (word) {
            while (*word && n < size - 2) buf[n++] = *word++;
            buf[n++] = ' ';
            word = NULL;
        } else if (!*p || *p == '\'') {
            break;
        } else if ((unsigned char) *p >= C_BASETOKEN) {
            const FunctionToken token = tokentbl_read(&p);  // tokenname() is a macro
            word = tokenname(token);
        } else {
            buf[n++] = *p++;
        }
    }
    buf[n] = '\0';
}

/** Is the word at p this one ? Returns what follows it. */
static const char *struct_word(const char *p, const char *word) {
    skipspace(p);
    while (*word && toupper(*p) == *word) {
        p++;
        word++;
    }
    if (*word || isnamechar(*p)) return NULL;
    skipspace(p);
    return p;
}

/** Adds the member a statement of a TYPE block declares: name[(bounds)] AS type. */
static MmResult struct_add_member(StructType *t, const char *p) {
    StructMember m = { 0 };
    const char *const invalid = "Invalid member definition in TYPE";
    p = struct_read_name(p, m.name);
    if (!p) return mmresult_ex(kError, invalid);
    skipspace(p);
    if (*p == '(') {
        p++;
        for (int d = 0; ; d++) {
            skipspace(p);
            char *end = NULL;
            const long bound = strtol(p, &end, 10);
            if (d == MAXDIM || !isdigit(*p) || bound > DIMTYPE_MAX) return mmresult_ex(kError, "Dimensions");
            m.dims[d] = DimEncode((DIMTYPE) bound);
            p = end;
            skipspace(p);
            if (*p == ')') break;
            if (*p++ != ',') return mmresult_ex(kError, "Dimensions");
        }
        p++;
    }
    if (!(p = struct_word(p, "AS"))) return mmresult_ex(kError, invalid);

    const char *q;
    if ((q = struct_word(p, "INTEGER")) || (q = struct_word(p, "INT"))) {
        m.type = T_INT;
    } else if ((q = struct_word(p, "FLOAT"))) {
        m.type = T_NBR;
    } else if ((q = struct_word(p, "STRING"))) {
        m.type = T_STR;
        m.size = MAXSTRLEN;
        const char *length = struct_word(q, "LENGTH");
        if (length) {
            char *end = NULL;
            const long n = strtol(length, &end, 10);
            if (n < 1 || n > MAXSTRLEN) return mmresult_ex(kError, invalid);
            m.size = (uint8_t) n;
            q = end;
        } else {
            q += strlen(q);  // the PicoMite reads no further: STRING * 31 has 255 characters
        }
    } else {
        char name[MAXVARLEN + 1];
        q = struct_read_name(p, name);
        const int index = q ? struct_type_find(name) : -1;
        // A type is in the table before its members are read, but it cannot hold itself.
        if (index < 0 || &types[index] == t) return mmresult_ex(kError, "Unknown type in TYPE definition");
        m.type = T_STRUCT;
        m.size = (uint8_t) index;
    }
    skipspace(q);
    if (*q) return mmresult_ex(kError, invalid);
    for (int i = 0; i < t->member_count; i++) {
        if (strcmp(t->members[i].name, m.name) == 0) {
            return mmresult_ex(kError, "%s already declared", m.name);
        }
    }
    StructMember *members = (StructMember *) realloc(
            t->members, (size_t) (t->member_count + 1) * sizeof(StructMember));
    if (!members) return kOutOfMemory;
    t->members = members;
    t->members[t->member_count++] = m;
    return kOk;
}

static int struct_nesting(int index) {
    int deepest = 0;
    for (int i = 0; i < types[index].member_count; i++) {
        const StructMember *m = &types[index].members[i];
        if (m->type != T_STRUCT) continue;
        const int depth = struct_nesting(m->size);
        if (depth > deepest) deepest = depth;
    }
    return deepest + 1;
}

MmResult struct_prepare(void) {
    for (int i = 0; i < struct_type_count; i++) free(types[i].members);
    memset(types, 0, sizeof(types));
    struct_type_count = 0;
    struct_write_back_count = 0;

    CurrentLinePtr = NULL;
    StructType *t = NULL;
    for (const char *p = ProgMemory; ; ) {
        if (*p != T_NEWLINE) {  // To the start of the next statement.
            while (*p) p++;
            p++;
        }
        if (*p == 0) break;
        if (*p == T_NEWLINE) CurrentLinePtr = p++;
        if (*p == T_LINENBR) p += 3;
        skipspace(p);
        if (*p == T_LABEL) {
            p += p[1] + 2;
            skipspace(p);
        }
        if (!*p || *p == '\'') continue;

        const bool is_command = (unsigned char) p[0] >= C_BASETOKEN && (unsigned char) p[1] >= C_BASETOKEN;
        const CommandToken cmd = is_command ? commandtbl_decode(p) : 0;
        if (is_command && cmd == cmdTYPE) {
            if (t) return mmresult_ex(kError, "Nested TYPE not allowed");
            char name[MAXVARLEN + 1];
            const char *after = struct_read_name(p + sizeof(CommandToken), name);
            if (after) skipspace(after);
            if (!after || (*after && *after != '\'')) return mmresult_ex(kError, "Invalid TYPE name");
            if (struct_type_find(name) >= 0) return mmresult_ex(kError, "%s already declared", name);
            if (struct_type_count == MAX_STRUCT_TYPES) return mmresult_ex(kError, "Too many TYPE definitions");
            t = &types[struct_type_count++];
            strcpy(t->name, name);
        } else if (is_command && cmd == cmdEND_TYPE) {
            if (!t) return mmresult_ex(kError, "END TYPE without TYPE");
            if (t->member_count == 0) return mmresult_ex(kError, "TYPE has no members");
            if (struct_nesting((int) (t - types)) > MAX_STRUCT_NESTING) {
                return mmresult_ex(kError, "TYPE nested too deep");
            }
            t = NULL;
        } else if (t) {
            char text[STRINGSIZE];
            struct_statement_text(p, text, sizeof(text));
            ON_FAILURE_RETURN(struct_add_member(t, text));
        }
    }
    if (t) return mmresult_ex(kError, "No matching END TYPE");
    return struct_layout();
}

//
// Members.
//

int struct_find_base(const char *p, const char **dot) {
    char name[MAXVARLEN + 1];
    skipspace(p);
    if (!isnamestart(*p)) return -1;
    size_t n = 0;
    while (isalnum((unsigned char) *p) || *p == '_') {
        if (n == MAXVARLEN) return -1;
        name[n++] = toupper(*p++);
    }
    if (*p != '.') return -1;
    name[n] = '\0';
    int idx = -1, global_idx = -1;
    if (FAILED(vartbl_find(name, LocalIndex, &idx, &global_idx))) idx = global_idx;
    if (idx < 0 || !(vartbl[idx].type & T_STRUCT)) return -1;
    if (dot) *dot = p;
    return idx;
}

static StructCopy *copies = NULL;
static int copies_capacity = 0;

void struct_write_back_exchange(StructWriteBack *other) {
    const StructWriteBack mine = { copies, struct_write_back_count, copies_capacity };
    copies = other->copies;
    struct_write_back_count = other->count;
    copies_capacity = other->capacity;
    *other = mine;
}

static char *struct_copy_out(char *base, int count, int stride, int element) {
    for (int i = 0; i < struct_write_back_count; i++) {
        const StructCopy *c = &copies[i];
        if (c->base == base && c->depth == ExecDepth && c->element == element) return c->copy;
    }
    char *copy = (char *) GetTempMemory((size_t) count * element);
    char *original = (char *) GetTempMemory((size_t) count * element);
    for (int i = 0; i < count; i++) {
        memcpy(copy + (size_t) i * element, base + (size_t) i * stride, element);
    }
    memcpy(original, copy, (size_t) count * element);
    if (struct_write_back_count == copies_capacity) {
        const int capacity = copies_capacity + 32;
        StructCopy *grown = (StructCopy *) realloc(copies, (size_t) capacity * sizeof(StructCopy));
        if (!grown) ON_FAILURE_ERROR_EX(kOutOfMemory, NULL);
        copies = grown;
        copies_capacity = capacity;
    }
    copies[struct_write_back_count++] =
            (StructCopy) { base, copy, original, count, stride, element, ExecDepth };
    return copy;
}

void struct_write_back(int depth) {
    while (struct_write_back_count > 0 && copies[struct_write_back_count - 1].depth >= depth) {
        const StructCopy *c = &copies[--struct_write_back_count];
        if (c->depth > depth) continue;
        for (int i = 0; i < c->count; i++) {
            const size_t at = (size_t) i * c->element;
            if (memcmp(c->copy + at, c->original + at, c->element) != 0) {
                memcpy(c->base + (size_t) i * c->stride, c->copy + at, c->element);
            }
        }
    }
}

void struct_write_back_discard(int depth) {
    while (struct_write_back_count > 0 && copies[struct_write_back_count - 1].depth >= depth) {
        struct_write_back_count--;
    }
}

bool struct_is_strided(const struct s_vartbl *var) {
    return var >= vartbl + MAXVARS && var->owner == -1;
}

static int struct_element_count(const DIMTYPE *dims) {
    int n = 1;
    for (int i = 0; i < MAXDIM && dims[i] != 0; i++) n *= DimUpper(dims[i]) + 1 - mmb_options.base;
    return n;
}

void *struct_resolve(char *base, int type, const char *p, int action, const struct s_vartbl *array) {
    static int next_view = 0;
    const StructType *t = struct_type(type);
    const StructMember *m = NULL;
    const DIMTYPE *dims = NULL;  // Of the view, when it is an array.

    for (;;) {
        char name[MAXVARLEN + 1];
        const char *after = struct_read_name(p + 1, name);
        if (!after) ON_FAILURE_ERROR_EX(kInvalidName, NULL);
        p = after;
        m = NULL;
        for (int i = 0; i < t->member_count && !m; i++) {
            if (strcmp(t->members[i].name, name) == 0) m = &t->members[i];
        }
        if (!m) {
            error_throw_ex(kError, "Unknown structure member $", name);
            return NULL;
        }
        if (*p == '$' || *p == '%' || *p == '!') {
            if (m->type != (*p == '$' ? T_STR : *p == '%' ? T_INT : T_NBR)) {
                error_throw_ex(kError, "Conflicting variable type");
                return NULL;
            }
            p++;
        }
        base += m->offset;
        skipspace(p);
        if (*p == '(') {
            if (m->dims[0] == 0) {
                error_throw_ex(kError, "Array dimensions");
                return NULL;
            }
            const char *inside = p + 1;
            skipspace(inside);
            const char *close = getclosebracket(p);
            if (*inside == ')') {
                if (!(action & V_EMPTY_OK) || array || close[1] == '.') {
                    error_throw_ex(kError, "Array dimensions");
                    return NULL;
                }
                dims = m->dims;
            } else {
                int index = 0, scale = 1, count = 0;
                getargs(&p, MAXDIM * 2, DELIM_BRA_COMMA);
                if (!(argc & 1)) ON_FAILURE_ERROR_EX(kInvalidArrayDimensions, NULL);
                for (int i = 0; i < argc; i += 2, count++) {
                    const int bound = count < MAXDIM ? m->dims[count] : 0;
                    if (bound == 0) {
                        error_throw_ex(kError, "Array dimensions");
                        return NULL;
                    }
                    const MMINTEGER at = getinteger(argv[i]);
                    if (at < mmb_options.base || at > DimUpper(bound)) {
                        error_throw_ex(kError, "Index out of bounds");
                        return NULL;
                    }
                    index += (int) (at - mmb_options.base) * scale;
                    scale *= DimUpper(bound) + 1 - mmb_options.base;
                }
                if (count < MAXDIM && m->dims[count] != 0) {
                    error_throw_ex(kError, "Array dimensions");
                    return NULL;
                }
                base += (size_t) index * struct_element_size(m);
            }
            p = close + 1;
        } else if (m->dims[0] != 0) {
            error_throw_ex(kError, "Array member requires index");
            return NULL;
        }
        if (*p != '.') break;
        if (m->type != T_STRUCT) {
            error_throw_ex(kError, "$ is not a structure", m->name);
            return NULL;
        }
        t = struct_type(m->size);
    }

    char *data = base;
    if (array) {
        if (m->type == T_STRUCT) {
            error_throw_ex(kError, "$ is a structure", m->name);
            return NULL;
        }
        data = struct_copy_out(base, struct_element_count(array->dims), struct_type(type)->size,
                               struct_element_size(m));
        dims = array->dims;
    }

    VarIndex = MAXVARS + next_view;
    next_view = (next_view + 1) % MAX_STRUCT_VIEWS;
    struct s_vartbl *view = &vartbl[VarIndex];
    memset(view, 0, sizeof(*view));
    memcpy(view->name, m->name, MAXVARLEN);
    view->type = m->type | T_IMPLIED | T_PTR;
    view->size = m->type & (T_STR | T_STRUCT) ? m->size : 0;
    view->owner = array ? -1 : 0;
    view->val.s = data;
    if (dims) memcpy(view->dims, dims, sizeof(view->dims));
    return data;
}

//
// Whole structures.
//

bool struct_is_function(int fun_idx) {
    if (!struct_type_count) return false;
    const char *p = funtbl[fun_idx].addr + sizeof(CommandToken);
    p = skipvar(p, false);
    skipspace(p);
    int type;
    if (tokentbl_peek(p) != tokenAS) return false;
    tokentbl_read(&p);
    return struct_check_type(p, &type) != NULL;
}

char *struct_value(const char *p, int *type) {
    skipspace(p);
    if (!isnamestart(*p)) {
        error_throw_ex(kError, "Expected a structure variable");
        return NULL;
    }
    const char *after = skipvar(p, false);
    skipspace(after);
    if (*after && *after != '\'') {
        error_throw_ex(kError, "Expression syntax");
        return NULL;
    }
    char *value = NULL;
    const int fun_idx = strchr(p, '(') ? FindSubFun(p, kFunction) : -1;
    if (fun_idx >= 0) {
        if (!struct_is_function(fun_idx)) {
            error_throw_ex(kError, "Expected a structure variable");
            return NULL;
        }
        MMFLOAT f = 0.0;
        MMINTEGER i = 0;
        int t = T_NOTYPE;
        DefinedSubFun(true, p, fun_idx, &f, &i, &value, &t);
        *type = STRUCT_TYPE_OF(t);
        return value;
    }
    value = (char *) findvar(p, V_FIND | V_NOFIND_ERR);
    if (!(vartbl[VarIndex].type & T_STRUCT)) {
        error_throw_ex(kError, "Expected a structure variable");
        return NULL;
    }
    *type = vartbl[VarIndex].size;
    return value;
}

void struct_let(char *dst, int type, const char *p) {
    int src_type = -1;
    const char *src = struct_value(p, &src_type);
    if (src_type != type) error_throw_ex(kError, "Structure types must match");
    memmove(dst, src, struct_type(type)->size);
}

/** Evaluates one value into a member; returns what follows it. */
static const char *struct_set_value(const char *p, const StructMember *m, char *dst) {
    MMFLOAT f = 0.0;
    MMINTEGER i = 0;
    char *s = NULL;
    int t = m->type;
    char sub_name[MAXVARLEN + 2];
    strcpy(sub_name, CurrentSubFunName);
    p = evaluate(p, &f, &i, &s, &t, false);
    strcpy(CurrentSubFunName, sub_name);
    if (m->type == T_STR) {
        if (*(unsigned char *) s > m->size) {
            ON_FAILURE_ERROR_EX(kStringTooLong, NULL);
        }
        Mstrcpy(dst, s);
    } else if (m->type == T_INT) {
        *(MMINTEGER *) dst = i;
    } else {
        *(MMFLOAT *) dst = f;
    }
    return p;
}

/** Sets the members of one structure from the list at p; 'first' until a value was read. */
static const char *struct_set_members(const char *p, int type, char *dst, bool *first) {
    const StructType *t = struct_type(type);
    for (int k = 0; k < t->member_count; k++) {
        const StructMember *m = &t->members[k];
        for (int e = 0; e < m->elements; e++) {
            char *to = dst + m->offset + (size_t) e * struct_element_size(m);
            if (m->type == T_STRUCT) {
                p = struct_set_members(p, m->size, to, first);
                continue;
            }
            if (!*first) {
                skipspace(p);
                if (*p != ',') {
                    error_throw_ex(kError, "Not enough initialisation values");
                    return NULL;
                }
                p++;
            }
            *first = false;
            p = struct_set_value(p, m, to);
        }
    }
    return p;
}

void struct_initialise(char *dst, int type, int count, const char *p) {
    skipspace(p);
    if (*p != '(') {
        if (count == 1 && isnamestart(*p)) {
            struct_let(dst, type, p);
            return;
        }
        error_throw_ex(kError, "Expected '(' for structure initialisation");
        return;
    }
    p++;
    bool first = true;
    for (int i = 0; i < count; i++) {
        p = struct_set_members(p, type, dst + (size_t) i * struct_type(type)->size, &first);
    }
    skipspace(p);
    if (*p != ')') error_throw_ex(kError, "Too many initialisation values");
}

void struct_list(const char *p) {
    int only = -1;
    if (!parse_is_end(p)) {
        char name[MAXVARLEN + 1];
        const char *after = struct_read_name(p, name);
        if (after) skipspace(after);
        if (!after || !parse_is_end(after)) ERROR_SYNTAX;
        only = struct_type_find(name);
        if (only < 0) error_throw_ex(kError, "TYPE not found");
    }
    if (struct_type_count == 0) {
        display_puts("No structure types defined\r\n");
        return;
    }
    char buf[STRINGSIZE];
    for (int i = 0; i < struct_type_count; i++) {
        if (only >= 0 && i != only) continue;
        const StructType *t = struct_type(i);
        display_puts("TYPE ");
        display_puts(t->name);
        display_puts("\r\n");
        for (int k = 0; k < t->member_count; k++) {
            const StructMember *m = &t->members[k];
            snprintf(buf, sizeof(buf), "    %s", m->name);
            display_puts(buf);
            for (int d = 0; d < MAXDIM && m->dims[d] != 0; d++) {
                snprintf(buf, sizeof(buf), "%s%d", d ? "," : "(", DimUpper(m->dims[d]));
                display_puts(buf);
            }
            if (m->dims[0] != 0) display_puts(")");
            display_puts(" AS ");
            if (m->type == T_INT) display_puts("INTEGER");
            else if (m->type == T_NBR) display_puts("FLOAT");
            else if (m->type == T_STRUCT) display_puts(types[m->size].name);
            else {
                snprintf(buf, sizeof(buf), "STRING LENGTH %d", m->size);
                display_puts(buf);
            }
            snprintf(buf, sizeof(buf), "  ' offset=%d\r\n", m->offset);
            display_puts(buf);
        }
        snprintf(buf, sizeof(buf), "END TYPE  ' size=%d bytes\r\n\r\n", t->size);
        display_puts(buf);
    }
}
