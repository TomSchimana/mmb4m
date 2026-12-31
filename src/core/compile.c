/*-*****************************************************************************

MMBasic for Linux (MMB4L)

compile.c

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

// See compile.h. The statements and expressions are found by where they stand:
// 'made' has a pointer for each byte of the program and of a pool with the
// arguments of functions, each ended as the interpreter ends its copy of them.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Commands.h"
#include "MMBasic.h"
#include "compile.h"
#include "funtbl.h"
#include "structs.h"
#include "thread.h"
#include "tokentbl.h"
#include "vartbl.h"
#include "../common/error.h"
#include "../common/mmb4l.h"
#include "../common/options.h"
#include "../common/parse.h"
#include "../common/utility.h"

#define POOL_SIZE    (1024 * 1024)
#define CHUNK_SIZE   (256 * 1024)
#define MAX_DEPTH    32
#define NOTES        512      // a power of two

enum { kTagNone = 1, kTagExpr, kTagStatement };

// Of a node.
enum {
    kInteger, kFloat, kString, kVariable, kArray, kFunctionCall,
    kCall,     // of a FUNCTION of the program
    kText,     // anything else that getvalue() can read
    kNot, kInv, kNegate,
    kAdd, kSubtract, kMultiply, kDivide, kDivideInt, kModulo, kAnd, kOr, kXor,
    kEqual, kNotEqual, kLess, kGreater, kLessEqual, kGreaterEqual, kShiftLeft, kShiftRight,
    kOperator  // any other: by its function
};

// Of a statement.
enum { kAsText, kCallSub, kLocal, kLet, kInc, kIf, kIfInline, kElse, kFor, kNext, kDo };

typedef union {
    MMFLOAT f;
    MMINTEGER i;
    char *s;
} Value;

typedef struct Node {
    uint8_t op;
    uint8_t type;           // of a variable the type of its suffix; of an operator or function its flags
    uint8_t count;          // of an array's indices
    bool keep;              // of an operator: the right operand can call a FUNCTION, which may change the left one's text
    FunctionToken token;
    int16_t symbol;
    Value value;            // of a constant
    const char *text;       // where it stands; of a function its argument in the pool
    struct Node *left, *right, **index;
    struct Call *call;
} Node;

typedef struct {
    uint8_t tag;
    bool pure;              // only constants, variables and operators: can be done twice
    Node *root;
    const char *text, *last, *end;  // its last byte + 1 without and with the spaces after it
} Expr;

#define COMPILE_MAX_PARAMETERS  20

typedef struct {
    int16_t symbol;
    uint8_t type;           // with T_IMPLIED if by AS; 0 for the default type
    bool array, by_value, by_reference;
} Parameter;

typedef struct {            // of a SUB or FUNCTION
    const char *body;       // NULL if DefinedSubFun() has to read it
    char name[MAXVARLEN + 2];
    uint8_t suffix;
    int count;
    Parameter result, parameter[COMPILE_MAX_PARAMETERS];
} Definition;

enum { kNoArgument, kVariableArgument, kValueArgument };

typedef struct {
    uint8_t kind;
    bool copy;              // a string: what follows may change it
    const Expr *expression;
    const char *text;
} Argument;

typedef struct Call {
    const Definition *definition;
    int index;
    Argument argument[];
} Call;

typedef struct {            // of a LOCAL
    Parameter variable;
    const Expr *value;
} Local;

typedef struct Branch {     // an ELSEIF
    const char *line, *cmdline, *next;
    const Expr *condition;
    struct Branch *otherwise;
    const char *target;     // where it goes on if there is no other ELSEIF
} Branch;

typedef struct {
    CompiledStatement base;
    Node *variable;
    const Expr *a, *b, *c;
    const char *name;
    int name_length;
    const char *target;     // found once
    Branch *branch;
    const CompiledStatement *then;
    const Call *call;
    const Local *local;
    int local_count;
    bool until;
} Statement;

typedef struct Chunk {
    struct Chunk *next;
    size_t used;
    char data[] ALIGNED_SUFFIX(8);
} Chunk;

typedef struct {
    bool pure;
    int depth;
    Node *texts;            // where there are structures, those getvalue() may read, linked by 'right'
} Parser;

bool compile_live = false;

static const uint8_t none = kTagNone;
static void **made = NULL;
static Definition *definitions[MAXSUBFUN];
static char *pool = NULL;
static size_t pool_used = 0;
static Chunk *chunks = NULL, *old_chunks = NULL;  // the program before may still have a statement running
static char *old_pool = NULL;
static bool shadow = false, shadow_text = false;
static CommandToken cmd_token_inc;
static struct { const char *copy, *text; } notes[NOTES];
static struct { uint32_t programs, statements, translated; uint64_t text, code; size_t bytes; } stats;

/*
 * Memory
 */

static void free_chunks(Chunk **list) {
    while (*list) {
        Chunk *next = (*list)->next;
        free(*list);
        *list = next;
    }
}

static void *make(size_t size) {
    size = (size + 7) & ~(size_t) 7;
    if (!chunks || chunks->used + size > CHUNK_SIZE) {
        Chunk *c = (Chunk *) calloc(1, sizeof(Chunk) + CHUNK_SIZE);
        if (!c) ON_FAILURE_ERROR_EX(kOutOfSystemMemory, NULL);
        c->next = chunks;
        chunks = c;
    }
    void *p = chunks->data + chunks->used;
    chunks->used += size;
    stats.bytes += size;
    return p;
}

static inline bool in_program(const char *p) { return p >= ProgMemory && p < ProgMemory + PROG_FLASH_SIZE; }
static inline bool in_pool(const char *p) { return p >= pool && p < pool + POOL_SIZE; }

/** The place in made[] for what stands at p, NULL if p is not in it. */
static inline void **place_of(const char *p) {
    if (in_program(p)) return &made[p - ProgMemory];
    if (in_pool(p)) return &made[PROG_FLASH_SIZE + (p - pool)];
    return NULL;
}

/** Puts text in the pool with a zero after it; NULL if it is full. */
static const char *pool_text(const char *p, size_t length) {
    if (pool_used + length + 1 > POOL_SIZE) return NULL;
    char *to = pool + pool_used;
    memcpy(to, p, length);
    to[length] = '\0';
    pool_used += length + 1;
    return to;
}

void compile_stop(void) {
    compile_live = false;
    mmbasic_set_evaluate_floor();
    (void) vartbl_symbols(false);
}

void compile_start(void) {
    compile_stop();
#if defined(COMPILE_ALWAYS)  // for tests: every program, whatever the option says
    const OptionsCompile mode = COMPILE_ALWAYS;
#else
    const OptionsCompile mode = mmb_options.compile;
#endif
    if (mode == kCompileOff) return;
    free_chunks(&old_chunks);
    old_chunks = chunks;
    chunks = NULL;
    free(old_pool);
    old_pool = pool;
    free(made);
    made = (void **) calloc(PROG_FLASH_SIZE + POOL_SIZE, sizeof(void *));
    pool = (char *) malloc(POOL_SIZE);
    pool_used = 0;
    const uint32_t programs = stats.programs;
    memset(&stats, 0, sizeof(stats));
    memset(notes, 0, sizeof(notes));
    memset(definitions, 0, sizeof(definitions));
    if (!made || !pool || FAILED(vartbl_symbols(true))) {
        compile_stop();
        return;
    }
    stats.programs = programs + 1;
    cmd_token_inc = commandtbl_get("Inc");
    shadow = mode == kCompileShadow;
    shadow_text = false;
    compile_live = true;
    mmbasic_set_evaluate_floor();
}

void compile_report(char *buf, size_t size) {
    if (mmb_options.compile == kCompileOff) {
        snprintf(buf, size, "OFF");
    } else if (!compile_live) {
        snprintf(buf, size, "NONE");
    } else {
        snprintf(buf, size, "COMPILED %u STMTS %u OF %u RAN %llu CODE %llu SIZE %zu", stats.programs,
                 stats.translated, stats.statements, (unsigned long long) (stats.text + stats.code),
                 (unsigned long long) stats.code, stats.bytes + pool_used);
    }
}

/*
 * Expressions: from the text. What this does not know gives NULL and is done
 * as text, so no error is found here.
 */

