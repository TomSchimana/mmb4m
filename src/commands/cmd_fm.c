/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_fm.c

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

// FM, the two panel file manager of PicoMite's docs/FM_User_Manual.md, written
// for a file system with paths: there are no drives A:, B: and C: here.
//
// All its memory is from malloc() and its file operations are the plain POSIX
// ones, which report a failure instead of leaving by longjmp(): a failure ends
// up on the status line.

// For FNM_CASEFOLD of glibc.
#if !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "cmd_fm.h"
#include "../common/audio.h"
#include "../common/display.h"
#include "../common/editor.h"
#include "../common/error.h"
#include "../common/gif.h"
#include "../common/graphics.h"
#include "../common/image.h"
#include "../common/keybuf.h"
#include "../common/keycodes.h"
#include "../common/mmb4l.h"
#include "../common/options.h"
#include "../common/program.h"
#include "../common/utility.h"
#include "../core/MMBasic.h"

#define FM_MIN_WIDTH   50
#define FM_MIN_HEIGHT  8
#define FM_STATUS_SZ   256

extern char cmd_run_args[STRINGSIZE];

typedef enum { kSortName = 0, kSortTime, kSortType } FmSort;

typedef struct {
    char *name;
    bool is_dir;
    bool marked;
    off_t size;
    time_t mtime;
} FmEntry;

typedef struct {
    char path[PATH_MAX];
    char filter[64];
    FmSort sort;
    FmEntry *items;
    int count;
    int selected;
    int top;
} FmPanel;

typedef struct {
    FmPanel panels[2];
    int active;
    int width;
    int height;
    char status[FM_STATUS_SZ];
} Fm;

/** Kept from one FM to the next, as on the PicoMite. */
static Fm fm;
static bool fm_has_context = false;

static bool fm_return = false;
static char fm_error[FM_STATUS_SZ] = "";

bool fm_return_pending(void) {
    return fm_return;
}

bool fm_take_return(void) {
    const bool result = fm_return;
    fm_return = false;
    return result;
}

void fm_program_error(const char *message) {
    if (fm_return) snprintf(fm_error, sizeof(fm_error), "%s", message);
}

void fm_cancel_return(void) {
    fm_return = false;
    fm_error[0] = '\0';
}

static void fm_status(const char *format, ...) __attribute__((format(printf, 1, 2)));

static void fm_status(const char *format, ...) {
    va_list args;
    va_start(args, format);
    (void) vsnprintf(fm.status, sizeof(fm.status), format, args);
    va_end(args);
}

static bool fm_join(char *out, const char *dir, const char *name) {
    const char *slash = dir[0] && dir[strlen(dir) - 1] == '/' ? "" : "/";
    if (snprintf(out, PATH_MAX, "%s%s%s", dir, slash, name) >= PATH_MAX) {
        errno = ENAMETOOLONG;
        return false;
    }
    return true;
}

static const char *fm_extension(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && dot != name ? dot : "";
}

static bool fm_has_extension(const char *name, const char *const *list) {
    for (; *list; ++list) {
        if (strcasecmp(fm_extension(name), *list) == 0) return true;
    }
    return false;
}

// ---- The panels ------------------------------------------------------------

static void fm_free_items(FmPanel *panel) {
    for (int i = 0; i < panel->count; ++i) free(panel->items[i].name);
    free(panel->items);
    panel->items = NULL;
    panel->count = 0;
}

static FmSort fm_compare_sort;

/** ".." first, then the folders, then the files. */
static int fm_compare(const void *a, const void *b) {
    const FmEntry *x = a, *y = b;
    const bool x_up = strcmp(x->name, "..") == 0, y_up = strcmp(y->name, "..") == 0;
    if (x_up || y_up) return (int) y_up - (int) x_up;
    if (x->is_dir != y->is_dir) return (int) y->is_dir - (int) x->is_dir;
    if (fm_compare_sort == kSortTime && x->mtime != y->mtime) return x->mtime < y->mtime ? 1 : -1;
    if (fm_compare_sort == kSortType) {
        const int result = strcasecmp(fm_extension(x->name), fm_extension(y->name));
        if (result) return result;
    }
    const int result = strcasecmp(x->name, y->name);
    return result ? result : strcmp(x->name, y->name);
}

static bool fm_append(FmPanel *panel, int *capacity, const char *name, const struct stat *st) {
    if (panel->count == *capacity) {
        const int wanted = *capacity ? *capacity * 2 : 64;
        FmEntry *items = realloc(panel->items, (size_t) wanted * sizeof(FmEntry));
        if (!items) return false;
        panel->items = items;
        *capacity = wanted;
    }
    FmEntry *entry = panel->items + panel->count;
    entry->name = strdup(name);
    if (!entry->name) return false;
    entry->is_dir = S_ISDIR(st->st_mode);
    entry->marked = false;
    entry->size = st->st_size;
    entry->mtime = st->st_mtime;
    panel->count++;
    return true;
}

static int fm_find(const FmPanel *panel, const char *name) {
    for (int i = 0; i < panel->count; ++i) {
        if (strcmp(panel->items[i].name, name) == 0) return i;
    }
    return -1;
}

/**
 * Reads the folder of a panel again. The selection stays on the same name, and
 * marks stay with their names.
 */
