/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_sql.c

Copyright 2011-2026 Geoff Graham, Peter Mather and Thomas Hugo Williams.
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


// SQL and SQL(: an SQLite database for BASIC programs, after Peter Mather's
// misc/SQL.c. The engine is the SQLite of the system, loaded by the first SQL
// OPEN, so that MMBasic starts and builds without it.

#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if !defined(_WIN32)
#include <dlfcn.h>
#include <strings.h>
#endif

#include "../common/cstring.h"
#include "../common/error.h"
#include "../common/memory.h"
#include "../common/mmb4l.h"
#include "../common/parse.h"
#include "../common/utility.h"
#include "../core/structs.h"
#include "../core/tokentbl.h"

#define MAX_VALUES  20  // after a statement
#define MAX_FIELDS  64  // a structure's members, those of nested ones and the elements of arrays counted

#if defined(__APPLE__)
#define SQLITE_LIBRARY  "/usr/lib/libsqlite3.dylib"
#else
#define SQLITE_LIBRARY  "libsqlite3.so.0"
#endif

// What is used of sqlite3.h; the numbers are part of SQLite's interface.
typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
#define SQLITE_OK               0
#define SQLITE_LOCKED           6
#define SQLITE_INTERRUPT        9
#define SQLITE_ROW              100
#define SQLITE_DONE             101
#define SQLITE_INTEGER          1
#define SQLITE_FLOAT            2
#define SQLITE_TEXT             3
#define SQLITE_BLOB             4
#define SQLITE_NULL             5
#define SQLITE_OPEN_READWRITE   0x02
#define SQLITE_OPEN_CREATE      0x04
#define SQLITE_TRANSIENT        ((void (*)(void *)) -1)

#define SQLITE_FUNCTIONS(X) \
    X(int, open_v2, (const char *, sqlite3 **, int, const char *)) \
    X(int, close, (sqlite3 *)) \
    X(int, busy_timeout, (sqlite3 *, int)) \
    X(void, progress_handler, (sqlite3 *, int, int (*)(void *), void *)) \
    X(const char *, errmsg, (sqlite3 *)) \
    X(int, prepare_v2, (sqlite3 *, const char *, int, sqlite3_stmt **, const char **)) \
    X(int, step, (sqlite3_stmt *)) \
    X(int, reset, (sqlite3_stmt *)) \
    X(int, finalize, (sqlite3_stmt *)) \
    X(int, bind_parameter_count, (sqlite3_stmt *)) \
    X(const char *, bind_parameter_name, (sqlite3_stmt *, int)) \
    X(int, bind_int64, (sqlite3_stmt *, int, int64_t)) \
    X(int, bind_double, (sqlite3_stmt *, int, double)) \
    X(int, bind_text, (sqlite3_stmt *, int, const char *, int, void (*)(void *))) \
    X(int, bind_null, (sqlite3_stmt *, int)) \
    X(int, column_count, (sqlite3_stmt *)) \
    X(const char *, column_name, (sqlite3_stmt *, int)) \
    X(const char *, column_decltype, (sqlite3_stmt *, int)) \
    X(int, column_type, (sqlite3_stmt *, int)) \
    X(int64_t, column_int64, (sqlite3_stmt *, int)) \
    X(double, column_double, (sqlite3_stmt *, int)) \
    X(const unsigned char *, column_text, (sqlite3_stmt *, int)) \
    X(const void *, column_blob, (sqlite3_stmt *, int)) \
    X(int, column_bytes, (sqlite3_stmt *, int)) \
    X(int, changes, (sqlite3 *)) \
    X(int64_t, last_insert_rowid, (sqlite3 *))

static struct {
#define X(type, name, args)  type (*name) args;
    SQLITE_FUNCTIONS(X)
#undef X
} sq;

static sqlite3 *db = NULL;
static sqlite3_stmt *cursor = NULL;  // SQL QUERY's statement
static bool on_row = false;          // the cursor is on a row
static bool all_read = false;        // the query has given all its rows, and is ended
static bool in_insert = false;       // an SQL INSERT of an array is in its savepoint

