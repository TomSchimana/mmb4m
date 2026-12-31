/*-*****************************************************************************

MMBasic for Linux (MMB4L)

path.c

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
   be displayed on the console at startup (additional copyright messages may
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

#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <strings.h>
#include <unistd.h>
#endif

#include "cstring.h"
#include "error.h"
#include "file.h"
#include "logger.h"
#include "options.h"
#include "path.h"
#include "safe_buffer.h"
#include "utility.h"
#include "../core/MMBasic.h"

// Forward declaration of real function implementations
static MmResult path_complete_impl(const char *path, char *out, size_t sz);

// Pointers to functions we want to override in unit-tests
MmResult (*path_complete)(const char *, char *, size_t) = path_complete_impl;

bool path_exists(const char *path) {
    // LOG_FN_ENTRY("path=\"%s\"", path);
    FileInfo info;
    ON_FAILURE_ERROR_EX(file_info(path, &info), false);
    RETURN_BOOL(info.exists);
}

bool path_is_directory(const char *path) {
    // LOG_FN_ENTRY("path=\"%s\"", path);
    FileInfo info;
    ON_FAILURE_ERROR_EX(file_info(path, &info), false);
    RETURN_BOOL(info.exists && (info.type == kFileTypeDirectory));
}

bool path_is_empty(const char *path) {
    // LOG_FN_ENTRY("path=\"%s\"", path);
    FileInfo info;
    ON_FAILURE_ERROR_EX(file_info(path, &info), false);
    RETURN_BOOL(info.exists && (info.size == 0));
}

bool path_is_regular(const char *path) {
    // LOG_FN_ENTRY("path=\"%s\"", path);
    FileInfo info;
    ON_FAILURE_ERROR_EX(file_info(path, &info), false);
    RETURN_BOOL(info.exists && (info.type == kFileTypeRegularFile));
}

bool path_has_extension(const char *path, const char *extension, bool case_insensitive) {
    if (extension[0] != '.') return false;
    int start = strlen(path) - strlen(extension);
    if (start < 0) return 0;
    for (size_t i = 0; i < strlen(extension); ++i) {
        if (case_insensitive) {
            if (toupper(path[i + start]) != toupper(extension[i])) return false;
        } else {
            if (path[i + start] != extension[i]) return false;
        }
    }
    return true;
}

typedef enum {
    kPathStateStart,
    kPathStateStartDot,
    kPathStateStartDotDot,
    kPathStateDefault,
    kPathStateSlash,
    kPathStateSlashDot,
    kPathStateSlashDotDot,
} PathState;

/**
 * @brief Searches through \p new_path backwards from \p pdst looking for a '/'
 *        or the start of \p new_path.
 *
 * @return  pointer to the first '/' encountered or to \p new_path if there
 *          were none.
 */
char *path_unwind(char *new_path, char *pdst) {
    if (pdst == new_path
            || ((pdst == new_path + 2) && memcmp(pdst - 2, "..", 2) == 0)
            || (pdst >= new_path + 3 && memcmp(pdst - 3, "/..", 3) == 0)) {
        // Can't unwind any further.
        return pdst;
    } else {
        char *p = pdst;
        while (--p >= new_path) {
            if (*p == '/' || p == new_path) {
                return p;
            }
        }
    }

    assert(false);
    return NULL;
}

#if !defined(_WIN32)
MmResult path_get_drive(char letter, char *dir, size_t sz) {
    ON_FAILURE_RETURN(file_get_config_dir(dir, sz));
    const char name[] = { '/', (char) toupper(letter), '\0' };
    return FAILED(cstring_cat(dir, name, sz)) ? kFilenameTooLong : kOk;
}

/** Is the path the directory, or in it? */
static bool path_is_under(const char *path, const char *dir) {
    const size_t len = strlen(dir);
    return len > 1 && strncmp(path, dir, len) == 0 && (path[len] == '/' || !path[len]);
}

/**
 * Is it a full path of this computer with a drive in front? Programs for
 * MMB4L write "A:" + CWD$ and the like. A folder on the drive comes first.
 */
