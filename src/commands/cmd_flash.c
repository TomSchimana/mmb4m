/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_flash.c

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

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <unistd.h>
#endif

#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/file.h"
#include "../common/flash.h"
#include "../common/image.h"
#include "../common/parse.h"
#include "../common/streamio.h"
#include "../common/path.h"
#include "../common/mmb4l.h"
#include "../common/program.h"
#include "../common/utility.h"
#include "../core/Commands.h"

// The program slots of version 8, FLASH and RAM, after Peter Mather's
// misc/FileIO.c. A slot is a file with the program's text, the lines of its
// #INCLUDE files in place: flash1.bas to flash3.bas in MMBasic's directory,
// where a board uses its flash; a RAM slot's is a temporary one, gone when
// MMBasic ends. Instead of a program it can hold an image or a file's bytes, see
// flash.h; for these the RAM slots are numbered on from the flash slots.

char *program_read_text(const char *path);  // cmd_library.c
char *program_add_text(char *text);         // cmd_library.c
void cmd_run_slot(const char *path, bool chain);  // cmd_run.c

typedef struct {
    const char *name;  // For messages.
    int count;
} SlotKind;

static const SlotKind kFlash = { "Flash", FLASH_NUM_SLOTS };
static const SlotKind kRam = { "RAM", FLASH_NUM_RAM_SLOTS };

/** The program FLASH RUN 0 goes back to: the one that ran before one from a slot did. */
static char slot_home[STRINGSIZE] = { 0 };

/** The directory of the RAM slots, made with the first of them; empty until then. */
static char ram_dir[STRINGSIZE] = { 0 };

/** The index of a slot's image or data, see flash.h. */
static inline unsigned slot_data_index(const SlotKind *kind, int n) {
    return (unsigned) (kind == &kFlash ? n - 1 : FLASH_NUM_SLOTS + n - 1);
}

/** The slot an image or data goes to: 1 to 3 are the flash slots, 4 to 8 the RAM slots. */
static const SlotKind *slot_of_image(int *n) {
    if (*n <= FLASH_NUM_SLOTS) return &kFlash;
    *n -= FLASH_NUM_SLOTS;
    return &kRam;
}

/** The file of a slot; empty for a RAM slot while there is none. */
static void slot_path(const SlotKind *kind, int n, char *path) {
    char name[32];
    snprintf(name, sizeof(name), "%s%d.bas", kind == &kFlash ? "flash" : "ram", n);
    if (kind == &kFlash) {
        ON_FAILURE_ERROR(file_get_config_dir(path, STRINGSIZE));
        if (!path_exists(path)) ON_FAILURE_ERROR(path_mkdir(path));
    } else {
        strcpy(path, ram_dir);
        if (!*path) return;
    }
    // Canonical, as CurrentFile is; the file itself need not exist.
    char dir[STRINGSIZE];
    ON_FAILURE_ERROR(path_get_canonical(path, dir, sizeof(dir)));
    ON_FAILURE_ERROR(cstring_cpy(path, dir, STRINGSIZE));
    ON_FAILURE_ERROR(cstring_cat(path, "/", STRINGSIZE));
    ON_FAILURE_ERROR(cstring_cat(path, name, STRINGSIZE));
}

static void slot_erase(const SlotKind *kind, int n) {
    char path[STRINGSIZE];
    slot_path(kind, n, path);
    if (*path && remove(path) != 0 && errno != ENOENT) ON_FAILURE_ERROR(errno);
    ON_FAILURE_ERROR(flash_erase(slot_data_index(kind, n)));
}

static bool slot_in_use(const SlotKind *kind, int n) {
    char path[STRINGSIZE];
    slot_path(kind, n, path);
    return path_exists(path) || flash_data_size(slot_data_index(kind, n)) > 0;
}

/** Leaves nothing of the RAM slots behind. */
static void slot_remove_ram(void) {
    for (int n = 1; n <= FLASH_NUM_RAM_SLOTS; n++) {
        char path[STRINGSIZE + 16];
        snprintf(path, sizeof(path), "%s/ram%d.bas", ram_dir, n);
        (void) remove(path);
    }
    (void) remove(ram_dir);
}

/** Makes the directory of the RAM slots, which only the user can read. */
static void slot_make_ram(void) {
    if (*ram_dir) return;
#if defined(_WIN32)
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
#else
    const char *tmp = getenv("TMPDIR");
    char dir[STRINGSIZE];
    if (snprintf(dir, sizeof(dir), "%s/mmbasic-XXXXXX", tmp && *tmp ? tmp : "/tmp") >= (int) sizeof(dir)) {
        ON_FAILURE_ERROR(kFilenameTooLong);
    }
    if (!mkdtemp(dir)) ON_FAILURE_ERROR(errno);
    strcpy(ram_dir, dir);
    (void) atexit(slot_remove_ram);
#endif
}

