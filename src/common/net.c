/*-*****************************************************************************

MMBasic for Linux (MMB4L)

net.c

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

#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <limits.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <SDL.h>

#include "error.h"
#include "events.h"
#include "mmb4l.h"
#include "mmtime.h"
#include "net.h"
#include "web.h"

#if !defined(MSG_NOSIGNAL)
#define MSG_NOSIGNAL  0  // a Mac's sockets have SO_NOSIGPIPE
#endif

void net_fail(const char *format, ...) {
    char message[MAXERRMSG];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    error_throw_ex(kError, "$", message);
    abort();  // not reached
}

int64_t net_now_ms(void) {
    return mmtime_now_ns() / 1000000;
}

void net_wait(int fd) {
    const int64_t began = net_now_ms();
    perform_background_tasks();
    struct pollfd p = { .fd = fd, .events = POLLIN };
    (void) poll(&p, fd == -1 ? 0 : 1, 5);
    web_hold_requests(net_now_ms() - began);
}

/*********************************************************************************
 Addresses
**********************************************************************************/

/** A name being looked up. getaddrinfo() cannot be interrupted: a thread waits for it, and Ctrl-C and the timeout work. */
typedef struct {
    char name[STRINGSIZE];
    struct in_addr address;
    bool found;
    SDL_atomic_t done;
    SDL_atomic_t holders;  // the thread and the statement: the last one frees it
} Lookup;

static void lookup_release(Lookup *job) {
    if (SDL_AtomicDecRef(&job->holders)) free(job);
}

static int lookup_run(void *data) {
    Lookup *job = data;
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *list = NULL;
    if (getaddrinfo(job->name, NULL, &hints, &list) == 0 && list) {
        job->address = ((struct sockaddr_in *) list->ai_addr)->sin_addr;
        job->found = true;
    }
    if (list) freeaddrinfo(list);
    SDL_AtomicSet(&job->done, 1);
    lookup_release(job);
    return 0;
}

struct in_addr net_find(const char *name, int timeout_ms) {
    static Lookup *job = NULL;  // left by a statement that Ctrl-C ended
    struct in_addr address;
    if (inet_pton(AF_INET, name, &address) == 1) return address;
    if (job) lookup_release(job);
    job = calloc(1, sizeof(*job));
    if (!job) net_fail("Not enough memory");
    snprintf(job->name, sizeof(job->name), "%s", name);
    SDL_AtomicSet(&job->holders, 2);
    SDL_Thread *thread = SDL_CreateThread(lookup_run, "lookup", job);
    if (!thread) {
        free(job);
        job = NULL;
        net_fail("Failed to convert web address");
    }
    SDL_DetachThread(thread);
    const int64_t end = net_now_ms() + timeout_ms;
    while (!SDL_AtomicGet(&job->done) && net_now_ms() < end) net_wait(-1);
    const bool done = SDL_AtomicGet(&job->done);
    const bool found = done && job->found;
    if (found) address = job->address;
    lookup_release(job);
    job = NULL;
    if (!found) net_fail(done ? "Cannot find the address of %s" : "No answer with the address of %s", name);
    return address;
}

const char *net_address(struct in_addr address) {
    static char text[INET_ADDRSTRLEN];
    return inet_ntop(AF_INET, &address, text, sizeof(text));
}

const char *net_own_address(void) {
    struct in_addr own = { 0 };
    // Connecting a socket for datagrams sends nothing, it only looks up the way there.
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in there = { .sin_family = AF_INET, .sin_port = htons(53) }, here;
    socklen_t size = sizeof(here);
    inet_pton(AF_INET, "192.0.2.1", &there.sin_addr);
    if (fd != -1) {
        if (connect(fd, (struct sockaddr *) &there, sizeof(there)) == 0
                && getsockname(fd, (struct sockaddr *) &here, &size) == 0) {
            own = here.sin_addr;
        }
        close(fd);
    }
    struct ifaddrs *list = NULL;
    if (!own.s_addr && getifaddrs(&list) == 0) {  // a network without a way out
        for (struct ifaddrs *i = list; i && !own.s_addr; i = i->ifa_next) {
            if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP)
                    && !(i->ifa_flags & IFF_LOOPBACK)) {
                own = ((struct sockaddr_in *) i->ifa_addr)->sin_addr;
            }
        }
        freeifaddrs(list);
    }
    return net_address(own);
}

struct sockaddr_in net_listen_address(int port) {
    const bool only_here = getenv("MMB4M_LOCALHOST") != NULL;
    return (struct sockaddr_in) { .sin_family = AF_INET, .sin_port = htons((uint16_t) port),
            .sin_addr.s_addr = htonl(only_here ? INADDR_LOOPBACK : INADDR_ANY) };
}

int net_udp(int port) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd == -1) return -1;
    const int on = 1;
    (void) setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
    (void) fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    (void) fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (port) {
        const struct sockaddr_in address = net_listen_address(port);
        if (bind(fd, (const struct sockaddr *) &address, sizeof(address)) == -1) {
            const int error = errno;
            close(fd);
            errno = error;
            return -1;
        }
    }
    return fd;
}