static void fm_read(FmPanel *panel) {
    // A folder that has gone: the nearest one above it that is still there.
    DIR *dir;
    bool gone = false;
    while (!(dir = opendir(panel->path))) {
        gone = true;
        char *slash = strrchr(panel->path, '/');
        if (!slash || slash == panel->path) {
            strcpy(panel->path, "/");
            dir = opendir("/");
            break;
        }
        *slash = '\0';
    }

    // Marks and the selection belong to the names of the folder that was listed.
    if (gone) {
        fm_free_items(panel);
        panel->selected = panel->top = 0;
    }
    FmPanel old = *panel;
    panel->items = NULL;
    panel->count = 0;
    int capacity = 0;
    struct stat st = { 0 };
    st.st_mode = S_IFDIR;
    if (strcmp(panel->path, "/") != 0) (void) fm_append(panel, &capacity, "..", &st);

    struct dirent *entry;
    while (dir && (entry = readdir(dir))) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        char path[PATH_MAX];
        if (!fm_join(path, panel->path, entry->d_name)) continue;
        // A link shows as what it points to; a link to nowhere as a file.
        if (stat(path, &st) != 0 && lstat(path, &st) != 0) continue;
        if (!S_ISDIR(st.st_mode) && fnmatch(panel->filter, entry->d_name, FNM_CASEFOLD) != 0) {
            continue;
        }
        if (!fm_append(panel, &capacity, entry->d_name, &st)) {
            fm_status("Not enough memory to list the whole folder");
            break;
        }
    }
    if (dir) closedir(dir);

    fm_compare_sort = panel->sort;
    if (panel->count) qsort(panel->items, (size_t) panel->count, sizeof(FmEntry), fm_compare);

    for (int i = 0; i < old.count; ++i) {
        if (!old.items[i].marked) continue;
        const int j = fm_find(panel, old.items[i].name);
        if (j >= 0) panel->items[j].marked = true;
    }
    if (old.selected < old.count) {
        const int j = fm_find(panel, old.items[old.selected].name);
        if (j >= 0) panel->selected = j;
    }
    if (panel->selected >= panel->count) panel->selected = panel->count - 1;
    if (panel->selected < 0) panel->selected = 0;
    fm_free_items(&old);
}

/** Puts a panel into another folder. */
static bool fm_go(FmPanel *panel, const char *path) {
    char full[PATH_MAX];
    struct stat st;
    if (!realpath(path, full) || stat(full, &st) != 0 || !S_ISDIR(st.st_mode)) {
        fm_status("No such folder: %s", path);
        return false;
    }
    DIR *dir = opendir(full);
    if (!dir) {
        fm_status("%s: %s", full, strerror(errno));
        return false;
    }
    closedir(dir);
    fm_free_items(panel);
    strcpy(panel->path, full);
    panel->selected = panel->top = 0;
    fm_read(panel);
    return true;
}

static void fm_go_up(FmPanel *panel) {
    char from[PATH_MAX], up[PATH_MAX];
    strcpy(from, panel->path);
    strcpy(up, panel->path);
    char *slash = strrchr(up, '/');
    if (!slash || !slash[1]) return;
    const char *name = strrchr(from, '/') + 1;
    if (slash == up) slash++;
    *slash = '\0';
    if (!fm_go(panel, up)) return;
    const int i = fm_find(panel, name);
    if (i >= 0) panel->selected = i;
}

static FmEntry *fm_current(FmPanel *panel) {
    return panel->selected < panel->count ? panel->items + panel->selected : NULL;
}

static int fm_marked(const FmPanel *panel) {
    int n = 0;
    for (int i = 0; i < panel->count; ++i) n += panel->items[i].marked;
    return n;
}

// ---- The screen ------------------------------------------------------------

/**
 * Writes text into a field of 'width' columns, cut or filled with spaces. A
 * UTF-8 character takes one column.
 */
static void fm_put_field(const char *text, int width) {
    char buf[STRINGSIZE * 4];
    size_t n = 0;
    int columns = 0;
    for (const char *p = text; *p && n < sizeof(buf) - 8; ++p) {
        const unsigned char c = (unsigned char) *p;
        const bool continuation = (c & 0xC0) == 0x80;
        if (!continuation) {
            if (columns == width) break;
            columns++;
        }
        buf[n++] = c < ' ' || c == 0x7f ? '?' : *p;
    }
    while (columns < width && n < sizeof(buf) - 1) {
        buf[n++] = ' ';
        columns++;
    }
    buf[n] = '\0';
    (void) display_puts(buf);
}

static void fm_at(int x, int y) {
    (void) display_set_cursor_pos(false, x, y);
}

static void fm_line(int y, const char *text, bool inverse) {
    fm_at(0, y);
    (void) display_inverse(inverse);
    // Not the last column: in the bottom line it would scroll the screen.
    fm_put_field(text, fm.width - 1);
    (void) display_inverse(false);
}

static int fm_rows(void) {
    return fm.height - 3;
}

static void fm_scroll_to_selection(FmPanel *panel) {
    const int rows = fm_rows();
    if (panel->selected < panel->top) panel->top = panel->selected;
    if (panel->selected >= panel->top + rows) panel->top = panel->selected - rows + 1;
    if (panel->top > panel->count - rows) panel->top = panel->count - rows;
    if (panel->top < 0) panel->top = 0;
}