/** Writes a slot, by way of another file so that a failure leaves the old one. */
static void slot_write(const SlotKind *kind, int n, char *text) {
    char path[STRINGSIZE], new_path[STRINGSIZE + 4];
    if (kind == &kRam) slot_make_ram();
    slot_path(kind, n, path);
    snprintf(new_path, sizeof(new_path), "%s.new", path);
    errno = 0;
    FILE *f = fopen(new_path, "wb");
    bool ok = f && fputs(text, f) >= 0;
    if (f) ok = (fclose(f) == 0) && ok;
    ok = ok && rename(new_path, path) == 0;
    const MmResult result = ok ? kOk : errno ? errno : kError;
    if (!ok) (void) remove(new_path);
    free(text);
    ON_FAILURE_ERROR(result);
    ON_FAILURE_ERROR(flash_erase(slot_data_index(kind, n)));
}

/** SAVE n and OVERWRITE n: the program in memory. */
static void slot_save(const SlotKind *kind, const char *p, bool overwrite) {
    if (kind == &kFlash && CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    const int n = getint(p, 1, kind->count);
    if (*ProgMemory != T_NEWLINE) error_throw_ex(kError, "Nothing to save");
    if (!overwrite && slot_in_use(kind, n)) error_throw_ex(kError, "Already programmed");
    char *text = program_add_text(NULL);
    if (!text) ON_FAILURE_ERROR(kOutOfMemory);
    slot_write(kind, n, text);
}

/** The path of a slot that holds a program, or an error. */
static void slot_program(const SlotKind *kind, int n, char *path) {
    slot_path(kind, n, path);
    if (!path_exists(path)) error_throw_ex(kError, "$ slot empty", kind->name);
}

/** The slot of this kind the running program is from, or 0. */
static int slot_running_of(const SlotKind *kind) {
    for (int n = 1; n <= kind->count; n++) {
        char path[STRINGSIZE];
        slot_path(kind, n, path);
        if (*path && strcmp(path, CurrentFile) == 0) return n;
    }
    return 0;
}

/** MM.INFO(FLASH): the number of the slot the program runs from, 0 for none. */
int cmd_flash_running_slot(void) {
    const int n = slot_running_of(&kFlash);
    return n ? n : slot_running_of(&kRam);
}

/** RUN n and CHAIN n; 0 is the program that was in memory before one from a slot. */
static void slot_run(const SlotKind *kind, const char *p, bool chain) {
    if (chain && !CurrentLinePtr) error_throw_ex(kError, "Invalid at command prompt");
    const int n = getint(p, 0, kind->count);
    char path[STRINGSIZE];
    if (cmd_flash_running_slot() == 0) strcpy(slot_home, CurrentFile);
    if (n > 0) slot_program(kind, n, path);
    else strcpy(path, slot_home);
    if (!*path) error_throw_ex(kError, "$ slot empty", kind->name);
    cmd_run_slot(path, chain);
}

/** LOAD n: a copy of the slot becomes the program in memory, so that EDIT leaves the slot as it is. */
static void slot_load(const SlotKind *kind, const char *p) {
    if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    char path[STRINGSIZE], copy[STRINGSIZE];
    slot_program(kind, getint(p, 1, kind->count), path);
    ON_FAILURE_ERROR(file_get_config_dir(copy, sizeof(copy)));
    if (!path_exists(copy)) ON_FAILURE_ERROR(path_mkdir(copy));
    ON_FAILURE_ERROR(cstring_cat(copy, "/program.bas", sizeof(copy)));
    char *text = program_read_text(path);
    if (!text) ON_FAILURE_ERROR(kOutOfMemory);
    errno = 0;
    FILE *f = fopen(copy, "wb");
    bool ok = f && fputs(text, f) >= 0;
    if (f) ok = (fclose(f) == 0) && ok;
    free(text);
    if (!ok) ON_FAILURE_ERROR(errno ? errno : kError);
    ON_FAILURE_ERROR(program_load_file(copy));
}

/** LIST [#n,] [n [, ALL]] */
static void slot_list(const SlotKind *kind, const char *p) {
    int fnbr = 0;
    p = list_redirect(p, &fnbr);
    getargs(&p, 3, DELIM_COMMA);
    char path[STRINGSIZE];
    if (argc == 0) {
        list_redirect_begin(fnbr);
        for (int n = 1; n <= kind->count; n++) {
            char line[STRINGSIZE * 2];
            slot_path(kind, n, path);
            char *text = path_exists(path) ? program_read_text(path) : NULL;
            const char *prefix = kind == &kFlash ? "" : "RAM ";
            if (text) {
                text[strcspn(text, "\r\n")] = '\0';
                snprintf(line, sizeof(line), " %sSlot %d in use: \"%s\"\r\n", prefix, n, text);
            } else if (slot_in_use(kind, n)) {
                const unsigned index = slot_data_index(kind, n);
                int width = 0, height = 0;
                if (FAILED(flash_get_image(index, &width, &height, NULL))) {
                    snprintf(line, sizeof(line), " %sSlot %d in use: %d bytes of data\r\n", prefix, n,
                             flash_data_size(index));
                } else {
                    snprintf(line, sizeof(line), " %sSlot %d in use: image %d x %d\r\n", prefix, n,
                             width, height);
                }
            } else {
                snprintf(line, sizeof(line), " %sSlot %d available\r\n", prefix, n);
            }
            free(text);
            display_puts(line);
        }
    } else {
        const int n = getint(argv[0], 1, kind->count);
        const bool all = argc == 3 && checkstring(argv[2], "ALL");
        if (argc != 1 && !all) ERROR_SYNTAX;
        if (fnbr && !all) error_throw_ex(kError, "ALL needed with #n");
        if (CurrentLinePtr && !all) ERROR_INVALID_IN_PROGRAM;
        slot_path(kind, n, path);
        char *text = path_exists(path) ? program_read_text(path) : NULL;
        if (text) {
            char *copy = (char *) GetTempMemory(strlen(text) + 1);  // a break in the list must not lose it
            strcpy(copy, text);
            free(text);
            list_redirect_begin(fnbr);
            int list_count = 1;
            for (char *line = copy, *end; (end = strchr(line, '\n')); line = end + 1) {
                *(end > line && end[-1] == '\r' ? end - 1 : end) = '\0';
                display_puts(line);
                ListNewLine(&list_count, all);
            }
        }
    }
    list_redirect_end();
}

/** RAM FILE LOAD n, file$ [, O[VERWRITE]] */
static void slot_file_load(const SlotKind *kind, const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) ERROR_SYNTAX;
    const int n = getint(argv[0], 1, kind->count);
    const bool overwrite = argc == 5 && (checkstring(argv[4], "O") || checkstring(argv[4], "OVERWRITE"));
    if (argc == 5 && !overwrite) ERROR_SYNTAX;
    if (slot_running_of(kind) == n) error_throw_ex(kError, "$ slot % holds the running program", kind->name, n);
    if (!overwrite && slot_in_use(kind, n)) error_throw_ex(kError, "Already programmed");
    char filename[STRINGSIZE], path[STRINGSIZE], parent[STRINGSIZE];
    ON_FAILURE_ERROR(parse_filename(argv[2], filename, sizeof(filename)));
    if (!path_exists(filename) && !strrchr(filename, '.')) {
        ON_FAILURE_ERROR(cstring_cat(filename, ".bas", sizeof(filename)));
    }
    if (!path_exists(filename)) ON_FAILURE_ERROR(kFileNotFound);
    ON_FAILURE_ERROR(path_get_canonical(filename, path, sizeof(path)));
    ON_FAILURE_ERROR(path_get_parent(path, parent, sizeof(parent)));
    char *text = program_read_text(path);
    // The slot is in another directory: an #INCLUDE file is named from the root.
    size_t extra = 1;
    for (const char *q = text; q && (q = strchr(q, '#')); q++) extra += strlen(parent) + 1;
    char *out = text ? (char *) malloc(strlen(text) + extra) : NULL;
    if (!out) {
        free(text);
        ON_FAILURE_ERROR(kOutOfMemory);
    }
    char *o = out;
    for (const char *line = text; *line; ) {
        const char *end = strchr(line, '\n') + 1;
        const char *q = line;
        skipspace(q);
        const char *name = strncasecmp(q, "#INCLUDE", 8) == 0 ? strchr(q, '"') : NULL;
        if (name && name < end && name[1] != '/' && name[1] != '~') {
            name++;
            memcpy(o, line, (size_t) (name - line));
            o += name - line;
            o += sprintf(o, "%s/", parent);
            line = name;
        }
        memcpy(o, line, (size_t) (end - line));
        o += end - line;
        line = end;
    }
    *o = '\0';
    free(text);
    slot_write(kind, n, out);
}

