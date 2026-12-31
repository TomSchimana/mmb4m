/*-*****************************************************************************

MMBasic for Linux (MMB4L)

vartbl.h

Copyright 2021-2022 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#if !defined(MMB4L_VARTBL_H)
#define MMB4L_VARTBL_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../Configuration.h"
#include "../common/mmresult.h"
#include "../common/utility.h"

#define GLOBAL_VAR     0
#define UNUSED_HASH   -1
#define DELETED_HASH  -2

// TODO: change to int16_t
#define DIMTYPE       int
#define DIMTYPE_MAX   (INT_MAX - 1)

// In the dims[] of a variable 0 means "no such dimension", so an upper bound
// of 0 (DIM a(0) under OPTION BASE 0, an array of one element) is held as
// DIM_ONE. It is positive, as every real bound is: only code that uses the
// bound itself has to decode it.
#define DIM_ONE       INT_MAX
#define DimUpper(d)   ((d) == DIM_ONE ? 0 : (d))   // the upper bound a dims[] entry stands for
#define DimEncode(d)  ((d) == 0 ? DIM_ONE : (d))   // an upper bound as dims[] holds it

typedef int16_t VarHashValue;

// Entries past the end of the table that describe members of structures.
#define MAX_STRUCT_VIEWS  1024

struct s_vartbl {                                     // structure of the variable table
    char name[MAXVARLEN];                             // variable's name
    char type;                                        // its type (T_NBR, T_INT or T_STR)
    uint8_t level;                                    // its subroutine or function level (used to track local variables):
                                                      // 0 for a global, else see vartbl_level()
    int16_t owner;                                    // for the data of a STATIC, 1 + index in funtbl of its SUB or
                                                      // FUNCTION, else 0; in what was padding
    DIMTYPE dims[MAXDIM];                             // the dimensions. it is an array if the first dimension is NOT zero
    uint8_t size;                                     // the number of chars to allocate for each element in a string array
    uint8_t level_high;                               // the rest of its level; in what was padding
    VarHashValue hash;                                // index into the hash table for the variable
    ALIGNED_PREFIX(8) union u_val {
        MMFLOAT f;                                    // the value if it is a float
        MMINTEGER i;                                  // the value if it is an integer
        MMFLOAT *fa;                                  // pointer to the allocated memory if it is an array of floats
        MMINTEGER *ia;                                // pointer to the allocated memory if it is an array of integers
        char *s;                                      // pointer to the allocated memory if it is a string
    } ALIGNED_SUFFIX(8) val;
};

// A parameter that begins at an element of an array; its dims[] has whole rows only. Beside
// the table, as programs PEEK and POKE a variable's entry there.
typedef struct {
    int left;                                         // the elements from there to the end, 0 for no such parameter
    int dim;                                          // the dimension that is shortened
} VarPart;
extern VarPart vartbl_parts[MAXVARS];

// A level above 0 in the two bytes of a variable: 'level' is 1 to 255 and never
// 0, and up to 255 it is the level itself, where PEEK(VARHEADER) finds it.
#define LEVEL_LOW(l)   ((uint8_t) ((l) <= 255 ? (l) : ((l) - 1) % 255 + 1))
#define LEVEL_HIGH(l)  ((uint8_t) ((l) <= 255 ? 0 : ((l) - 1) / 255))

/** Is an index above the bound of dimension dim in what is left of a row? offset: of the element, as far as dim. */
__attribute__((noinline, cold)) bool vartbl_in_part(const struct s_vartbl *var, int dim, int64_t offset);

/** The level of a variable; those of a thread are from LEVELS_PER_THREAD times its number. */
static inline int vartbl_level(const struct s_vartbl *var) {
    return var->level_high * 255 + var->level;
}

// For compile.c: the names its translated program uses, and for each the
// variables of that name there are now.
extern int16_t vartbl_symbol_first[];               // a symbol's first variable or -1
extern int16_t vartbl_symbol_next[];                // after a variable the next of that name or -1

/** Turns the symbols on, with none, or off. */
MmResult vartbl_symbols(bool on);

/** Finds again which variable has which name, after the table was written directly. */
void vartbl_symbols_sync(void);

/** The symbol of a name as parse_name() gives it, made if it is new; -1 if there is no room. */
int vartbl_symbol(const char *name);

/**
 * vartbl_add() for a symbol's name, a variable of one value whose memory, if it
 * needs any, the caller gives it.
 */
MmResult vartbl_add_symbol(int symbol, uint8_t type, int level, uint8_t size, int *var_idx);

/** Bytes of one structure of each type, kept by structs.c; and see struct_write_back() there. */
extern int struct_sizes[255];
extern int struct_write_back_count;

/** Table of variables. */
extern struct s_vartbl vartbl[MAXVARS + MAX_STRUCT_VIEWS];  // the views: see structs.h

