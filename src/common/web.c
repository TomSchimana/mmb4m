/*-*****************************************************************************

MMBasic for Linux (MMB4L)

web.c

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

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "display.h"
#include "error.h"
#include "mmb4l.h"
#include "mmtime.h"
#include "mqtt.h"
#include "options.h"
#include "web.h"
#include "../core/thread.h"

#define MOST_OF_A_REQUEST  65536
#define CLOSING_MS         1000
#define KEPT_MS            20000  // and the timeout, as on the devices

typedef struct {
    NetConnection connection;
    char *request;
    int length;
    bool waits;      // a request the program has not read
    bool read;       // one it has read and not answered
    bool ended;      // the other side sends nothing more
    bool closing;    // answered: only what the other side still sends is thrown away
    int64_t since_ms;
    int64_t kept_until_ms;  // gone before its answer: the number is not given to another one yet
} Visitor;

bool web_quiet = false;
char web_message[STRINGSIZE], web_topic[STRINGSIZE], web_address[STRINGSIZE];
NetConnection web_client = NET_CLOSED;
bool web_client_opened = false;

static bool active = false;  // there is something to do in the background
static int listener = -1, udp = -1;
static int listen_error = 0, udp_error = 0;
static Visitor visitors[WEB_CONNECTIONS];
static bool visitors_ready = false;
static int replying = 0;  // the connection web_reply() sends to

static struct {
    bool on;
    int index[3];  // the data, the place read and the place written
    struct s_vartbl was[3];
    char *data;
    int size;
} stream;

/*********************************************************************************
 Messages
**********************************************************************************/

bool web_may_deliver(InterruptType type) {
    return !interrupt_running() && !interrupt_pending(kInterruptWebMqtt) && !interrupt_pending(kInterruptWebUdp);
}

void web_deliver(InterruptType type, const char *topic, const char *message, const char *address) {
    if (topic) Mstrcpy(web_topic, topic);
    Mstrcpy(web_message, message);
    snprintf(web_address, STRINGSIZE, "%s", address);
    CtoM(web_address);
    interrupt_fire(type);
}

static void take_datagrams(void) {
    while (udp != -1 && web_may_deliver(kInterruptWebUdp)) {
        char data[65536], message[STRINGSIZE], address[INET_ADDRSTRLEN];
        struct sockaddr_in from;
        socklen_t size = sizeof(from);
        const ssize_t n = recvfrom(udp, data, sizeof(data), 0, (struct sockaddr *) &from, &size);
        if (n < 0) return;
        message[0] = (char) (n > 255 ? 255 : n);
        memcpy(message + 1, data, (size_t) (n > 255 ? 255 : n));
        inet_ntop(AF_INET, &from.sin_addr, address, sizeof(address));
        web_deliver(kInterruptWebUdp, NULL, message, address);
    }
}

/*********************************************************************************
 Client
**********************************************************************************/

void web_client_stream(int data_index, int read_index, int write_index, char *data, int size) {
    const int index[3] = { data_index, read_index, write_index };
    for (int i = 0; i < 3; ++i) {
        stream.index[i] = index[i];
        stream.was[i] = vartbl[index[i]];
    }
    stream.data = data;
    stream.size = size;
    stream.on = true;
    active = true;
}

void web_client_close(void) {
    stream.on = false;
    net_close(&web_client);
}

static void take_stream(void) {
    // ERASE and CLEAR take the variables away, and others may have their places since.
    for (int i = 0; i < 3; ++i) {
        const struct s_vartbl *var = vartbl + stream.index[i], *was = stream.was + i;
        if (memcmp(var->name, was->name, sizeof(var->name)) != 0 || var->type != was->type
                || vartbl_level(var) != vartbl_level(was) || memcmp(var->dims, was->dims, sizeof(var->dims)) != 0) {
            stream.on = false;
        }
    }
    if (vartbl[stream.index[0]].val.s + 8 != stream.data) stream.on = false;
    if (!stream.on) return;
    MMINTEGER *read = &vartbl[stream.index[1]].val.i, *write = &vartbl[stream.index[2]].val.i;
    char data[16384];
    const int n = net_receive(&web_client, data, sizeof(data));
    if (n < 0) {
        web_client_close();
        return;
    }
    if (n > 0 && (*write < 0 || *write >= stream.size)) *write = 0;
    for (int i = 0; i < n; ++i) {
        stream.data[*write] = data[i];
        *write = (*write + 1) % stream.size;
        if (*write == *read) *read = (*read + 1) % stream.size;  // full: the oldest byte is lost
    }
}