/** What FLASH and RAM have in common; false if it is something else. */
static bool slot_command(const SlotKind *kind) {
    const char *p;
    if ((p = checkstring(cmdline, "ERASE ALL"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        if (kind == &kFlash && CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
        for (int n = 1; n <= kind->count; n++) slot_erase(kind, n);
    } else if ((p = checkstring(cmdline, "ERASE"))) {
        slot_erase(kind, getint(p, 1, kind->count));
    } else if ((p = checkstring(cmdline, "OVERWRITE"))) {
        slot_save(kind, p, true);
    } else if ((p = checkstring(cmdline, "SAVE"))) {
        slot_save(kind, p, false);
    } else if ((p = checkstring(cmdline, "LIST"))) {
        slot_list(kind, p);
    } else if ((p = checkstring(cmdline, "LOAD"))) {
        slot_load(kind, p);
    } else if ((p = checkstring(cmdline, "CHAIN"))) {
        slot_run(kind, p, true);
    } else if ((p = checkstring(cmdline, "RUN"))) {
        slot_run(kind, p, false);
    } else {
        return false;
    }
    return true;
}

void cmd_ram(void) {
    const char *p;
    if ((p = checkstring(cmdline, "FILE LOAD"))) slot_file_load(&kRam, p);
    else if (!slot_command(&kRam)) ERROR_SYNTAX;
}

/**
 * FLASH DISK LOAD n, file$ [, O[VERWRITE]]: the bytes of a file.
 * FLASH LOAD IMAGE n, file$ [, O[VERWRITE]]: a BMP file in the PicoMite's 16 colours, which
 * BLIT FLASH draws.
 */
static MmResult cmd_flash_load(const char *p, bool image) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) return kArgumentCount;

    const unsigned index = getint(argv[0], 1, FLASH_NUM_IMAGE_SLOTS) - 1;
    int n = index + 1;
    const SlotKind *kind = slot_of_image(&n);

    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[2], filename, STRINGSIZE));

    const bool overwrite = argc == 5;
    if (overwrite && !checkstring(argv[4], "O") && !checkstring(argv[4], "OVERWRITE")) return kSyntax;
    if (!overwrite && slot_in_use(kind, n)) return mmresult_ex(kError, "Already programmed");
    if (slot_running_of(kind) == n) {
        error_throw_ex(kError, "$ slot % holds the running program", kind->name, n);
    }

    if (image) {
        uint8_t *data = NULL;
        size_t size = 0;
        ON_FAILURE_RETURN(image_load_rgb121(filename, FLASH_SLOT_SIZE, &data, &size));
        const MmResult result = flash_store(index, data, size);
        free(data);
        ON_FAILURE_RETURN(result);
    } else {
        ON_FAILURE_RETURN(flash_disk_load(index, filename, overwrite));
    }
    char path[STRINGSIZE];
    slot_path(kind, n, path);
    if (*path) (void) remove(path);  // the program that was in the slot

    if (image && !CurrentLinePtr) {
        int width = 0, height = 0;
        ON_FAILURE_RETURN(flash_get_image(index, &width, &height, NULL));
        char s[STRINGSIZE * 2];
        snprintf(s, sizeof(s), "Saving %s to %s slot %d\r\nImage is %d by %d RGB121 pixels\r\n",
                 filename, kind == &kFlash ? "flash" : "RAM", n, width, height);
        display_puts(s);
    }
    return kOk;
}