static bool path_is_host_path(const char *munged, const char *drive) {
    char top[PATH_MAX];
    if (snprintf(top, sizeof(top), "%s%.*s", drive, (int) (1 + strcspn(munged + 1, "/")), munged)
            >= (int) sizeof(top) || path_exists(top)) return false;
    char dir[PATH_MAX];
    if (SUCCEEDED(file_get_home(dir, sizeof(dir))) && path_is_under(munged, dir)) return true;
    if (SUCCEEDED(file_getcwd(dir, sizeof(dir))) && path_is_under(munged, dir)) return true;
    const char *tmp = getenv("TMPDIR");
    if (tmp && SUCCEEDED(cstring_cpy(dir, tmp, sizeof(dir)))) {
        const size_t len = strlen(dir);
        if (len > 1 && dir[len - 1] == '/') dir[len - 1] = '\0';
        if (path_is_under(munged, dir)) return true;
    }
    return path_is_under(munged, "/tmp") && munged[4];
}

/** Drives A:, B: and C:, whose names are all from the drive's root, which ".." does not leave. */
static MmResult path_munge_drive(const char *path, char *new_path, size_t sz) {
    char rest[PATH_MAX] = "/";
    char munged[PATH_MAX];
    if (FAILED(cstring_cat(rest, path + 2, sizeof(rest)))) return kFilenameTooLong;
    ON_FAILURE_RETURN(path_munge(rest, munged, sizeof(munged)));
    ON_FAILURE_RETURN(path_get_drive(path[0], new_path, sz));
    if (path_is_host_path(munged, new_path)) {
        return FAILED(cstring_cpy(new_path, munged, sz)) ? kFilenameTooLong : kOk;
    }
    if (strcmp(munged, "/") == 0) return kOk;
    return FAILED(cstring_cat(new_path, munged, sz)) ? kFilenameTooLong : kOk;
}

static bool path_has_drive(const char *path) {
    return *path && strchr("ABCabc", *path) && path[1] == ':';
}

void path_as_on_drive(char *path, size_t sz) {
    for (const char *letter = PATH_DRIVES; *letter; ++letter) {
        char dir[PATH_MAX];
        char real[PATH_MAX];
        if (FAILED(path_get_drive(*letter, dir, sizeof(dir))) || !realpath(dir, real)) continue;
        const size_t len = strlen(real);
        if (strncmp(path, real, len) != 0 || (path[len] && path[len] != '/')) continue;
        char tmp[PATH_MAX];
        snprintf(tmp, sizeof(tmp), "%c:%s", *letter, path[len] ? path + len : "/");
        (void) cstring_cpy(path, tmp, sz);
        return;
    }
}
#endif

#if defined(_WIN32) || defined(__APPLE__)
void path_match_case(char *path) {
    (void) path;  // the disk does it
}
#else
/**
 * Looks in a directory for a name that differs only in its letters' case.
 *
 * @param  name  is replaced by the first of them by name, if there is one.
 */
static bool path_find_case(const char *dir, char *name) {
    DirStream *stream = NULL;
    if (FAILED(file_opendir(dir, &stream))) return false;
    char found[NAME_MAX + 1] = "";
    DirEntry *entry = NULL;
    while (SUCCEEDED(file_readdir(stream, &entry)) && entry) {
        if (strcasecmp(entry->name, name) == 0 && (!*found || strcmp(entry->name, found) < 0)) {
            strcpy(found, entry->name);
        }
    }
    (void) file_closedir(stream);
    if (*found) memcpy(name, found, strlen(found));  // of the same length
    return *found;
}

void path_match_case(char *path) {
    const OptionsSimulate device = keyword_device != kSimulateUnspecified ? keyword_device : mmb_options.simulate;
    if (device == kSimulateUnspecified || simulate_is_host(device)) return;
    if (!*path || access(path, F_OK) == 0) return;

    // From the left, each part that is not there as written.
    char *part = path;
    while (*part == '/') part++;
    while (*part) {
        char *end = part + strcspn(part, "/");
        const char after = *end;
        *end = '\0';
        bool there = access(path, F_OK) == 0;
        if (!there) {
            const char first = *part;
            *part = '\0';
            char dir[PATH_MAX];
            const bool ok = SUCCEEDED(cstring_cpy(dir, part == path ? "." : path, sizeof(dir)));
            *part = first;
            there = ok && path_find_case(dir, part);
        }
        *end = after;
        if (!there) return;
        part = end;
        while (*part == '/') part++;
    }
}
#endif

