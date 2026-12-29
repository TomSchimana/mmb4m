/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmdline.h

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

#if !defined(MMB4L_CMDLINE)
#define MMB4L_CMDLINE

#include <stdbool.h>

#include "../Configuration.h"
#include "mmresult.h"
#include "options.h"

typedef struct {
    char help;
    char help_topic[32];
    char log[16];
    char show_prompt;
    char status;
    char version;
    char wrong;  // after a mistake: 's', 'l' or 'd' for that option, 'o' for an unknown one
    char run_cmd[INPBUF_SIZE];
    char directory[STRINGSIZE];
    OptionsSimulate simulate;
} CmdLineArgs;

MmResult cmdline_parse(int argc, const char *argv[], CmdLineArgs *out);

/** What was wrong with a command line, what is possible and an example, on stderr. */
void cmdline_print_error(const CmdLineArgs *args, MmResult result);

/** What is set: the machine, the editor, MMBasic's folder, the options changed. Changes nothing. */
MmResult cmdline_print_status(const CmdLineArgs *args);

/**
 * The help, in colour in a terminal.
 *
 * @param  topic  Empty for the overview.
 * @return        false if there is no such topic; the topics are shown then, on stderr.
 */
bool cmdline_print_help(const char *topic);

#endif
