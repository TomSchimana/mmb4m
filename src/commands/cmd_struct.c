/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_struct.c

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

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "../common/file_private.h"
#include "../common/mmb4l.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/streamio.h"
#include "../core/structs.h"
#include "../core/tokentbl.h"

/** TYPE: the block was read when the program was loaded, so it is stepped over. */
void cmd_type(void) {
    if (!CurrentLinePtr) ERROR_INVALID("at the prompt");
    const char *p = nextstmt;
    for (;;) {
        p = GetNextCommand(p, NULL, "No matching END TYPE");
        if (commandtbl_decode(p) == cmdEND_TYPE) {
            skipelement(p);
            nextstmt = p;
            line_after_jump();
            return;
        }
    }
}

void cmd_end_type(void) {
    error_throw_ex(kError, "END TYPE without TYPE");
}

typedef struct {
    char *data;
    int type;    // The index of its structure type.
    int size;    // Bytes of one structure.
    int count;   // Structures: more than 1 only for a whole array.
    bool array;  // Written as array().
} StructRef;

/** Does the argument end in empty brackets, array() ? */
static bool ends_in_empty_brackets(const char *arg) {
    const char *end = arg + strlen(arg);
    while (end > arg && end[-1] == ' ') end--;
    if (end == arg || *--end != ')') return false;
    while (end > arg && end[-1] == ' ') end--;
    return end > arg && end[-1] == '(';
}

/** The structure or, with 'array' allowed, the array of structures an argument names. */
static StructRef struct_ref(const char *arg, const char *message) {
    StructRef ref = { 0 };
    ref.array = ends_in_empty_brackets(arg);
    ref.data = (char *) findvar(arg, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
    const struct s_vartbl *var = &vartbl[VarIndex];
    if (!(var->type & T_STRUCT)) error_throw_ex(kError, message);
    ref.type = var->size;
    ref.size = struct_type(ref.type)->size;
    ref.count = 1;
    if (ref.array) {
        for (int i = 0; i < MAXDIM && var->dims[i] != 0; i++) {
            ref.count *= DimUpper(var->dims[i]) + 1 - mmb_options.base;
        }
    }
    return ref;
}

static void cmd_struct_copy(const char *p) {
    const DelimType delim[] = { tokenTO, 0 };
    getargs(&p, 3, delim);
    if (argc != 3) error_throw_ex(kError, "Expected TO");
    const StructRef src = struct_ref(argv[0], "Source must be a structure variable");
    const StructRef dst = struct_ref(argv[2], "Destination must be a structure variable");
    if (src.type != dst.type) error_throw_ex(kError, "Structure types must match");
    if (src.array != dst.array) {
        error_throw_ex(kError, "Both source and destination must be arrays or both must be single structs");
    }
    if (dst.count < src.count) error_throw_ex(kError, "Destination array too small");
    memmove(dst.data, src.data, (size_t) src.count * src.size);
}

static void cmd_struct_clear(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_SYNTAX;
    const StructRef ref = struct_ref(argv[0], "Expected a structure variable");
    memset(ref.data, 0, (size_t) ref.count * ref.size);
}

static void cmd_struct_swap(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) error_throw_ex(kError, "Expected comma");
    const StructRef a = struct_ref(argv[0], "First argument must be a structure variable");
    const StructRef b = struct_ref(argv[2], "Second argument must be a structure variable");
    if (a.type != b.type) error_throw_ex(kError, "Structure types must match");
    if (a.array || b.array) error_throw_ex(kError, "Expected a structure variable");
    char *tmp = (char *) GetTempMemory(a.size);
    memcpy(tmp, a.data, a.size);
    memmove(a.data, b.data, a.size);
    memcpy(b.data, tmp, a.size);
}

/** What array().member names: the member's values lie 'stride' bytes apart. */
typedef struct {
    char *elements;  // The first structure.
    int stride;
    int count;
    char *values;    // A copy of the member of each, end to end.
    int type;        // T_INT, T_NBR or T_STR.
    int size;        // The maximum length of a string.
    int width;       // Bytes of one value.
} StructColumn;