static void fm_format_entry(const FmEntry *entry, int width, char *out, size_t out_sz) {
    char size[24] = "";
    if (entry->is_dir) {
        strcpy(size, "<DIR>");
    } else if (entry->size < 100000) {
        snprintf(size, sizeof(size), "%lld", (long long) entry->size);
    } else if (entry->size < 100000LL * 1024) {
        snprintf(size, sizeof(size), "%lldK", (long long) (entry->size / 1024));
    } else {
        snprintf(size, sizeof(size), "%lldM", (long long) (entry->size / (1024 * 1024)));
    }

    char date[16] = "";
    const bool up = strcmp(entry->name, "..") == 0;
    if (up) size[0] = '\0';
    struct tm tm;
    if (!up && width >= 36 && localtime_r(&entry->mtime, &tm)) {
        strftime(date, sizeof(date), " %d/%m/%y", &tm);
    }

    // Marker, name, a space, the size and the date.
    const int name_width = width - 1 - 1 - 6 - (width >= 36 ? 9 : 0);
    char name[STRINGSIZE * 2];
    size_t n = 0;
    int columns = 0;
    for (const char *p = entry->name; *p && n < sizeof(name) - 8; ++p) {
        if (((unsigned char) *p & 0xC0) != 0x80) {
            if (columns == name_width) break;
            columns++;
        }
        name[n++] = *p;
    }
    while (columns++ < name_width && n < sizeof(name) - 1) name[n++] = ' ';
    name[n] = '\0';
    snprintf(out, out_sz, "%c%s %6s%s", entry->marked ? '*' : ' ', name, size, date);
}

static void fm_draw_panel(int index) {
    FmPanel *panel = &fm.panels[index];
    const bool active = index == fm.active;
    const int left_width = (fm.width - 1) / 2;
    const int x = index == 0 ? 0 : left_width + 1;
    const int width = index == 0 ? left_width : fm.width - left_width - 2;
    fm_scroll_to_selection(panel);

    // The header: the end of the path matters most.
    char header[PATH_MAX + 80];
    const char *path = panel->path;
    const int room = width - (strcmp(panel->filter, "*") ? (int) strlen(panel->filter) + 3 : 0) - 1;
    const int length = (int) strlen(path);
    const bool cut = length > room && room > 2;
    if (cut) {
        path += length - room + 2;
        while (((unsigned char) *path & 0xC0) == 0x80) path++;
    }
    snprintf(header, sizeof(header), " %s%.*s%s%s%s", cut ? ".." : "", PATH_MAX - 1, path,
             strcmp(panel->filter, "*") ? " [" : "",
             strcmp(panel->filter, "*") ? panel->filter : "",
             strcmp(panel->filter, "*") ? "]" : "");
    fm_at(x, 0);
    (void) display_inverse(active);
    fm_put_field(header, width);
    (void) display_inverse(false);

    for (int row = 0; row < fm_rows(); ++row) {
        const int i = panel->top + row;
        char line[STRINGSIZE * 3] = "";
        if (i < panel->count) fm_format_entry(panel->items + i, width, line, sizeof(line));
        fm_at(x, row + 1);
        (void) display_inverse(active && i == panel->selected && i < panel->count);
        fm_put_field(line, width);
        (void) display_inverse(false);
    }
}

static void fm_draw_status(const char *text) {
    fm_line(fm.height - 2, text, false);
}

static void fm_draw(void) {
    fm_draw_panel(0);
    fm_draw_panel(1);
    const int left_width = (fm.width - 1) / 2;
    for (int row = 0; row < fm_rows() + 1; ++row) {
        fm_at(left_width, row);
        (void) display_puts("|");
    }
    fm_draw_status(fm.status);
    fm_line(fm.height - 1,
            "F1 Help F3 List F4 Edit F5 Copy F9 Filter F11 MkDir DEL Del ESC Exit", true);
    (void) display_flush();
}

static void fm_measure(void) {
    int width = -1, height = -1;
    if (SUCCEEDED(display_get_size(false, &width, &height)) && width > 0 && height > 0) {
        fm.width = width;
        fm.height = height;
    }
}

static void fm_clear(void) {
    (void) display_cls();
    (void) display_set_cursor_pos(false, 0, 0);
}

// ---- Keys and questions ----------------------------------------------------

static int fm_key(void) {
    int ch;
    do {
        perform_background_tasks();
        ch = keybuf_get();
    } while (ch == -1);
    return ch;
}

/** Asks for a line on the status line. ESC gives up. */
static bool fm_ask(const char *question, char *out, size_t out_sz) {
    size_t n = strlen(out);
    for (;;) {
        char line[PATH_MAX + 80];
        const size_t room = fm.width > (int) strlen(question) + 4
                ? (size_t) fm.width - strlen(question) - 4 : 1;
        snprintf(line, sizeof(line), "%.70s %.*s_", question, PATH_MAX - 1, out + (n > room ? n - room : 0));
        fm_draw_status(line);
        (void) display_flush();
        const int ch = fm_key();
        if (ch == ESC) return false;
        if (ch == ENTER || ch == '\r') return n > 0;
        if (ch == BKSP) {
            while (n && ((unsigned char) out[--n] & 0xC0) == 0x80) { }
        } else if (ch >= ' ' && ch != DEL && n < out_sz - 1
                && (ch < 0x80 || (ch & 0xC0) == 0x80 || ch >= 0xC2)) {
            out[n++] = (char) ch;
        }
        out[n] = '\0';
    }
}

static bool fm_confirm(const char *format, ...) __attribute__((format(printf, 1, 2)));

static bool fm_confirm(const char *format, ...) {
    char question[FM_STATUS_SZ];
    va_list args;
    va_start(args, format);
    (void) vsnprintf(question, sizeof(question), format, args);
    va_end(args);
    strncat(question, " (Y/N)", sizeof(question) - strlen(question) - 1);
    fm_draw_status(question);
    (void) display_flush();
    const int ch = fm_key();
    return ch == 'y' || ch == 'Y';
}

/** A name for a new file or folder: a name, not a path. */
static bool fm_ask_name(const char *question, char *name, size_t name_sz) {
    if (!fm_ask(question, name, name_sz)) return false;
    if (strchr(name, '/') || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        fm_status("A name, not a path: %s", name);
        return false;
    }
    return true;
}

static bool fm_exists(const char *path) {
    struct stat st;
    return lstat(path, &st) == 0;
}