bool path_exists_any_case(char *path) {
    path_match_case(path);
    return path_exists(path);
}

MmResult path_munge(const char *original_path, char *new_path, size_t sz) {
#if !defined(_WIN32)
    if (path_has_drive(original_path)) {
        ON_FAILURE_RETURN(path_munge_drive(original_path, new_path, sz));
        path_match_case(new_path);
        return kOk;
    }
#endif
    // LOG_FN_ENTRY("original_path=\"%s\", new_path=0x%" PRIxPTR ", sz=%d", original_path, (uintptr_t) new_path, sz);

    const char *psrc = original_path;
    bool absolute = file_is_separator(psrc[0]);

    // Handle Windows drive letter paths, e.g. "C:\path\to\file" or "C:/path/to/file"
    if (isalpha(psrc[0]) && psrc[1] == ':' && file_is_separator(psrc[2])) {
        absolute = true;
#if !defined(_WIN32)
        // On Linux ignore the leading drive letter and colon
        psrc += 2;
#endif
    }

    memset(new_path, 0, sz);
    SafeBuffer safe_dst;
    safe_buffer_init(&safe_dst, new_path, sz);
    PathState state = kPathStateStart;
    do {
        switch (*psrc) {

            case '\0':
                switch (state) {
                    case kPathStateStartDot:
                        safe_buffer_write(&safe_dst, ".", 1);
                        break;
                    case kPathStateStartDotDot:
                        safe_buffer_write(&safe_dst, "..", 2);
                        break;
                    case kPathStateSlash:
                    case kPathStateSlashDot:
                        safe_buffer_write(&safe_dst, "/", 1);
                        break;
                    case kPathStateSlashDotDot: {
                        char *p = path_unwind(new_path, safe_dst.pos);
                        if (p == safe_dst.pos) {
                            safe_buffer_write(&safe_dst, "/..", absolute ? 1 : 3);
                        } else if (file_is_separator(*p)) {
                            safe_buffer_set_pos(&safe_dst, p + 1);
                        } else {
                            safe_buffer_set_pos(&safe_dst, p);
                        }
                        break;
                    }
                    default:
                        break;
                }

                safe_buffer_write_char(&safe_dst, *psrc); // Copies the '/0'
                break;

            case '.':
                switch (state) {
                    case kPathStateStart:
                        state = kPathStateStartDot;
                        break;
                    case kPathStateStartDot:
                        state = kPathStateStartDotDot;
                        break;
                    case kPathStateSlash:
                        state = kPathStateSlashDot;
                        break;
                    case kPathStateSlashDot:
                        state = kPathStateSlashDotDot;
                        break;
                    default:
                        safe_buffer_write_char(&safe_dst, '.');
                        break;
                }
                break;

            case '\\':
            case '/':
                switch (state) {
                    case kPathStateStartDot:
                        // Ignore ./
                        state = kPathStateDefault;
                        break;
                    case kPathStateStartDotDot:
                        safe_buffer_write(&safe_dst, "..", 2);
                        state = kPathStateSlash;
                        break;
                    case kPathStateSlash:
                        // Ignore repeated slashes.
                        break;
                    case kPathStateSlashDot:
                        // Treat /./ as /
                        state = kPathStateSlash;
                        break;
                    case kPathStateSlashDotDot: {
                        char *p = path_unwind(new_path, safe_dst.pos);
                        if (p == safe_dst.pos) {
                            safe_buffer_write(&safe_dst, "/..", absolute ? 1 : 3);
                            state = kPathStateSlash;
                        } else {
                            state = *p == '/' ? kPathStateSlash : kPathStateDefault;
                            safe_buffer_set_pos(&safe_dst, p);
                        }
                        break;
                    }
                    default:
                        state = kPathStateSlash;
                        break;
                }
                break;

            case '~':
                if (state == kPathStateStart) {
                    psrc++;
                    if (*psrc == '\0' || file_is_separator(*psrc)) {
                        if (safe_dst.pos != safe_dst.base) RETURN_RESULT(INTERNAL_FAULT);
                        ON_FAILURE_RETURN(file_get_home(safe_dst.base, safe_dst.limit - safe_dst.base));
                        safe_dst.end = safe_dst.base + strlen(safe_dst.base);  // Don't include trailing '\0'.
                        safe_dst.pos = safe_dst.end;
                    } else {
                        safe_buffer_write_char(&safe_dst, '~');
                    }
                    psrc--;
                    state = kPathStateDefault;
                    break;
                } else {
                    CASE_FALLTHROUGH;
                }

            default:
                switch (state) {
                    case kPathStateStartDot:
                        safe_buffer_write_char(&safe_dst, '.');
                        break;
                    case kPathStateStartDotDot:
                        safe_buffer_write(&safe_dst, "..", 2);
                        break;
                    case kPathStateSlash:
                        safe_buffer_write_char(&safe_dst, '/');
                        break;
                    case kPathStateSlashDot:
                        safe_buffer_write(&safe_dst, "/.", 2);
                        break;
                    case kPathStateSlashDotDot:
                        safe_buffer_write(&safe_dst, "/..", 3);
                        break;
                    default:
                        break;
                }
                state = kPathStateDefault;
                safe_buffer_write_char(&safe_dst, *psrc);
                break;

        } // switch

    } while (*psrc++ && !safe_dst.overrun);

    // Strip trailing slash unless it is a root path, i.e. if it is not '/' or 'C:/'
    if (*(safe_dst.end - 2) == '/') {
        if (safe_dst.end - safe_dst.base == 2) {
            // Linux root path '/' should remain unchanged
        } else if (safe_dst.end - safe_dst.base == 4
            && isalpha(safe_dst.base[0])
            && safe_dst.base[1] == ':'
            && safe_dst.base[2] == '/') {
            // Windows root path 'C:/' should remain unchanged
        } else {
            // Strip trailing slash
            *(safe_dst.end - 2) = '\0';
            safe_dst.end--;
        }
    }

    if (*new_path == '\0') {
        new_path[0] = '.';
        new_path[1] = '\0';
    }

    MmResult result = (new_path[sz - 1] != '\0' || safe_dst.overrun) ? kFilenameTooLong : kOk;
    new_path[sz - 1] = '\0'; // Ensure null termination.
#if !defined(_WIN32)
    if (SUCCEEDED(result) && strncmp(new_path, "..", 2) == 0 && (!new_path[2] || new_path[2] == '/')) {
        // On a drive ".." stops at its root in a relative path too.
        char full[PATH_MAX];
        if (SUCCEEDED(file_getcwd(full, sizeof(full)))) {
            path_as_on_drive(full, sizeof(full));
            if (path_has_drive(full)) {
                if (FAILED(cstring_cat(full, "/", sizeof(full)))
                        || FAILED(cstring_cat(full, new_path, sizeof(full)))) return kFilenameTooLong;
                result = path_munge_drive(full, new_path, sz);
            }
        }
    }
#endif
    if (SUCCEEDED(result)) path_match_case(new_path);
    RETURN_RESULT_EX(result, "new_path=\"%s\"", new_path);
}