static StructColumn struct_column(const char *arg) {
    StructColumn col = { 0 };
    const char *open = strchr(arg, '(');
    if (!open) error_throw_ex(kError, "Expected a structure array");
    char array[STRINGSIZE];
    const size_t len = (size_t) (getclosebracket(open) + 1 - arg);
    memcpy(array, arg, len);
    array[len] = '\0';
    if (!ends_in_empty_brackets(array)) error_throw_ex(kError, "Expected structarray().membername syntax");
    const StructRef ref = struct_ref(array, "Expected a structure array");
    if (arg[len] != '.') error_throw_ex(kError, "Expected structarray().membername syntax");
    col.elements = ref.data;
    col.stride = ref.size;
    col.count = ref.count;
    col.values = (char *) findvar(arg, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
    col.type = TypeMask(vartbl[VarIndex].type);
    col.size = vartbl[VarIndex].size;
    col.width = (col.type & T_STR) ? col.size + 1 : 8;
    return col;
}

// STRUCT SORT's order, for qsort().
static const StructColumn *sort_column;
static int sort_flags;

static int struct_sort_compare(const void *pa, const void *pb) {
    const int ia = *(const int *) pa, ib = *(const int *) pb;
    const char *a = sort_column->values + (size_t) ia * sort_column->width;
    const char *b = sort_column->values + (size_t) ib * sort_column->width;
    int cmp = 0;
    if (sort_column->type & T_INT) {
        const MMINTEGER x = *(const MMINTEGER *) a, y = *(const MMINTEGER *) b;
        cmp = (x > y) - (x < y);
    } else if (sort_column->type & T_NBR) {
        const MMFLOAT x = *(const MMFLOAT *) a, y = *(const MMFLOAT *) b;
        cmp = (x > y) - (x < y);
    } else {
        const int la = (unsigned char) *a, lb = (unsigned char) *b;
        if ((sort_flags & 4) && (la == 0) != (lb == 0)) return la == 0 ? 1 : -1;  // empty ones last
        for (int i = 1; cmp == 0 && i <= la && i <= lb; i++) {
            int x = (unsigned char) a[i], y = (unsigned char) b[i];
            if (sort_flags & 2) {
                x = toupper(x);
                y = toupper(y);
            }
            cmp = (x > y) - (x < y);
        }
        if (cmp == 0) cmp = (la > lb) - (la < lb);
    }
    if (sort_flags & 1) cmp = -cmp;
    return cmp ? cmp : (ia > ib) - (ia < ib);  // equal ones keep their order
}

static void cmd_struct_sort(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    const int flags = argc == 3 ? (int) getint(argv[2], 0, 7) : 0;
    const StructColumn col = struct_column(argv[0]);
    int *order = (int *) GetTempMemory((size_t) col.count * sizeof(int));
    for (int i = 0; i < col.count; i++) order[i] = i;
    sort_column = &col;
    sort_flags = flags;
    qsort(order, col.count, sizeof(int), struct_sort_compare);
    char *sorted = (char *) GetTempMemory((size_t) col.count * col.stride);
    for (int i = 0; i < col.count; i++) {
        memcpy(sorted + (size_t) i * col.stride, col.elements + (size_t) order[i] * col.stride, col.stride);
    }
    memcpy(col.elements, sorted, (size_t) col.count * col.stride);
}

/** STRUCT EXTRACT array().member, dest() and STRUCT INSERT src(), array().member */
static void cmd_struct_extract(const char *p, bool insert) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) error_throw_ex(kError, insert ? "Expected comma after source array" : "Expected comma and destination array");
    const char *simple = insert ? argv[0] : argv[2];
    const StructColumn col = struct_column(insert ? argv[2] : argv[0]);

    char *data = (char *) findvar(simple, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
    const struct s_vartbl *var = &vartbl[VarIndex];
    if ((var->type & T_STRUCT) || struct_is_strided(var)) {
        error_throw_ex(kError, insert ? "Source must be a simple array, not a structure"
                                      : "Destination must be a simple array, not a structure");
    }
    if (var->dims[0] == 0 || !ends_in_empty_brackets(simple)) {
        error_throw_ex(kError, insert ? "Source must be an array" : "Destination must be an array");
    }
    if (var->dims[1] != 0) {
        error_throw_ex(kError, insert ? "Source must be a 1-dimensional array"
                                      : "Destination must be a 1-dimensional array");
    }
    if (!insert && (var->type & T_CONST)) ERROR_CANNOT_CHANGE_A_CONSTANT;
    const int count = DimUpper(var->dims[0]) + 1 - mmb_options.base;
    if (count != col.count) {
        error_throw_ex(kError, "Arrays must have the same size (source=%, dest=%)",
                       insert ? count : col.count, insert ? col.count : count);
    }
    if (TypeMask(var->type) != col.type) {
        error_throw_ex(kError, "Type mismatch: structure member and array must have same type");
    }
    if ((col.type & T_STR) && var->size != col.size) {
        error_throw_ex(kError, "String length mismatch: member length=%, array length=%", col.size, var->size);
    }
    // The copy of the member is written back at the end of the command.
    if (insert) memcpy(col.values, data, (size_t) count * col.width);
    else memcpy(data, col.values, (size_t) count * col.width);
}