static Node *parse_operand(Parser *x, const char **pp, FunctionToken *next);
static Node *parse_operator(Parser *x, const char **pp, Node *left, FunctionToken *next);
static Call *parse_call(const char **pp, bool is_function);
static bool run_call(const Call *c, bool is_function, Value *v, int *type);

static bool at_end(const char *p) {
    skipspace(p);
    return *p == 0 || *p == '\'';
}

static Node *new_node(uint8_t op) {
    Node *n = (Node *) make(sizeof(Node));
    n->op = op;
    n->symbol = -1;
    return n;
}

/** getclosebracket(), but NULL if there is none. */
static const char *close_bracket(const char *p) {
    int depth = 0;
    bool in_quote = false;
    do {
        if (*p == 0) return NULL;
        if (*p == '"') in_quote = !in_quote;
        if (!in_quote) {
            if (*p == ')') {
                depth--;
            } else if (*p == '(') {
                depth++;
            } else {
                const FunctionToken token = tokentbl_read(&p);
                if (tokentype(token) & T_FUN) depth++;
                p--;
            }
        }
        p++;
    } while (depth);
    return p - 1;
}

static Node *parse_expression(Parser *x, const char **pp) {
    if (++x->depth > MAX_DEPTH) return NULL;
    FunctionToken next;
    Node *n = parse_operand(x, pp, &next);
    while (n && next != E_END) n = parse_operator(x, pp, n, &next);
    x->depth--;
    return n;
}

/** The operator at *pp or E_END, as at the end of getvalue(). */
static FunctionToken parse_next(const char **pp) {
    skipspace((*pp));
    return (tokentype(tokentbl_peek(*pp)) & T_OPER) ? tokentbl_read(pp) : E_END;
}

/** A name: a variable or an array's element, or NULL. */
static Node *parse_variable(Parser *x, const char **pp) {
    const char *p = *pp;
    if (!isnamestart(*p)) return NULL;
    char name[MAXVARLEN + 1] = { 0 };
    if (FAILED(parse_name(&p, name))) return NULL;
    if (struct_type_count && strchr(name, '.')) return NULL;
    Node *n = new_node(kVariable);
    n->text = *pp;
    if (*p == '$') n->type = T_STR;
    else if (*p == '%') n->type = T_INT;
    else if (*p == '!') n->type = T_NBR;
    if (n->type) p++;
    const char *after = p;
    skipspace(after);
    if (*p == '(') {
        int index = -1;
        if (funtbl_find(name, kFunction | kSub, &index) != kFunctionNotFound) return NULL;
        Node *indices[MAXDIM];
        n->op = kArray;
        do {
            p++;
            if (n->count == MAXDIM) return NULL;
            Node *i = parse_expression(x, &p);
            if (!i) return NULL;
            indices[n->count++] = i;
            skipspace(p);
        } while (*p == ',');
        if (*p != ')') return NULL;
        p++;
        if (*p == '.') return NULL;  // a member of a structure
        n->index = (Node **) make(n->count * sizeof(Node *));
        memcpy(n->index, indices, n->count * sizeof(Node *));
    } else if (*after == '(') {
        return NULL;
    }
    const int symbol = vartbl_symbol(name);
    if (symbol < 0) return NULL;
    n->symbol = (int16_t) symbol;
    if (struct_type_count) { n->right = x->texts; x->texts = n; }
    *pp = p;
    return n;
}

static Node *parse_function(Parser *x, const char **pp, FunctionToken token) {
    const char *p = *pp;
    Node *n = new_node(kFunctionCall);
    n->token = token;
    n->type = tokentype(token);
    x->pure = false;
    if (n->type & T_FUN) {
        const char *end = close_bracket(p);
        const char *start = p + tokensize(token);
        if (!end || end - start >= STRINGSIZE) return NULL;
        n->text = pool_text(start, end - start);
        if (!n->text) return NULL;
        *pp = end + 1;
    } else {
        *pp = p + tokensize(token);
    }
    return n;
}

static uint8_t operator_of(FunctionToken token) {
    void (*const f)(void) = tokenfunction(token);
    return f == op_add ? kAdd : f == op_subtract ? kSubtract : f == op_mul ? kMultiply : f == op_div ? kDivide
            : f == op_divint ? kDivideInt : f == op_mod ? kModulo : f == op_and ? kAnd : f == op_or ? kOr
            : f == op_xor ? kXor : f == op_equal ? kEqual : f == op_ne ? kNotEqual : f == op_lt ? kLess
            : f == op_gt ? kGreater : f == op_lte ? kLessEqual : f == op_gte ? kGreaterEqual
            : f == op_shiftleft ? kShiftLeft : f == op_shiftright ? kShiftRight : kOperator;
}

/** As getvalue(). */
static Node *parse_operand(Parser *x, const char **pp, FunctionToken *next) {
    if (++x->depth > MAX_DEPTH) return NULL;
    skipspace((*pp));
    const char *p = *pp;
    Node *n = NULL;
    if (*p >= C_BASETOKEN) {
        const FunctionToken token = tokentbl_peek(p);
        void (*const f)(void) = tokenfunction(token);
        if (f == op_not || f == op_inv || f == op_subtract || f == op_add) {
            *pp = p + tokensize(token);
            Node *value = parse_operand(x, pp, next);
            if (value && f == op_subtract) {
                while (value && *next != E_END && tokenfunction(*next) == op_exp) {
                    value = parse_operator(x, pp, value, next);
                }
            }
            x->depth--;
            if (!value || f == op_add) return value;
            n = new_node(f == op_not ? kNot : f == op_inv ? kInv : kNegate);
            n->left = value;
            return n;
        }
        if (!(tokentype(token) & (T_FUN | T_FNA))) return NULL;
        n = parse_function(x, pp, token);
    } else if (isnamestart(*p)) {
        n = parse_variable(x, pp);
        if (!n) {
            // A FUNCTION, a structure's member: as text.
            x->pure = false;
            const char *q = p;
            Call *call = parse_call(&q, true);
            const char *end = p + 1;
            while (isnamechar(*end)) end++;
            if (*end == '$' || *end == '%' || *end == '!') end++;
            const char *bracket = end;
            skipspace(bracket);
            if (*bracket == '(') {
                if (!close_bracket(bracket)) return NULL;
                end = skipvar(p, true);
            }
            n = new_node(call ? kCall : kText);
            n->call = call;
            n->text = p;
            *pp = call ? q : end;
            if (struct_type_count) { n->right = x->texts; x->texts = n; }
        }
    } else if (isdigit(*p) || *p == '.'
            || (*p == '&' && (toupper(p[1]) == 'H' || toupper(p[1]) == 'O' || toupper(p[1]) == 'B'))) {
        MMFLOAT f = 0;
        MMINTEGER i = 0;
        char *s = NULL;
        int type = T_NOTYPE;
        *pp = getvalue(p, &f, &i, &s, next, &type);
        n = new_node(type & T_INT ? kInteger : kFloat);
        if (type & T_INT) n->value.i = i; else n->value.f = f;
        x->depth--;
        return n;
    } else if (*p == '(') {
        *pp = p + 1;
        n = parse_expression(x, pp);
        if (!n || **pp != ')') return NULL;
        (*pp)++;
    } else if (*p == '"') {
        const char *end = strchr(p + 1, '"');
        if (!end || end - p - 1 > MAXSTRLEN) return NULL;
        if (memchr(p, '\\', end - p)) {  // OPTION ESCAPE decides
            n = new_node(kText);
            n->text = p;
            x->pure = false;
        } else {
            n = new_node(kString);
            n->value.s = (char *) make(MAXSTRLEN + 1);
            n->value.s[0] = (char) (end - p - 1);
            memcpy(n->value.s + 1, p + 1, end - p - 1);
        }
        *pp = end + 1;
    }
    if (!n) return NULL;
    *next = parse_next(pp);
    x->depth--;
    return n;
}