/*********************************************************************************
 Server
**********************************************************************************/

static void forget(Visitor *v) {
    net_close(&v->connection);
    free(v->request);
    memset(v, 0, sizeof(*v));
    v->connection.fd = -1;
}

/** Forgets one the program is answering: what it still sends must not go to the next visitor. */
static void forget_unanswered(Visitor *v) {
    forget(v);
    v->kept_until_ms = net_now_ms() + mmb_options.tcp_timeout + KEPT_MS;
}

static int open_listener(void) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) return -1;
    const int on = 1;
    (void) setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    (void) fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    (void) fcntl(fd, F_SETFD, FD_CLOEXEC);
    const struct sockaddr_in address = net_listen_address(mmb_options.tcp_port);
    if (bind(fd, (const struct sockaddr *) &address, sizeof(address)) == -1 || listen(fd, WEB_CONNECTIONS) == -1) {
        const int error = errno;
        close(fd);
        errno = error;
        return -1;
    }
    return fd;
}

void web_begin(void) {
    replying = 0;  // an error or Ctrl-C may have ended the last statement
    active = true;
}

void web_listen(void) {
    if (!visitors_ready) {
        for (int i = 0; i < WEB_CONNECTIONS; ++i) visitors[i].connection.fd = -1;
        visitors_ready = true;
    }
    if (listener == -1 && mmb_options.tcp_port) {
        listener = open_listener();
        listen_error = listener == -1 ? errno : 0;
    }
    active = true;
}

void web_need_server(void) {
    web_listen();
    if (listener == -1) {
        if (!mmb_options.tcp_port) net_fail("Server not open");
        net_fail("Failed to create TCP server on port %d: %s", mmb_options.tcp_port, strerror(listen_error));
    }
}

void web_need_udp(void) {
    if (udp == -1 && mmb_options.udp_port) {
        udp = net_udp(mmb_options.udp_port);
        udp_error = udp == -1 ? errno : 0;
    }
    if (udp == -1 && mmb_options.udp_port) {
        net_fail("Failed to create UDP server on port %d: %s", mmb_options.udp_port, strerror(udp_error));
    }
}

void web_stop_listening(void) {
    if (listener != -1) close(listener);
    if (udp != -1) close(udp);
    listener = udp = -1;
    for (int i = 0; visitors_ready && i < WEB_CONNECTIONS; ++i) forget(visitors + i);
}

bool web_request_waits(int number) {
    return visitors_ready && visitors[number - 1].waits;
}

int web_request_length(int number) {
    return visitors[number - 1].length;
}

const char *web_request_read(int number, int *length) {
    Visitor *v = visitors + number - 1;
    if (!v->waits) return NULL;
    v->waits = false;
    v->read = true;
    v->since_ms = net_now_ms();
    *length = v->length;
    return v->request;
}

void web_reply(int number, const void *data, size_t size) {
    Visitor *v = visitors + number - 1;
    if (!net_is_open(&v->connection) || v->closing) return;
    replying = number;
    const bool sent = net_send(&v->connection, data, size, 5000, true);
    replying = 0;
    if (!sent) {
        forget_unanswered(v);
        return;
    }
    v->since_ms = net_now_ms();
}

void web_reply_end(int number) {
    Visitor *v = visitors + number - 1;
    v->kept_until_ms = 0;
    if (!net_is_open(&v->connection) || v->closing) return;
    // The socket is closed when the other side has closed too: closing it with something unread in it would throw
    // away what is still on its way there.
    shutdown(v->connection.fd, SHUT_WR);
    v->waits = v->read = false;
    v->closing = true;
    v->since_ms = net_now_ms();
}

/** The place for the next visitor, or NULL. */
static Visitor *free_place(void) {
    Visitor *oldest = NULL;
    for (int i = 0; i < WEB_CONNECTIONS; ++i) {
        Visitor *v = visitors + i;
        if (net_is_open(&v->connection)) continue;
        if (net_now_ms() >= v->kept_until_ms) return v;
        if (!oldest || v->kept_until_ms < oldest->kept_until_ms) oldest = v;
    }
    // fixed in PicoMite f5fc5fa
    // None: the one given up longest ago. Eight requests left alone kept every other visitor out.
    return oldest;
}