// ---- File operations -------------------------------------------------------

/** Deletes a file, a link or a folder with all it holds. A link is not followed. */
static bool fm_remove_tree(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return false;
    if (!S_ISDIR(st.st_mode)) return unlink(path) == 0;
    DIR *dir = opendir(path);
    if (!dir) return false;
    bool ok = true;
    struct dirent *entry;
    while (ok && (entry = readdir(dir))) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        char child[PATH_MAX];
        ok = fm_join(child, path, entry->d_name) && fm_remove_tree(child);
    }
    const int error = errno;
    closedir(dir);
    errno = error;
    return ok && rmdir(path) == 0;
}

static bool fm_copy_file(const char *from, const char *to, mode_t mode) {
    FILE *in = fopen(from, "rb");
    if (!in) return false;
    FILE *out = fopen(to, "wb");
    if (!out) {
        const int error = errno;
        fclose(in);
        errno = error;
        return false;
    }
    char buf[16384];
    size_t n;
    bool ok = true;
    while (ok && (n = fread(buf, 1, sizeof(buf), in)) > 0) ok = fwrite(buf, 1, n, out) == n;
    if (ferror(in)) ok = false;
    int error = errno;
    fclose(in);
    if (fclose(out) != 0 && ok) {
        ok = false;
        error = errno;
    }
    if (ok) (void) chmod(to, mode & 0777);
    errno = error;
    return ok;
}

static bool fm_replace_all;  // "All" was pressed. Both are cleared as a command starts.
static int fm_skipped;       // the files left as they are

/** A file that is there is only replaced after a yes: 1 replace it, 0 leave it, -1 stop. */
// fixed in PicoMite 75fd2f5
static int fm_may_replace(const char *path) {
    if (fm_replace_all) return 1;
    char question[FM_STATUS_SZ];
    const char *slash = strrchr(path, '/');
    snprintf(question, sizeof(question), "Overwrite %.200s? (Y/N/All/Esc)", slash ? slash + 1 : path);
    fm_draw_status(question);
    (void) display_flush();
    for (;;) {
        switch (fm_key()) {
            case 'a': case 'A': fm_replace_all = true; return 1;
            case 'y': case 'Y': return 1;
            case 'n': case 'N': fm_skipped++; return 0;
            case ESC: return -1;
        }
    }
}

/**
 * Copies a file, a link or a folder with all it holds, over what is there. A
 * link stays a link; a device or a pipe is refused, as reading it may not end.
 */
static bool fm_copy_tree(const char *from, const char *to) {
    struct stat st, dst;
    if (lstat(from, &st) != 0) return false;
    const bool there = lstat(to, &dst) == 0;
    // Onto itself, under any name: opening it for writing would empty it.
    if (there && st.st_dev == dst.st_dev && st.st_ino == dst.st_ino) {
        errno = EEXIST;
        return false;
    }
    if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        const ssize_t n = readlink(from, target, sizeof(target) - 1);
        if (n < 0) return false;
        target[n] = '\0';
        // Onto the file it points to: the link would replace it and point to itself.
        struct stat pointed;
        if (there && stat(from, &pointed) == 0
                && pointed.st_dev == dst.st_dev && pointed.st_ino == dst.st_ino) {
            errno = EEXIST;
            return false;
        }
        if (!there) return symlink(target, to) == 0;
        if (!S_ISDIR(dst.st_mode)) {
            const int may = fm_may_replace(to);
            if (may <= 0) {
                errno = ECANCELED;
                return may == 0;
            }
        }
        // Made beside it first: a file system without links keeps what is there.
        char beside[PATH_MAX];
        if (snprintf(beside, sizeof(beside), "%s.fm~", to) >= (int) sizeof(beside)) {
            errno = ENAMETOOLONG;
            return false;
        }
        if (symlink(target, beside) != 0) return false;
        if (rename(beside, to) == 0) return true;
        const int error = errno;
        (void) unlink(beside);
        errno = error;
        return false;
    }
    if (S_ISREG(st.st_mode)) {
        // Opening a pipe for writing waits for a reader.
        if (there && !S_ISREG(dst.st_mode) && !S_ISLNK(dst.st_mode)) {
            errno = S_ISDIR(dst.st_mode) ? EISDIR : EINVAL;
            return false;
        }
        if (there) {
            const int may = fm_may_replace(to);
            if (may <= 0) {
                errno = ECANCELED;
                return may == 0;
            }
        }
        // A link at the destination is replaced, not written through.
        if (there && S_ISLNK(dst.st_mode) && unlink(to) != 0) return false;
        return fm_copy_file(from, to, st.st_mode);
    }
    if (!S_ISDIR(st.st_mode)) {
        errno = EINVAL;
        return false;
    }
    // A link to a folder is not merged into: it may lead back into the source.
    if (there && !S_ISDIR(dst.st_mode)) {
        errno = ENOTDIR;
        return false;
    }
    if (mkdir(to, (st.st_mode & 0777) | 0700) != 0 && errno != EEXIST) return false;
    DIR *dir = opendir(from);
    if (!dir) return false;
    bool ok = true;
    struct dirent *entry;
    while (ok && (entry = readdir(dir))) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        char child_from[PATH_MAX], child_to[PATH_MAX];
        ok = fm_join(child_from, from, entry->d_name) && fm_join(child_to, to, entry->d_name)
                && fm_copy_tree(child_from, child_to);
    }
    const int error = errno;
    closedir(dir);
    errno = error;
    return ok;
}