/**
 * @brief Resolves symbolic links in \p src writing the resolved path into \p dst.
 *
 * @param src  source path.
 * @param dst  buffer for destination path.
 * @param sz   size of buffer.
 * @return     kOk on success.
 */
static MmResult path_resolve_symlinks(const char *src, char *dst, size_t sz) {
    size_t count = 0;
    const char *psrc = src;
    SafeBuffer safe_dst;
    safe_buffer_init(&safe_dst, dst, sz);
    char buf[PATH_MAX] = { 0 };

    // Note 1: In various places we ensure that the current dst is '\0' is null terminated but
    //         then back off one byte in safe_dst.ptr to ensure any further appends are made after
    //         the (non-terminated) content.

    do {
        if (*psrc == '/' || *psrc == '\0') {
try_again:
            safe_buffer_write_char(&safe_dst, '\0');
            if (safe_dst.overrun) break;
            safe_buffer_inc_pos(&safe_dst, -1);  // See note 1.

            // On success update 'dst' with target of link.
            size_t buf_sz = PATH_MAX;
            if (SUCCEEDED(file_readlink(dst, buf, &buf_sz))) {

                if (++count > 16) return kTooManySymbolicLinks;

                if (buf[0] == '/') {
                    // Handle absolute symbolic link.
                    safe_buffer_reset(&safe_dst);
                } else {
                    // Handle relative symbolic link.
                    safe_buffer_write(&safe_dst, "/../", 4);
                }

                safe_buffer_write(&safe_dst, buf, buf_sz);
                safe_buffer_write_char(&safe_dst, '\0');
                if (safe_dst.overrun) break;
                safe_buffer_inc_pos(&safe_dst, -1);  // See note 1.
                ON_FAILURE_RETURN(path_munge(dst, buf, PATH_MAX));
                safe_buffer_reset(&safe_dst);
                safe_buffer_write_string(&safe_dst, buf);
                if (safe_dst.overrun) break;
                safe_buffer_inc_pos(&safe_dst, -1);  // See note 1.

                goto try_again;  // Handle symbolic links to symbolic links.
            }

            // Handle edge case of a symbolic link to root.
            if (*psrc == '/' && safe_dst.pos > safe_dst.base && *(safe_dst.pos - 1) == '/')
                safe_buffer_inc_pos(&safe_dst, -1);
        }
        safe_buffer_write_char(&safe_dst, *psrc);
    } while (*psrc++ != '\0' && !safe_dst.overrun);

    return (dst[sz - 1] != '\0' || safe_dst.overrun) ? kFilenameTooLong : kOk;
}

