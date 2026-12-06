/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_unimplemented.c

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
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "../common/mmb4l.h"
#include "../common/error.h"

// The commands of version 8 of the PicoMite and the CMM2 that MMB4M has not
// built yet: recognised, so that a program stops with "Unimplemented: NAME",
// which ON ERROR traps, instead of "Unknown command" or a variable of that
// name. Each is built in its release (github/ROADMAP.md).
void cmd_unimplemented(void) {
    char name[32];
    const char *s = commandtbl[cmdtoken].name;
    size_t n = 0;
    while (s[n] && s[n] != '(' && n < sizeof(name) - 1) {
        name[n] = toupper((unsigned char) s[n]);
        n++;
    }
    name[n] = '\0';
    ERROR_UNIMPLEMENTED(name);
}

// Stops with "Unimplemented: COMMAND NAME", or "FUNCTION(NAME)" when command
// ends with a bracket, if p starts with one of the names, NULL-terminated: a
// version 8 sub-command or selector, of a command or function MMB4M has, not
// built yet.
void error_if_unimplemented(const char *p, const char *command, const char *const *names) {
    const size_t len = strlen(command);
    const bool function = len > 0 && command[len - 1] == '(';
    for (const char *const *n = names; *n; n++) {
        if (checkstring(p, (char *) *n)) {
            char name[64];
            snprintf(name, sizeof(name), function ? "%s%s)" : "%s %s", command, *n);
            ERROR_UNIMPLEMENTED(name);
        }
    }
}