/** Is 'dir' the folder 'source' or inside it? A copy there would not end. */
static bool fm_is_inside(const char *dir, const char *source) {
    struct stat st, wanted;
    if (lstat(source, &wanted) != 0 || !S_ISDIR(wanted.st_mode)) return false;
    char path[PATH_MAX];
    if (!realpath(dir, path)) return false;
    for (;;) {
        if (stat(path, &st) == 0 && st.st_dev == wanted.st_dev && st.st_ino == wanted.st_ino) {
            return true;
        }
        char *slash = strrchr(path, '/');
        if (!slash || !slash[1]) return false;
        if (slash == path) slash++;
        *slash = '\0';
    }
}

typedef enum { kOpCopy, kOpMove, kOpDelete, kOpDeleteTree } FmOp;

/** Copies, moves or deletes the marked entries, or else the selected one. */
static void fm_operate(FmOp op) {
    FmPanel *panel = &fm.panels[fm.active];
    const FmPanel *other = &fm.panels[1 - fm.active];
    const int marked = fm_marked(panel);
    FmEntry *current = fm_current(panel);
    if (!marked && (!current || strcmp(current->name, "..") == 0)) return;

    char what[STRINGSIZE];
    if (marked) {
        snprintf(what, sizeof(what), "%d marked item%s", marked, marked == 1 ? "" : "s");
    } else {
        snprintf(what, sizeof(what), "%.200s", current->name);
    }
    if (op == kOpDelete && !fm_confirm("Delete %s?", what)) {
        fm_status("Nothing deleted");
        return;
    }
    if (op == kOpDeleteTree
            && !(fm_confirm("Delete %s and everything in it?", what)
                    && fm_confirm("Are you sure? This cannot be undone."))) {
        fm_status("Nothing deleted");
        return;
    }

    int done = 0;
    fm_replace_all = false;
    fm_skipped = 0;
    for (int i = 0; i < panel->count; ++i) {
        FmEntry *entry = panel->items + i;
        if (marked ? !entry->marked : entry != current) continue;
        char from[PATH_MAX], to[PATH_MAX];
        bool ok = fm_join(from, panel->path, entry->name);
        if (ok && (op == kOpCopy || op == kOpMove)) ok = fm_join(to, other->path, entry->name);

        fm_status("%s %s ...", op == kOpCopy ? "Copying" : op == kOpMove ? "Moving" : "Deleting",
                  entry->name);
        fm_draw_status(fm.status);
        (void) display_flush();

        if (ok && (op == kOpCopy || op == kOpMove) && fm_is_inside(other->path, from)) {
            fm_status("%s: a folder cannot go into itself", entry->name);
            break;
        }

        if (!ok) {
            // The path is too long.
        } else if (op == kOpCopy) {
            ok = fm_copy_tree(from, to);
            if (!ok && errno == EEXIST) {
                fm_status("%s: source and destination are the same", entry->name);
                break;
            }
        } else if (op == kOpMove) {
            if (fm_exists(to)) {
                fm_status("%s is there already", entry->name);
                break;
            }
            ok = rename(from, to) == 0;
            if (!ok && errno == EXDEV) {
                // To another file system: a file is copied, then deleted here.
                struct stat st;
                if (lstat(from, &st) == 0 && S_ISDIR(st.st_mode)) {
                    fm_status("A folder cannot move to another file system: copy it, then delete");
                    break;
                }
                ok = fm_copy_tree(from, to) && unlink(from) == 0;
            }
        } else if (op == kOpDelete) {
            ok = remove(from) == 0;
        } else {
            ok = fm_remove_tree(from);
        }

        if (!ok) {
            if (errno == ECANCELED) fm_status("Stopped at %s", entry->name);
            else fm_status("%s: %s", entry->name, strerror(errno));
            break;
        }
        done++;
        entry->marked = false;
        if (i == panel->count - 1 || done == (marked ? marked : 1)) {
            char skipped[40] = "";
            if (fm_skipped) {
                snprintf(skipped, sizeof(skipped), ", %d file%s skipped", fm_skipped, fm_skipped == 1 ? "" : "s");
            }
            fm_status("%s %s%s", op == kOpCopy ? "Copied" : op == kOpMove ? "Moved" : "Deleted",
                      what, skipped);
        }
    }
    fm_read(&fm.panels[0]);
    fm_read(&fm.panels[1]);
}

/** R and D: the selected entry under a new name in the same folder. */
static void fm_rename_or_duplicate(bool duplicate) {
    FmPanel *panel = &fm.panels[fm.active];
    FmEntry *entry = fm_current(panel);
    if (!entry || strcmp(entry->name, "..") == 0) return;
    char name[256];
    snprintf(name, sizeof(name), "%s", entry->name);
    if (!fm_ask_name(duplicate ? "Duplicate as:" : "Rename to:", name, sizeof(name))) return;
    char from[PATH_MAX], to[PATH_MAX];
    if (!fm_join(from, panel->path, entry->name) || !fm_join(to, panel->path, name)) {
        fm_status("%s: %s", name, strerror(errno));
        return;
    }
    // On a Mac a name that differs only in case is the same file.
    struct stat a, b;
    const bool same = lstat(from, &a) == 0 && lstat(to, &b) == 0
            && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
    if (fm_exists(to) && !(same && !duplicate && strcmp(entry->name, name) != 0)) {
        fm_status("%s is there already", name);
        return;
    }
    const bool ok = duplicate ? fm_copy_tree(from, to) : rename(from, to) == 0;
    if (ok) {
        fm_status("%s %s", duplicate ? "Duplicated as" : "Renamed to", name);
    } else {
        fm_status("%s: %s", name, strerror(errno));
    }
    fm_read(&fm.panels[0]);
    fm_read(&fm.panels[1]);
    const int i = fm_find(panel, name);
    if (i >= 0) panel->selected = i;
}