MmResult path_get_canonical(const char *path, char *canonical_path, size_t sz) {
    char tmp_path[PATH_MAX] = { 0 };

    if ((path[0] == '~') && (path[1] == '\0' || path[1] == '\\' || path[1] == '/')) {

        // Replace '~' prefix with the user's HOME directory.
        ON_FAILURE_RETURN(file_get_home(tmp_path, PATH_MAX));
        if (!file_is_absolute(tmp_path)) return INTERNAL_FAULT;
        path++; // Skip the '~'.

#if !defined(_WIN32)
    } else if (path_has_drive(path)) {

        ON_FAILURE_RETURN(path_munge_drive(path, tmp_path, PATH_MAX));
        path = "";
#endif

    } else if (isalpha(path[0]) && path[1] == ':') {
#if !defined(_WIN32)
        // Replace DOS drive prefix with root dir;
        // Any repeated '/' will be dealt with by the later call to path_munge().
        if (FAILED(cstring_cat(tmp_path, "/", PATH_MAX))) return kFilenameTooLong;
        path += 2; // Skip the drive prefix.
#endif
    } else if (!file_is_absolute(path)) {

        // If the 'path' is not absolute then copy the current working directory
        // into 'tmp_path'.
        ON_FAILURE_RETURN(file_getcwd(tmp_path, PATH_MAX));
        if (FAILED(cstring_cat(tmp_path, "/", PATH_MAX))) return kFilenameTooLong;
    }

    // Append 'path'.
    if (FAILED(cstring_cat(tmp_path, path, PATH_MAX))) return kFilenameTooLong;

    // Munge 'tmp_path' into 'canonical_path' to deal with any
    // repeated slashes, slash-dots, slash-dot-dots, or back-slashes.
    ON_FAILURE_RETURN(path_munge(tmp_path, canonical_path, sz));

    // Resolve symbolic links into 'tmp_path'.
    ON_FAILURE_RETURN(path_resolve_symlinks(canonical_path, tmp_path, PATH_MAX));
    if (strlen(tmp_path) >= sz) return kFilenameTooLong;
    strcpy(canonical_path, tmp_path);

    return kOk;
}

MmResult path_get_parent(const char *path, char *parent_path, size_t sz) {
    bool absolute = file_is_absolute(path);
    MmResult result = path_munge(path, parent_path, sz);
    if (FAILED(result)) return result;
    char *p = strrchr(parent_path, '/');
    if (!p) return kFileNotFound;
    *p = '\0';
    if (parent_path[0] == '\0' && absolute) {
        parent_path[0] = '/';
        parent_path[1] = '\0';
    }
    return kOk;
}

const char *path_get_extension(const char *path) {
    const char *p = strrchr(path, '.');
    return p ? p : path + strlen(path);
}

static MmResult path_mkdir_internal(const char *path) {
    // LOG_FN_ENTRY("path=\"%s\"", path);

    MmResult result = kError;
    if (path[0] == '\0') {
        result = kOk;
    } else if (path_exists(path)) {
        result = path_is_directory(path) ? kOk : kNotADirectory;
    } else {
        result = file_mkdir(path);
        // Another MMBasic, started at the same moment, may have made it since.
        if (result == EEXIST && path_is_directory(path)) result = kOk;
    }

    RETURN_RESULT(result);
}