/** As doexpr(). */
static Node *parse_operator(Parser *x, const char **pp, Node *left, FunctionToken *next) {
    if (++x->depth > MAX_DEPTH) return NULL;
    const FunctionToken token = *next;
    FunctionToken after;
    const bool keep = calls_function(*pp, token);
    Node *right = parse_operand(x, pp, &after);
    while (right && after != E_END && tokenprecedence(token) > tokenprecedence(after)) {
        right = parse_operator(x, pp, right, &after);
    }
    if (!right) return NULL;
    Node *n = new_node(operator_of(token));
    n->token = token;
    n->type = tokentype(token);
    n->keep = keep;
    n->left = left;
    n->right = right;
    *next = after;
    x->depth--;
    return n;
}

/**
 * The expression at p, where there are no spaces, or NULL.
 *
 * @param  whole  Is it done from the program's text, not from a copy of the argument?
 */
static const Expr *expression(const char *p, bool whole) {
    void **place = place_of(p);
    if (!place) return NULL;
    if (*place) return *(uint8_t *) *place == kTagExpr ? (const Expr *) *place : NULL;
    *place = (void *) &none;
    Parser x = { .pure = true, .depth = 0 };
    const char *end = p;
    Node *root = parse_expression(&x, &end);
    if (!root) return NULL;
    skipspace(end);
    Expr *e = (Expr *) make(sizeof(Expr));
    e->tag = kTagExpr;
    e->pure = x.pure;
    e->root = root;
    e->text = p;
    e->end = e->last = end;
    while (e->last > p && e->last[-1] == ' ') e->last--;
    // "A structure is not a value" shows the rest of the text it stands in.
    for (Node *n = x.texts; n; n = n->right) {
        n->text = pool_text(n->text, (size_t) ((whole ? e->end : e->last) - n->text));
        if (!n->text) return NULL;
    }
    *place = e;
    return e;
}

/*
 * Expressions: their value
 */

/** The variable of a name that is seen here, or NULL. */
static inline struct s_vartbl *variable_of(const Node *n) {
    int global = -1;
    for (int i = vartbl_symbol_first[n->symbol]; i >= 0; i = vartbl_symbol_next[i]) {
        struct s_vartbl *v = &vartbl[i];
        if (v->owner != vartbl_owner) continue;
        if (v->level == 0) {
            global = i;
            if (LocalIndex == 0) break;
        } else if (vartbl_level(v) == LocalIndex) {
            VarIndex = i;
            return v;
        }
    }
    if (global < 0) return NULL;
    VarIndex = global;
    return &vartbl[global];
}

/** Has the variable the type that the name asks for, and is it no structure? */
static inline bool fits(const Node *n, const struct s_vartbl *v) {
    return (v->type & (n->type ? n->type : (mmb_options.default_type | T_IMPLIED))) && !(v->type & T_STRUCT);
}

static int value_of(const Node *n, Value *v);

/** The data of the variable of a node, or NULL if findvar() has to say what is wrong or make it. */
static inline char *data_of(const Node *n, int *type) {
    struct s_vartbl *v = variable_of(n);
    if (!v || !fits(n, v)) return NULL;
    if (n->op == kVariable) {
        if (v->dims[0] != 0) return NULL;
        *type = TypeMask(v->type);
        return (v->type & (T_PTR | T_STR)) ? v->val.s : (char *) &v->val;
    }
    int count = 0;
    while (count < MAXDIM && v->dims[count] != 0) count++;
    if (count != n->count || v->dims[0] < 0) return NULL;
    const int base = mmb_options.base;
    MMINTEGER at[MAXDIM];
    for (int i = 0; i < count; i++) {
        Value index;
        const int t = value_of(n->index[i], &index);
        if (t == T_STR) {  // as text it counts as 0
            if (base > 0) ON_FAILURE_ERROR_EX(kInvalidArrayDimensions, NULL);
            error_throw_legacy("Array dimensions");
        }
        const MMINTEGER in = t == T_NBR ? FloatToInt32(index.f) : index.i;
        if (in > DIMTYPE_MAX) error_throw_legacy("Array bound exceeds maximum: %", DIMTYPE_MAX);
        at[i] = (DIMTYPE) in;
        if (at[i] < base) ON_FAILURE_ERROR_EX(kInvalidArrayDimensions, NULL);
    }
    v = variable_of(n);  // a FUNCTION in an index may have changed the table
    int now = 0;
    while (v && now < MAXDIM && v->dims[now] != 0) now++;
    if (!v || now != count || !fits(n, v)) error_throw_legacy("Array dimensions");
    size_t offset = 0, step = 1;
    for (int i = 0; i < count; i++) {
        const int upper = DimUpper(v->dims[i]);
        offset += (size_t) (at[i] - base) * step;
        if (at[i] > upper && !vartbl_in_part(v, i, (int64_t) offset)) error_throw_legacy("Index out of bounds");
        step *= (size_t) (upper + 1 - base);
    }
    *type = TypeMask(v->type);
    return v->val.s + offset * ((v->type & T_STR) ? (size_t) v->size + 1 : 8);
}

/** The value of a node by getvalue(): what is not translated, and what is an error. */
static __attribute__((noinline)) int text_value(const Node *n, Value *v) {
    MMFLOAT f = 0;
    MMINTEGER i = 0;
    char *s = NULL;
    FunctionToken next;
    int type = T_NOTYPE;
    mmbasic_check_stack();
    getvalue(n->text, &f, &i, &s, &next, &type);
    type = TypeMask(type);
    if (type & T_NBR) v->f = f;
    else if (type & T_INT) v->i = i;
    else v->s = s;
    return type;
}

static __attribute__((noinline)) int function_value(const Node *n, Value *v) {
    mmbasic_check_stack();
    if (n->text) ep = n->text;
    targ = TypeMask(n->type);
    const int allowed = targ;
    tokenfunction(n->token)();
    if ((allowed & targ) == 0) {
        ON_FAILURE_ERROR_EX(INTERNAL_FAULT_EX("function returned unexpected type: expected=%d, got=%d", allowed, targ),
                            0);
    }
    if (targ & T_NBR) v->f = fret;
    if (targ & T_INT) v->i = iret;
    if (targ & T_STR) v->s = sret;
    return targ;
}

/** An operator by its function, as doexpr() applies it. */
static __attribute__((noinline)) int operator_value(const Node *n, int t1, Value a, int t2, Value b, Value *v) {
    if ((t1 & T_STR) != (t2 & T_STR)) error_throw_legacy("Incompatible types in expression");
    const int takes = n->type & (T_NBR | T_INT);
    if (takes == T_NBR || (takes == (T_NBR | T_INT) && ((t1 | t2) & T_NBR))) {
        if (t1 & T_INT) { a.f = (MMFLOAT) a.i; t1 = T_NBR; }
        if (t2 & T_INT) { b.f = (MMFLOAT) b.i; t2 = T_NBR; }
    } else if (takes == T_INT) {
        if (t1 & T_NBR) { a.i = FloatToInt64(a.f); t1 = T_INT; }
        if (t2 & T_NBR) { b.i = FloatToInt64(b.f); t2 = T_INT; }
    }
    if (!(n->type & T_OPER) || !(n->type & t1)) error_throw_legacy("Invalid operator");
    farg1 = (t1 & T_NBR) ? a.f : 0; farg2 = (t2 & T_NBR) ? b.f : 0;
    iarg1 = (t1 & T_INT) ? a.i : 0; iarg2 = (t2 & T_INT) ? b.i : 0;
    sarg1 = (t1 & T_STR) ? a.s : NULL; sarg2 = (t2 & T_STR) ? b.s : NULL;
    targ = t1;
    mmresult_clear();
    tokenfunction(n->token)();
    if (targ & T_NBR) v->f = fret;
    if (targ & T_INT) v->i = iret;
    if (targ & T_STR) v->s = sret;
    return targ;
}

/** value_of() for what is most often there, without a call. */
static inline int simple_value(const Node *n, Value *v) {
    if (n->op == kInteger) {
        v->i = n->value.i;
        return T_INT;
    }
    if (n->op == kVariable) {
        int type;
        const char *data = data_of(n, &type);
        if (data) {
            if (type & T_STR) v->s = (char *) data; else v->i = *(const MMINTEGER *) data;
            return type;
        }
    }
    return value_of(n, v);
}