static void accept_visitors(void) {
    Visitor *v;
    while (listener != -1 && (v = free_place()) != NULL) {
        const int fd = accept(listener, NULL, NULL);
        if (fd == -1) return;
        v->kept_until_ms = 0;
        const int on = 1;
        (void) on;
#if defined(SO_NOSIGPIPE)
        (void) setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
        (void) fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
        (void) fcntl(fd, F_SETFD, FD_CLOEXEC);
        v->connection.fd = fd;
        v->since_ms = net_now_ms();
    }
}

static void take_request(Visitor *v) {
    char data[8192];
    while (!v->ended && (v->closing || !v->waits || v->length + (int) sizeof(data) <= MOST_OF_A_REQUEST)) {
        const int n = net_receive(&v->connection, data, sizeof(data));
        if (n == 0) return;
        if (n < 0) {
            v->ended = true;
            return;
        }
        if (v->closing) continue;
        const int before = v->waits ? v->length : 0;
        char *request = realloc(v->request, (size_t) (before + n));
        if (!request) return;
        for (int i = 0; i < n; ++i) request[before + i] = data[i] ? data[i] : ' ';  // as on the devices
        v->request = request;
        v->length = before + n;
        v->waits = true;
        v->read = false;
        v->since_ms = net_now_ms();
        interrupt_fire(kInterruptWebTcp);
    }
}

/** One that has ended may only have closed its sending side, or be gone: then it would keep its place. */
static void hold_requests(int64_t ms, bool ended_too) {
    for (int i = 0; visitors_ready && i < WEB_CONNECTIONS; ++i) {
        Visitor *v = visitors + i;
        if ((v->waits || v->read) && (ended_too || !v->ended)) v->since_ms += ms;
    }
}

void web_hold_requests(int64_t ms) {
    hold_requests(ms, false);
}

/** Returns the connections whose request the program has left alone for too long, bit 0 for number 1. */
static unsigned look_after_visitors(void) {
    unsigned late = 0;
    for (int i = 0; visitors_ready && i < WEB_CONNECTIONS; ++i) {
        Visitor *v = visitors + i;
        if (!net_is_open(&v->connection) || i + 1 == replying) continue;
        take_request(v);
        const int64_t age_ms = net_now_ms() - v->since_ms;
        if (v->closing) {
            if (v->ended || age_ms > CLOSING_MS) forget(v);
        } else if (v->waits && !CurrentLinePtr) {  // no program: as the devices answer at the prompt
            static const char none[] = "HTTP/1.0 404\r\n\r\n";
            (void) net_send(&v->connection, none, sizeof(none) - 1, 100, false);
            web_reply_end(i + 1);
        } else if (v->ended && !v->waits && !v->read) {
            forget(v);
        } else if (age_ms > mmb_options.tcp_timeout) {
            if (v->waits && !v->ended) late |= 1u << i;
            if (v->read) forget_unanswered(v); else forget(v);
        }
    }
    return late;
}

/*********************************************************************************
 Background
**********************************************************************************/

void web_clear(void) {
    web_client_close();
    web_client_opened = false;
    mqtt_close();
    web_stop_listening();
    interrupt_disable(kInterruptWebTcp);
    interrupt_disable(kInterruptWebMqtt);
    interrupt_disable(kInterruptWebUdp);
    web_message[0] = web_topic[0] = web_address[0] = 0;
    web_quiet = false;
    active = false;
}

void web_background(void) {
    static int64_t next_ns = 0;
    if (!active) return;
    const int64_t now_ns = mmtime_now_ns();
    if (now_ns < next_ns) return;
    next_ns = now_ns + 1000000;
    if (stream.on) take_stream();
    mqtt_background();
    take_datagrams();
    accept_visitors();
    // A FUNCTION in an {expression} of a page: the program is answering, and the others wait for that.
    static int64_t last_ms = 0;
    const int64_t now_ms = net_now_ms();
    if (last_ms && thread_is_on_a_page()) hold_requests(now_ms - last_ms, true);
    last_ms = now_ms;
    // fixed in PicoMite cbd88f3
    // A warning: as an error it ended the program, and with it the server, for one request.
    unsigned late = look_after_visitors();
    for (int i = 1; late; i++, late >>= 1) {
        if (!(late & 1)) continue;
        char warning[80];
        snprintf(warning, sizeof(warning), "Warning: No response to request from connection no. %d\r\n", i);
        display_puts(warning);
    }
}
