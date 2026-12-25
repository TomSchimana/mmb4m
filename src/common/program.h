/*-*****************************************************************************

MMBasic for Linux (MMB4L)

program.h

Copyright 2021-2025 Geoff Graham, Peter Mather and Thomas Hugo Williams.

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

#if !defined(MMB4L_PROGRAM_H)
#define MMB4L_PROGRAM_H

#include "../Configuration.h"
#include "mmresult.h"
#include "options.h"

#define EDIT_BUFFER_SIZE  512 * 1024

extern char CurrentFile[STRINGSIZE];

/** The source lines the last program loaded was read from, its #INCLUDE files too: MM.INFO(LINES). */
extern int program_line_count;

/** @brief Dumps contents of \p ProgMemory to STDOUT. */
void program_dump_memory();

/**
 * @brief Gets the absolute canonical path to an MMBasic program file (.bas)
 *
 * If 'filename' does not have a (".bas", ".BAS", "Bas") file extension then
 * one will be appended to the result. This will try to match the
 * capitalisation of an existing file in the order (".bas", ".BAS", "Bas") if
 * one isn't present then will append ".bas".
 *
 * @param filename   unprocessed filename.
 * @param file_path  absolute canonical path to file is returned in this buffer.
 * @return           kOk on success.
 */
MmResult program_get_bas_file(const char *filename, char *out);

/**
 * The host's device for the program in memory. On a Mac that is MMB4M, but a
 * program that has the string "MMB4L" and not "MMB4M" is one for MMB4L, and
 * would take a name it does not know for a board.
 */
OptionsSimulate program_host_device(void);

/**
 * @brief Gets the absolute canonical path to an MMBasic include file (.inc)
 *
 * If 'filename' does not have a (".inc", ".INC", "Inc") file extension then
 * one will be appended to the result. This will try to match the
 * capitalisation of an existing file in the order (".inc", ".INC", "Inc") if
 * one isn't present then will append ".inc".
 *
 * @param parent_file  path to the MMBasic program file that is including the file.
 * @param filename     unprocessed filename.
 * @param out          absolute canonical path to file is returned in this buffer.
 * @return             kOk on success.
 */
MmResult program_get_inc_file(const char *parent_file, const char *filename, char *out);

/** @return  kOk on success. */
MmResult program_load_file(const char *filename);

// The library, as in version 8: BASIC source that is in memory behind every
// program, so that the program can use its SUBs, FUNCTIONs, fonts and DATA. Its
// own statements run before the program's first. It is the file "library.bas"
// in MMBasic's directory, or for one run the files LIBRARY LOAD ..., RAM names.

#define MAX_LIBRARY_FILES  8

/** Where the library starts in ProgMemory, NULL if there is none. */
extern const char *program_library_start;

/** Set by LIBRARY LOAD ..., RAM for the next program_load_file(), the same program again: its files stay the library. */
extern bool program_library_keep;

/** The files of LIBRARY LOAD ..., RAM. */
extern char program_library_ram[MAX_LIBRARY_FILES][STRINGSIZE];
extern int program_library_ram_count;

/** The path of library.bas, which need not exist. */
MmResult program_library_path(char *path, size_t size);

/** The files in memory as the library: a line marked "LIBRARY" is from the first, "LIBRARY2" from the second. */
extern char program_library_files[MAX_LIBRARY_FILES][STRINGSIZE];

/** The statement a run starts with: the library's first, or the program's. */
const char *program_first_statement(void);

void program_list_csubs(int all);

#endif
