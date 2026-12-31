/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_git.c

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

// GIT: a folder kept in step with a branch of a GitHub repository, through GitHub's REST API: no history here.
//
// After apps/git/gitmod.c of CMM2V1.5, which is under this licence:
//
/* MIT License. Copyright (c) 2026 Peter Mather.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this file, to deal in it without
 * restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of it, and to permit persons to whom it is furnished to do so, subject to the following condition:
 * the above copyright notice and this permission notice shall be included in all copies or substantial portions.
 * THE FILE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
 * WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 * OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE FILE OR THE USE OR OTHER DEALINGS IN IT.
 */
//
// Not as there: the network is the system's libcurl, loaded by the first GIT that needs it; the token is in
// MMBasic's own directory; and files are here as they are in the repository, with its line endings. Only a folder
// from a CMM2's card, whose record says that a file is CR LF there and LF in the repository, is kept that way.

#include "../common/mmb4l.h"

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <dirent.h>
#include <dlfcn.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "../common/cstring.h"
#include "../common/display.h"
#include "../common/error.h"
#include "../common/file.h"
#include "../common/mmtime.h"
#include "../common/parse.h"
#include "../common/path.h"
#include "../common/utility.h"
#include "../core/MMBasic.h"
#include "cmd_git.h"

#if defined(_WIN32)

void cmd_git(void) {
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
}

void cmd_git_info(const char *p) {
    ERROR_NOT_SUPPORTED_ON_PLATFORM;
}

#else

#if !defined(GIT_API)
#define GIT_API     "https://api.github.com"  // another one only for a test
#endif
#define TOKEN_FILE  "git-token"
#define STATE_FILE  ".cmm2git"
#define PART_FILE   STATE_FILE ".part"  // a file that is being written
#define SECONDS     30L    // the longest wait for GitHub
#define MAX_NAME    1000   // of a file's path in the repository
#define MAX_PATH    (PATH_MAX + MAX_NAME + 16)

/*********************************************************************************
 libcurl
**********************************************************************************/

// What is used of curl.h and multi.h; the numbers are part of libcurl's interface.
typedef struct {
    int msg;
    void *easy_handle;
    union { void *whatever; int result; } data;
} CurlMessage;
#define CURL_GLOBAL_DEFAULT          3L
#define CURLMSG_DONE                 1
#define CURLINFO_RESPONSE_CODE       0x200002
#define CURLOPT_LOW_SPEED_LIMIT      19
#define CURLOPT_LOW_SPEED_TIME       20
#define CURLOPT_CONNECTTIMEOUT       78
#define CURLOPT_NOSIGNAL             99
#define CURLOPT_WRITEDATA            10001
#define CURLOPT_URL                  10002
#define CURLOPT_ERRORBUFFER          10010
#define CURLOPT_POSTFIELDS           10015
#define CURLOPT_HTTPHEADER           10023
#define CURLOPT_CUSTOMREQUEST        10036
#define CURLOPT_WRITEFUNCTION        20011
#define CURLOPT_POSTFIELDSIZE_LARGE  30120
#define CURL_ERROR_SIZE              256

#define CURL_FUNCTIONS(X) \
    X(int, global_init, (long)) \
    X(void *, easy_init, (void)) \
    X(void, easy_reset, (void *)) \
    X(int, easy_setopt, (void *, int, ...)) \
    X(int, easy_getinfo, (void *, int, ...)) \
    X(const char *, easy_strerror, (int)) \
    X(void, easy_cleanup, (void *)) \
    X(void *, multi_init, (void)) \
    X(int, multi_add_handle, (void *, void *)) \
    X(int, multi_remove_handle, (void *, void *)) \
    X(int, multi_perform, (void *, int *)) \
    X(int, multi_wait, (void *, void *, unsigned, int, int *)) \
    X(CurlMessage *, multi_info_read, (void *, int *)) \
    X(int, multi_cleanup, (void *)) \
    X(void *, slist_append, (void *, const char *)) \
    X(void, slist_free_all, (void *))

static struct {
#define X(type, name, args)  type (*name) args;
    CURL_FUNCTIONS(X)
#undef X
} curl;

/*********************************************************************************
 What a GIT statement holds, given back by git_release()
**********************************************************************************/

/** A file of the folder, as .cmm2git has it. */
typedef struct {
    char sha[41];     // Its hash in the repository, "" for none.
    char newsha[41];  // The one it has here now.
    char eol;         // 'L': LF in the repository, CR LF here; '-': as it is.
    char exec;        // '7': mode 100755; '6': 100644.
    char state;       // What git_find_changes() found: 0 as it was, 'M' changed, 'D' deleted, 'N' new.
    char *path;
} Entry;

/** A file of the repository. */
typedef struct {
    char *path;
    char sha[41];
    char exec;
} RemoteEntry;

/** Bytes that grow. */
typedef struct {
    char *data;
    size_t size, capacity;
    bool full;  // There was no memory for more.
} Bytes;

static struct {
    void *easy, *multi, *headers;
    bool added;            // 'easy' is in 'multi'.
    Bytes body;            // GitHub's reply, a zero behind it.
    long status;           // Its HTTP status.
    char *file;            // A file read.
    Entry *entries;
    int count, capacity;
    RemoteEntry *remote;
    int remote_count, remote_capacity;
    char dir[PATH_MAX];    // The folder.
    char repo[STRINGSIZE], branch[STRINGSIZE];
    char commit[41], tree[41];
    char token[STRINGSIZE];
    char token_file[PATH_MAX];
} git;

static void git_release(void) {
    if (git.added) curl.multi_remove_handle(git.multi, git.easy);
    if (git.easy) curl.easy_cleanup(git.easy);
    if (git.multi) curl.multi_cleanup(git.multi);
    if (git.headers) curl.slist_free_all(git.headers);
    free(git.body.data);
    free(git.file);
    for (int i = 0; i < git.count; ++i) free(git.entries[i].path);
    free(git.entries);
    for (int i = 0; i < git.remote_count; ++i) free(git.remote[i].path);
    free(git.remote);
    memset(&git, 0, sizeof(git));
}

/** What comes from GitHub must not steer the terminal. */
static void git_no_controls(char *s) {
    for (; *s; ++s) {
        if (((unsigned char) *s < 32 && *s != '\r' && *s != '\n') || *s == 127) *s = '?';
    }
}

/** MMBasic's error, once what the statement holds is given back. */
static void git_fail(const char *format, ...) __attribute__((noreturn, format(printf, 1, 2)));
static void git_fail(const char *format, ...) {
    char message[MAXERRMSG];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    git_no_controls(message);
    git_release();
    error_throw_ex(kError, "$", message);
    abort();  // Not reached.
}

