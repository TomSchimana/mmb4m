/*-*****************************************************************************

MMBasic for Linux (MMB4L)

structs.h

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

#if !defined(MMB4L_STRUCTS_H)
#define MMB4L_STRUCTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "MMBasic.h"
#include "vartbl.h"

// Structures: TYPE ... END TYPE, as in version 8.
//
// PrepareProgram() reads the TYPE blocks into a table of types. A variable of a
// type is one entry in the variable table with T_STRUCT set, its 'size' the
// index of the type and its data one block of memory laid out as version 8
// does. findvar() resolves p.x, pts(3).name or p.values() and then points
// VarIndex at a "view": an entry past the end of the variable table that
// describes the member as if it were a variable of its own, so that whatever
// reads vartbl[VarIndex] works on members too.

#define MAX_STRUCT_TYPES    255
#define MAX_STRUCT_NESTING  8

/** The type index is carried in these bits next to T_STRUCT in a type or findvar() action. */
#define STRUCT_TYPE_SHIFT    16
#define STRUCT_TYPE_BITS(i)  ((i) << STRUCT_TYPE_SHIFT)
#define STRUCT_TYPE_OF(t)    (((t) >> STRUCT_TYPE_SHIFT) & 0xFF)

typedef struct {
    char name[MAXVARLEN + 1];
    uint8_t type;          // T_INT, T_NBR, T_STR or T_STRUCT.
    uint8_t size;          // The maximum length of a string, or the index of a structure's type.
    int offset;            // In bytes from the start of the structure.
    int elements;          // 1, or the number of elements of an array.
    DIMTYPE dims[MAXDIM];  // As in the variable table.
} StructMember;

typedef struct {
    char name[MAXVARLEN + 1];
    int member_count;
    StructMember *members;
    int size;              // In bytes.
    bool aligned;          // Holds a number somewhere, so its size is a multiple of 8.
} StructType;

/** The number of types of the program, 0 for one that uses none: then nothing here costs time. */
extern int struct_type_count;

/** Reads the TYPE blocks of the program in memory. */
MmResult struct_prepare(void);

const StructType *struct_type(int index);

/** A sum of what the members of a type are and where. */
uint32_t struct_type_sum(int index);

/** Finds a type by its name, any case; -1 if there is none. */
int struct_type_find(const char *name);

/**
 * If p is at the name of a type then sets *type to T_STRUCT | T_IMPLIED with
 * the type's index and returns what follows the name, else returns NULL.
 */
const char *struct_check_type(const char *p, int *type);

/** If p is at name.member and name is a structure in scope, gives its index in the variable table, else -1. */
int struct_find_base(const char *p, const char **dot);

/**
 * Resolves .member[(index)][.member ...] from p, at the '.', in the structure
 * at base; points VarIndex at a view of the member.
 *
 * @param  array  NULL, or the array the structure is the first element of, for
 *                pts().x: the view is then a copy of that member of all its
 *                elements, written back at the end of the command.
 * @return        the member's data.
 */
void *struct_resolve(char *base, int type, const char *p, int action, const struct s_vartbl *array);

/** Is this entry a view of a member of all elements of an array, pts().x ? */
bool struct_is_strided(const struct s_vartbl *var);

/** Writes what a command at this depth changed in copies of members of arrays back to them. */
void struct_write_back(int depth);

// A copy of one member of all elements of an array, for a command that works
// on an array of numbers or strings laid end to end.
typedef struct {
    char *base;      // The member in the first element.
    char *copy;
    char *original;  // The values as they were copied: only what a command changed is written back.
    int count;
    int stride;
    int element;
    int depth;       // ExecuteProgram()'s, of the command that made it.
} StructCopy;

/** The copies not written back yet; each thread has its own. */
typedef struct {
    StructCopy *copies;
    int count;
    int capacity;
} StructWriteBack;

/** Exchanges the running thread's with 'other'. */
void struct_write_back_exchange(StructWriteBack *other);

/** Forgets the copies made at this depth or deeper, after an error. */
void struct_write_back_discard(int depth);

/** Is the FUNCTION at this index of funtbl declared AS a structure type ? */
bool struct_is_function(int fun_idx);

/**
 * Evaluates an expression whose value is a whole structure: a variable, an
 * element, a member, or a FUNCTION that returns one.
 */
char *struct_value(const char *p, int *type);

/** variable = structure, for LET. */
void struct_let(char *dst, int type, const char *p);

/** The initial values after DIM var AS type = . */
void struct_initialise(char *dst, int type, int count, const char *p);

/** LIST TYPE [name] */
void struct_list(const char *p);

#endif // #if !defined(MMB4L_STRUCTS_H)
