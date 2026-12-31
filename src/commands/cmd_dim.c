/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_dim.c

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

#include <ctype.h>
#include <string.h>

#include "../common/cstring.h"
#include "../common/mmb4l.h"
#include "../common/utility.h"
#include "../core/structs.h"
#include "../core/tokentbl.h"

/** Evaluates an initial value into v; 'size' is the most characters a string there holds. */
static const char *SetValue(const char *p, int t, void *v, int size) {
    MMFLOAT f = 0.0;
    MMINTEGER i64 = 0;
    char *s = NULL;
    char TempCurrentSubFunName[MAXVARLEN + 2];                      // requires extra byte to store optional type suffix.

    strcpy(TempCurrentSubFunName, CurrentSubFunName);               // save the current sub/fun name
    if(t & T_STR) {
        p = evaluate(p, &f, &i64, &s, &t, true);
        // fixed in PicoMite 9749c83
        if (*(unsigned char *) s > size) error_throw_legacy("String too long");
        Mstrcpy(v, s);
    }
    else if(t & T_NBR) {
        p = evaluate(p, &f, &i64, &s, &t, false);
        if(t & T_NBR)
            (*(MMFLOAT *)v) = f;
        else
            (*(MMFLOAT *)v) = (MMFLOAT)i64;
    } else {
        p = evaluate(p, &f, &i64, &s, &t, false);
        if(t & T_INT)
            (*(MMINTEGER *)v) = i64;
        else
            (*(MMINTEGER *)v) = FloatToInt64(f);
    }
    strcpy(CurrentSubFunName, TempCurrentSubFunName);               // restore the current sub/fun name
    return p;
}

/**
 * A declaration's text, name(bounds) LENGTH n, with the bounds and the length as numbers, each worked out here, once.
 * findvar() reads them to see if the variable is there, again to make it, and a third time for a STATIC's local, and a
 * FUNCTION in them was called each time. What findvar() has an error for is left to it. Only a string has a LENGTH.
 */
static const char *declaration_in_numbers(const char *arg, int type) {
    const char *p = arg;
    skipspace(p);
    while (isnamechar(*p)) p++;
    if (*p == '$') type = T_STR;
    else if (*p == '%') type = T_INT;
    else if (*p == '!') type = T_NBR;
    if (isnameend(*p) && !isnamechar(*p)) p++;

    const char *q = p;                                              // numbers already?
    if (*q == '(') {
        do q++; while (isdigit((unsigned char) *q) || *q == ' ' || *q == ',');
        q = (*q == ')') ? q + 1 : NULL;
    }
    if (q) {
        skipspace(q);
        if (!*q || !(type & T_STR) || !(q = checkstring(q, "LENGTH"))) return arg;
        while (isdigit((unsigned char) *q)) q++;
        if (!*q) return arg;
    }

    char *out = GetTempMemory(STRINGSIZE * 2);                      // the text and at most MAXDIM + 1 numbers more
    if (strlen(arg) >= STRINGSIZE) return arg;                      // cmd_dim() has the error
    memcpy(out, arg, (size_t) (p - arg));
    char *o = out + (p - arg);
    if (*p == '(') {
        int n = 0;
        do {
            MMFLOAT f = 0.0;
            MMINTEGER i64 = 0;
            char *s = NULL;
            int t = T_NOTYPE;
            p++;
            skipspace(p);
            if (n == MAXDIM || *p == ',' || *p == ')') return arg;
            p = evaluate(p, &f, &i64, &s, &t, false);
            if (t & T_STR) return arg;
            if (t & T_NBR) i64 = FloatToInt32(f);
            if (i64 < 0) return arg;                                // nor is a minus sign as text an operator
            *o++ = n++ ? ',' : '(';
            IntToStr(o, i64, 10);
            o += strlen(o);
            skipspace(p);
        } while (*p == ',');
        if (*p != ')') return arg;
        p++;
        *o++ = ')';
    }
    skipspace(p);
    if ((type & T_STR) && (q = checkstring(p, "LENGTH"))) {
        strcpy(o, " LENGTH ");
        IntToStr(o + strlen(o), getint(q, 1, MAXSTRLEN), 10);
    } else {
        if (*p) *o++ = ' ';
        strcpy(o, p);
    }
    return out;
}

/** In a declaration, the next AS, '=' or comment from p, or the end of the text. */
static char *declaration_end(char *p) {
    // fixed in PicoMite c016053
    // Only an AS or '=' outside brackets ends the LENGTH expression:
    // LENGTH CHOICE(wide = 1, 80, 40) has a comparison inside one. A
    // function token opens a bracket.
    int depth = 0;
    while (*p != 0 && *p != '\'') {
        if (*p == '"') {                                            // a string's bytes are not tokens
            tokentbl_read_text((const char **) &p);
            continue;
        }
        const FunctionToken funtok = tokentbl_peek(p);
        if (depth == 0 && (funtok == tokenAS || funtok == tokenEQUAL)) break;
        if (funtok == '(' || (tokentype(funtok) & T_FUN)) depth++;
        else if (funtok == ')' && depth > 0) depth--;
        p += tokensize(funtok);
    }
    return p;
}