MmResult path_mkdir(const char *path) {
    // LOG_FN_ENTRY("path=\"%s\"", path);

    char tmp_path[PATH_MAX];
    ON_FAILURE_RETURN(path_munge(path, tmp_path, PATH_MAX));

    // Make intermediate elements of the path.
    char *end = strchr(tmp_path, '/');
    while (end) {
        *end = '\0';
        ON_FAILURE_RETURN(path_mkdir_internal(tmp_path));
        *end = '/';
        end = strchr(end + 1, '/');
    }

    // Make final element of the path.
    MmResult result = path_mkdir_internal(tmp_path);
    RETURN_RESULT(result == kNotADirectory ? kFileExists : result);
}

static MmResult path_complete_impl(const char *path, char *out, size_t sz) {
    // LOG_FN_ENTRY("path=%s, out=%p, sz=%zu", path, out, sz);

    out[0] = '\0';

    char basename[NAME_MAX + 1];
    char dirname[PATH_MAX];
    {
        char tmp[PATH_MAX];
        ON_FAILURE_RETURN(path_munge(path, tmp, PATH_MAX));

        if (tmp[0] == '\0' || path_exists(tmp)) RETURN_RESULT(kOk);

        ON_FAILURE_RETURN(file_basename(tmp, basename, sizeof(basename)));
        ON_FAILURE_RETURN(file_dirname(tmp, dirname, sizeof(dirname)));
    }

    // If 'dirname' doesn not exist or is not a directory then exit.
    if (!path_exists(dirname)) RETURN_RESULT(kFileNotFound);
    if (!path_is_directory(dirname)) RETURN_RESULT(kNotADirectory);

    // Open 'dirname'.
    DirStream *fd = NULL;
    ON_FAILURE_RETURN(file_opendir(dirname, &fd));

    // LOG_DEBUG("dirname = %s, basename = %s", dirname, basename);

    // Loop through files in 'dirname' to identify a common completion 'out'.
    const size_t basename_len = strlen(basename);
    MmResult result = kOk;
    bool matched = false;
    for (;;) {
        DirEntry *entry = NULL;
        result = file_readdir(fd, &entry);
        if (FAILED(result) || !entry) break;
        // LOG_DEBUG("entry->name = %s", entry->name);
        if (strcmp(entry->name, ".") == 0 || strcmp(entry->name, "..") == 0) continue;
        char *p = strstr(entry->name, basename);
        if (p != entry->name) continue;
        if (!matched) {
            cstring_cat(out, entry->name + basename_len, sz);
            matched = true;
        } else {
            p = out;
            char *p2 = entry->name + basename_len;
            while (*p == *p2 && *p != '\0') { p++; p2++; }
            *p = '\0';
        }
    }

    ON_FAILURE_LOG(file_closedir(fd));
    RETURN_RESULT_EX(result, "out=\"%s\"", out);
}

MmResult path_try_extension(const char *path, const char *extension, char *out, size_t out_sz) {
    if (extension[0] != '.') return kFileInvalidExtension;

    if (FAILED(cstring_cpy(out, path, out_sz))) return kStringTooLong;

    // Check for an exact match.
    if (path_exists(out) && path_has_extension(out, extension, true)) return kOk;

    // Try various capitalisations of the extension.
    char ext[3][32];
    if (FAILED(cstring_cpy(ext[0], extension, 32))) return kStringTooLong;
    cstring_tolower(ext[0]); // All lower-case
    if (FAILED(cstring_cpy(ext[1], extension, 32))) return kStringTooLong;
    cstring_tolower(ext[1]);
    ext[1][1] = toupper(ext[1][1]); // Capital letter immediately after the period,
                                    // remainder lower-case.
    if (FAILED(cstring_cpy(ext[2], extension, 32))) return kStringTooLong;
    cstring_toupper(ext[2]); // All upper-case.
    for (int i = 0; i < 3; ++i) {
        if (FAILED(cstring_cat(out, ext[i], out_sz))) return kFilenameTooLong;
        if (path_exists(out)) return kOk;
        out[strlen(out) - strlen(ext[i])] = '\0'; // Remove the extension.
    }

    return kFileNotFound;
}