static void git_say(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void git_say(const char *format, ...) {
    char text[MAX_PATH + STRINGSIZE];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    git_no_controls(text);
    display_puts(text);
}

/** Between two steps: nothing of the system's is running, so that an error of an event's may leave from here. */
static void git_background(void) {
    if (SDL_AtomicGet(&MMAbort)) {
        SDL_AtomicSet(&MMAbort, false);  // taken by this error, which ON ERROR can catch
        git_fail("GIT stopped by Ctrl-C");
    }
    perform_background_tasks();
}

static void *git_alloc(void *p, size_t size) {
    void *result = realloc(p, size ? size : 1);
    if (!result) git_fail("GIT has not enough memory");
    return result;
}

static char *git_strdup(const char *s) {
    return strcpy(git_alloc(NULL, strlen(s) + 1), s);
}

static long long git_now_ms(void) {
    return (long long) (mmtime_now_ns() / 1000000);
}

/*********************************************************************************
 SHA-1 (FIPS 180-4), for git's hashes
**********************************************************************************/

typedef struct {
    uint32_t h[5];
    uint64_t length;
    uint8_t block[64];
} Sha1;

static uint32_t sha1_rol(uint32_t x, int k) {
    return (x << k) | (x >> (32 - k));
}

static void sha1_block(Sha1 *s) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) {
        const uint8_t *p = s->block + 4 * i;
        w[i] = (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 8 | p[3];
    }
    for (int i = 16; i < 80; ++i) w[i] = sha1_rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20) {
            f = (b & c) | (~b & d);
            k = 0x5A827999;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDC;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6;
        }
        const uint32_t t = sha1_rol(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = sha1_rol(b, 30);
        b = a;
        a = t;
    }
    s->h[0] += a;
    s->h[1] += b;
    s->h[2] += c;
    s->h[3] += d;
    s->h[4] += e;
}

static void sha1_add(Sha1 *s, const void *data, size_t size) {
    const uint8_t *p = data;
    for (size_t i = 0; i < size; ++i) {
        s->block[s->length++ % 64] = p[i];
        if (s->length % 64 == 0) sha1_block(s);
    }
}

/** The hash git gives a file with these bytes. */
static void git_hash(const char *data, size_t size, char out[41]) {
    Sha1 s = { .h = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 } };
    char head[32];
    sha1_add(&s, head, (size_t) snprintf(head, sizeof(head), "blob %zu", size) + 1);
    sha1_add(&s, data, size);
    const uint64_t bits = s.length * 8;
    sha1_add(&s, "\x80", 1);
    while (s.length % 64 != 56) sha1_add(&s, "", 1);
    uint8_t end[8];
    for (int i = 0; i < 8; ++i) end[i] = (uint8_t) (bits >> (56 - 8 * i));
    sha1_add(&s, end, sizeof(end));
    for (int i = 0; i < 5; ++i) snprintf(out + 8 * i, 9, "%08x", (unsigned) s.h[i]);
}

/*********************************************************************************
 JSON: just enough to read GitHub's replies, on a string with a zero at its end
**********************************************************************************/

static const char *json_space(const char *p) {
    while (p && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p;
    return p;
}

/** Past the string that starts at p. */
static const char *json_skip_string(const char *p) {
    for (++p; *p && *p != '"'; ++p) {
        if (*p == '\\' && p[1]) ++p;
    }
    return *p ? p + 1 : p;
}

/** Past the value at p. */
static const char *json_skip(const char *p) {
    int depth = 0;
    p = json_space(p);
    do {
        if (*p == '\0') return p;
        if (*p == '"') {
            p = json_skip_string(p);
        } else if (*p == '{' || *p == '[') {
            ++depth;
            ++p;
        } else if (*p == '}' || *p == ']') {
            --depth;
            ++p;
        } else if (depth == 0) {  // a number, true, false or null
            while (*p && !strchr(",}] \n\r\t", *p)) ++p;
        } else {
            ++p;
        }
    } while (depth > 0);
    return p;
}

/** The value of 'key' in the object at p, or NULL. */
static const char *json_get(const char *p, const char *key) {
    const size_t length = strlen(key);
    p = json_space(p);
    if (!p || *p != '{') return NULL;
    p = json_space(p + 1);
    while (*p == '"') {
        const char *name = p + 1;
        const char *end = json_skip_string(p);
        p = json_space(end);
        if (*p != ':') return NULL;
        p = json_space(p + 1);
        if ((size_t) (end - name) == length + 1 && strncmp(name, key, length) == 0) return p;
        p = json_space(json_skip(p));
        if (*p == ',') p = json_space(p + 1);
    }
    return NULL;
}

/** Four hexadecimal digits, or -1. */
static int json_hex(const char *p) {
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        if (!isxdigit((unsigned char) p[i])) return -1;
        value = value * 16 + (isdigit((unsigned char) p[i]) ? p[i] - '0' : (p[i] | 32) - 'a' + 10);
    }
    return value;
}

/** The string at p in UTF-8, cut to the size: its length, or -1 if it is none. */
static int json_string(const char *p, char *out, int size) {
    int n = 0;
    out[0] = '\0';
    p = json_space(p);
    if (!p || *p != '"') return -1;
    for (++p; *p && *p != '"' && n < size - 4; ++p) {
        if (*p != '\\') {
            out[n++] = *p;
            continue;
        }
        const char *const from = "nrtbf", *const to = "\n\r\t\b\f";
        const char *found = *++p ? strchr(from, *p) : NULL;
        int c = *p == 'u' ? json_hex(p + 1) : -1;
        if (!*p) break;
        if (c < 0) {
            out[n++] = found ? to[found - from] : *p;
            continue;
        }
        p += 4;
        if (c >= 0xD800 && c < 0xDC00 && p[1] == '\\' && p[2] == 'u') {
            const int low = json_hex(p + 3);
            if (low >= 0xDC00 && low < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                p += 6;
            }
        }
        if (c < 0x80) {
            out[n++] = (char) (c ? c : '?');
        } else if (c < 0x800) {
            out[n++] = (char) (0xC0 | c >> 6);
            out[n++] = (char) (0x80 | (c & 63));
        } else {
            if (c < 0x10000) {
                out[n++] = (char) (0xE0 | c >> 12);
            } else {
                out[n++] = (char) (0xF0 | c >> 18);
                out[n++] = (char) (0x80 | (c >> 12 & 63));
            }
            out[n++] = (char) (0x80 | (c >> 6 & 63));
            out[n++] = (char) (0x80 | (c & 63));
        }
    }
    while (*p && *p != '"' && n > 0 && ((unsigned char) out[n - 1] & 0xC0) == 0x80
            && ((unsigned char) *p & 0xC0) == 0x80) --n;  // no part of a character at a cut
    out[n] = '\0';
    return n;
}

/** A hash at p. */
static bool json_sha(const char *p, char out[41]) {
    char text[48];
    if (json_string(p, text, sizeof(text)) != 40 || strspn(text, "0123456789abcdef") != 40) return false;
    strcpy(out, text);
    return true;
}

/** The first element of the array at p, or NULL. */
static const char *json_first(const char *p) {
    p = json_space(p);
    if (!p || *p != '[') return NULL;
    p = json_space(p + 1);
    return *p == ']' || *p == '\0' ? NULL : p;
}

/** The element after p, or NULL. */
static const char *json_next(const char *p) {
    p = json_space(json_skip(p));
    return *p == ',' ? json_space(p + 1) : NULL;
}

/** Did all of the array at p arrive? Something follows it, as it is part of an object. */
static bool json_is_whole(const char *p) {
    return *json_space(json_skip(p)) != '\0';
}

/*********************************************************************************
 Requests
**********************************************************************************/

static bool git_append(Bytes *to, const char *data, size_t size) {
    if (to->size + size + 1 > to->capacity) {
        const size_t capacity = (to->size + size + 1) * 2;
        char *p = realloc(to->data, capacity);
        if (!p) {
            to->full = true;
            return false;
        }
        to->data = p;
        to->capacity = capacity;
    }
    memcpy(to->data + to->size, data, size);
    to->size += size;
    to->data[to->size] = '\0';
    return true;
}