#define ARITHMETIC(op)                                                             \
        if (t1 == T_INT && t2 == T_INT) {                                          \
            v->i = (MMINTEGER) ((uint64_t) a.i op (uint64_t) b.i);                 \
            return T_INT;                                                          \
        }                                                                          \
        if ((t1 | t2) & T_STR) break;                                              \
        v->f = (t1 == T_INT ? (MMFLOAT) a.i : a.f) op (t2 == T_INT ? (MMFLOAT) b.i : b.f); \
        return T_NBR

// Floats by their difference, as compare().
#define COMPARE(op)                                                                \
        if (t1 == T_INT && t2 == T_INT) {                                          \
            v->i = a.i op b.i;                                                     \
            return T_INT;                                                          \
        }                                                                          \
        if ((t1 | t2) & T_STR) break;                                              \
        {                                                                          \
            const MMFLOAT d = (t1 == T_INT ? (MMFLOAT) a.i : a.f) - (t2 == T_INT ? (MMFLOAT) b.i : b.f); \
            v->i = ((d > 0) - (d < 0)) op 0;                                       \
            return T_INT;                                                          \
        }

#define INTEGERS                                                                   \
        if ((t1 | t2) & T_STR) break;                                              \
        if (t1 == T_NBR) { a.i = FloatToInt64(a.f); t1 = T_INT; }                  \
        if (t2 == T_NBR) { b.i = FloatToInt64(b.f); t2 = T_INT; }

static __attribute__((noinline)) int value_of(const Node *n, Value *v) {
    switch (n->op) {
        case kInteger:
            v->i = n->value.i;
            return T_INT;
        case kFloat:
            v->f = n->value.f;
            return T_NBR;
        case kString:
            v->s = n->value.s;
            return T_STR;
        case kVariable:
        case kArray: {
            int type;
            const char *data = data_of(n, &type);
            if (!data) return text_value(n, v);
            if (type & T_STR) v->s = (char *) data; else v->i = *(const MMINTEGER *) data;
            return type;
        }
        case kFunctionCall:
            return function_value(n, v);
        case kCall: {
            int type;
            return run_call(n->call, true, v, &type) ? type : text_value(n, v);
        }
        case kText:
            return text_value(n, v);
        case kNot:
        case kInv:
        case kNegate: {
            const int t = value_of(n->left, v);
            if (t & T_STR) error_throw_legacy("Expected a number");
            if (n->op == kInv) {
                v->i = ~(t & T_NBR ? FloatToInt64(v->f) : v->i);
                return T_INT;
            }
            if (n->op == kNot) {
                if (t & T_NBR) v->f = v->f != 0 ? 0 : 1; else v->i = v->i != 0 ? 0 : 1;
            } else {
                if (t & T_NBR) v->f = -v->f; else v->i = (MMINTEGER) (0 - (uint64_t) v->i);
            }
            return t;
        }
        default:
            break;
    }

    Value a, b;
    int t1 = simple_value(n->left, &a);
    if (__builtin_expect(n->keep, 0) && (t1 & T_STR)) {
        char *copy = (char *) GetTempStrMemory();
        Mstrcpy(copy, a.s);
        a.s = copy;
    }
    int t2 = simple_value(n->right, &b);
    switch (n->op) {
        case kAdd:       ARITHMETIC(+);
        case kSubtract:  ARITHMETIC(-);
        case kMultiply:  ARITHMETIC(*);
        case kDivide: {
            if ((t1 | t2) & T_STR) break;
            const MMFLOAT by = t2 == T_INT ? (MMFLOAT) b.i : b.f;
            if (by == 0) break;
            v->f = (t1 == T_INT ? (MMFLOAT) a.i : a.f) / by;
            return T_NBR;
        }
        case kDivideInt:
            INTEGERS;
            if (b.i == 0 || b.i == -1) break;
            v->i = a.i / b.i;
            return T_INT;
        case kModulo:
            INTEGERS;
            if (b.i == 0 || b.i == -1) break;
            v->i = a.i % b.i;
            return T_INT;
        case kAnd:
            INTEGERS;
            v->i = a.i & b.i;
            return T_INT;
        case kOr:
            INTEGERS;
            v->i = a.i | b.i;
            return T_INT;
        case kXor:
            INTEGERS;
            v->i = a.i ^ b.i;
            return T_INT;
        case kEqual:        COMPARE(==);
        case kNotEqual:     COMPARE(!=);
        case kLess:         COMPARE(<);
        case kGreater:      COMPARE(>);
        case kLessEqual:    COMPARE(<=);
        case kGreaterEqual: COMPARE(>=);
        case kShiftLeft:
            INTEGERS;
            if (b.i < 0 || b.i > 63) break;
            v->i = (MMINTEGER) ((uint64_t) a.i << b.i);
            return T_INT;
        case kShiftRight:
            INTEGERS;
            if (b.i < 0 || b.i > 63) break;
            v->i = (MMINTEGER) ((uint64_t) a.i >> b.i);
            return T_INT;
        default:
            break;
    }
    return operator_value(n, t1, a, t2, b, v);
}

/** OPTION COMPILE SHADOW: the same as text, and an error if it is not the same. */
static void check_with_text(const Expr *e, int type, Value v) {
    MMFLOAT f = 0;
    MMINTEGER i = 0;
    char *s = NULL;
    int t = T_NOTYPE;
    shadow_text = true;
    evaluate(e->text, &f, &i, &s, &t, E_NOERROR);
    shadow_text = false;
    t = TypeMask(t);
    const bool same = t == type && ((t & T_NBR) ? memcmp(&f, &v.f, sizeof(f)) == 0 || (f != f && v.f != v.f)
            : (t & T_INT) ? i == v.i : Mstrcmp(s, v.s) == 0);
    if (s != v.s) ClearTempValue(s);  // a SELECT CASE of hundreds of texts would run out of them
    if (!same) error_throw_ex(kInternalFault, "OPTION COMPILE SHADOW: not the value the text gives");
}

/** The value of an expression, of the type asked for as evaluate() has it; T_NOTYPE takes any. */
static int expression_value(const Expr *e, int want, Value *v) {
    const int type = value_of(e->root, v);
    if (shadow && e->pure) check_with_text(e, type, *v);
    if ((want & (T_NBR | T_INT)) && (type & T_STR)) error_throw_legacy("Expected a number");
    if ((want & T_STR) && !(type & T_STR)) error_throw_legacy("Expected a string");
    if ((want & T_NBR) && (type & T_INT)) v->f = (MMFLOAT) v->i;
    else if ((want & T_INT) && (type & T_NBR)) v->i = FloatToInt64(v->f);
    return type;
}

static inline MMFLOAT expression_number(const Expr *e) {
    Value v;
    expression_value(e, T_NBR, &v);
    return v.f;
}

static inline MMINTEGER expression_integer(const Expr *e) {
    Value v;
    expression_value(e, T_INT, &v);
    return v.i;
}

void compile_argument(const char *copy, const char *text) {
    if (!in_program(text) && !in_pool(text)) return;
    const unsigned at = (unsigned) ((uintptr_t) copy & (NOTES - 1));
    notes[at].copy = copy;
    notes[at].text = text;
}

const char *compile_evaluate(const char *p, MMFLOAT *fa, MMINTEGER *ia, char **sa, int *ta, int flags) {
    if (shadow_text) return NULL;
    skipspace(p);
    const char *text = p;
    if (!in_program(p) && !in_pool(p)) {
        const unsigned at = (unsigned) ((uintptr_t) p & (NOTES - 1));
        if (notes[at].copy != p) return NULL;
        text = notes[at].text;
    }
    const Expr *e = expression(text, text == p);
    if (!e) return NULL;
    const char *end;
    if (text == p) {
        end = e->end;
    } else {
        // The copy may have gone and other text be in its place.
        const size_t length = (size_t) (e->last - text);
        if (memcmp(p, text, length) != 0) return NULL;
        end = p + length;
        skipspace(end);
    }
    if (*end != 0 && *end != ',' && *end != ')' && *end != '\'' && !(text == p && (flags & E_NOERROR))) return NULL;
    Value v;
    const int want = *ta;
    const int type = value_of(e->root, &v);
    if (shadow && e->pure) check_with_text(e, type, v);
    if ((want & (T_NBR | T_INT)) && (type & T_STR)) error_throw_legacy("Expected a number");
    if ((want & T_STR) && !(type & T_STR)) error_throw_legacy("Expected a string");
    *fa = (type & T_NBR) ? v.f : (type & T_INT) && (want & T_NBR) ? (MMFLOAT) v.i : 0;
    *ia = (type & T_INT) ? v.i : (type & T_NBR) && (want & T_INT) ? FloatToInt64(v.f) : 0;
    *sa = (type & T_STR) ? v.s : NULL;
    *ta = type;
    return end;
}