// define a variable
// DIM [AS INTEGER|FLOAT|STRING] var[(d1 [,d2,...]] [AS INTEGER|FLOAT|STRING] [, ..., ...]
// LOCAL also uses this function the routines only differ in that LOCAL can only be used in a sub/fun
void cmd_dim(void) {
    int i, j, k, type, typeSave, ImpliedType = 0, VIndexSave, StaticVar = false;
    char chSave, *chPosit;
    char VarName[STRINGSIZE];
    void *v, *tv;

    const char *pconst = NULL;
    if (tokentbl_peek(cmdline) == tokenAS) {                    // this means that we can use DIM AS INTEGER a, b, etc
        cmdline += tokensize(tokenAS);
        pconst = struct_check_type(cmdline, &type);
    } else if (struct_type_count) {
        pconst = struct_check_type(cmdline, &type);             // DIM type a, b, not a variable of that name
        if (pconst && !isnamestart(*pconst)) pconst = NULL;
    }
    if (!pconst) pconst = CheckIfTypeSpecified(cmdline, &type, true);  // check for DIM FLOAT A, B, ...
    ImpliedType = type;
    {
        getargs(&pconst, (MAX_ARG_COUNT * 2) - 1, DELIM_COMMA);
        if((argc & 0x01) == 0) ERROR_SYNTAX;

        // 'p' will be pointing into the items of argv[] which we know are not
        // constants so we can cast away const-ness as necessary to remove
        // warnings.
        char *p;
        for(i = 0; i < argc; i += 2) {
            p = (char *) skipvar(argv[i], false);                   // point to after the variable
            const char *name_end = p;
            p = declaration_end(p);                                 // skip over a LENGTH keyword if there and see if we can find "AS"
            const FunctionToken funtok = tokentbl_peek(p);
            const char *name = argv[i];
            chSave = *p; chPosit = p; *p = 0;                       // save the char then terminate the string so that LENGTH is evaluated correctly
            if (funtok == tokenAS) {                                // are we using Microsoft syntax (eg, AS INTEGER)?
                if(ImpliedType & T_IMPLIED) error_throw_legacy("Type specified twice");
                p += tokensize(tokenAS);                            // step over the AS token
                char *after = (char *) struct_check_type(p, &type);
                p = after ? after : (char *) CheckIfTypeSpecified(p, &type, true);  // and get the type
                if(!(type & T_IMPLIED)) {
                    error_throw_legacy(struct_type_count ? "Structure type not found" : "Variable type");
                }
                // fixed in PicoMite 9a9f201
                // AS STRING LENGTH n, as in a TYPE: findvar() reads the length behind the name.
                skipspace(p);
                if ((type & T_STR) && checkstring(p, "LENGTH")) {
                    char *to = declaration_end(p);
                    const size_t n = strlen(argv[i]), length = (size_t) (to - p);
                    char *text = (char *) GetTempMemory(n + length + 2);
                    memcpy(text, argv[i], n);
                    text[n] = ' ';
                    memcpy(text + n + 1, p, length);
                    name = text;
                    name_end = text + n;
                    p = to;
                }
            }

            if(cmdtoken == cmdLOCAL) {
                if(LocalIndex == 0) error_throw_legacy("Invalid here");
                type |= V_LOCAL;                                    // local if defined in a sub/fun
            }

            // fixed in PicoMite ee680d4
            // The data of a STATIC is a global variable of the same name, owned
            // by the SUB or FUNCTION it is declared in (vartbl_owner), and so
            // apart from other variables and from other routines' statics.
            int16_t owner = 0;
            if (cmdtoken == cmdSTATIC) {
                if (LocalIndex == 0) error_throw_legacy("Invalid here");
                // The routine this runs in is the innermost call frame that has
                // one (a GOSUB has none).
                // fixed in PicoMite b0f448e
                const char *def = NULL;
                for (k = gosubindex - 1; k >= 0 && def == NULL; k--) def = substack[k];
                if (def == NULL) error_throw_legacy("Invalid here");
                def += sizeof(CommandToken);
                skipspace(def);
                char routine[MAXVARLEN + 1];
                for (k = 0; k < MAXVARLEN && isnamechar(def[k]); k++) routine[k] = toupper(def[k]);
                routine[k] = 0;
                int fun_idx = -1;
                if (funtbl_find(routine, kFunction | kSub, &fun_idx) != kOk) error_throw_legacy("Invalid here");
                owner = (int16_t) (fun_idx + 1);
                StaticVar = true;
            }
            // A name alone, as most are, has no numbers.
            const char *declaration = (*name_end || name_end[-1] == ')') ? declaration_in_numbers(name, type) : name;
            if (FAILED(cstring_cpy(VarName, declaration, sizeof(VarName)))) ERROR_LINE_LENGTH;

            vartbl_owner = owner;
            v = findvar(VarName, type | V_NOFIND_NULL);             // check if the variable exists
            vartbl_owner = 0;
            typeSave = type;
            VIndexSave = VarIndex;
            if(v == NULL) {                                         // if not found
                vartbl_owner = owner;
                v = findvar(VarName, type | V_FIND | V_DIM_VAR);    // create the variable
                vartbl_owner = 0;
                type = TypeMask(vartbl[VarIndex].type);
                VIndexSave = VarIndex;
                *chPosit = chSave;                                  // restore the char previously removed
                if(vartbl[VarIndex].dims[0] == -1) error_throw_legacy("Array dimensions");
                if(vartbl[VarIndex].dims[0] > 0) {
                    DimUsed = true;                                 // prevent OPTION BASE from being used
                    v = vartbl[VarIndex].val.s;
                }
                FunctionToken funtok = INVALID_TOKEN;
                int depth = 0;                                      // the '=' outside brackets (fixed in PicoMite c016053)
                while (*p != 0 && *p != '\'' && !(funtok == tokenEQUAL && depth == 0)) {  // search through the line looking for the equals sign
                    funtok = tokentbl_read_text((const char **) &p);  // a string's bytes are not tokens
                    if (funtok == '(' || (tokentype(funtok) & T_FUN)) depth++;
                    else if (funtok == ')' && depth > 0) depth--;
                }
                if (depth != 0) funtok = INVALID_TOKEN;
                if (funtok == tokenEQUAL) {
                    skipspace(p);
                    if(vartbl[VIndexSave].type & T_STRUCT) {
                        for(j = 1, k = 0; k < MAXDIM && vartbl[VIndexSave].dims[k]; k++) {
                            j *= (DimUpper(vartbl[VIndexSave].dims[k]) + 1 - mmb_options.base);
                        }
                        struct_initialise(vartbl[VIndexSave].val.s, vartbl[VIndexSave].size, j, p);
                    } else if(vartbl[VarIndex].dims[0] > 0 && *p == '(') {
                        // calculate the overall size of the array
                        for(j = 1, k = 0; k < MAXDIM && vartbl[VIndexSave].dims[k]; k++) {
                            j *= (DimUpper(vartbl[VIndexSave].dims[k]) + 1 - mmb_options.base);
                        }
                        do {
                            p++;                                    // step over the opening bracket or terminating comma
                            p = (char *) SetValue(p, type, v, vartbl[VIndexSave].size);
                            if(type & T_STR) v = (char *)v + vartbl[VIndexSave].size + 1;
                            if(type & T_NBR) v = (char *)v + sizeof(MMFLOAT);
                            if(type & T_INT) v = (char *)v + sizeof(MMINTEGER);
                            skipspace(p); j--;
                        } while(j > 0 && *p == ',');
                        if(*p != ')') error_throw_legacy("Number of initialising values");
                        if(j != 0) error_throw_legacy("Number of initialising values");
                    } else
                        SetValue(p, type, v, vartbl[VIndexSave].size);
                }
                type = ImpliedType;
            } else {
                if(!StaticVar) error_throw_legacy("$ already declared", argv[i]);
            }

            // if it is a STATIC var create a local var pointing to the global var
            if(StaticVar) {
                // fixed in PicoMite 74ed383
                // Cut the text again where the char was restored above, so that
                // findvar() reads the name, its dimensions and LENGTH but not "= value".
                *chPosit = 0;
                tv = findvar(VarName, typeSave | V_LOCAL | V_NOFIND_NULL);                        // check if the local variable exists
                if(tv != NULL) error_throw_legacy("$ already declared", argv[i]);
                tv = findvar(VarName, typeSave | V_LOCAL | V_FIND | V_DIM_VAR);                   // create the variable
                if(vartbl[VIndexSave].dims[0] > 0 || (vartbl[VIndexSave].type & (T_STR | T_STRUCT))) {
                    FreeMemory(tv);                                                               // we don't need the memory allocated to the local
                    vartbl[VarIndex].val.s = vartbl[VIndexSave].val.s;                            // point to the memory of the global variable
                } else
                    vartbl[VarIndex].val.ia = &(vartbl[VIndexSave].val.i);                        // point to the data of the variable
                vartbl[VarIndex].type = vartbl[VIndexSave].type | T_PTR;                          // set the type to a pointer
                vartbl[VarIndex].size = vartbl[VIndexSave].size;                                  // just in case it is a string copy the size
                for(j = 0; j < MAXDIM; j++) vartbl[VarIndex].dims[j] = vartbl[VIndexSave].dims[j];// just in case it is an array copy the dimensions
            }
        }
    }
}