/** Adds s as the characters of a JSON string. */
static void git_append_json(Bytes *to, const char *s) {
    for (; *s; ++s) {
        const unsigned char c = (unsigned char) *s;
        char text[8] = { (char) c, '\0' };
        if (c == '"' || c == '\\') {
            snprintf(text, sizeof(text), "\\%c", c);
        } else if (c < 32) {
            snprintf(text, sizeof(text), "\\u%04x", c);
        }
        git_append(to, text, strlen(text));
    }
}

static void git_append_text(Bytes *to, const char *s) {
    git_append(to, s, strlen(s));
}

static size_t git_received(char *data, size_t size, size_t count, void *userdata) {
    return git_append((Bytes *) userdata, data, size * count) ? size * count : 0;
}

static void git_load_curl(void) {
    static bool loaded = false;
    if (!loaded) {
#if defined(__APPLE__)
        static const char *const names[] = { "/usr/lib/libcurl.4.dylib" };
#else
        static const char *const names[] = { "libcurl.so.4", "libcurl-gnutls.so.4" };
#endif
        void *library = NULL;
        for (size_t i = 0; !library && i < sizeof(names) / sizeof(names[0]); ++i) {
            library = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
        }
        if (!library) git_fail("GIT: libcurl is not installed (%s)", names[0]);
#define X(type, name, args) \
        *(void **) &curl.name = dlsym(library, "curl_" #name); \
        if (!curl.name) git_fail("GIT: %s has no curl_%s", names[0], #name);
        CURL_FUNCTIONS(X)
#undef X
        if (curl.global_init(CURL_GLOBAL_DEFAULT) != 0) git_fail("GIT: libcurl does not start");
        loaded = true;
    }
    if (!git.easy) git.easy = curl.easy_init();
    if (!git.multi) git.multi = curl.multi_init();
    if (!git.easy || !git.multi) git_fail("GIT has not enough memory");
}

static void git_add_header(const char *header) {
    void *headers = curl.slist_append(git.headers, header);
    if (!headers) git_fail("GIT has not enough memory");
    git.headers = headers;
}

/** GitHub's message in a refusal. */
static const char *git_message(void) {
    static char message[160];
    if (json_string(json_get(git.body.data, "message"), message, sizeof(message)) <= 0) return "no message";
    return message;
}

/** One request, and its reply read into git.body: its status, what is not expected left to the caller. */
static long git_request(const char *method, const char *path, const Bytes *json, const char *accept) {
    char line[MAX_NAME * 3 + STRINGSIZE * 4];
    char error[CURL_ERROR_SIZE] = { 0 };
    git_load_curl();
    if (json && json->full) git_fail("GIT has not enough memory");
    git.body.size = 0;
    if (!git_append(&git.body, "", 0)) git_fail("GIT has not enough memory");
    if (git.headers) curl.slist_free_all(git.headers);
    git.headers = NULL;
    snprintf(line, sizeof(line), "Accept: %s", accept ? accept : "application/vnd.github+json");
    git_add_header(line);
    git_add_header("User-Agent: MMBasic-GIT");
    git_add_header("X-GitHub-Api-Version: 2022-11-28");
    git_add_header("Expect:");
    if (json) git_add_header("Content-Type: application/json");
    if (git.token[0]) {
        snprintf(line, sizeof(line), "Authorization: Bearer %s", git.token);
        git_add_header(line);
    }
    snprintf(line, sizeof(line), "%s%s", GIT_API, path);
    curl.easy_reset(git.easy);  // Its connection stays.
    curl.easy_setopt(git.easy, CURLOPT_URL, line);
    curl.easy_setopt(git.easy, CURLOPT_CUSTOMREQUEST, method);
    curl.easy_setopt(git.easy, CURLOPT_HTTPHEADER, git.headers);
    curl.easy_setopt(git.easy, CURLOPT_WRITEFUNCTION, git_received);
    curl.easy_setopt(git.easy, CURLOPT_WRITEDATA, &git.body);
    curl.easy_setopt(git.easy, CURLOPT_ERRORBUFFER, error);
    curl.easy_setopt(git.easy, CURLOPT_NOSIGNAL, 1L);
    curl.easy_setopt(git.easy, CURLOPT_CONNECTTIMEOUT, SECONDS);
    curl.easy_setopt(git.easy, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl.easy_setopt(git.easy, CURLOPT_LOW_SPEED_TIME, SECONDS);
    if (json) {
        curl.easy_setopt(git.easy, CURLOPT_POSTFIELDSIZE_LARGE, (int64_t) json->size);
        curl.easy_setopt(git.easy, CURLOPT_POSTFIELDS, json->data);
    }
    if (curl.multi_add_handle(git.multi, git.easy) != 0) git_fail("GIT: libcurl does not start");
    git.added = true;
    int running = 1, code = curl.multi_perform(git.multi, &running);
    while (running && code == 0) {
        git_background();
        code = curl.multi_wait(git.multi, NULL, 0, 20, NULL);
        if (code == 0) code = curl.multi_perform(git.multi, &running);
    }
    int left, result = -1;
    for (CurlMessage *m; (m = curl.multi_info_read(git.multi, &left)); ) {
        if (m->msg == CURLMSG_DONE) result = m->data.result;
    }
    curl.multi_remove_handle(git.multi, git.easy);
    git.added = false;
    if (git.body.full) git_fail("GIT has not enough memory");
    if (result != 0) {
        git_fail("No connection to GitHub: %.150s",
                 error[0] ? error : result > 0 ? curl.easy_strerror(result) : "libcurl failed");
    }
    curl.easy_getinfo(git.easy, CURLINFO_RESPONSE_CODE, &git.status);
    if (git.status == 401) git_fail("Token refused (401: %.40s): see %s", git_message(), git.token_file);
    if (git.status == 403 || git.status == 429) git_fail("GitHub %ld: %s", git.status, git_message());
    return git.status;
}

/** A request whose reply has to be a good one. */
static void git_request_ok(const char *method, const char *path, const Bytes *json, const char *what) {
    const long status = git_request(method, path, json, NULL);
    if (status == 404) git_fail("%s: not found (is the token right?)", what);
    if (status == 409 && strstr(git_message(), "empty")) {
        git_fail("Empty repository: make a first commit on GitHub (a README)");
    }
    if (status < 200 || status > 299) git_fail("%s: GitHub said %ld, %s", what, status, git_message());
}

/** Adds s to a path of the API. */
static void git_url_add(char *path, size_t size, const char *s) {
    size_t n = strlen(path);
    for (; *s && n + 4 < size; ++s) {
        const unsigned char c = (unsigned char) *s;
        if (isalnum(c) || strchr("-._~/", c)) {
            path[n++] = (char) c;
        } else {
            n += (size_t) snprintf(path + n, size - n, "%%%02X", c);
        }
    }
    path[n] = '\0';
}

/*********************************************************************************
 Files
**********************************************************************************/

// Each command reads it, behind its arguments: a MM.INFO(GIT ...) in one empties 'git'.
static void git_read_token(void) {
    char dir[PATH_MAX];
    if (FAILED(file_get_config_dir(dir, sizeof(dir)))) return;
    snprintf(git.token_file, sizeof(git.token_file), "%.*s/" TOKEN_FILE, PATH_MAX - 16, dir);
    FILE *file = fopen(git.token_file, "rb");
    if (!file) return;
    if (!fgets(git.token, sizeof(git.token), file)) git.token[0] = '\0';
    fclose(file);
    git.token[strcspn(git.token, "\r\n \t")] = '\0';
}

static void git_local_name(char *out, const char *path) {
    if (snprintf(out, MAX_PATH, "%s/%s", git.dir, path) >= MAX_PATH) git_fail("The name is too long");
}

/** Can a file of the repository be here? None may be beside the folder, nor be GIT's own record or git's. */
static bool git_name_ok(const char *path) {
    if (strlen(path) >= MAX_NAME || !*path) return false;
    for (const char *p = path; *p; ++p) {
        if ((unsigned char) *p < 32 || *p == 127 || *p == '\\') return false;  // a '\' is a '/' to path.c
    }
    for (const char *p = path; ; ) {
        const size_t length = strcspn(p, "/");
        if (length == 0 || (length == 1 && *p == '.') || (length == 2 && strncmp(p, "..", 2) == 0)
                || (length == 4 && strncasecmp(p, ".git", 4) == 0)
                || strncasecmp(p, STATE_FILE, sizeof(STATE_FILE) - 1) == 0) return false;
        if (!p[length]) return true;
        p += length + 1;
    }
}

/** Is it LF at the end of its lines alone, in text? */
static bool git_is_lf(const char *data, size_t size) {
    if (memchr(data, 0, size < 8000 ? size : 8000)) return false;
    for (size_t i = 0; i + 1 < size; ++i) {
        if (data[i] == '\r' && data[i + 1] == '\n') return false;
    }
    return true;
}

/** Reads a file of the folder into git.file, as the repository has it. */
static size_t git_read_file(const char *path, char eol) {
    char name[MAX_PATH];
    git_local_name(name, path);
    free(git.file);
    git.file = NULL;
    FILE *file = fopen(name, "rb");
    if (!file) git_fail("Cannot open %s", path);
    struct stat st;
    size_t size = 0;
    bool ok = fstat(fileno(file), &st) == 0;
    if (ok) {
        git.file = malloc((size_t) st.st_size + 1);
        ok = git.file && (size = fread(git.file, 1, (size_t) st.st_size, file)) == (size_t) st.st_size;
    }
    fclose(file);
    if (!ok) git_fail("Cannot read %s", path);
    if (eol != 'L') return size;
    size_t n = 0;
    for (size_t i = 0; i < size; ++i) {
        if (git.file[i] == '\r' && i + 1 < size && git.file[i + 1] == '\n') continue;
        git.file[n++] = git.file[i];
    }
    return n;
}

static void git_hash_file(Entry *e) {
    const size_t size = git_read_file(e->path, e->eol);
    git_hash(git.file, size, e->newsha);
    free(git.file);
    git.file = NULL;
}

/** Is there anything of that name in the folder? */
static bool git_is_there(const char *path) {
    char name[MAX_PATH];
    struct stat st;
    git_local_name(name, path);
    return lstat(name, &st) == 0;
}

/** A file of GitHub's cannot be where a folder is, unless that is empty. */
static void git_make_room(const char *path) {
    char name[MAX_PATH];
    struct stat st;
    git_local_name(name, path);
    if (lstat(name, &st) != 0 || !S_ISDIR(st.st_mode)) return;
    if (rmdir(name) != 0) git_fail("%.100s is a folder here, and a file on GitHub", path);
}

/** What is behind a symbolic link is not the repository's: stops if a folder of the path is one. */
static void git_check_folders(const char *path) {
    char name[MAX_PATH], folder[MAX_NAME];
    struct stat st;
    for (const char *p = strchr(path, '/'); p; p = strchr(p + 1, '/')) {
        snprintf(folder, sizeof(folder), "%.*s", (int) (p - path), path);
        git_local_name(name, folder);
        if (lstat(name, &st) != 0) return;
        if (S_ISLNK(st.st_mode)) git_fail("%.100s is a symbolic link here, and a folder on GitHub", folder);
    }
}

/** Gets a file from GitHub and writes it as 'to' in the folder. Its line endings here, given those it had. */
static char git_fetch(const RemoteEntry *r, const char *to, char eol) {
    char path[STRINGSIZE * 2], name[MAX_PATH], parent[MAX_PATH], part[MAX_PATH], sha[41];
    snprintf(path, sizeof(path), "/repos/%s/git/blobs/%s", git.repo, r->sha);
    if (git_request("GET", path, NULL, "application/vnd.github.raw+json") != 200) {
        git_fail("%.80s: GitHub said %ld, %s", r->path, git.status, git_message());
    }
    const char *data = git.body.data;
    const size_t size = git.body.size;
    git_hash(data, size, sha);
    if (strcmp(sha, r->sha) != 0) git_fail("%.100s arrived damaged (its hash is not GitHub's)", r->path);
    if (eol == 'L' && !git_is_lf(data, size)) eol = '-';

    git_local_name(name, to);
    if (FAILED(path_get_parent(name, parent, sizeof(parent))) || FAILED(path_mkdir(parent))) {
        git_fail("Cannot make the folder of %.100s", to);
    }
    // Beside it first: what cannot be written whole changes nothing.
    git_local_name(part, PART_FILE);
    FILE *file = fopen(part, "wb");
    if (!file) git_fail("Cannot write %.100s", to);
    bool ok = true;
    struct stat old;
    if (lstat(name, &old) == 0 && S_ISREG(old.st_mode)) (void) fchmod(fileno(file), old.st_mode & 07777);
    if (eol == 'L') {
        for (size_t i = 0; ok && i < size; ++i) {
            if (data[i] == '\n') ok = fputc('\r', file) != EOF;
            ok = ok && fputc(data[i], file) != EOF;
        }
    } else {
        ok = fwrite(data, 1, size, file) == size;
    }
    if (r->exec == '7') {
        struct stat st;
        if (fstat(fileno(file), &st) == 0) {
            (void) fchmod(fileno(file), st.st_mode | ((st.st_mode & 0444) >> 2));  // for those who can read it
        }
    }
    if (fclose(file) != 0) ok = false;
    if (!ok || rename(part, name) != 0) {
        (void) remove(part);
        git_fail("Cannot write %.100s", to);
    }
    return eol;
}

/*********************************************************************************
 .cmm2git
**********************************************************************************/

static Entry *git_add_entry(const char *path) {
    if (git.count == git.capacity) {
        const int capacity = git.capacity ? git.capacity * 2 : 64;
        git.entries = git_alloc(git.entries, (size_t) capacity * sizeof(Entry));
        git.capacity = capacity;
    }
    char *copy = git_strdup(path);
    Entry *e = &git.entries[git.count++];
    memset(e, 0, sizeof(*e));
    e->path = copy;
    e->eol = '-';
    e->exec = '6';
    return e;
}

static Entry *git_find_entry(const char *path) {
    for (int i = 0; i < git.count; ++i) {
        if (strcmp(git.entries[i].path, path) == 0) return &git.entries[i];
    }
    return NULL;
}

/** Is "owner/name" the name of a repository? */
static bool git_repo_ok(const char *repo) {
    const char *slash = strchr(repo, '/');
    if (!slash || slash == repo || !slash[1] || strchr(slash + 1, '/')) return false;
    if (strcmp(slash, "/.") == 0 || strcmp(slash, "/..") == 0 || *repo == '.') return false;
    for (const char *p = repo; *p; ++p) {
        if (!isalnum((unsigned char) *p) && !strchr("-._/", *p)) return false;
    }
    return true;
}

static bool git_sha_ok(const char *sha) {
    return strlen(sha) == 40 && strspn(sha, "0123456789abcdef") == 40;
}

/** Reads the record of the current directory, or of the nearest one above it. */
static void git_load_state(void) {
    char name[MAX_PATH], line[MAX_NAME + 100];
    if (!getcwd(git.dir, sizeof(git.dir))) git_fail("The current directory cannot be read");
    for (;;) {
        if (strcmp(git.dir, "/") == 0) git.dir[0] = '\0';
        git_local_name(name, STATE_FILE);
        if (path_is_regular(name)) break;
        char *slash = strrchr(git.dir, '/');
        if (!slash) git_fail("Not a GIT folder: GIT CLONE one, then CHDIR to it");
        *slash = '\0';
    }
    FILE *file = fopen(name, "rb");
    if (!file) git_fail("Cannot open %s", name);
    bool ok = true;
    while (ok && fgets(line, sizeof(line), file)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '#' || line[0] == '\0') continue;
        if (strncmp(line, "repo ", 5) == 0) {
            snprintf(git.repo, sizeof(git.repo), "%.250s", line + 5);
        } else if (strncmp(line, "branch ", 7) == 0) {
            snprintf(git.branch, sizeof(git.branch), "%.250s", line + 7);
        } else if (strncmp(line, "commit ", 7) == 0) {
            if (strcmp(line + 7, "none") != 0) snprintf(git.commit, sizeof(git.commit), "%.40s", line + 7);
        } else if (strncmp(line, "tree ", 5) == 0) {
            if (strcmp(line + 5, "none") != 0) snprintf(git.tree, sizeof(git.tree), "%.40s", line + 5);
        } else if (strlen(line) > 44 && line[40] == ' ' && line[43] == ' ') {
            line[40] = '\0';
            ok = git_sha_ok(line) && git_name_ok(line + 44);
            if (!ok) break;
            Entry *e = git_add_entry(line + 44);
            strcpy(e->sha, line);
            e->eol = line[41];
            e->exec = line[42];
        }
    }
    fclose(file);
    if (!ok || !git_repo_ok(git.repo) || !git.branch[0] || (git.commit[0] && !git_sha_ok(git.commit))
            || (git.tree[0] && !git_sha_ok(git.tree))) {
        git_fail("%s is damaged", name);
    }
}

static void git_save_state(void) {
    char name[MAX_PATH], new_name[MAX_PATH];
    git_local_name(name, STATE_FILE);
    git_local_name(new_name, STATE_FILE ".new");
    FILE *file = fopen(new_name, "wb");
    if (!file) git_fail("Cannot write %s", new_name);
    fprintf(file, "# GIT's record of this folder (MMBasic's GIT command): do not change it\r\n");
    fprintf(file, "repo %s\r\nbranch %s\r\ncommit %s\r\ntree %s\r\n", git.repo, git.branch,
            git.commit[0] ? git.commit : "none", git.tree[0] ? git.tree : "none");
    for (int i = 0; i < git.count; ++i) {
        const Entry *e = &git.entries[i];
        if (e->sha[0]) fprintf(file, "%s %c%c %s\r\n", e->sha, e->eol, e->exec, e->path);
    }
    const bool ok = !ferror(file);
    if (fclose(file) != 0 || !ok || rename(new_name, name) != 0) git_fail("Cannot write %s", name);
}

/*********************************************************************************
 The branch on GitHub
**********************************************************************************/

/** The commit the branch is at now; false if the repository is empty, it has none yet. */
static bool git_branch_commit(char sha[41]) {
    char path[STRINGSIZE * 5];
    snprintf(path, sizeof(path), "/repos/%s/git/ref/heads/", git.repo);
    git_url_add(path, sizeof(path), git.branch);
    const long status = git_request("GET", path, NULL, NULL);
    sha[0] = '\0';
    if (status == 409 && strstr(git_message(), "empty")) return false;
    if (status == 404) git_fail("Branch %.80s: not found (is the token right?)", git.branch);
    if (status != 200) git_fail("Branch %.80s: GitHub said %ld, %s", git.branch, status, git_message());
    if (!json_sha(json_get(json_get(git.body.data, "object"), "sha"), sha)) {
        git_fail("GitHub gave no commit for %.100s", git.branch);
    }
    return true;
}

/** The folder's commit, as STATUS and PULL name it. */
static const char *git_commit_name(void) {
    static char name[48];
    if (!git.commit[0]) return "no commit yet (an empty repository)";
    snprintf(name, sizeof(name), "commit %.7s", git.commit);
    return name;
}

static bool git_same_name(const char *a, const char *b);

/** The files of a commit, into git.remote. How many are left out. */
static int git_read_tree(const char *commit, char tree[41]) {
    char path[STRINGSIZE * 2], name[MAX_NAME + 100], type[16], mode[16];
    int skipped = 0;
    snprintf(path, sizeof(path), "/repos/%s/git/commits/%s", git.repo, commit);
    git_request_ok("GET", path, NULL, "The commit");
    if (!json_sha(json_get(json_get(git.body.data, "tree"), "sha"), tree)) {
        git_fail("GitHub gave no tree for the commit");
    }
    snprintf(path, sizeof(path), "/repos/%s/git/trees/%s?recursive=1", git.repo, tree);
    git_request_ok("GET", path, NULL, "The tree");
    const char *truncated = json_get(git.body.data, "truncated");
    if (truncated && strncmp(truncated, "true", 4) == 0) {
        git_fail("The repository has more files than GitHub lists at once");
    }
    const char *list = json_get(git.body.data, "tree");
    if (!list || *list != '[' || !json_is_whole(list)) git_fail("GitHub's list of the files is incomplete");
    for (const char *p = json_first(list); p; p = json_next(p)) {
        json_string(json_get(p, "type"), type, sizeof(type));
        if (strcmp(type, "tree") == 0) continue;
        json_string(json_get(p, "path"), name, sizeof(name));
        json_string(json_get(p, "mode"), mode, sizeof(mode));
        const char *why = strcmp(type, "blob") != 0 ? "a submodule"
                : strcmp(mode, "120000") == 0 ? "a symbolic link"
                : !git_name_ok(name) ? "a name it cannot have here" : NULL;
        for (int i = 0; !why && i < git.remote_count; ++i) {
            if (git_same_name(git.remote[i].path, name)) why = "the same name here as another file";
        }
        if (why) {
            git_say("  skipped: %s (%s)\r\n", name, why);
            ++skipped;
            continue;
        }
        if (git.remote_count == git.remote_capacity) {
            const int capacity = git.remote_capacity ? git.remote_capacity * 2 : 64;
            git.remote = git_alloc(git.remote, (size_t) capacity * sizeof(RemoteEntry));
            git.remote_capacity = capacity;
        }
        char *copy = git_strdup(name);
        RemoteEntry *r = &git.remote[git.remote_count++];
        r->path = copy;
        r->exec = strcmp(mode, "100755") == 0 ? '7' : '6';
        if (!json_sha(json_get(p, "sha"), r->sha)) git_fail("GitHub gave no hash for %.100s", name);
    }
    return skipped;
}

/*********************************************************************************
 The folder now
**********************************************************************************/

/** Are two names of files the same one here? */
static bool git_same_name(const char *a, const char *b) {
#if defined(__APPLE__)
    return strcasecmp(a, b) == 0;
#else
    return strcmp(a, b) == 0;
#endif
}

/** Is a file one that GIT does not send? */
static bool git_ignored(const char *name) {
    size_t length = strlen(name);
    while (length > 0 && isdigit((unsigned char) name[length - 1])) --length;
    return strcmp(name, ".DS_Store") == 0                                   // the Finder's
            || (length > 7 && strncmp(name + length - 7, ".remote", 7) == 0);  // PULL's copies of GitHub's
}

/** Adds the files under a directory that the record does not have; symbolic links are left out. */
static int git_scan(const char *relative, int known) {
    char path[MAX_PATH], name[MAX_NAME + NAME_MAX + 2];
    struct dirent **list = NULL;
    git_local_name(path, relative);
    const int n = scandir(path, &list, NULL, alphasort);
    // Copied first: an error below would lose the list.
    // In one block, as there are 256 at most.
    size_t size = 0;
    for (int i = 0; i < n; ++i) size += sizeof(char *) + strlen(list[i]->d_name) + 1;
    char **names = n > 0 ? GetTempMemory((int) size) : NULL;
    char *next = (char *) (names + max(n, 0));
    for (int i = 0; i < n; ++i) {
        names[i] = strcpy(next, list[i]->d_name);
        next += strlen(next) + 1;
        free(list[i]);
    }
    free(list);
    int found = 0;
    for (int i = 0; i < n; ++i) {
        if (strcmp(names[i], ".") == 0 || strcmp(names[i], "..") == 0) continue;
        snprintf(name, sizeof(name), "%s%s%s", relative, *relative ? "/" : "", names[i]);
        if (!git_name_ok(name) || git_ignored(names[i])) continue;
        git_local_name(path, name);
        struct stat st;
        if (lstat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            found += git_scan(name, known);
        } else if (S_ISREG(st.st_mode)) {
            bool have = false;
            for (int j = 0; !have && j < known; ++j) have = git_same_name(git.entries[j].path, name);
            if (have) continue;
            Entry *e = git_add_entry(name);
            e->state = 'N';
            if (st.st_mode & 0100) e->exec = '7';
            ++found;
        }
    }
    if (names) ClearSpecificTempMemory(names);
    return found;
}

/** Finds the state of every file. How many are not as they were. */
static int git_find_changes(void) {
    char name[MAX_PATH];
    const int known = git.count;
    int changes = 0;
    for (int i = 0; i < known; ++i) {
        Entry *e = &git.entries[i];
        git_local_name(name, e->path);
        if (!path_is_regular(name)) {
            e->state = 'D';
            ++changes;
            continue;
        }
        git_hash_file(e);
        if (strcmp(e->newsha, e->sha) != 0) {
            e->state = 'M';
            ++changes;
        }
        git_background();
    }
    changes += git_scan("", known);
    for (int i = known; i < git.count; ++i) {
        git_hash_file(&git.entries[i]);
        git_background();
    }
    return changes;
}

/*********************************************************************************
 The commands
**********************************************************************************/

/** GIT CLONE "owner/repo" [, branch$] [, folder$] */
static void git_clone(const char *p) {
    char tree[41], path[STRINGSIZE * 2], folder[STRINGSIZE];
    const long long start = git_now_ms();
    getargs(&p, 5, DELIM_COMMA);
    if (argc < 1 || !*argv[0]) git_fail("GIT CLONE \"owner/repo\" [, branch$] [, folder$]");
    const char *repo = getCstring(argv[0]);
    const char *branch = (argc >= 3 && *argv[2]) ? getCstring(argv[2]) : NULL;
    const bool has_folder = argc >= 5 && *argv[4];
    if (has_folder) ON_FAILURE_ERROR(parse_filename(argv[4], folder, sizeof(folder)));
    git_read_token();
    snprintf(git.repo, sizeof(git.repo), "%s", repo);
    if (branch) snprintf(git.branch, sizeof(git.branch), "%s", branch);
    if (!strchr(git.repo, '/')) git_fail("The repository is owner/name");
    if (!git_repo_ok(git.repo)) git_fail("%s is not a repository's name", git.repo);
    if (!has_folder) {
        snprintf(folder, sizeof(folder), "%s", strchr(git.repo, '/') + 1);
    }
    if (folder[0] == '/') {
        snprintf(git.dir, sizeof(git.dir), "%s", folder);
    } else {
        char cwd[PATH_MAX];
        if (!getcwd(cwd, sizeof(cwd)) || strlen(cwd) + strlen(folder) + 2 > sizeof(git.dir)) {
            git_fail("The current directory cannot be read");
        }
        char joined[PATH_MAX + STRINGSIZE + 1];
        snprintf(joined, sizeof(joined), "%s/%s", cwd, folder);
        ON_FAILURE_ERROR(path_munge(joined, git.dir, sizeof(git.dir)));
    }

    char name[MAX_PATH];
    git_local_name(name, STATE_FILE);
    if (path_exists(name)) git_fail("%s is a GIT folder already: GIT PULL there", git.dir);
    if (path_exists(git.dir)) {  // an empty folder may be cloned into
        DIR *dir = opendir(git.dir);
        bool any = !dir;
        for (struct dirent *d; dir && !any && (d = readdir(dir)); ) {
            any = strcmp(d->d_name, ".") != 0 && strcmp(d->d_name, "..") != 0;
        }
        if (dir) closedir(dir);
        if (any) git_fail("%s is there already, and not empty", git.dir);
    }
    if (!git.branch[0]) {
        snprintf(path, sizeof(path), "/repos/%s", git.repo);
        git_request_ok("GET", path, NULL, git.repo);
        if (json_string(json_get(git.body.data, "default_branch"), git.branch, sizeof(git.branch)) <= 0) {
            git_fail("GitHub gave no default branch");
        }
    }
    const bool empty = !git_branch_commit(git.commit);
    const int skipped = empty ? 0 : git_read_tree(git.commit, tree);
    if (FAILED(path_mkdir(git.dir))) git_fail("Cannot make %s", git.dir);
    if (empty) {
        git_save_state();
        git_say("Cloned %s into %s: the repository is empty (branch %s). GIT PUSH sends this folder's files as "
                "its first commit\r\n", git.repo, git.dir, git.branch);
        return;
    }
    strcpy(git.tree, tree);
    const int n = git.remote_count;
    size_t bytes = 0;
    git_say("Cloning %s, branch %s, commit %.7s: %d file%s\r\n", git.repo, git.branch, git.commit, n, n == 1 ? "" : "s");
    for (int i = 0; i < n; ++i) {
        const RemoteEntry *r = &git.remote[i];
        git_fetch(r, r->path, '-');
        Entry *e = git_add_entry(r->path);
        strcpy(e->sha, r->sha);
        e->exec = r->exec;
        bytes += git.body.size;
        git_say("  %s\r\n", r->path);
    }
    git_save_state();
    git_say("%d file%s, %zu bytes in %lld ms into %s%s\r\n", n, n == 1 ? "" : "s", bytes, git_now_ms() - start, git.dir,
            skipped ? " (some skipped: see above)" : "");
}

/** GIT STATUS */
static void git_status(const char *p) {
    checkend(p);
    git_load_state();
    const int n = git_find_changes();
    git_say("%s, branch %s, %s, in %s\r\n", git.repo, git.branch, git_commit_name(), *git.dir ? git.dir : "/");
    for (int i = 0; i < git.count; ++i) {
        const Entry *e = &git.entries[i];
        if (!e->state) continue;
        git_say("  %s %s\r\n", e->state == 'M' ? "changed:" : e->state == 'N' ? "new:    " : "deleted:", e->path);
    }
    if (n) {
        git_say("%d change%s: GIT PUSH \"message\" sends %s\r\n", n, n == 1 ? "" : "s", n == 1 ? "it" : "them");
    } else {
        git_say("No changes\r\n");
    }
}

/** GIT PULL */
static void git_pull(const char *p) {
    char now[41], tree[41], remote_name[MAX_NAME + 16];
    int updated = 0, deleted = 0, conflicts = 0;
    const long long start = git_now_ms();
    checkend(p);
    git_read_token();
    git_load_state();
    git_find_changes();
    if (!git_branch_commit(now)) {
        if (git.commit[0]) git_fail("The repository on GitHub has no commit now");
        git_say("Already up to date: the repository is empty\r\n");
        return;
    }
    if (strcmp(now, git.commit) == 0) {
        git_say("Already up to date: commit %.7s\r\n", now);
        return;
    }
    git_read_tree(now, tree);
    git_say("Pulling %s, branch %s: %s to commit %.7s\r\n", git.repo, git.branch, git_commit_name(), now);
    for (int i = 0; i < git.count; ++i) git_check_folders(git.entries[i].path);
    for (int i = 0; i < git.remote_count; ++i) git_check_folders(git.remote[i].path);
    for (int i = 0; i < git.count; ++i) {                // first what GitHub no longer has: a new name may need its place
        Entry *e = &git.entries[i];
        bool there = !e->sha[0];
        for (int j = 0; !there && j < git.remote_count; ++j) there = strcmp(git.remote[j].path, e->path) == 0;
        if (there) continue;
        if (e->state == 0) {
            char name[MAX_PATH];
            git_local_name(name, e->path);
            if (remove(name) != 0) git_fail("Cannot delete %s", e->path);
            git_say("  deleted: %s\r\n", e->path);
            ++deleted;
        } else if (e->state != 'D') {
            git_say("  deleted on GitHub, changed here: %s (kept)\r\n", e->path);
        }
        e->sha[0] = '\0';
    }
    for (int i = 0; i < git.remote_count; ++i) {
        const RemoteEntry *r = &git.remote[i];
        Entry *e = git_find_entry(r->path);
        if (e && strcmp(e->sha, r->sha) == 0) continue;  // the same on GitHub as it was
        if (!e) git_make_room(r->path);
        if (e ? e->state == 0 : !git_is_there(r->path)) {  // new or changed on GitHub alone
            const char eol = git_fetch(r, r->path, e ? e->eol : '-');
            git_say("  %s %s\r\n", e ? "updated:" : "new:    ", r->path);
            if (!e) e = git_add_entry(r->path);
            e->eol = eol;
            ++updated;
        } else if (e && e->state != 'D' && strcmp(e->newsha, r->sha) == 0) {
            // the same change on both sides
        } else {                                         // changed on both sides: GitHub's beside it
            snprintf(remote_name, sizeof(remote_name), "%s.remote", r->path);
            for (int n = 2; git_is_there(remote_name); ++n) {
                snprintf(remote_name, sizeof(remote_name), "%s.remote%d", r->path, n);
            }
            git_fetch(r, remote_name, e ? e->eol : '-');
            if (!e) e = git_add_entry(r->path);
            git_say("  both changed: %s (GitHub's is %s)\r\n", r->path, remote_name);
            ++conflicts;
        }
        strcpy(e->sha, r->sha);  // The next PUSH sends what this folder has.
        e->exec = r->exec;
        e->state = 0;
    }
    strcpy(git.commit, now);
    strcpy(git.tree, tree);
    git_save_state();
    git_say("%d file%s updated, %d deleted, %d changed on both sides, in %lld ms\r\n", updated, updated == 1 ? "" : "s",
            deleted, conflicts, git_now_ms() - start);
}

/** Empty text for a request; that of the last one is freed. */
static Bytes *git_json(void) {
    static Bytes json;
    free(json.data);
    memset(&json, 0, sizeof(json));
    return &json;
}

/** Sends a file in base64: 'json' has what comes before it. */
static void git_send_file(const char *method, const char *path, Bytes *json, const Entry *e) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const size_t size = git_read_file(e->path, e->eol);
    const uint8_t *in = (const uint8_t *) git.file;
    for (size_t i = 0; i < size && !json->full; i += 3) {
        const int left = size - i > 2 ? 3 : (int) (size - i);
        const uint32_t v = (uint32_t) in[i] << 16 | (left > 1 ? (uint32_t) in[i + 1] << 8 : 0) | (left > 2 ? in[i + 2] : 0);
        const char out[4] = { digits[v >> 18], digits[v >> 12 & 63], left > 1 ? digits[v >> 6 & 63] : '=',
                              left > 2 ? digits[v & 63] : '=' };
        git_append(json, out, sizeof(out));
    }
    git_append_text(json, "\"}");
    if (git_request(method, path, json, NULL) == 201) return;
    if (git.status == 409 || git.status == 422) {
        if (strcmp(method, "PUT") == 0) git_fail("GIT PULL first: the repository has a commit now");
    }
    if (git.status == 404) git_fail("%.100s: not found (may the token write?)", e->path);
    git_fail("%.80s: GitHub said %ld, %s", e->path, git.status, git_message());
}

static void git_check_sent(const char *sha, const Entry *e) {
    char got[41];
    if (!json_sha(sha, got) || strcmp(got, e->newsha) != 0) {
        git_fail("%.100s: GitHub's hash of it is not GIT's (was it changed just now?)", e->path);
    }
}

/**
 * The first commit of an empty repository, with one file, made by GitHub's contents API: the one for trees and
 * commits does not work there yet.
 */
static void git_push_first(const Entry *e, const char *message, char commit[41], char tree[41]) {
    char path[MAX_NAME * 3 + STRINGSIZE * 2];
    snprintf(path, sizeof(path), "/repos/%s/contents/", git.repo);
    git_url_add(path, sizeof(path), e->path);
    Bytes *json = git_json();
    git_append_text(json, "{\"message\":\"");
    git_append_json(json, message);
    git_append_text(json, "\",\"branch\":\"");
    git_append_json(json, git.branch);
    git_append_text(json, "\",\"content\":\"");
    git_send_file("PUT", path, json, e);
    git_check_sent(json_get(json_get(git.body.data, "content"), "sha"), e);
    const char *c = json_get(git.body.data, "commit");
    if (!json_sha(json_get(c, "sha"), commit) || !json_sha(json_get(json_get(c, "tree"), "sha"), tree)) {
        git_fail("GitHub gave no commit for %.100s", e->path);
    }
}

/** The changes as a tree and a commit of their own, on the folder's commit or, for an empty repository, on none. */
static void git_push_commit(const char *message, char commit[41], char tree[41]) {
    char path[STRINGSIZE * 2], mode[32];
    const char *comma = "";
    Bytes *json = git_json();
    git_append_text(json, "{");
    if (git.commit[0]) {
        git_append_text(json, "\"base_tree\":\"");
        git_append_text(json, git.tree);
        git_append_text(json, "\",");
    }
    git_append_text(json, "\"tree\":[");
    for (int i = 0; i < git.count; ++i) {
        const Entry *e = &git.entries[i];
        if (!e->state) continue;
        git_append_text(json, comma);
        git_append_text(json, "{\"path\":\"");
        git_append_json(json, e->path);
        snprintf(mode, sizeof(mode), "\",\"mode\":\"100%s\"", e->exec == '7' ? "755" : "644");
        git_append_text(json, mode);
        git_append_text(json, ",\"type\":\"blob\",\"sha\":");
        if (e->state == 'D') {
            git_append_text(json, "null}");
        } else {
            git_append_text(json, "\"");
            git_append_text(json, e->newsha);
            git_append_text(json, "\"}");
        }
        comma = ",";
    }
    git_append_text(json, "]}");
    snprintf(path, sizeof(path), "/repos/%s/git/trees", git.repo);
    git_request_ok("POST", path, json, "The new tree");
    if (!json_sha(json_get(git.body.data, "sha"), tree)) git_fail("GitHub gave no tree");

    json = git_json();
    git_append_text(json, "{\"message\":\"");
    git_append_json(json, message);
    git_append_text(json, "\",\"tree\":\"");
    git_append_text(json, tree);
    git_append_text(json, "\",\"parents\":[");
    if (git.commit[0]) {
        git_append_text(json, "\"");
        git_append_text(json, git.commit);
        git_append_text(json, "\"");
    }
    git_append_text(json, "]}");
    snprintf(path, sizeof(path), "/repos/%s/git/commits", git.repo);
    git_request_ok("POST", path, json, "The commit");
    if (!json_sha(json_get(git.body.data, "sha"), commit)) git_fail("GitHub gave no commit");
}

/** GIT PUSH "message" */
static void git_push(const char *p) {
    char message[STRINGSIZE], now[41], tree[41], commit[41], first_commit[41] = "", path[STRINGSIZE * 5];
    const long long start = git_now_ms();
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) git_fail("GIT PUSH \"message\"");
    snprintf(message, sizeof(message), "%s", getCstring(argv[0]));
    if (!message[0]) git_fail("GIT PUSH needs a message");
    git_read_token();
    if (!git.token[0]) git_fail("GIT PUSH needs a GitHub token, the first line of %s", git.token_file);
    git_load_state();
    const int n = git_find_changes();
    if (n == 0) {
        git_say("No changes to push\r\n");
        return;
    }
    const bool root = !git.commit[0];  // This push makes the first commit.
    if (git_branch_commit(now)) {
        if (strcmp(now, git.commit) != 0) git_fail("GIT PULL first: the branch has moved on GitHub");
    } else if (!root) {
        git_fail("The repository on GitHub has no commit now");
    }
    snprintf(path, sizeof(path), "/repos/%s/git/blobs", git.repo);
    for (int i = 0; i < git.count; ++i) {
        const Entry *e = &git.entries[i];
        if (e->state != 'M' && e->state != 'N') continue;
        if (root && !first_commit[0]) {
            git_say("  sending %s, the repository's first commit\r\n", e->path);
            git_push_first(e, message, first_commit, tree);
            continue;
        }
        git_say("  sending %s\r\n", e->path);
        Bytes *json = git_json();
        git_append_text(json, "{\"encoding\":\"base64\",\"content\":\"");
        git_send_file("POST", path, json, e);
        git_check_sent(json_get(git.body.data, "sha"), e);
    }
    if (root && n == 1) {
        strcpy(commit, first_commit);  // That commit is the push.
    } else {
        git_push_commit(message, commit, tree);
        // The branch moves to it, which GitHub refuses if it has moved since. The first commit of an empty
        // repository gives way to this one, which has every file: that takes force, and only while the branch is
        // still where GIT put it.
        if (root && (!git_branch_commit(now) || strcmp(now, first_commit) != 0)) {
            git_fail("GIT PULL first: someone pushed while this push was made");
        }
        snprintf(path, sizeof(path), "/repos/%s/git/refs/heads/", git.repo);
        git_url_add(path, sizeof(path), git.branch);
        Bytes *json = git_json();
        git_append_text(json, "{\"sha\":\"");
        git_append_text(json, commit);
        git_append_text(json, root ? "\",\"force\":true}" : "\",\"force\":false}");
        const long status = git_request("PATCH", path, json, NULL);
        if (status == 422) git_fail("GIT PULL first: the branch moved on GitHub while pushing");
        if (status != 200) git_fail("The branch: GitHub said %ld, %s", status, git_message());
    }
    strcpy(git.commit, commit);
    strcpy(git.tree, tree);
    for (int i = 0; i < git.count; ++i) {
        Entry *e = &git.entries[i];
        if (e->state == 'D') {
            e->sha[0] = '\0';
        } else if (e->state) {
            strcpy(e->sha, e->newsha);
        }
    }
    git_save_state();
    git_say("Pushed %d change%s as commit %.7s to %s, branch %s%s, in %lld ms\r\n", n, n == 1 ? "" : "s", commit, git.repo,
            git.branch, root ? " (its first)" : "", git_now_ms() - start);
}