/*********************************************************************************
 TLS, by the system's libcurl, as GIT uses it
**********************************************************************************/

// The numbers are part of libcurl's interface.
#define CURLE_AGAIN                  81
#define CURLINFO_ACTIVESOCKET        0x50002C
#define CURLOPT_NOPROGRESS           43
#define CURLOPT_SSL_VERIFYPEER       64
#define CURLOPT_SSL_VERIFYHOST       81
#define CURLOPT_HTTP_VERSION         84
#define CURLOPT_NOSIGNAL             99
#define CURLOPT_IPRESOLVE            113
#define CURLOPT_CONNECT_ONLY         141
#define CURLOPT_CONNECTTIMEOUT_MS    156
#define CURLOPT_SSL_ENABLE_ALPN      226
#define CURLOPT_URL                  10002
#define CURLOPT_PROXY                10004
#define CURLOPT_ERRORBUFFER          10010
#define CURLOPT_CAINFO               10065
#define CURLOPT_CAPATH               10097
#define CURLOPT_XFERINFOFUNCTION     20219
#define CURL_FUNCTIONS(X) \
    X(int, global_init, (long)) \
    X(void *, easy_init, (void)) \
    X(int, easy_setopt, (void *, int, ...)) \
    X(int, easy_getinfo, (void *, int, ...)) \
    X(int, easy_perform, (void *)) \
    X(int, easy_send, (void *, const void *, size_t, size_t *)) \
    X(int, easy_recv, (void *, void *, size_t, size_t *)) \
    X(const char *, easy_strerror, (int)) \
    X(void, easy_cleanup, (void *))

static struct {
#define X(type, name, args)  type (*name) args;
    CURL_FUNCTIONS(X)
#undef X
} curl;

static char net_ca[PATH_MAX];

void net_set_ca(const char *filename) {
    snprintf(net_ca, sizeof(net_ca), "%s", filename);
}

