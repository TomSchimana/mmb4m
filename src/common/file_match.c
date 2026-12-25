/*-*****************************************************************************

MMBasic for Linux (MMB4L)

file_match.c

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

#include "file_match.h"

#include <stdlib.h>
#include <string.h>

#include "mmb4l.h"
#include "error.h"
#include "file.h"

bool file_match_is_wildcard(const char *fspec) {
    return strchr(fspec, '*') || strchr(fspec, '?');
}

static int compare_names(const void *a, const void *b) {
    return strcmp(*(const char *const *) a, *(const char *const *) b);
}

const char *file_match_names(const char *fspec, char *dir, size_t dir_sz) {
    const char *slash = strrchr(fspec, '/');
    const size_t dir_len = slash ? (size_t) (slash - fspec) + 1 : 0;
    if (dir_len >= dir_sz) ON_FAILURE_ERROR_EX(kFilenameTooLong, NULL);
    memcpy(dir, fspec, dir_len);
    dir[dir_len] = '\0';
    const char *pattern = fspec + dir_len;
    if (file_match_is_wildcard(dir)) error_throw_ex(kError, "$ not a directory", dir);

    // Twice through the directory: to know how much memory, then to fill it.
    char *names = NULL, *sorted = NULL;
    const char **index = NULL;
    size_t bytes = 1, count = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            names = (char *) GetTempMemory(bytes);
            sorted = (char *) GetTempMemory(bytes);
            index = (const char **) GetTempMemory((count + 1) * sizeof(char *));
        }
        DirStream *stream = NULL;
        if (FAILED(file_opendir(dir_len ? dir : ".", &stream))) {
            error_throw_ex(kError, "$ not a directory", dir_len ? dir : ".");
        }
        size_t used = 0, n = 0;
        DirEntry *entry = NULL;
        while (SUCCEEDED(file_readdir(stream, &entry)) && entry) {
            bool match = false;
            if (entry->name[0] == '.' && pattern[0] != '.') continue;
            if (FAILED(file_fnmatch(pattern, entry->name, &match)) || !match) continue;
            char path[PATH_MAX];
            if (snprintf(path, sizeof(path), "%s%s", dir, entry->name) >= (int) sizeof(path)) continue;
            if (!file_exists_regular(path)) continue;
            const size_t len = strlen(entry->name) + 1;
            if (pass == 0) {
                bytes += len;
                count++;
            } else if (n < count && used + len < bytes) {  // the directory may have grown
                memcpy(names + used, entry->name, len);
                index[n++] = names + used;
                used += len;
            }
        }
        (void) file_closedir(stream);
        if (pass == 1) count = n;
    }

    qsort(index, count, sizeof(char *), compare_names);
    char *to = sorted;
    for (size_t i = 0; i < count; i++) {
        strcpy(to, index[i]);
        to += strlen(to) + 1;
    }
    *to = '\0';
    return sorted;
}