/** K and N: a new folder, or a new empty file. Returns true with its path. */
static bool fm_create(bool folder, char *path) {
    FmPanel *panel = &fm.panels[fm.active];
    char name[256] = "";
    if (!fm_ask_name(folder ? "New folder:" : "New file:", name, sizeof(name))) return false;
    bool ok = fm_join(path, panel->path, name);
    if (ok && fm_exists(path)) {
        fm_status("%s is there already", name);
        return false;
    }
    if (ok && folder) ok = mkdir(path, 0777) == 0;
    if (ok && !folder) {
        FILE *f = fopen(path, "wx");
        ok = f && fclose(f) == 0;
    }
    if (!ok) {
        fm_status("%s: %s", name, strerror(errno));
        return false;
    }
    fm_status("Made %s", name);
    fm_read(&fm.panels[0]);
    fm_read(&fm.panels[1]);
    const int i = fm_find(panel, name);
    if (i >= 0) panel->selected = i;
    return true;
}

// ---- Viewing ---------------------------------------------------------------

/** F3: the file a page at a time. ESC or Ctrl-C goes back. */
static void fm_list(const char *path) {
    struct stat st;
    FILE *f = stat(path, &st) == 0 && S_ISREG(st.st_mode) ? fopen(path, "rb") : NULL;
    if (!f) {
        fm_status("Cannot list %s", path);
        return;
    }
    fm_clear();
    int row = 0, column = 0, ch;
    char line[STRINGSIZE * 4];
    size_t n = 0;
    while ((ch = fgetc(f)) != EOF) {
        if (ch == '\r') continue;
        const bool continuation = (ch & 0xC0) == 0x80;
        const bool full = !continuation && column >= fm.width - 1;
        if (ch == '\n' || full || n >= sizeof(line) - 16) {
            line[n] = '\0';
            (void) display_puts(line);
            (void) display_puts("\r\n");
            n = 0;
            column = 0;
            if (++row >= fm.height - 1) {
                (void) display_puts("PRESS ANY KEY ...");
                (void) display_flush();
                const int key = fm_key();
                if (key == ESC || key == 3) {
                    fclose(f);
                    return;
                }
                fm_clear();
                row = 0;
            }
            if (ch == '\n') continue;
        }
        if (ch == '\t') {
            do { line[n++] = ' '; } while (++column % 4);
        } else {
            line[n++] = (ch < ' ' || ch == 0x7f) ? '.' : (char) ch;
            column += !continuation;
        }
    }
    line[n] = '\0';
    (void) display_puts(line);
    (void) display_puts("\r\nEND OF FILE, PRESS ANY KEY ...");
    (void) display_flush();
    (void) fm_key();
    fclose(f);
}

static void fm_help(void) {
    static const char *const help[] = {
        "FM keys",
        "",
        "TAB, LEFT, RIGHT  other panel",
        "UP DOWN PGUP PGDN, HOME root, END last",
        "BACKSPACE  folder above      G  go to a path",
        "ENTER, F2  open or run       /  find by name",
        "F3 L  list      F4 E  edit   N  new file",
        "F5 Y  copy      M  move      D  duplicate",
        "R  rename       K F11  new folder",
        "DEL  delete     X  delete with its contents",
        "SPACE  mark     *  mark all  \\  clear marks",
        "F9 F  filter    F10 W  none  S  sort order",
        "F6 T  stop audio   F7 F8 (- +)  volume",
        "ESC  leave FM",
    };
    fm_clear();
    for (int i = 0; i < (int) (sizeof(help) / sizeof(help[0])) && i < fm.height - 1; ++i) {
        fm_line(i, help[i], false);
    }
    (void) display_flush();
    (void) fm_key();
}

static void fm_preview(const char *path) {
    if (!graphics_current || !(mmb_options.console & kScreen)) {
        fm_status("An image needs a graphics window");
        return;
    }
    char name[STRINGSIZE];
    if (snprintf(name, sizeof(name), "%s", path) >= (int) sizeof(name)) {
        fm_status("The path is too long");
        return;
    }
    (void) graphics_cls(graphics_current, 0);
    const char *extension = fm_extension(path);
    MmResult result;
    if (strcasecmp(extension, ".bmp") == 0) {
        result = image_load_bmp(graphics_current, name, 0, 0);
    } else if (strcasecmp(extension, ".png") == 0) {
        result = image_load_png(graphics_current, name, 0, 0, &(ImagePngOptions) { .cutoff = -1, .transparent = -1 });
    } else if (strcasecmp(extension, ".gif") == 0) {
        result = gif_load(graphics_current->id, name, 0, 0);  // plays until a key
    } else {
        result = image_load_jpg(graphics_current, name, 0, 0, (ImageDitherMode) -1, 0, 0, 1);
    }
    if (FAILED(result)) {
        fm_status("Cannot show the image: %s", mmresult_to_string(result));
        return;
    }
    (void) fm_key();
    gif_stop();
}

static void fm_play(const char *path) {
    const char *extension = fm_extension(path);
    MmResult result;
    (void) audio_stop();
    if (strcasecmp(extension, ".wav") == 0) {
        result = audio_play_wav(path, NULL);
    } else if (strcasecmp(extension, ".flac") == 0) {
        result = audio_play_flac(path, NULL);
    } else if (strcasecmp(extension, ".mp3") == 0) {
        result = audio_play_mp3(path, NULL);
    } else {
        result = audio_play_modfile(path, 44100, NULL);
    }
    if (SUCCEEDED(result)) {
        fm_status("Playing %s", strrchr(path, '/') + 1);
    } else {
        fm_status("Cannot play it: %s", mmresult_to_string(result));
    }
}