/** What a variable is a part of, or NULL. */
#define vartbl_part(var)  (((var)->type & T_PTR) ? vartbl_part_of(var) : NULL)
static inline const VarPart *vartbl_part_of(const struct s_vartbl *var) {
    if (var < vartbl || var >= vartbl + MAXVARS) return NULL;
    const VarPart *part = vartbl_parts + (var - vartbl);
    return part->left ? part : NULL;
}

/**
 * @brief  Has vartbl_init() been called ?
 */
extern bool vartbl_init_called;

/**
 * @brief  Hashmap from a hash of the first 32 characters of the
 *         variable name to the corresponding entry in the \p vartbl.
 *         Empty hash table entries will contain -1.
 */
extern VarHashValue vartbl_hashmap[VARS_HASHMAP_SIZE];

/**
 * @brief  Index of the lowest index "potentially" free slot in the
 *         variables table.
 *
 * When a free slot is required (for a new variable) the code should
 * start looking at this index by checking if:
 *
 *     vartbl[vartbl_free_idx].type == T_NOTYPE
 *
 * and then proceed to increment \p vartbl_free_idx until a free slot
 * is found.
 */
extern int vartbl_free_idx;

/**
 * @brief  The owner that vartbl_find() matches and vartbl_add() records.
 *
 * 0 for ordinary variables. STATIC sets it to its SUB's owner value for the
 * findvar() that creates or finds the data, so the data is apart from every
 * other variable of the same name and from the statics of other SUBs. findvar()
 * takes it for that name only and resets it, so the names in the dimensions
 * are looked up as usual. Reset to 0 when an error is raised.
 */
extern int16_t vartbl_owner;

/**
 * @brief  Largest index into the variables table.
 */
extern int varcnt;

/**
 * @brief  Initialises variables/structures for the variables table.
 */
void vartbl_init();

/**
 * @brief  Adds a variable to the variables table.
 *
 * @param  name   Name for the variable.
 *                @warning  This is case-sensitive, but MMB4L should always call
 *                          it with an UPPER-CASE name.
 *                @warning  Only the first 32 characters are used.
 *                @warning  Validity of the name is not checked.
 *                @warning  Name/level duplication is not checked.
 * @param  type   Type of variable, a logical OR of one or more of:
 *                T_NBR, T_STR, T_INT, T_PTR, T_IMPLIED and T_CONST.
 * @param  level  Subroutine depth for a local variable,
 *                or 0 for a global variable.
 * @param  dims   Upper bounds for up to 8 dimensions. If dims[0] == 0
 *                 then it is a scalar variable; an upper
 *                bound of 0 is given as DIM_ONE.
 * @param  slen   Maximum length for a string variable, only really relevant
 *                for arrays since scalar strings always require at least
 *                255 + 1 bytes of heap storage.
 * @param[out]  var_idx  On exit, the index of the new variable,
 *                       or -1 on error.
 * @return        kOk                - on success.
 *                kTooManyVariables  - if the variable table is full.
 *                kInvalidArrayDimensions - if the array dimensions are invalid.
 *                kHashmapFull       - if the variable hashmap is full, this
 *                                     should never happen because the hashmap
 *                                     is larger than the variable table.
 */
MmResult vartbl_add(
        const char *name,
        uint8_t type,
        int level,
        DIMTYPE* dims,
        uint8_t slen,
        int *var_idx);

/**
 * @brief  Deletes a variable from the variable table.
 *
 * @param  var_idx  Index of the variable to delete.
 */
void vartbl_delete(int var_idx);

/**
 * @brief  Deletes all variables of a given 'level' or above from the
 *         variable table.
 *
 * @param  level  variables of this level and above will be deleted, but
 *                not those of another thread, see thread.h.
 *                A value of 0 deletes all variables including globals
 *                (which by definition are of level 0).
 */
void vartbl_delete_all(int level);

/**
 * @brief  Finds a variable by name in the variables table.
 *
 * @param  name   Name of the variable to find.
 *                @warning  This is case-sensitive, but MMB4L should always call
 *                          it with an UPPER-CASE name.
 *                @warning  Only the first 32 characters are used.
 * @param  level  Subroutine depth to find a local variable,
 *                or 0 to find a global variable.
 * @param[out]  var_idx
 *                On exit the index of the matching variable,
 *                or -1 if not found.
 * @param[out]  global_idx
 *                If non-NULL then on exit the index of a global
 *                variable with the same name, or -1 if not found.
 * @return        kOk if the variable was found at the given level.
 *                kVariableNotFound if the variable was not found at the
 *                given level. However if a local variable (level > 0) is
 *                not found but there is a corresponding global variable
 *                then \p global_idx will be set to the index of the
 *                global variable.
 */
MmResult vartbl_find(
        const char *name, int level, int *var_idx, int *global_idx);

/** Called with an array or a structure whose memory is about to be freed. */
extern void (*vartbl_on_free)(const struct s_vartbl *var);

#endif // #if !defined(MMB4L_VARTBL_H)
