/*-*****************************************************************************

MMBasic for Linux (MMB4L)

mmregex.h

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

#if !defined(MMREGEX_H)
#define MMREGEX_H

#include <stddef.h>

#include "mmresult.h"

/**
 * Searches text for the first match of a regular expression, for INSTR() and LINSTR().
 *
 * Syntax: . ^ $ * + ? | ( ) [abc] [^abc] [a-z] {n} {n,} {,m} {n,m}, the classes
 * \d \D \w \W \s \S, the word boundary \b (also \< \>) and its opposite \B, \xHH,
 * and \ before any other character for the character itself. Repeats are greedy.
 *
 * The time taken is at most proportional to the length of the pattern times the
 * length of the text, whatever the pattern.
 *
 * @param  pattern    the regular expression, '\0' terminated.
 * @param  text       the text, which may hold any byte.
 * @param  len        its length.
 * @param  start      offset to search from; ^ matches there.
 * @param  match      on exit the offset of the match, or -1 if there is none or
 *                    the pattern is not a valid one.
 * @param  match_len  on exit the length of the match, 0 if there is none.
 * @return            kOk, kOutOfMemory, or an error if the pattern is too long.
 */
MmResult mmregex_search(const char *pattern, const char *text, size_t len, size_t start,
                        ptrdiff_t *match, size_t *match_len);

#endif // #if !defined(MMREGEX_H)