/*
 * SUBs and FUNCTIONs: as DefinedSubFun(), with the definition and the call
 * taken apart once. What is unusual in either is left to that.
 */

/** The type at the end of a name; 0 if there is none. */
static uint8_t parse_suffix(const char **pp) {
    const char c = **pp;
    const uint8_t type = c == '$' ? T_STR : c == '%' ? T_INT : c == '!' ? T_NBR : 0;
    if (type) (*pp)++;
    return type;
}

/** "AS type" at *pp, if it is there; false if it cannot be with this suffix. */
static bool parse_as(const char **pp, uint8_t *type) {
    skipspace((*pp));
    if (tokentbl_peek(*pp) != tokenAS) return true;
    *pp += tokensize(tokenAS);
    int given = 0;
    *pp = CheckIfTypeSpecified(*pp, &given, true);
    if (!(given & T_IMPLIED) || (*type && !(*type & given))) return false;
    *type = (uint8_t) given;
    skipspace((*pp));
    return true;
}

/** The symbol of a name for a local variable, or -1. */
static int local_symbol(const char **pp) {
    char name[MAXVARLEN + 1] = { 0 };
    int index = -1;
    if (!isnamestart(**pp) || FAILED(parse_name(pp, name))) return -1;
    if (funtbl_find(name, kFunction | kSub, &index) != kFunctionNotFound) return -1;
    return vartbl_symbol(name);
}

static const Definition *definition_of(int index, bool is_function) {
    Definition *d = definitions[index];
    if (d) return d->body ? d : NULL;
    d = definitions[index] = (Definition *) make(sizeof(Definition));
    const CommandToken token = commandtbl_decode(funtbl[index].addr);
    if (token == cmdCSUB || token == cmdCFUN) return NULL;
    const char *p = funtbl[index].addr + sizeof(CommandToken);
    skipspace(p);
    const char *start = p;
    char name[MAXVARLEN + 1] = { 0 };
    if (!isnamestart(*p) || FAILED(parse_name(&p, name))) return NULL;
    d->suffix = d->result.type = parse_suffix(&p);
    memcpy(d->name, start, p - start);
    if (is_function ? *p != '(' : d->suffix != 0) return NULL;
    const int symbol = vartbl_symbol(name);
    if (symbol < 0) return NULL;
    d->result.symbol = (int16_t) symbol;
    skipspace(p);
    const bool bracket = *p == '(';
    if (bracket) p++;
    skipspace(p);
    if (!at_end(p) && *p != ')') {
        for (;;) {
            if (d->count == COMPILE_MAX_PARAMETERS) return NULL;
            Parameter *a = &d->parameter[d->count];
            skipspace(p);
            if (toupper(p[0]) == 'B' && toupper(p[1]) == 'Y') {
                if (checkstring(p + 2, "VAL")) a->by_value = true;
                else if (checkstring(p + 2, "REF")) a->by_reference = true;
                if (a->by_value || a->by_reference) p += 5;
                skipspace(p);
            }
            const int s = local_symbol(&p);
            if (s < 0 || s == symbol) return NULL;
            a->symbol = (int16_t) s;
            for (int i = 0; i < d->count; i++) if (d->parameter[i].symbol == s) return NULL;
            a->type = parse_suffix(&p);
            if (*p == '(') {
                p++;
                skipspace(p);
                if (*p++ != ')') return NULL;
                a->array = true;
            }
            if (!parse_as(&p, &a->type)) return NULL;
            d->count++;
            if (*p != ',') break;
            p++;
        }
    }
    if (bracket) {
        if (*p != ')') return NULL;
        p++;
    }
    if (is_function && (!parse_as(&p, &d->result.type) || *p == '(')) return NULL;
    if (!at_end(p)) return NULL;
    skipelement(p);
    d->body = p;
    return d;
}

/** A call at *pp, which is left after it; NULL if it is not as usual. */
static Call *parse_call(const char **pp, bool is_function) {
    const char *p = *pp;
    char name[MAXVARLEN + 1] = { 0 };
    int index = -1;
    if (struct_type_count || FAILED(parse_name(&p, name))) return NULL;
    if (funtbl_find(name, is_function ? kFunction : kSub, &index) != kOk) return NULL;
    const uint8_t suffix = parse_suffix(&p);
    const Definition *d = definition_of(index, is_function);
    if (!d || d->suffix != suffix || (is_function && *p != '(')) return NULL;
    Call *c = (Call *) make(sizeof(Call) + d->count * sizeof(Argument));
    c->definition = d;
    c->index = index;
    skipspace(p);
    const bool bracket = *p == '(';
    if (bracket) p++;
    skipspace(p);
    if (!at_end(p) && *p != ')') {
        if (*p == ',') return NULL;
        for (int i = 0;; i++) {
            if (i == d->count) return NULL;
            const Parameter *to = &d->parameter[i];
            Argument *a = &c->argument[i];
            skipspace(p);
            if (*p != ',') {
                if (at_end(p) || *p == ')') return NULL;
                if (to->array) return NULL;  // a whole array is passed as text
                const Expr *e = expression(p, false);
                if (!e) return NULL;
                a->expression = e;
                a->text = pool_text(p, e->last - p);
                if (!a->text) return NULL;
                const bool variable = isnamestart(*p) && (e->root->op == kVariable || e->root->op == kArray);
                if (to->by_reference && !variable) return NULL;
                a->kind = variable && !to->by_value ? kVariableArgument : kValueArgument;
                if (!e->pure) for (int j = 0; j < i; j++) c->argument[j].copy = true;
                p = e->end;
            }
            if (*p != ',') break;
            p++;
        }
    }
    if (bracket) {
        if (*p != ')') return NULL;
        p++;
    }
    if (!is_function && !at_end(p)) return NULL;
    *pp = p;
    return c;
}

/** The type and flags of a variable declared so; 0 if OPTION DEFAULT NONE leaves it without. */
static inline uint8_t declared_type(uint8_t type) {
    return type ? type : (uint8_t) mmb_options.default_type;
}

static inline struct s_vartbl *add_local(const Parameter *a) {
    // A call that ended with an error can have left its variables, see DefinedSubFun().
    for (int j = vartbl_symbol_first[a->symbol]; j >= 0; j = vartbl_symbol_next[j]) {
        if (vartbl_level(&vartbl[j]) == LocalIndex) {
            char name[MAXVARLEN + 1] = { 0 };
            memcpy(name, vartbl[j].name, MAXVARLEN);
            error_throw_legacy("$ already declared", name);
        }
    }
    int i = -1;
    ON_FAILURE_ERROR_EX(vartbl_add_symbol(a->symbol, declared_type(a->type), LocalIndex, 0, &i), NULL);
    VarIndex = i;
    return &vartbl[i];
}

/**
 * Calls a SUB, whose body is then the next statement, or a FUNCTION.
 *
 * @param[out] v     The FUNCTION's value.
 * @param[out] type  The type of it.
 * @return           false if nothing was done and DefinedSubFun() has to do it.
 */