static void sql_load(void) {
#if defined(_WIN32)
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
#else
    static bool loaded = false;
    if (loaded) return;
    void *library = dlopen(SQLITE_LIBRARY, RTLD_NOW | RTLD_LOCAL);
    if (!library) error_throw_ex(kError, "SQL: SQLite is not installed ($)", SQLITE_LIBRARY);
#define X(type, name, args) \
    *(void **) &sq.name = dlsym(library, "sqlite3_" #name); \
    if (!sq.name) error_throw_ex(kError, "SQL: $ has no sqlite3_$", SQLITE_LIBRARY, #name);
    SQLITE_FUNCTIONS(X)
#undef X
    loaded = true;
#endif
}

static void sql_need_open(void) {
    if (!db) error_throw_ex(kError, "No database: SQL OPEN first");
}

/** Ends the query: one not read to its end holds memory and its tables. */
static void sql_end_query(void) {
    if (cursor) (void) sq.finalize(cursor);
    cursor = NULL;
    on_row = all_read = false;
}

void sql_close(void) {
    if (!db) return;
    sql_end_query();
    (void) sq.close(db);
    db = NULL;
    in_insert = false;
}

/** The rows of an SQL INSERT that stops part way are undone. */
static void sql_undo(void) {
    if (!in_insert) return;
    in_insert = false;
    static const char *const undo[] = { "ROLLBACK TO sql_insert", "RELEASE sql_insert" };
    for (int i = 0; i < 2; i++) {
        sqlite3_stmt *st = NULL;
        if (sq.prepare_v2(db, undo[i], -1, &st, NULL) == SQLITE_OK) (void) sq.step(st);
        (void) sq.finalize(st);
    }
}

/** SQLite's error as MMBasic's; ends the statement. */
static void sql_fail(int rc, sqlite3_stmt *st) {
    char message[STRINGSIZE];
    if (FAILED(cstring_cpy(message, sq.errmsg(db), sizeof(message)))) message[STRINGSIZE - 1] = '\0';
    if (st && st == cursor) {
        cursor = NULL;
        on_row = false;
    }
    (void) sq.finalize(st);
    sql_undo();
    if (rc == SQLITE_INTERRUPT) {
        SDL_AtomicSet(&MMAbort, false);  // taken by this error, which ON ERROR can catch
        error_throw_ex(kError, "SQL: stopped by Ctrl-C");
    }
    error_throw_ex(kError, "SQL: $", message);
}

/** SQLite asks this now and then while a statement runs. */
static int sql_stopped(void *data) {
    (void) data;
    return SDL_AtomicGet(&MMAbort);
}

/** Ctrl-C between the statements or the rows of one command. */
static void sql_check_stopped(sqlite3_stmt *st) {
    if (SDL_AtomicGet(&MMAbort)) sql_fail(SQLITE_INTERRUPT, st);
}

static int elements(const DIMTYPE *dims, int d) {
    return DimUpper(dims[d]) + 1 - mmb_options.base;
}

/** Is p a variable and nothing else ? Sets *whole for name(). */
static bool sql_is_variable(const char *p, bool *whole) {
    if (!isnamestart(*p)) return false;
    const char *end = skipvar(p, false);
    const char *after = end;
    skipspace(after);
    if (*after) return false;
    *whole = false;
    if (end > p && *--end == ')') {
        do end--; while (*end == ' ');
        *whole = *end == '(';
    }
    return true;
}

/** The LONGSTRING findvar() has found at a, name(); NULL if it is something else. */
static MMINTEGER *sql_found_longstring(MMINTEGER *a) {
    const struct s_vartbl *var = &vartbl[VarIndex];
    if (!a || !(var->type & T_INT) || var->dims[0] <= 0) return NULL;
    if (var->dims[1] != 0) error_throw_ex(kError, "SQL: a LONGSTRING is an integer array of one dimension");
    if (a[0] < 0 || a[0] > (MMINTEGER) (elements(var->dims, 0) - 1) * 8) {
        error_throw_ex(kError, "SQL: not a LONGSTRING");
    }
    return a;
}

/** The LONGSTRING p names, name(); NULL if it is something else. */
static MMINTEGER *sql_longstring(const char *p) {
    bool whole = false;
    skipspace(p);
    if (!sql_is_variable(p, &whole) || !whole) return NULL;
    return sql_found_longstring((MMINTEGER *) findvar(p, V_FIND | V_NOFIND_NULL | V_EMPTY_OK));
}

/** A statement: a string, or a LONGSTRING for one longer than 255 characters. */
static const char *sql_text(const char *p) {
    const MMINTEGER *a = sql_longstring(p);
    if (!a) return getCstring(p);
    char *s = (char *) GetTempMemory((int) a[0] + 1);
    memcpy(s, a + 1, (size_t) a[0]);
    return s;
}

/*********************************************************************************
 Structures: the members of a TYPE as columns
**********************************************************************************/

typedef struct {
    char name[STRINGSIZE];
    int type, offset, size;
} Field;

// Members of a structure in it are PARENT_CHILD, the elements of an array
// NAME_0, NAME_1 and so on, from OPTION BASE.
static int sql_add_fields(int type, int base, const char *prefix, Field *fields, int n) {
    const StructType *t = struct_type(type);
    for (int m = 0; m < t->member_count; m++) {
        const StructMember *member = &t->members[m];
        if (member->dims[0] != 0 && member->dims[1] != 0) {
            error_throw_ex(kError, "SQL: member $ has more than one dimension", member->name);
        }
        const int size = member->type & T_STR ? member->size + 1
                : member->type & T_STRUCT ? struct_type(member->size)->size : 8;
        for (int k = 0; k < member->elements; k++) {
            char name[STRINGSIZE];
            int len = snprintf(name, sizeof(name), "%s%s", prefix, member->name);
            if (member->dims[0] != 0 && len < STRINGSIZE) {
                len += snprintf(name + len, sizeof(name) - len, "_%d", k + mmb_options.base);
            }
            if (len >= STRINGSIZE - 1) ON_FAILURE_ERROR_EX(kNameTooLong, 0);
            const int offset = base + member->offset + k * size;
            if (member->type & T_STRUCT) {
                strcat(name, "_");
                n = sql_add_fields(member->size, offset, name, fields, n);
            } else {
                if (n == MAX_FIELDS) error_throw_ex(kError, "SQL: more than % members", MAX_FIELDS);
                strcpy(fields[n].name, name);
                fields[n].type = member->type;
                fields[n].offset = offset;
                fields[n].size = member->size;
                n++;
            }
        }
    }
    return n;
}

static Field *sql_fields(int type, int *n) {
    Field *fields = (Field *) GetTempMemory(MAX_FIELDS * sizeof(Field));
    *n = sql_add_fields(type, 0, "", fields, 0);
    return fields;
}

static const Field *sql_find_field(const Field *fields, int n, const char *name) {
    for (int i = 0; i < n; i++) {
        if (cstring_casecmp(fields[i].name, name) == 0) return &fields[i];
    }
    return NULL;
}

/** What sql_structure() found last, a structure or not; vartbl[VarIndex] describes it. */
static char *sql_found = NULL;

/** The structure p names, its type and how many there are (name() of an array); NULL if it is something else. */
static char *sql_structure(const char *p, int *type, int *count) {
    bool whole = false;
    sql_found = NULL;
    if (struct_type_count == 0) return NULL;
    skipspace(p);
    if (!sql_is_variable(p, &whole)) return NULL;
    char *data = (char *) findvar(p, V_FIND | V_NOFIND_NULL | V_EMPTY_OK);
    sql_found = data;
    const struct s_vartbl *var = &vartbl[VarIndex];
    if (!data || !(var->type & T_STRUCT)) return NULL;
    *type = var->size;
    *count = 1;
    if (whole) {
        if (var->dims[0] <= 0 || var->dims[1] != 0) {
            error_throw_ex(kError, "SQL: a structure array of one dimension");
        }
        *count = elements(var->dims, 0);
    }
    return data;
}

/*********************************************************************************
 Values into a statement, columns into variables
**********************************************************************************/

static void sql_bind_field(sqlite3_stmt *st, int i, const char *data, const Field *f, bool zero_is_null) {
    int rc = SQLITE_OK;
    const char *v = data + f->offset;
    if (f->type & T_INT) {
        const MMINTEGER n = *(const MMINTEGER *) v;
        rc = zero_is_null && n == 0 ? sq.bind_null(st, i) : sq.bind_int64(st, i, n);
    } else if (f->type & T_NBR) {
        rc = sq.bind_double(st, i, *(const MMFLOAT *) v);
    } else {
        rc = sq.bind_text(st, i, v + 1, (unsigned char) *v, SQLITE_TRANSIENT);
    }
    if (rc != SQLITE_OK) sql_fail(rc, st);
}

/**
 * The values for a statement, evaluated before it is prepared: a FUNCTION
 * among them may use SQL itself, or end in an error. A structure gives the
 * :name parameters, the others the rest in turn.
 */
typedef struct {
    int type;          // T_INT, T_NBR, T_STR, or 0 for the structure
    MMINTEGER i;
    MMFLOAT f;
    const char *text;  // for T_STR
    int length;
} Value;

typedef struct {
    int count;
    Value value[MAX_VALUES];
    const char *data;
    Field *fields;
    int field_count;
} Values;

/** Is p a variable alone, and one of a structure ? Then findvar() evaluates its index, and nothing else may. */
static bool sql_is_of_structure(const char *p) {
    bool whole = false;
    char name[MAXVARLEN + 1];
    if (struct_type_count == 0 || !sql_is_variable(p, &whole)) return false;
    int idx = -1, global_idx = -1;
    const char *q = p;
    size_t n = 0;
    while (isnamechar(*q) && *q != '.' && n < MAXVARLEN) name[n++] = (char) toupper(*q++);
    name[n] = '\0';
    if (FAILED(vartbl_find(name, LocalIndex, &idx, &global_idx))) idx = global_idx;
    return idx >= 0 && (vartbl[idx].type & T_STRUCT);
}

static void sql_read_longstring(Value *v, const MMINTEGER *a) {
    if (!a) ERROR_SYNTAX;
    v->type = T_STR;
    v->length = (int) a[0];
    char *copy = (char *) GetTempMemory(v->length + 1);
    memcpy(copy, a + 1, (size_t) v->length);
    v->text = copy;
}

static void sql_read_value(Values *values, const char *p) {
    if (values->count == MAX_VALUES) ERROR_ARGUMENT_COUNT;
    Value *v = &values->value[values->count++];
    memset(v, 0, sizeof(*v));
    skipspace(p);
    char *s = NULL;
    if (sql_is_of_structure(p)) {
        int type = 0, count = 0;
        char *data = sql_structure(p, &type, &count);
        if (data) {
            if (count != 1) error_throw_ex(kError, "SQL: one structure, not an array, for a statement's names");
            // A copy, as of the others: it may change before it is used.
            const size_t size = struct_type(type)->size;
            values->data = (char *) memcpy(GetTempMemory(size), data, size);
            values->fields = sql_fields(type, &values->field_count);
            return;
        }
        // A member that is a value: sql_structure() has found it.
        const struct s_vartbl *var = &vartbl[VarIndex];
        data = sql_found;
        if (data && struct_is_strided(var)) error_throw_ex(kError, "SQL: a value, not a member of all elements");
        bool whole = false;
        (void) sql_is_variable(p, &whole);
        if (whole) {
            sql_read_longstring(v, sql_found_longstring((MMINTEGER *) data));
            return;
        }
        if (!data) ERROR_SYNTAX;
        v->type = var->type & (T_INT | T_NBR | T_STR);
        if (v->type & T_INT) v->i = *(MMINTEGER *) data;
        else if (v->type & T_NBR) v->f = *(MMFLOAT *) data;
        else s = data;
    } else {
        const MMINTEGER *a = sql_longstring(p);
        if (a) {
            sql_read_longstring(v, a);
            return;
        }
        int t = T_NOTYPE;
        (void) evaluate(p, &v->f, &v->i, &s, &t, false);
        v->type = t & (T_INT | T_NBR | T_STR);
    }
    if (v->type & T_STR) {
        v->length = (unsigned char) *s;
        char *copy = (char *) GetTempMemory(v->length + 1);  // the variable may change before it is used
        memcpy(copy, s + 1, (size_t) v->length);
        v->text = copy;
    }
}

static void sql_read_values(Values *v, int argc, char **argv, int first) {
    memset(v, 0, sizeof(*v));
    for (int i = first; i < argc; i += 2) sql_read_value(v, argv[i]);
    sql_need_open();  // still
}

static void sql_bind_value(sqlite3_stmt *st, int i, const Value *v) {
    const int rc = v->type & T_STR ? sq.bind_text(st, i, v->text, v->length, SQLITE_TRANSIENT)
            : v->type & T_INT ? sq.bind_int64(st, i, v->i) : sq.bind_double(st, i, v->f);
    if (rc != SQLITE_OK) sql_fail(rc, st);
}

static void sql_bind(sqlite3_stmt *st, const Values *v) {
    const int parameters = sq.bind_parameter_count(st);
    int next = 0;
    for (int i = 1; i <= parameters; i++) {
        const char *name = sq.bind_parameter_name(st, i);
        if (name && strchr(":@$", *name)) {
            const Field *f = v->data ? sql_find_field(v->fields, v->field_count, name + 1) : NULL;
            if (!f) {
                char copy[STRINGSIZE];
                snprintf(copy, sizeof(copy), "%s", name);
                (void) sq.finalize(st);
                error_throw_ex(kError, "SQL: no value for $", copy);
            }
            sql_bind_field(st, i, v->data, f, false);
        } else {
            while (next < v->count && !v->value[next].type) next++;
            if (next >= v->count) {
                (void) sq.finalize(st);
                error_throw_ex(kError, "SQL: % values for % parameters", v->count - (v->data ? 1 : 0), parameters);
            }
            sql_bind_value(st, i, &v->value[next++]);
        }
    }
}

/** The text of column c and its length; that of a BLOB as it is, which stays one for SQL(TYPE. */
static const char *sql_column_text(sqlite3_stmt *st, int c, int *n) {
    const char *s = sq.column_type(st, c) == SQLITE_BLOB
            ? (const char *) sq.column_blob(st, c) : (const char *) sq.column_text(st, c);
    *n = sq.column_bytes(st, c);
    return s;
}

/** Column c into a variable; a string of at most 'size' characters. */
static void sql_get_column(sqlite3_stmt *st, int c, int type, char *v, int size) {
    if (type & T_INT) {
        *(MMINTEGER *) v = sq.column_int64(st, c);  // 0 for NULL
    } else if (type & T_NBR) {
        *(MMFLOAT *) v = sq.column_double(st, c);
    } else {
        int n = 0;
        const char *s = sql_column_text(st, c, &n);
        if (n > size) {
            // The query stays on its row: SQL(LONGSTRING can still read it.
            if (st != cursor) (void) sq.finalize(st);
            error_throw_ex(kError, "SQL: a string of % characters, longer than %", n, size);
        }
        if (n) memcpy(v + 1, s, (size_t) n);
        *v = (char) n;
    }
}

/** The row into a structure, by the columns' names; members without one are cleared. */
static void sql_get_row(sqlite3_stmt *st, char *data, int type, const Field *fields, int n) {
    memset(data, 0, (size_t) struct_type(type)->size);
    for (int c = 0; c < sq.column_count(st); c++) {
        const Field *f = sql_find_field(fields, n, sq.column_name(st, c));
        if (f) sql_get_column(st, c, f->type, data + f->offset, f->size);
    }
}

/*********************************************************************************
 SQL
**********************************************************************************/

/** One statement from a text, and what follows it; NULL for a text of spaces. */
static sqlite3_stmt *sql_prepare(const char *sql, const char **tail) {
    sqlite3_stmt *st = NULL;
    const int rc = sq.prepare_v2(db, sql, -1, &st, tail);
    if (rc != SQLITE_OK) sql_fail(rc, st);
    return st;
}

static int sql_run_to_end(sqlite3_stmt *st) {
    int rc;
    while ((rc = sq.step(st)) == SQLITE_ROW) { }
    return rc;
}

/**
 * Runs the statements of a text, each with the values in argv from the third on; the rows they give are not kept. A
 * statement's values are worked out after those before it have run, as SQL(ID) or a FUNCTION may depend on them.
 */
static void sql_run(const char *sql, int argc, char **argv) {
    Values values;
    const bool has_values = argc > 2;
    bool now = has_values && !strchr(sql, ';');  // one statement: its values first, so that it is prepared once
    while (*sql) {
        const int used = StrTmpIndex, copies = struct_write_back_count;
        if (now) sql_read_values(&values, argc, argv, 2);
        const char *start = sql;
        sqlite3_stmt *st = sql_prepare(start, &sql);
        if (!st) continue;
        if (has_values && !now && sq.bind_parameter_count(st) > 0) {
            // Let go while a FUNCTION may use SQL itself, or end in an error.
            (void) sq.finalize(st);
            sql_read_values(&values, argc, argv, 2);
            st = sql_prepare(start, &sql);
        }
        now = false;
        if (!has_values) values.count = 0, values.data = NULL;
        if (argc) sql_bind(st, &values);
        // The statement has its own copies: a text of hundreds of them would run out of temporary memory.
        // Not with a member of all elements among them, which is written back when the command ends.
        if (struct_write_back_count == copies) ClearTempFrom(used);
        int rc = sql_run_to_end(st);
        if (rc == SQLITE_LOCKED && cursor) {
            // A query not read to its end still holds the table.
            sql_end_query();
            (void) sq.reset(st);
            rc = sql_run_to_end(st);
        }
        if (rc != SQLITE_DONE) sql_fail(rc, st);
        (void) sq.finalize(st);
        if (*sql) sql_check_stopped(NULL);
    }
}

/** SQL OPEN file$ [, poolKB [, cacheKB]] */
static void cmd_sql_open(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 1 && argc != 3 && argc != 5) ERROR_ARGUMENT_COUNT;
    char name[STRINGSIZE];
    const char *given = getCstring(argv[0]);
    if (strcmp(given, ":memory:") == 0) strcpy(name, ":memory:");
    else ON_FAILURE_ERROR(parse_filename_of(given, name, sizeof(name)));
    // The sizes of the board's memory for the engine; there is enough here.
    if (argc >= 3 && *argv[2]) (void) getint(argv[2], 256, 16384);
    if (argc == 5) (void) getint(argv[4], 64, 16384);
    sql_load();
    sql_close();
    int rc = sq.open_v2(name, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
    // The file is read for the first time here, so that one that is no
    // database is refused now.
    sqlite3_stmt *st = NULL;
    if (rc == SQLITE_OK) rc = sq.prepare_v2(db, "PRAGMA schema_version", -1, &st, NULL);
    if (rc == SQLITE_OK) rc = sq.step(st) == SQLITE_ROW ? SQLITE_OK : sq.reset(st);
    if (rc != SQLITE_OK) {
        char message[STRINGSIZE];
        snprintf(message, sizeof(message), "%s", db ? sq.errmsg(db) : "out of memory");
        (void) sq.finalize(st);
        (void) sq.close(db);
        db = NULL;
        error_throw_ex(kError, "SQL: $", message);
    }
    (void) sq.finalize(st);
    (void) sq.busy_timeout(db, 2000);
    sq.progress_handler(db, 1000, sql_stopped, NULL);
}

/** SQL QUERY sql$ [, value ...] */
static void cmd_sql_query(const char *p) {
    getargs(&p, MAX_VALUES * 2 + 1, DELIM_COMMA);
    if (!(argc & 1)) ERROR_ARGUMENT_COUNT;
    sql_need_open();
    Values values;
    const char *sql = sql_text(argv[0]);
    sql_read_values(&values, argc, argv, 2);
    sql_end_query();
    const char *tail = NULL;
    sqlite3_stmt *st = sql_prepare(sql, &tail);
    if (!st) error_throw_ex(kError, "SQL: no statement");
    while (*tail == ' ' || *tail == ';' || *tail == '\t') tail++;
    if (*tail) {
        (void) sq.finalize(st);
        error_throw_ex(kError, "SQL QUERY: one statement");
    }
    sql_bind(st, &values);
    cursor = st;
}

/** Adds to a statement that is being put together. */
static void sql_cat(char *sql, size_t sz, const char *before, const char *name, const char *after) {
    if (FAILED(cstring_cat(sql, before, sz)) || FAILED(cstring_cat(sql, name, sz))
            || FAILED(cstring_cat(sql, after, sz))) {
        ON_FAILURE_ERROR(kStringTooLong);
    }
}

#define SQL_BUFFER  (MAX_FIELDS * (STRINGSIZE + 32))

/** SQL CREATE type [, table$] */
static void cmd_sql_create(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_ARGUMENT_COUNT;
    sql_need_open();
    char *name = argv[0];
    skipspace(name);
    const int type = struct_type_find(name);
    if (type < 0) error_throw_ex(kError, "SQL: no TYPE $", name);
    int n = 0;
    const Field *fields = sql_fields(type, &n);
    char *sql = (char *) GetTempMemory(SQL_BUFFER);
    sql_cat(sql, SQL_BUFFER, "CREATE TABLE IF NOT EXISTS \"",
            argc == 3 ? getCstring(argv[2]) : struct_type(type)->name, "\"(");
    for (int i = 0; i < n; i++) {
        const char *column = fields[i].type & T_NBR ? "\" REAL" : fields[i].type & T_STR ? "\" TEXT"
                : cstring_casecmp(fields[i].name, "ID") == 0 ? "\" INTEGER PRIMARY KEY" : "\" INTEGER";
        sql_cat(sql, SQL_BUFFER, i ? ", \"" : "\"", fields[i].name, column);
    }
    sql_cat(sql, SQL_BUFFER, ")", "", "");
    sql_need_open();  // still, after the arguments
    sql_run(sql, 0, NULL);
}

/** SQL INSERT var [, table$]: a structure, or all of an array of them in one transaction. */
static void cmd_sql_insert(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 1 && argc != 3) ERROR_ARGUMENT_COUNT;
    sql_need_open();
    int type = 0, count = 0, n = 0, id = -1;
    char *data = sql_structure(argv[0], &type, &count);
    if (!data) error_throw_ex(kError, "SQL INSERT: a structure, or an array of them");
    const Field *fields = sql_fields(type, &n);
    char *sql = (char *) GetTempMemory(SQL_BUFFER);
    sql_cat(sql, SQL_BUFFER, "INSERT INTO \"", argc == 3 ? getCstring(argv[2]) : struct_type(type)->name, "\"(");
    for (int i = 0; i < n; i++) {
        sql_cat(sql, SQL_BUFFER, i ? ", \"" : "\"", fields[i].name, "\"");
        if ((fields[i].type & T_INT) && cstring_casecmp(fields[i].name, "ID") == 0) id = i;
    }
    sql_cat(sql, SQL_BUFFER, ") VALUES(", "", "");
    for (int i = 0; i < n; i++) sql_cat(sql, SQL_BUFFER, i ? ", ?" : "?", "", "");
    sql_cat(sql, SQL_BUFFER, ")", "", "");
    sql_need_open();  // still, after the arguments
    if (count > 1) {
        sql_run("SAVEPOINT sql_insert", 0, NULL);
        in_insert = true;
    }
    sqlite3_stmt *st = sql_prepare(sql, NULL);
    for (int k = 0; k < count; k++) {
        char *row = data + (size_t) k * struct_type(type)->size;
        for (int i = 0; i < n; i++) sql_bind_field(st, i + 1, row, &fields[i], i == id);
        const int rc = sq.step(st);
        if (rc != SQLITE_DONE) sql_fail(rc, st);
        if (id >= 0) {
            MMINTEGER *key = (MMINTEGER *) (row + fields[id].offset);
            if (*key == 0) *key = sq.last_insert_rowid(db);
        }
        (void) sq.reset(st);
        if (k + 1 < count) sql_check_stopped(st);
    }
    (void) sq.finalize(st);
    if (count > 1) {
        in_insert = false;
        sql_run("RELEASE sql_insert", 0, NULL);
    }
}

void cmd_sql(void) {
    const char *p;
    if ((p = checkstring(cmdline, "OPEN"))) {
        cmd_sql_open(p);
    } else if ((p = checkstring(cmdline, "CLOSE"))) {
        const char *q = checkstring(p, "QUERY");
        if (!parse_is_end(q ? q : p)) ERROR_SYNTAX;
        if (!q) sql_close();
        else if (db) sql_end_query();
    } else if ((p = checkstring(cmdline, "EXEC"))) {
        getargs(&p, MAX_VALUES * 2 + 1, DELIM_COMMA);
        if (!(argc & 1)) ERROR_ARGUMENT_COUNT;
        sql_need_open();
        const char *sql = sql_text(argv[0]);
        sql_need_open();  // still
        sql_run(sql, argc, argv);
    } else if ((p = checkstring(cmdline, "QUERY"))) {
        cmd_sql_query(p);
    } else if ((p = checkstring(cmdline, "CREATE"))) {
        cmd_sql_create(p);
    } else if ((p = checkstring(cmdline, "INSERT"))) {
        cmd_sql_insert(p);
    } else {
        ERROR_SYNTAX;
    }
}

/*********************************************************************************
 SQL(
**********************************************************************************/

static void sql_need_query(void) {
    sql_need_open();
    if (!cursor) error_throw_ex(kError, "SQL: no query (SQL QUERY first)");
}

static int sql_check_column(int c) {
    const int n = sq.column_count(cursor);
    if (c > n) error_throw_ex(kError, "% is invalid (valid is % to %)", c, 1, n);
    return c - 1;
}

/** The column p names, from 1, of the row the query is on; from 0. */
static int sql_column_of_row(const char *p) {
    sql_need_open();
    if (!cursor || !on_row) error_throw_ex(kError, "SQL: no row (SQL QUERY, then SQL(NEXT))");
    const int c = getint(p, 1, INT_MAX);
    // A FUNCTION in p may have ended the query.
    if (!cursor || !on_row) error_throw_ex(kError, "SQL: no row (SQL QUERY, then SQL(NEXT))");
    return sql_check_column(c);
}

/** The query's next row: 1, or 0 when there is none, which ends it. */
static int sql_next(void) {
    sql_need_open();
    if (!cursor && all_read) return 0;
    sql_need_query();
    const int rc = sq.step(cursor);
    on_row = rc == SQLITE_ROW;
    if (on_row) return 1;
    if (rc != SQLITE_DONE) sql_fail(rc, cursor);
    sql_end_query();
    all_read = true;
    return 0;
}

/** SQL(SELECT sql$, array() [, value ...]): the rows into an array; how many it took. */
static int sql_select(const char *p) {
    getargs(&p, MAX_VALUES * 2 + 3, DELIM_COMMA);
    if (argc < 3 || !(argc & 1)) ERROR_ARGUMENT_COUNT;
    sql_need_open();
    Values values;
    const char *sql = sql_text(argv[0]);
    sql_read_values(&values, argc, argv, 4);
    const Field *fields = NULL;
    int field_count = 0, struct_index = 0, rows = 0, columns = 1, size = 0, type = T_STRUCT;
    char *data = sql_structure(argv[2], &struct_index, &rows);
    if (data) {
        size = struct_type(struct_index)->size;
        fields = sql_fields(struct_index, &field_count);
    } else {
        // A member of a structure has been found: its index is worked out once.
        data = sql_found ? sql_found : (char *) findvar(argv[2], V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
        const struct s_vartbl *var = &vartbl[VarIndex];
        type = var->type & (T_INT | T_NBR | T_STR);
        if (var->type & T_CONST) ERROR_CANNOT_CHANGE_A_CONSTANT;
        // From an element behind the first the rows would be written past the array's end.
        if (!type || var->dims[0] <= 0
                || !(is_whole_array(argv[2]) || struct_is_strided(var) || data == var->val.s)) {
            error_throw_ex(kError, "SQL(SELECT): an array");
        }
        rows = elements(var->dims, 0);
        if (var->dims[1] != 0) {
            if (var->dims[2] != 0) error_throw_ex(kError, "SQL(SELECT): one or two dimensions");
            columns = elements(var->dims, 1);
        }
        size = type & T_STR ? var->size + 1 : 8;
    }
    sql_need_open();  // still
    sqlite3_stmt *st = sql_prepare(sql, NULL);
    if (!st) error_throw_ex(kError, "SQL: no statement");
    sql_bind(st, &values);
    if (columns > sq.column_count(st)) columns = sq.column_count(st);
    int n = 0, rc = SQLITE_DONE;
    for (; n < rows && (rc = sq.step(st)) == SQLITE_ROW; n++) {
        if (type == T_STRUCT) {
            sql_get_row(st, data + (size_t) n * size, struct_index, fields, field_count);
        } else {
            for (int c = 0; c < columns; c++) {
                sql_get_column(st, c, type, data + ((size_t) n + (size_t) c * rows) * size, size - 1);
            }
        }
    }
    if (n < rows && rc != SQLITE_DONE) sql_fail(rc, st);
    (void) sq.finalize(st);
    return n;
}

/** SQL(LONGSTRING n, a%()): the text of any length of column n; its length. */
static int sql_get_longstring(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_ARGUMENT_COUNT;
    int c = sql_column_of_row(argv[0]) + 1;
    MMINTEGER *a = (MMINTEGER *) findvar(argv[2], V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
    const struct s_vartbl *var = &vartbl[VarIndex];
    if (var->type & T_CONST) ERROR_CANNOT_CHANGE_A_CONSTANT;
    if (!(var->type & T_INT) || var->dims[0] <= 0 || var->dims[1] != 0) {
        error_throw_ex(kError, "SQL: a LONGSTRING is an integer array of one dimension");
    }
    ERROR_ON_LONGSTRING_ELEMENT(a);
    const int room = (elements(var->dims, 0) - 1) * 8;
    // Again: a FUNCTION in the array's index may have ended the query, or started another.
    if (!cursor || !on_row) error_throw_ex(kError, "SQL: no row (SQL QUERY, then SQL(NEXT))");
    c = sql_check_column(c);
    int n = 0;
    const char *s = sql_column_text(cursor, c, &n);
    if (n > room) {
        error_throw_ex(kError, "SQL: a string of % characters, longer than the LONGSTRING's %", n, room);
    }
    if (n) memcpy(a + 1, s, (size_t) n);
    a[0] = n;
    return n;
}

/** SQL(n): as the column holds it; for NULL 0 or "", as the column is declared. */
static int sql_get_value(int c) {
    int type = sq.column_type(cursor, c);
    if (type == SQLITE_NULL) {
        char declared[STRINGSIZE] = { 0 };
        const char *d = sq.column_decltype(cursor, c);
        if (d) snprintf(declared, sizeof(declared), "%s", d);
        (void) cstring_toupper(declared);
        type = strstr(declared, "CHAR") || strstr(declared, "TEXT") || strstr(declared, "CLOB") ? SQLITE_TEXT
                : strstr(declared, "REAL") || strstr(declared, "FLOA") || strstr(declared, "DOUB") ? SQLITE_FLOAT
                : SQLITE_INTEGER;
    }
    switch (type) {
        case SQLITE_INTEGER:
            g_integer_rtn = sq.column_int64(cursor, c);
            return T_INT;
        case SQLITE_FLOAT:
            g_float_rtn = sq.column_double(cursor, c);
            return T_NBR;
        default:
            g_string_rtn = GetTempStrMemory();
            sql_get_column(cursor, c, T_STR, g_string_rtn, MAXSTRLEN);
            return T_STR;
    }
}

void fun_sql(void) {
    const char *p;
    int type = T_INT;  // set at the end: an argument's expression sets g_rtn_type too
    MMINTEGER n = 0;
    if ((p = checkstring(ep, "NEXT"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        n = sql_next();
    } else if ((p = checkstring(ep, "FETCH"))) {
        int struct_index = 0, count = 0;
        char *data = sql_structure(p, &struct_index, &count);
        if (!data || count != 1) error_throw_ex(kError, "SQL(FETCH): a structure");
        int field_count = 0;
        const Field *fields = sql_fields(struct_index, &field_count);
        n = sql_next();
        if (n) sql_get_row(cursor, data, struct_index, fields, field_count);
    } else if ((p = checkstring(ep, "SELECT"))) {
        n = sql_select(p);
    } else if ((p = checkstring(ep, "COLUMNS"))) {
        sql_need_open();
        n = cursor ? sq.column_count(cursor) : 0;
    } else if ((p = checkstring(ep, "NAME"))) {
        sql_need_query();
        const int number = getint(p, 1, INT_MAX);
        sql_need_query();
        const int c = sql_check_column(number);
        char *name = (char *) GetTempStrMemory();
        snprintf(name, STRINGSIZE, "%s", sq.column_name(cursor, c));
        CtoM(name);
        g_string_rtn = name;
        type = T_STR;
    } else if ((p = checkstring(ep, "ISNULL"))) {
        const int c = sql_column_of_row(p);
        n = sq.column_type(cursor, c) == SQLITE_NULL;
    } else if ((p = checkstring(ep, "TYPE"))) {
        const int c = sql_column_of_row(p);
        n = sq.column_type(cursor, c);
    } else if ((p = checkstring(ep, "ROWS"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        sql_need_open();
        n = sq.changes(db);
    } else if ((p = checkstring(ep, "ID"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        sql_need_open();
        n = sq.last_insert_rowid(db);
    } else if ((p = checkstring(ep, "LONGSTRING"))) {
        n = sql_get_longstring(p);
    } else {
        g_rtn_type = sql_get_value(sql_column_of_row(ep));
        return;
    }
    if (type == T_INT) g_integer_rtn = n;
    g_rtn_type = type;
}