/**
 * FLASH MODBUFF LOAD file$: on a PicoMite writes a MOD file to the flash memory that PLAY MODFILE plays from.
 * PLAY MODFILE reads the file here, so this only says whether it is there.
 */
static MmResult cmd_flash_modbuff_load(const char *p) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) return kArgumentCount;
    char *filename = GetTempStrMemory();
    ON_FAILURE_RETURN(parse_filename(argv[0], filename, STRINGSIZE));
    const int fnbr = streamio_find_free();
    ON_FAILURE_RETURN(streamio_open(filename, "rb", fnbr));
    return streamio_close(fnbr);
}

void cmd_flash(void) {
    // FLASH UF2 writes firmware to a Pico on the PicoMite's USB drive.
    if (checkstring(cmdline, "UF2")) ERROR_NOT_SUPPORTED_ON_PLATFORM;

    const char *p;
    if ((p = checkstring(cmdline, "MODBUFF LOAD"))) {
        ON_FAILURE_ERROR(cmd_flash_modbuff_load(p));
    } else if ((p = checkstring(cmdline, "DISK LOAD"))) {
        ON_FAILURE_ERROR(cmd_flash_load(p, false));
    } else if ((p = checkstring(cmdline, "LOAD IMAGE"))) {
        ON_FAILURE_ERROR(cmd_flash_load(p, true));
    } else if (!slot_command(&kFlash)) {
        ERROR_UNKNOWN_SUBCOMMAND("FLASH");
    }
}