/** GIT LOG [n] */
static void git_log(const char *p) {
    char path[STRINGSIZE * 5], sha[48], date[32], who[64], message[120];
    skipspace(p);
    const int n = parse_is_end(p) ? 10 : (int) getint(p, 1, 100);
    git_read_token();
    git_load_state();
    snprintf(path, sizeof(path), "/repos/%s/commits?per_page=%d&sha=", git.repo, n);
    git_url_add(path, sizeof(path), git.branch);
    const long status = git_request("GET", path, NULL, NULL);
    if (status == 409 && strstr(git_message(), "empty")) {
        git_say("No commits: the repository is empty\r\n");
        return;
    }
    if (status == 404) git_fail("The log: not found (is the token right?)");
    if (status != 200) git_fail("The log: GitHub said %ld, %s", status, git_message());
    for (const char *e = json_first(git.body.data); e; e = json_next(e)) {
        const char *c = json_get(e, "commit");
        json_string(json_get(e, "sha"), sha, sizeof(sha));
        json_string(json_get(json_get(c, "author"), "date"), date, sizeof(date));
        json_string(json_get(json_get(c, "author"), "name"), who, sizeof(who));
        json_string(json_get(c, "message"), message, sizeof(message));
        message[strcspn(message, "\r\n")] = '\0';
        git_say("%.7s %.10s %-16.16s %s%s\r\n", sha, date, who, message,
                strcmp(sha, git.commit) == 0 ? "  <- this folder" : "");
    }
}