// ---- Leaving for the editor or a program ------------------------------------

/**
 * Loads a .bas file and runs it from the panel's folder, as F2 in the editor
 * does. The main loop runs FM again when the program has ended.
 */
static void fm_launch(const char *path) {
    char file[PATH_MAX];
    snprintf(file, sizeof(file), "%s", path);
    fm_clear();
    fm_return = true;  // before loading: a program that does not load comes back too
    if (strlen(file) >= STRINGSIZE) ON_FAILURE_ERROR(kFilenameTooLong);
    ON_FAILURE_ERROR(program_load_file(file));
    *cmd_run_args = '\0';
    ON_FAILURE_ERROR(PrepareProgram(true));
    if (*ProgMemory == T_NEWLINE) {
        nextstmt = program_first_statement();
        RunDepth = ExecDepth;
    }
}

typedef enum { kStay, kLeave, kRun } FmAction;

/** F4: the built-in editor. Returns kRun if the editor was left with F2 on a program. */
static FmAction fm_edit(const char *path) {
    char file[PATH_MAX];
    snprintf(file, sizeof(file), "%s", path);
    struct stat st;
    if (stat(file, &st) != 0 || !S_ISREG(st.st_mode)) {
        fm_status("Cannot edit %s", file);
        return kStay;
    }
    // The line of the error a program ended with, if it was in this file.
    int line = 1;
    char real[PATH_MAX];
    if (*mmb_error_state_ptr->file && realpath(mmb_error_state_ptr->file, real)
            && strcmp(real, file) == 0 && mmb_error_state_ptr->line > 1) {
        line = mmb_error_state_ptr->line;
    }
    fm_clear();
    bool run_on_exit = false;
    const char *old_codepage = mmb_options.codepage;
    mmb_options.codepage = NULL;
    const MmResult result = editor_show(file, line, &run_on_exit);
    mmb_options.codepage = old_codepage;
    if (FAILED(result)) fm_status("%s", mmresult_to_string(result));
    fm_clear();
    fm_read(&fm.panels[0]);
    fm_read(&fm.panels[1]);
    return run_on_exit && strcasecmp(fm_extension(file), ".bas") == 0 ? kRun : kStay;
}

/** ENTER or F2 on the selected entry. */
static FmAction fm_open(char *path) {
    static const char *const audio[] = { ".wav", ".flac", ".mp3", ".mod", NULL };
    static const char *const images[] = { ".bmp", ".png", ".jpg", ".jpeg", ".gif", NULL };
    FmPanel *panel = &fm.panels[fm.active];
    FmEntry *entry = fm_current(panel);
    if (!entry) return kStay;
    if (strcmp(entry->name, "..") == 0) {
        fm_go_up(panel);
    } else if (!fm_join(path, panel->path, entry->name)) {
        fm_status("%s: %s", entry->name, strerror(errno));
    } else if (entry->is_dir) {
        fm_go(panel, path);
    } else if (strcasecmp(fm_extension(entry->name), ".bas") == 0) {
        return kRun;
    } else if (fm_has_extension(entry->name, audio)) {
        fm_play(path);
    } else if (fm_has_extension(entry->name, images)) {
        fm_preview(path);
        fm_clear();
    } else {
        fm_status("%s", entry->name);
    }
    return kStay;
}

/** '/': type the beginning of a name. ENTER opens it, any other key goes on as usual. */
static int fm_type_select(void) {
    FmPanel *panel = &fm.panels[fm.active];
    if (panel->sort != kSortName) {
        panel->sort = kSortName;
        fm_read(panel);
    }
    char prefix[128] = "";
    size_t n = 0;
    for (;;) {
        fm_status("Find: %s", prefix);
        fm_draw();
        const int ch = fm_key();
        if (ch == ESC) {
            fm_status("%s", "");
            return 0;
        }
        if (ch == BKSP) {
            if (n) prefix[--n] = '\0';
        } else if (ch >= ' ' && ch < DEL && n < sizeof(prefix) - 1) {
            prefix[n++] = (char) ch;
            prefix[n] = '\0';
        } else {
            fm_status("%s", "");
            return ch;
        }
        for (int i = 0; i < panel->count; ++i) {
            if (n && strncasecmp(panel->items[i].name, prefix, n) == 0) {
                panel->selected = i;
                break;
            }
        }
    }
}

// ---- The command -----------------------------------------------------------