static bool run_call(const Call *c, bool is_function, Value *v, int *type) {
    const Definition *d = c->definition;
    if (mmb_profiling || gosubindex >= MAXGOSUB || (LocalIndex == 0 && CurrentLinePtr == NULL)
            || (mmb_options.default_type == T_NOTYPE)) return false;
    for (int i = 0; i < d->count; i++) {
        if (d->parameter[i].array) return false;
    }
    mmbasic_check_stack();
    fun_array_count = 0;
    DefinedSubFunState state;
    DefinedSubFunSaveState(&state);
    error_set_callback(DefinedSubFunRestoreStateCb, &state);
    errorstack[gosubindex] = state.line_ptr;
    levelstack[gosubindex] = LocalIndex + 1;
    substack[gosubindex] = funtbl[c->index].addr;
    gosubstack[gosubindex++] = is_function ? NULL : nextstmt;

    struct {
        Value value;
        uint8_t type, flags, size;
    } got[COMPILE_MAX_PARAMETERS];
    for (int i = 0; i < d->count; i++) {
        const Argument *a = &c->argument[i];
        got[i].type = 0;
        got[i].flags = 0;
        if (a->kind == kVariableArgument) {
            const Node *n = a->expression->root;
            int t;
            char *data = data_of(n, &t);
            if (!data) data = (char *) findvar(n->text, V_FIND | V_EMPTY_OK);
            const struct s_vartbl *from = &vartbl[VarIndex];
            if (!(from->type & T_CONST)) {
                got[i].type = TypeMask(from->type);
                got[i].size = from->size;
                got[i].value.s = data;
                got[i].flags = T_PTR;
            } else if (d->parameter[i].by_reference) {
                error_throw_legacy("Variable required for BYREF");
            }
        }
        if (a->kind != kNoArgument && !got[i].type) {
            got[i].type = (uint8_t) expression_value(a->expression, T_NOTYPE, &got[i].value);
            if ((got[i].type & T_STR) && a->copy) {
                char *s = (char *) GetTempStrMemory();
                Mstrcpy(s, got[i].value.s);
                got[i].value.s = s;
            }
        }
    }

    LocalIndex++;
    for (int i = 0; i < d->count; i++) {
        const Parameter *to = &d->parameter[i];
        CurrentLinePtr = funtbl[c->index].addr;  // an error of the declaration is the definition's
        struct s_vartbl *local = add_local(to);
        CurrentLinePtr = state.line_ptr;
        const int want = TypeMask(local->type);
        int have = got[i].type;
        if (want & T_STR) local->size = MAXSTRLEN;
        if (got[i].flags & T_PTR) {
            if (have == want) {
                local->type |= T_PTR;
                local->size = got[i].size;
                local->val.s = got[i].value.s;
                continue;
            }
            if (to->by_reference) error_throw_legacy("BYREF requires same types: $", c->argument[i].text);
            if ((have | want) & T_STR) error_throw_legacy("Incompatible type: $", c->argument[i].text);
            got[i].value.i = *(const MMINTEGER *) got[i].value.s;
        }
        if (want & T_STR) {
            local->val.s = (char *) GetMemory(MAXSTRLEN + 1);
            if (have) {
                if (!(have & T_STR)) error_throw_legacy("Incompatible type: $", c->argument[i].text);
                Mstrcpy(local->val.s, got[i].value.s);
                if (c->argument[i].copy) ClearSpecificTempMemory(got[i].value.s);
            }
        } else if (have) {
            if (have & T_STR) error_throw_legacy("Incompatible type: $", c->argument[i].text);
            if (want & T_NBR) local->val.f = (have & T_INT) ? (MMFLOAT) got[i].value.i : got[i].value.f;
            else local->val.i = (have & T_INT) ? got[i].value.i : FloatToInt64(got[i].value.f);
        }
    }
    strcpy(CurrentSubFunName, d->name);
    if (!is_function) {
        CurrentLinePtr = nextstmt = d->body;
        error_clear_callback();
        return true;
    }

    const bool regex_pattern = mmb_regex_pattern;
    mmb_regex_pattern = false;
    struct s_vartbl *result = add_local(&d->result);
    *type = TypeMask(result->type);
    char *data = (char *) &result->val;
    if (*type & T_STR) {
        result->type |= T_PTR;
        result->size = MAXSTRLEN;
        LocalIndex--;  // the memory is the caller's
        data = result->val.s = (char *) GetTempMemory(STRINGSIZE);
        LocalIndex++;
    }
    error_clear_callback();
    const uint8_t page = in_page;
    if (page) in_page = IN_PAGE_ANSWERED;  // the names here are the program's
    CurrentLinePtr = d->body;
    ExecuteProgram(d->body);
    if (page) in_page = page;
    mmb_regex_pattern = regex_pattern;
    if (*type & T_STR) v->s = data; else v->i = *(const MMINTEGER *) data;
    DefinedSubFunRestoreState(&state);
    return true;
}

/*
 * Statements: from the text
 */

static Node *statement_variable(const char **pp) {
    Parser x = { .pure = true, .depth = 0 };
    skipspace((*pp));
    Node *n = parse_variable(&x, pp);
    skipspace((*pp));
    return n;
}

static const Expr *expression_after(const char **pp, bool whole) {
    skipspace((*pp));
    const Expr *e = expression(*pp, whole);
    if (e) *pp = e->end;
    return e;
}

static uint8_t translate_let(Statement *s, const char *p) {
    s->variable = statement_variable(&p);
    if (!s->variable || tokentbl_peek(p) != tokenEQUAL) return kAsText;
    p += tokensize(tokenEQUAL);
    s->a = expression_after(&p, true);
    return s->a && at_end(p) ? kLet : kAsText;
}

/** LOCAL of variables that are no arrays and have no LENGTH. */
static uint8_t translate_local(Statement *s, const char *p) {
    Local list[COMPILE_MAX_PARAMETERS] = { 0 };
    if (struct_type_count) return kAsText;
    if (tokentbl_peek(p) == tokenAS) p += tokensize(tokenAS);
    int given = 0;
    const char *after = CheckIfTypeSpecified(p, &given, true);
    if (given & T_IMPLIED) p = after; else given = 0;
    for (;;) {
        if (s->local_count == COMPILE_MAX_PARAMETERS) return kAsText;
        Local *l = &list[s->local_count];
        skipspace(p);
        const int symbol = local_symbol(&p);
        if (symbol < 0) return kAsText;
        for (int i = 0; i < s->local_count; i++) if (list[i].variable.symbol == symbol) return kAsText;
        l->variable.symbol = (int16_t) symbol;
        l->variable.type = parse_suffix(&p);
        skipspace(p);
        if (given && tokentbl_peek(p) == tokenAS) return kAsText;
        if (given && l->variable.type && !(l->variable.type & given)) return kAsText;
        if (given) l->variable.type = (uint8_t) given;
        else if (!parse_as(&p, &l->variable.type)) return kAsText;
        if (tokentbl_peek(p) == tokenEQUAL) {
            p += tokensize(tokenEQUAL);
            l->value = expression_after(&p, false);
            if (!l->value) return kAsText;
        }
        s->local_count++;
        if (*p != ',') break;
        p++;
    }
    if (!at_end(p)) return kAsText;
    s->local = (Local *) make(s->local_count * sizeof(Local));
    memcpy((void *) s->local, list, s->local_count * sizeof(Local));
    return kLocal;
}

static uint8_t translate_inc(Statement *s, const char *p) {
    s->variable = statement_variable(&p);
    if (!s->variable) return kAsText;
    if (*p == ',') {
        p++;
        s->a = expression_after(&p, false);
        if (!s->a) return kAsText;
    }
    return at_end(p) ? kInc : kAsText;
}

/** Where a block IF goes when its test fails; false if something is not as it should be. */
static bool find_branches(const char *p, const char *line, Branch **branch, const char **target) {
    int depth = 1;
    for (;;) {
        p = GetNextCommand(p, &line, NULL);
        if (*p == 0) return false;
        const CommandToken cmd = commandtbl_decode(p);
        if (cmd == cmdIF) {
            const char *tp = p + sizeof(CommandToken);
            while (*tp && tokentbl_read_text(&tp) != tokenTHEN) { }
            if (at_end(tp)) depth++; else skipelement(p);
            continue;
        }
        if ((cmd == cmdELSEIF || cmd == cmdELSE_IF) && depth == 1) {
            Branch *b = (Branch *) make(sizeof(Branch));
            b->line = line;
            b->cmdline = p + sizeof(CommandToken);
            skipspace(b->cmdline);
            const char *q = b->cmdline;
            b->condition = expression_after(&q, false);
            if (!b->condition || tokentbl_peek(q) != tokenTHEN) return false;
            q += tokensize(tokenTHEN);
            if (!at_end(q)) return false;
            skipelement(p);
            b->next = p;
            if (!find_branches(p, line, &b->otherwise, &b->target)) return false;
            *branch = b;
            return true;
        }
        if (cmd == cmdENDIF || cmd == cmdEND_IF) depth--;
        if (depth == 0 || (cmd == cmdELSE && depth == 1)) {
            skipelement(p);
            *target = p;
            return true;
        }
    }
}