static void struct_print_value(const StructMember *m, const char *data) {
    char buf[STRINGSIZE];
    if (m->type == T_INT) {
        IntToStr(buf, *(const MMINTEGER *) data, 10);
        display_puts(buf);
    } else if (m->type == T_NBR) {
        FloatToStr(buf, *(const MMFLOAT *) data, 0, STR_AUTO_PRECISION, ' ');
        display_puts(buf);
    } else {
        display_puts("\"");
        memcpy(buf, data + 1, (unsigned char) *data);
        buf[(unsigned char) *data] = '\0';
        display_puts(buf);
        display_puts("\"");
    }
}

static void struct_print_members(int type, const char *data, int indent) {
    const StructType *t = struct_type(type);
    char buf[STRINGSIZE];
    for (int i = 0; i < t->member_count; i++) {
        const StructMember *m = &t->members[i];
        const char *at = data + m->offset;
        const bool array = m->dims[0] != 0;
        if (m->type == T_STRUCT) {
            const StructType *nested = struct_type(m->size);
            for (int e = 0; e < m->elements; e++) {
                if (array) snprintf(buf, sizeof(buf), "%*s.%s(%d) = %s:\r\n", indent, "", m->name, e + mmb_options.base, nested->name);
                else snprintf(buf, sizeof(buf), "%*s.%s = %s:\r\n", indent, "", m->name, nested->name);
                display_puts(buf);
                struct_print_members(m->size, at + (size_t) e * nested->size, indent + 2);
            }
            continue;
        }
        snprintf(buf, sizeof(buf), "%*s.%s%s = ", indent, "", m->name, array ? "()" : "");
        display_puts(buf);
        for (int e = 0; e < m->elements; e++) {
            if (e) display_puts(", ");
            struct_print_value(m, at + (size_t) e * (m->type == T_STR ? m->size + 1 : 8));
        }
        display_puts("\r\n");
    }
}

static void cmd_struct_print(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_SYNTAX;
    const StructRef ref = struct_ref(argv[0], "Expected a structure variable");
    char buf[STRINGSIZE];
    if (!ref.array) {
        snprintf(buf, sizeof(buf), "%s:\r\n", struct_type(ref.type)->name);
        display_puts(buf);
        struct_print_members(ref.type, ref.data, 2);
        return;
    }
    snprintf(buf, sizeof(buf), "%s array (%d elements):\r\n", struct_type(ref.type)->name, ref.count);
    display_puts(buf);
    for (int i = 0; i < ref.count; i++) {
        snprintf(buf, sizeof(buf), "[%d]:\r\n", i + mmb_options.base);
        display_puts(buf);
        struct_print_members(ref.type, ref.data + (size_t) i * ref.size, 2);
    }
}

/** STRUCT SAVE #n, var and STRUCT LOAD #n, var: the bytes of the structure or of the whole array. */
static void cmd_struct_file(const char *p, bool load) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc == 0 || *argv[0] != '#') error_throw_ex(kError, "Expected #filenumber");
    if (argc != 3) error_throw_ex(kError, "Expected comma");
    const int fnbr = (int) getint(argv[0] + 1, 1, MAXOPENFILES);
    if (file_table[fnbr].type == fet_closed) error_throw_ex(kError, "File not open");
    if (file_table[fnbr].type != fet_file) error_throw_ex(kError, "Not a disk file");
    const StructRef ref = struct_ref(argv[2], "Expected a structure variable");
    const size_t bytes = (size_t) ref.count * ref.size;
    if (load) {
        char *data = (char *) GetTempMemory(bytes);
        if (streamio_read(fnbr, data, bytes) != bytes) error_throw_ex(kError, "Not enough data in the file");
        memcpy(ref.data, data, bytes);
    } else if (streamio_write(fnbr, ref.data, bytes) != bytes) {
        ON_FAILURE_ERROR(errno ? errno : kError);
    }
}