static void load_curl(void) {
    static bool loaded = false;
    if (loaded) return;
#if defined(__APPLE__)
    static const char *const names[] = { "/usr/lib/libcurl.4.dylib" };
#else
    static const char *const names[] = { "libcurl.so.4", "libcurl-gnutls.so.4" };
#endif
    void *library = NULL;
    for (size_t i = 0; !library && i < sizeof(names) / sizeof(names[0]); ++i) {
        library = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    }
    if (!library) net_fail("TLS needs libcurl, which is not installed (%s)", names[0]);
#define X(type, name, args) \
    *(void **) &curl.name = dlsym(library, "curl_" #name); \
    if (!curl.name) net_fail("%s has no curl_%s", names[0], #name);
    CURL_FUNCTIONS(X)
#undef X
    if (curl.global_init(3L) != 0) net_fail("libcurl does not start");
    loaded = true;
}

static int stop_on_break(void *data, int64_t a, int64_t b, int64_t c, int64_t d) {
    events_pump();  // a window's Ctrl-C, and the end of MMBasic
    return SDL_AtomicGet(&MMAbort) != 0;
}

static void open_tls(NetConnection *c, const char *name, int port, int timeout_ms) {
    static char error[256];  // CURL_ERROR_SIZE; the handle keeps the pointer
    char url[STRINGSIZE + 32];
    load_curl();
    c->curl = curl.easy_init();
    if (!c->curl) net_fail("Not enough memory");
    snprintf(url, sizeof(url), "https://%s:%d/", name, port);
    error[0] = '\0';
    curl.easy_setopt(c->curl, CURLOPT_URL, url);
    curl.easy_setopt(c->curl, CURLOPT_CONNECT_ONLY, 1L);
    curl.easy_setopt(c->curl, CURLOPT_PROXY, "");
    curl.easy_setopt(c->curl, CURLOPT_NOSIGNAL, 1L);
    curl.easy_setopt(c->curl, CURLOPT_IPRESOLVE, 1L);
    curl.easy_setopt(c->curl, CURLOPT_HTTP_VERSION, 2L);
    curl.easy_setopt(c->curl, CURLOPT_SSL_ENABLE_ALPN, 0L);
    curl.easy_setopt(c->curl, CURLOPT_ERRORBUFFER, error);
    curl.easy_setopt(c->curl, CURLOPT_CONNECTTIMEOUT_MS, (long) timeout_ms);
    curl.easy_setopt(c->curl, CURLOPT_XFERINFOFUNCTION, stop_on_break);
    curl.easy_setopt(c->curl, CURLOPT_NOPROGRESS, 0L);
    curl.easy_setopt(c->curl, CURLOPT_SSL_VERIFYPEER, *net_ca ? 1L : 0L);
    curl.easy_setopt(c->curl, CURLOPT_SSL_VERIFYHOST, *net_ca ? 2L : 0L);
    if (*net_ca) {
        curl.easy_setopt(c->curl, CURLOPT_CAINFO, net_ca);
        curl.easy_setopt(c->curl, CURLOPT_CAPATH, NULL);
    }
    void (*before)(int) = signal(SIGPIPE, SIG_IGN);  // as in curl_transfer()
    const int result = curl.easy_perform(c->curl);
    signal(SIGPIPE, before);
    if (result == 0) curl.easy_getinfo(c->curl, CURLINFO_ACTIVESOCKET, &c->fd);
    if (result != 0 || c->fd == -1) {
        char reason[256];
        snprintf(reason, sizeof(reason), "%s", *error ? error : curl.easy_strerror(result));
        net_close(c);
        perform_background_tasks();  // Ctrl-C leaves here
        net_fail("TLS client error: %s", reason);
    }
}

/*********************************************************************************
 Connections
**********************************************************************************/

void net_open(NetConnection *c, const char *name, int port, int timeout_ms, bool tls) {
    c->fd = -1;
    c->curl = NULL;
    if (tls) {
        open_tls(c, name, port, timeout_ms);
        return;
    }
    const struct sockaddr_in there = { .sin_family = AF_INET, .sin_port = htons((uint16_t) port),
                                       .sin_addr = net_find(name, timeout_ms) };
    c->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (c->fd == -1) net_fail("Failed to open client: %s", strerror(errno));
    const int on = 1;
#if defined(SO_NOSIGPIPE)
    (void) setsockopt(c->fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
    (void) setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    (void) fcntl(c->fd, F_SETFL, fcntl(c->fd, F_GETFL) | O_NONBLOCK);
    (void) fcntl(c->fd, F_SETFD, FD_CLOEXEC);
    int error = connect(c->fd, (const struct sockaddr *) &there, sizeof(there)) == 0 ? 0 : errno;
    const int64_t end = net_now_ms() + timeout_ms;
    while (error == EINPROGRESS) {
        struct pollfd p = { .fd = c->fd, .events = POLLOUT };
        if (poll(&p, 1, 5) > 0) {
            socklen_t size = sizeof(error);
            (void) getsockopt(c->fd, SOL_SOCKET, SO_ERROR, &error, &size);
        } else if (net_now_ms() >= end) {
            net_close(c);
            net_fail("No response from client");
        } else {
            perform_background_tasks();
        }
    }
    if (error) {
        net_close(c);
        net_fail("Failed to open client: %s", strerror(error));
    }
}

bool net_is_open(const NetConnection *c) {
    return c->fd != -1;
}

/** libcurl's TLS library may write into a socket that is closed, which must not end MMBasic. */
static int curl_transfer(NetConnection *c, void *in, const void *out, size_t size, size_t *n) {
    void (*before)(int) = signal(SIGPIPE, SIG_IGN);
    const int result = in ? curl.easy_recv(c->curl, in, size, n) : curl.easy_send(c->curl, out, size, n);
    signal(SIGPIPE, before);
    return result;
}

int net_receive(NetConnection *c, void *data, size_t size) {
    if (c->fd == -1) return -1;
    if (size > INT_MAX) size = INT_MAX;
    if (c->curl) {
        size_t n = 0;
        const int result = curl_transfer(c, data, NULL, size, &n);
        return result == CURLE_AGAIN ? 0 : result == 0 && n > 0 ? (int) n : -1;
    }
    const ssize_t n = recv(c->fd, data, size, 0);
    if (n > 0) return (int) n;
    return n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
}

bool net_send(NetConnection *c, const void *data, size_t size, int idle_ms, bool background) {
    const char *p = data;
    int64_t held = net_now_ms(), end = held + idle_ms;
    while (size > 0) {
        if (c->fd == -1) return false;
        ssize_t sent = 0;
        if (c->curl) {
            size_t n = 0;
            const int result = curl_transfer(c, NULL, p, size, &n);
            if (result != 0 && result != CURLE_AGAIN) return false;
            sent = result == 0 ? (ssize_t) n : 0;
        } else {
            sent = send(c->fd, p, size, MSG_NOSIGNAL);
            if (sent == -1) {
                if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
                sent = 0;
            }
        }
        if (sent > 0) {
            p += sent;
            size -= (size_t) sent;
            end = net_now_ms() + idle_ms;
        } else {
            if (net_now_ms() >= end) return false;
            struct pollfd wait = { .fd = c->fd, .events = POLLOUT };
            (void) poll(&wait, 1, 5);
            if (background) {
                const int64_t now = net_now_ms();
                web_hold_requests(now - held);
                held = now;
                perform_background_tasks();
            }
        }
    }
    return true;
}

void net_close(NetConnection *c) {
    if (c->curl) {
        void (*before)(int) = signal(SIGPIPE, SIG_IGN);  // it says goodbye, as in curl_transfer()
        curl.easy_cleanup(c->curl);                      // closes the socket too
        signal(SIGPIPE, before);
    } else if (c->fd != -1) {
        close(c->fd);
    }
    c->curl = NULL;
    c->fd = -1;
}