/** Handles one key. 'path' is set for kRun. */
static FmAction fm_handle(int key, char *path) {
    FmPanel *panel = &fm.panels[fm.active];
    FmEntry *entry = fm_current(panel);
    const bool is_file = entry && !entry->is_dir && fm_join(path, panel->path, entry->name);
    const int page = fm_rows();

    switch (key) {
        case ESC:
            return kLeave;
        case TAB: case LEFT: case RIGHT:
            fm.active = 1 - fm.active;
            break;
        case CTRLKEY('S'):
            fm.active = 0;
            break;
        case CTRLKEY('D'):
            fm.active = 1;
            break;
        case UP: case CTRLKEY('E'):
            if (panel->selected > 0) panel->selected--;
            break;
        case DOWN: case CTRLKEY('X'):
            if (panel->selected < panel->count - 1) panel->selected++;
            break;
        case PUP: case CTRLKEY('P'):
            panel->selected = panel->selected > page ? panel->selected - page : 0;
            break;
        case PDOWN: case CTRLKEY('L'):
            panel->selected += page;
            if (panel->selected >= panel->count) {
                panel->selected = panel->count ? panel->count - 1 : 0;
            }
            break;
        case HOME: case CTRLKEY('U'):
            fm_go(panel, "/");
            break;
        case END: case CTRLKEY('K'):
            panel->selected = panel->count ? panel->count - 1 : 0;
            break;
        case BKSP:
            fm_go_up(panel);
            break;
        case ENTER: case '\r': case F2:
            return fm_open(path);
        case F1: case 'h': case 'H': case '?':
            fm_help();
            fm_clear();
            break;
        case F3: case 'l': case 'L':
            if (is_file) {
                fm_list(path);
                fm_clear();
            }
            break;
        case F4: case 'e': case 'E':
            if (is_file) return fm_edit(path);
            break;
        case F5: case 'y': case 'Y':
            fm_operate(kOpCopy);
            break;
        case 'm': case 'M':
            fm_operate(kOpMove);
            break;
        case DEL:
            fm_operate(kOpDelete);
            break;
        case 'x': case 'X':
            fm_operate(kOpDeleteTree);
            break;
        case 'r': case 'R':
            fm_rename_or_duplicate(false);
            break;
        case 'd': case 'D':
            fm_rename_or_duplicate(true);
            break;
        case F11: case 'k': case 'K':
            (void) fm_create(true, path);
            break;
        case 'n': case 'N':
            if (fm_create(false, path)) return fm_edit(path);
            break;
        case 'g': case 'G': {
            char to[PATH_MAX] = "", full[PATH_MAX];
            if (!fm_ask("Go to:", to, sizeof(to))) break;
            if (to[0] == '~' && (to[1] == '/' || !to[1]) && getenv("HOME")) {
                if (fm_join(full, getenv("HOME"), to[1] ? to + 2 : "")) fm_go(panel, full);
            } else if (to[0] == '/') {
                fm_go(panel, to);
            } else if (fm_join(full, panel->path, to)) {
                fm_go(panel, full);
            }
            break;
        }
        case F9: case 'f': case 'F': {
            char filter[sizeof(panel->filter)] = "";
            if (!fm_ask("Filter:", filter, sizeof(filter))) break;
            strcpy(panel->filter, filter);
            fm_read(panel);
            fm_status("Filter %s", panel->filter);
            break;
        }
        case F10: case 'w': case 'W':
            strcpy(panel->filter, "*");
            fm_read(panel);
            fm_status("Filter cleared");
            break;
        case 's': case 'S': {
            static const char *const names[] = { "name", "date and time", "type, then name" };
            panel->sort = (FmSort) ((panel->sort + 1) % 3);
            fm_read(panel);
            fm_status("Sorted by %s", names[panel->sort]);
            break;
        }
        case ' ':
            if (entry && strcmp(entry->name, "..") != 0) {
                entry->marked = !entry->marked;
                fm_status("%d marked", fm_marked(panel));
            }
            if (panel->selected < panel->count - 1) panel->selected++;
            break;
        case '*': case '\\':
            for (int i = 0; i < panel->count; ++i) {
                panel->items[i].marked = key == '*' && strcmp(panel->items[i].name, "..") != 0;
            }
            fm_status("%d marked", fm_marked(panel));
            break;
        case F6: case 't': case 'T':
            (void) audio_stop();
            fm_status("Audio stopped");
            break;
        case F7: case '-': case F8: case '+': case '=': {
            static int volume = 100;
            volume += key == F7 || key == '-' ? -10 : 10;
            if (volume < 0) volume = 0;
            if (volume > 100) volume = 100;
            (void) audio_set_volume((uint8_t) volume, (uint8_t) volume);
            fm_status("Volume %d", volume);
            break;
        }
        case '/': {
            const int next = fm_type_select();
            if (next == ENTER || next == '\r') return fm_open(path);
            if (next) return fm_handle(next, path);
            break;
        }
        default:
            break;
    }
    return kStay;
}

/** FM */
void cmd_fm(void) {
    skipspace(cmdline);
    if (CurrentLinePtr) ERROR_INVALID_IN_PROGRAM;
    if (!parse_is_end(cmdline)) ON_FAILURE_ERROR(kSyntax);

    fm.width = fm.height = 0;
    fm_measure();
    if (fm.width < FM_MIN_WIDTH || fm.height < FM_MIN_HEIGHT) {
        error_throw_ex(kError, "FM needs at least 50 columns and 8 rows");
    }

    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof(cwd))) strcpy(cwd, "/");
    fm.status[0] = '\0';
    if (!fm_has_context) {
        for (int i = 0; i < 2; ++i) {
            strcpy(fm.panels[i].path, cwd);
            strcpy(fm.panels[i].filter, "*");
        }
        fm_status("FM ready, F1 for help");
        fm_has_context = true;
    }
    if (fm_error[0]) {
        fm_status("%s", fm_error);
        fm_error[0] = '\0';
    }
    fm_read(&fm.panels[0]);
    fm_read(&fm.panels[1]);

    // ESC leaves FM: the break key does nothing in it.
    const int break_key = SDL_AtomicGet(&mmb_options.break_key);
    SDL_AtomicSet(&mmb_options.break_key, 0);
    (void) display_show_cursor(false);
    fm_clear();

    char path[PATH_MAX];
    FmAction action = kStay;
    while (action == kStay) {
        fm_measure();
        fm_draw();
        action = fm_handle(fm_key(), path);
    }

    SDL_AtomicSet(&mmb_options.break_key, break_key);
    (void) display_reset();
    (void) display_show_cursor(true);
    fm_clear();

    // The panel's folder is the current one for the editor and the program; on
    // leaving FM the folder is the one it was started in.
    if (action == kRun) {
        if (chdir(fm.panels[fm.active].path) != 0) ON_FAILURE_ERROR(errno);
        fm_launch(path);
    }
}