/** MM.INFO(GIT STATUS | BRANCH | REPO | COMMIT) */
void cmd_git_info(const char *p) {
    git_release();  // what an error of an event's has left
    git_load_state();
    const char *q, *value = NULL;
    if ((q = checkstring(p, "STATUS"))) {
        g_rtn_type = T_INT;
        g_integer_rtn = git_find_changes();
    } else if ((q = checkstring(p, "BRANCH"))) {
        value = git.branch;
    } else if ((q = checkstring(p, "REPO"))) {
        value = git.repo;
    } else if ((q = checkstring(p, "COMMIT"))) {
        git.commit[7] = '\0';
        value = git.commit;
    } else {
        git_fail("MM.INFO(GIT STATUS | BRANCH | REPO | COMMIT)");
    }
    if (!parse_is_end(q)) git_fail("MM.INFO(GIT STATUS | BRANCH | REPO | COMMIT)");
    if (value) {
        g_rtn_type = T_STR;
        g_string_rtn = GetTempStrMemory();
        strcpy(g_string_rtn, value);
        CtoM(g_string_rtn);
    }
    git_release();
}

/** GIT CLONE | STATUS | PULL | PUSH | LOG | CLOSE */
void cmd_git(void) {
    static const struct {
        const char *name;
        void (*fn)(const char *p);
    } commands[] = {
        { "CLONE", git_clone }, { "STATUS", git_status }, { "PULL", git_pull }, { "PUSH", git_push }, { "LOG", git_log },
    };
    const char *p;
    git_release();
    git_json();
    if ((p = checkstring(cmdline, "CLOSE"))) {  // The CMM2's lets go of its module.
        checkend(p);
        return;
    }
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        if ((p = checkstring(cmdline, commands[i].name))) {
            commands[i].fn(p);
            git_release();
            git_json();
            return;
        }
    }
    git_fail("GIT CLONE, STATUS, PULL, PUSH, LOG or CLOSE");
}

#endif  // !_WIN32