static uint8_t translate_if(Statement *s, const char *p) {
    if (!in_program(p)) return kAsText;
    s->a = expression_after(&p, false);
    if (!s->a || tokentbl_peek(p) != tokenTHEN) return kAsText;
    p += tokensize(tokenTHEN);
    const char *q = p;
    skipspace(q);
    if (at_end(q)) return find_branches(s->base.next, CurrentLinePtr, &s->branch, &s->target) ? kIf : kAsText;

    // On one line: what follows THEN is the next statement, unless there is an ELSE.
    s->name = p;
    const bool command = q[0] >= C_BASETOKEN && q[1] >= C_BASETOKEN;
    if (!command && !isnamestart(*q)) return kAsText;
    const char *tp = q;
    if (!command || commandtbl_decode(q) != cmdIF) {
        if (command) tp += sizeof(CommandToken);
        while (*tp && *tp != '\'') {
            const char *here = tp;
            const FunctionToken token = tokentbl_read_text(&tp);
            if (token == tokenTHEN) return kAsText;
            if (token != tokenELSE) continue;
            const char *end = here;
            while (end > q && end[-1] == ' ') end--;
            const char *otherwise = tp;
            skipspace(otherwise);
            const bool nested = otherwise[0] >= C_BASETOKEN && otherwise[1] >= C_BASETOKEN;
            if (end == q || at_end(otherwise) || (!nested && !isnamestart(*otherwise))) return kAsText;
            if (!nested || commandtbl_decode(otherwise) != cmdIF) {
                if (nested) otherwise += sizeof(CommandToken);
                while (*otherwise && *otherwise != '\'') {
                    const FunctionToken other = tokentbl_read_text(&otherwise);
                    if (other == tokenTHEN || other == tokenELSE) return kAsText;
                }
            }
            const char *text = pool_text(q, end - q);
            if (!text) return kAsText;
            s->then = compile_statement(text);
            s->target = tp;
            return s->then ? kIfInline : kAsText;
        }
    }
    const char *line = s->base.cmdline;
    skipline(line);
    s->target = line;
    return kIfInline;
}

static uint8_t translate_for(Statement *s, const char *p) {
    if (!in_program(p)) return kAsText;
    s->name = p;
    s->variable = statement_variable(&p);
    if (!s->variable || s->variable->op != kVariable || tokentbl_peek(p) != tokenEQUAL) return kAsText;
    const char *end = p;
    while (end > s->name && end[-1] == ' ') end--;
    s->name_length = (int) (end - s->name);
    p += tokensize(tokenEQUAL);
    s->a = expression_after(&p, false);
    if (!s->a || tokentbl_peek(p) != tokenTO) return kAsText;
    p += tokensize(tokenTO);
    s->b = expression_after(&p, false);
    if (!s->b) return kAsText;
    if (tokentbl_peek(p) == tokenSTEP) {
        p += tokensize(tokenSTEP);
        s->c = expression_after(&p, false);
        if (!s->c) return kAsText;
    }
    return at_end(p) ? kFor : kAsText;
}

static uint8_t translate_next(Statement *s, const char *p) {
    if (!in_program(p)) return kAsText;
    if (!at_end(p)) {
        s->variable = statement_variable(&p);
        if (!s->variable || s->variable->op != kVariable) return kAsText;
    }
    return at_end(p) ? kNext : kAsText;
}

static uint8_t translate_do(Statement *s, const char *p) {
    if (!in_program(p)) return kAsText;
    if (s->base.token == cmdWHILE) {
        s->name = p;
    } else if (!at_end(p)) {
        const FunctionToken token = tokentbl_read(&p);
        if (token != tokenWHILE && token != tokenUNTIL) return kAsText;
        s->until = token == tokenUNTIL;
        s->name = p;
    }
    if (s->name) {
        s->a = expression_after(&p, true);
        if (!s->a) return kAsText;
    }
    return at_end(p) ? kDo : kAsText;
}

static Statement *translate(const char *p) {
    Statement *s = (Statement *) make(sizeof(Statement));
    s->base.tag = kTagStatement;
    s->base.text = p;
    s->base.sub = -1;
    s->base.cmdline = p + sizeof(CommandToken);
    skipspace(s->base.cmdline);
    // An element can be one letter long, a SUB's name.
    s->base.next = p + strlen(p);
    if (s->base.cmdline > s->base.next) s->base.cmdline = s->base.next;
    stats.statements++;
    s->base.kind = kAsText;
    if (p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN) {
        const CommandToken cmd = s->base.token = commandtbl_decode(p);
        const char *c = s->base.cmdline;
        if (cmd == cmdLET) s->base.kind = translate_let(s, c);
        else if (cmd == cmdLOCAL) s->base.kind = translate_local(s, c);
        else if (cmd == cmd_token_inc) s->base.kind = translate_inc(s, c);
        else if (cmd == cmdIF) s->base.kind = translate_if(s, c);
        else if (cmd == cmdFOR) s->base.kind = translate_for(s, c);
        else if (cmd == cmdNEXT) s->base.kind = translate_next(s, c);
        else if (cmd == cmdDO || cmd == cmdWHILE) s->base.kind = translate_do(s, c);
        else if (cmd == cmdELSE || cmd == cmdELSEIF || cmd == cmdELSE_IF) s->base.kind = in_program(p) ? kElse : kAsText;
    } else if (isnamestart(*p) && !struct_type_count) {
        char name[MAXVARLEN + 1];
        const char *q = p;
        int index = -1;
        if (SUCCEEDED(parse_name(&q, name)) && SUCCEEDED(funtbl_find(name, kSub, &index))) {
            s->base.sub = index;
            q = p;
            s->call = parse_call(&q, false);
            if (s->call) s->base.kind = kCallSub;
        }
    }
    if (s->base.kind != kAsText) stats.translated++;
    return s;
}

const CompiledStatement *compile_statement(const char *p) {
    void **place = place_of(p);
    if (!place) return NULL;
    if (!*place) {
        *place = (void *) &none;
        *place = translate(p);
    }
    return *(uint8_t *) *place == kTagStatement ? (const CompiledStatement *) *place : NULL;
}

/*
 * Statements: run
 */

/** Sets a variable. False if it is a structure and nothing was done. */
static bool run_let(const Statement *s) {
    const Node *n = s->variable;
    const struct s_vartbl *v = variable_of(n);
    if (v && (v->type & T_STRUCT)) return false;
    int type;
    char *data = data_of(n, &type);
    if (!data) {
        data = (char *) findvar(n->text, V_FIND);
        type = TypeMask(vartbl[VarIndex].type);
    }
    const int size = vartbl[VarIndex].size;
    if (vartbl[VarIndex].type & T_CONST) error_throw_legacy("Cannot change a constant");
    Value value;
    expression_value(s->a, type, &value);
    if (type & T_STR) {
        if (*value.s > size) error_throw_legacy("String too long");
        Mstrcpy(data, value.s);
    } else {
        *(MMINTEGER *) data = value.i;  // or the float's bits
    }
    return true;
}

static bool run_local(const Statement *s) {
    if (LocalIndex == 0 || mmb_options.default_type == T_NOTYPE) return false;
    for (int i = 0; i < s->local_count; i++) {
        for (int j = vartbl_symbol_first[s->local[i].variable.symbol]; j >= 0; j = vartbl_symbol_next[j]) {
            if (vartbl_level(&vartbl[j]) == LocalIndex) return false;  // already declared
        }
    }
    for (int i = 0; i < s->local_count; i++) {
        const Local *l = &s->local[i];
        struct s_vartbl *v = add_local(&l->variable);
        const int type = TypeMask(v->type);
        if (type & T_STR) {
            v->size = MAXSTRLEN;
            v->val.s = (char *) GetMemory(MAXSTRLEN + 1);
        }
        if (!l->value) continue;
        char name[MAXVARLEN + 2];
        strcpy(name, CurrentSubFunName);
        Value value;
        expression_value(l->value, type, &value);
        if (type & T_STR) Mstrcpy(v->val.s, value.s); else v->val.i = value.i;
        strcpy(CurrentSubFunName, name);
    }
    return true;
}