void cmd_struct(void) {
    const char *p;
    if ((p = checkstring(cmdline, "COPY"))) cmd_struct_copy(p);
    else if ((p = checkstring(cmdline, "SORT"))) cmd_struct_sort(p);
    else if ((p = checkstring(cmdline, "CLEAR"))) cmd_struct_clear(p);
    else if ((p = checkstring(cmdline, "SWAP"))) cmd_struct_swap(p);
    else if ((p = checkstring(cmdline, "SAVE"))) cmd_struct_file(p, false);
    else if ((p = checkstring(cmdline, "LOAD"))) cmd_struct_file(p, true);
    else if ((p = checkstring(cmdline, "PRINT"))) cmd_struct_print(p);
    else if ((p = checkstring(cmdline, "EXTRACT"))) cmd_struct_extract(p, false);
    else if ((p = checkstring(cmdline, "INSERT"))) cmd_struct_extract(p, true);
    else error_throw_ex(kError, "Unknown STRUCT subcommand");
}

/** STRUCT(FIND array().member, value [, start]) or (FIND array().member, pattern$, [start], size) */
static void fun_struct_find(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 3 && argc != 5 && argc != 7) ERROR_ARGUMENT_COUNT;
    const StructColumn col = struct_column(argv[0]);
    int start = 0;
    if (argc >= 5 && *argv[4]) {
        start = (int) getint(argv[4], mmb_options.base, col.count + mmb_options.base) - mmb_options.base;
    }
    MMINTEGER at_index = -1;  // iret is also what a function in the value sets

    if (argc == 7) {
        if (!(col.type & T_STR)) error_throw_ex(kError, "Regex search only works with string members");
        // The pattern and the variable for the size are worked out once, not for each element.
        const char *pattern = parse_regex_pattern(argv[2]);
        const unsigned char *found = NULL;
        for (int i = start; i < col.count && !found; i++) {
            const unsigned char *s = (const unsigned char *) col.values + (size_t) i * col.width;
            if (!parse_regex_search((const char *) s + 1, *s, 0, pattern, NULL)) continue;
            found = s;
            at_index = i + mmb_options.base;
        }
        // Again for the size of the match; there is none beyond the end of a text: 0.
        if (found) (void) parse_regex_search((const char *) found + 1, *found, 0, pattern, argv[6]);
        else (void) parse_regex_search("", 0, 1, pattern, argv[6]);
        targ = T_INT;
        iret = at_index;
        return;
    }

    MMFLOAT f = 0.0;
    MMINTEGER n = 0;
    char *s = NULL;
    int t = T_NOTYPE;
    evaluate(argv[2], &f, &n, &s, &t, false);
    if ((col.type & T_STR) && !(t & T_STR)) error_throw_ex(kError, "Type mismatch: expected string value");
    if (!(col.type & T_STR) && (t & T_STR)) error_throw_ex(kError, "Type mismatch: expected numeric value");
    for (int i = start; i < col.count; i++) {
        const char *at = col.values + (size_t) i * col.width;
        const bool found = (col.type & T_STR) ? Mstrcmp(at, s) == 0
                : (col.type & T_INT) ? ((t & T_INT) ? *(const MMINTEGER *) at == n : (MMFLOAT) *(const MMINTEGER *) at == f)
                : *(const MMFLOAT *) at == ((t & T_INT) ? (MMFLOAT) n : f);
        if (found) {
            at_index = i + mmb_options.base;
            break;
        }
    }
    targ = T_INT;
    iret = at_index;
}

static const StructType *struct_named(const char *arg) {
    const int index = struct_type_find(getCstring(arg));
    if (index < 0) error_throw_ex(kError, "Structure type not found");
    return struct_type(index);
}

/** STRUCT(OFFSET type$, member$) and STRUCT(TYPE type$, member$) */
static void fun_struct_member(const char *p, bool offset) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_ARGUMENT_COUNT;
    const StructType *t = struct_named(argv[0]);
    const char *name = getCstring(argv[2]);
    for (int i = 0; i < t->member_count; i++) {
        if (strcasecmp(t->members[i].name, name) == 0) {
            iret = offset ? t->members[i].offset : TypeMask(t->members[i].type);
            targ = T_INT;
            return;
        }
    }
    error_throw_ex(kError, "Member not found in structure");
}

void fun_struct(void) {
    const char *p;
    if ((p = checkstring(ep, "FIND"))) {
        fun_struct_find(p);
    } else if ((p = checkstring(ep, "OFFSET"))) {
        fun_struct_member(p, true);
    } else if ((p = checkstring(ep, "TYPE"))) {
        fun_struct_member(p, false);
    } else if ((p = checkstring(ep, "SIZEOF"))) {
        iret = struct_named(p)->size;
        targ = T_INT;
    } else {
        ERROR_SYNTAX;
    }
}