static bool run_inc(const Statement *s) {
    const struct s_vartbl *v = variable_of(s->variable);
    if (!v || (v->type & (T_STRUCT | T_CONST | T_STR))) return false;
    int type;
    char *data = data_of(s->variable, &type);
    if (!data) return false;
    if (type & T_NBR) {
        const MMFLOAT was = *(MMFLOAT *) data;
        *(MMFLOAT *) data = was + (s->a ? expression_number(s->a) : 1.0);
    } else {
        const uint64_t was = *(uint64_t *) data;
        *(MMINTEGER *) data = (MMINTEGER) (was + (uint64_t) (s->a ? expression_integer(s->a) : 1));
    }
    return true;
}

static void run_then(const CompiledStatement *then) {
    perform_background_tasks_after_statement();
    targ = T_CMD;
    const char *text = then->text;
    if (text[0] >= C_BASETOKEN && text[1] >= C_BASETOKEN) {
        if (then->token == cmdWHILE || then->token == cmdDO || then->token == cmdFOR) {
            error_throw_legacy("Invalid inside THEN ... ELSE");
        }
        cmdtoken = then->token;
        cmdline = then->cmdline;
        if (!compile_run(then)) commandtbl[then->token].fptr();
    } else if (!compile_run(then)) {
        const int i = then->sub >= 0 ? then->sub : FindSubFun(text, kSub);
        if (i < 0) error_unknown_command(text);
        DefinedSubFun(false, text, i, NULL, NULL, NULL, NULL);
    }
    ClearTempMemory();
}

static void run_if(const Statement *s) {
    if (expression_number(s->a) != 0) return;
    const char *target = s->target;
    for (const Branch *b = s->branch; b; b = b->otherwise) {
        CurrentLinePtr = b->line;
        nextstmt = b->next;  // also where it goes on after an error in the test
        if (expression_number(b->condition) != 0) return;
        target = b->target;
    }
    nextstmt = target;
    line_after_jump();
}

static void run_if_inline(const Statement *s) {
    const CompiledStatement *then = s->then;
    if (expression_number(s->a) == 0) nextstmt = s->target;
    else if (then) run_then(then);
    else nextstmt = s->name;
}

static bool run_for(Statement *s) {
    int type;
    char *data = data_of(s->variable, &type);
    if (!data) {
        data = (char *) findvar(s->variable->text, V_FIND);
        type = TypeMask(vartbl[VarIndex].type);
    }
    if (vartbl[VarIndex].type & T_CONST) error_throw_legacy("Cannot change a constant");
    if ((type & T_STR) || (vartbl[VarIndex].type & T_STRUCT)) error_throw_legacy("Invalid variable");
    // Before the loop is on the stack, as in cmd_for(): an error in one leaves no entry behind.
    const char *next = nextstmt;
    union { MMFLOAT f; MMINTEGER i; } to, step;
    if (type & T_NBR) {
        *(MMFLOAT *) data = expression_number(s->a);
        to.f = expression_number(s->b);
        step.f = s->c ? expression_number(s->c) : 1.0;
    } else {
        *(MMINTEGER *) data = expression_integer(s->a);
        to.i = expression_integer(s->b);
        step.i = s->c ? expression_integer(s->c) : 1;
    }
    for (int i = 0; i < forindex; i++) {
        if (forstack[i].var == data && forstack[i].level == LocalIndex) {
            memmove(&forstack[i], &forstack[i + 1], (size_t) (forindex - 1 - i) * sizeof(forstack[0]));
            forindex--;
            break;
        }
    }
    if (forindex == MAXFORLOOPS) error_throw_legacy("Too many nested FOR loops");
    struct s_forstack *f = &forstack[forindex];
    f->var = data;
    f->vartype = type;
    f->level = LocalIndex;
    if (type & T_NBR) {
        f->tovalue.f = to.f;
        f->stepvalue.f = step.f;
    } else {
        f->tovalue.i = to.i;
        f->stepvalue.i = step.i;
    }
    bool over;
    f->forptr = next + 1;
    if (!s->target) s->target = cmd_for_find_next(s->name, s->name_length, next);
    f->nextptr = s->target;
    if (type & T_NBR) {
        const MMFLOAT at = *(MMFLOAT *) data;
        over = (f->stepvalue.f >= 0 && at > f->tovalue.f) || (f->stepvalue.f < 0 && at < f->tovalue.f);
    } else {
        const MMINTEGER at = *(MMINTEGER *) data;
        over = (f->stepvalue.i >= 0 && at > f->tovalue.i) || (f->stepvalue.i < 0 && at < f->tovalue.i);
    }
    if (over) {
        nextstmt = s->target;
        skipelement(nextstmt);
        line_after_jump();
    } else {
        forindex++;
    }
    return true;
}

static bool run_next(const Statement *s) {
    int i = forindex - 1;
    if (s->variable) {
        int type;
        const char *data = data_of(s->variable, &type);
        if (!data) return false;
        while (i >= 0 && forstack[i].var != data) i--;
    } else {
        while (i >= 0 && forstack[i].nextptr != s->base.text) i--;
    }
    if (i < 0 || !forstack[i].var) return false;
    struct s_forstack *f = &forstack[i];
    bool over;
    if (f->vartype & T_INT) {
        MMINTEGER at;
        over = __builtin_add_overflow(*(MMINTEGER *) f->var, f->stepvalue.i, &at);
        *(MMINTEGER *) f->var = at;
        over = over || (f->stepvalue.i >= 0 && at > f->tovalue.i) || (f->stepvalue.i < 0 && at < f->tovalue.i);
    } else {
        const MMFLOAT at = *(MMFLOAT *) f->var += f->stepvalue.f;
        over = (f->stepvalue.f >= 0 && at > f->tovalue.f) || (f->stepvalue.f < 0 && at < f->tovalue.f);
    }
    if (over) {
        memmove(f, f + 1, (size_t) (forindex - 1 - i) * sizeof(*f));
        forindex--;
    } else {
        nextstmt = f->forptr;
        line_after_jump();
    }
    return true;
}

static bool run_do(Statement *s) {
    for (int i = 0; i < doindex; i++) {
        if (dostack[i].doptr == nextstmt && dostack[i].level == LocalIndex) {
            memmove(&dostack[i], &dostack[i + 1], (size_t) (doindex - 1 - i) * sizeof(dostack[0]));
            doindex--;
            break;
        }
    }
    if (doindex == MAXDOLOOPS) error_throw_ex(kError, "Too many nested DO or WHILE loops");
    struct s_dostack *d = &dostack[doindex];
    d->evalptr = s->name;
    d->doptr = nextstmt;
    d->level = LocalIndex;
    d->untiltest = s->until;
    if (!s->target) s->target = cmd_do_find_loop(nextstmt, s->base.token == cmdWHILE, s->name != NULL);
    d->loopptr = s->target;
    doindex++;
    if (s->a && (expression_number(s->a) != 0) == s->until) {
        doindex--;
        nextstmt = s->target;
        skipelement(nextstmt);
        line_after_jump();
    }
    return true;
}

bool compile_run(const CompiledStatement *base) {
    Statement *s = (Statement *) base;
    bool done = true;
    shadow_text = false;  // an error may have left it
    switch (base->kind) {
        case kCallSub:  done = run_call(s->call, false, NULL, NULL); break;
        case kLocal:    done = run_local(s); break;
        case kLet:      done = run_let(s); break;
        case kInc:      done = run_inc(s); break;
        case kIf:       run_if(s); break;
        case kIfInline: run_if_inline(s); break;
        case kFor:      done = run_for(s); break;
        case kNext:     done = run_next(s); break;
        case kDo:       done = run_do(s); break;
        case kElse:     // the same way each time
            if (s->target) {
                nextstmt = s->target;
                line_after_jump();
            } else {
                cmd_else();
                s->target = nextstmt;
            }
            break;
        default:        done = false; break;
    }
    if (done) stats.code++; else stats.text++;
    return done;
}
