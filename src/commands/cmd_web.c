/*-*****************************************************************************

MMBasic for Linux (MMB4L)

cmd_web.c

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

// WEB, as version 8 of the CMM2 and the PicoMite have it. The network is the computer's: WEB CONNECT only looks
// whether there is one and never changes it.

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>

#include "../common/display.h"
#include "../common/error.h"
#include "../common/mmb4l.h"
#include "../common/mmtime.h"
#include "../common/mqtt.h"
#include "../common/net.h"
#include "../common/parse.h"
#include "../common/path.h"
#include "../common/web.h"
#include "../core/tokentbl.h"

#if !defined(NTP_PORT)
#define NTP_PORT   123  // others only for a test
#endif
#if !defined(TFTP_PORT)
#define TFTP_PORT  69
#endif
#define NTP_SERVER       "pool.ntp.org"
#define NTP_TO_UNIX_S    2208988800LL
#define TFTP_BLOCK       512
#define TFTP_RESEND_MS   2000
#define TFTP_RESENDS     5

static void say(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *format, ...) {
    char line[STRINGSIZE * 2];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    display_puts(line);
}

/** An argument that is a long string: its array, and in *size the bytes there are behind the length. */
static char *long_string(const char *p, int number, int *size) {
    void *ptr = findvar(p, V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
    const struct s_vartbl *var = vartbl + VarIndex;
    if (!(var->type & T_INT) || var->dims[0] <= 0 || var->dims[1] != 0) ERROR_ARG_NOT_INTEGER_ARRAY(number);
    ERROR_ON_LONGSTRING_ELEMENT(ptr);
    if (var->type & T_CONST) ERROR_CANNOT_CHANGE_A_CONSTANT;
    *size = (DimUpper(var->dims[0]) - mmb_options.base) * 8;
    return ptr;
}

/** The bytes of a long string to be sent. */
static const char *long_string_data(const char *p, int number, size_t *length) {
    int size;
    const char *s = long_string(p, number, &size);
    const MMINTEGER n = *(const MMINTEGER *) s;
    if (n < 0 || n > size) net_fail("Invalid long string");
    *length = (size_t) n;
    return s + 8;
}

/*********************************************************************************
 WEB OPEN, WEB TCP CLIENT, WEB CLOSE, WEB TLS
**********************************************************************************/

static bool client_is_stream = false;

static void web_open(const char *p, bool tls, bool is_stream) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) ERROR_SYNTAX;
    const char *address = getCstring(argv[0]);
    const int port = getint(argv[2], 1, 65535);
    const int timeout_ms = argc == 5 ? getint(argv[4], 1, 100000) : 5000;
    web_client_close();
    web_client_opened = false;
    net_open(&web_client, address, port, timeout_ms, tls);
    web_client_opened = true;
    client_is_stream = is_stream;
}

static void need_client(void) {
    if (!net_is_open(&web_client)) net_fail("No connection");
}

/** Reads what comes until nothing has for 500 ms in all after the first of it, as on the devices. */
static void client_receive(char *s, int size, int timeout_ms) {
    char data[16384];
    MMINTEGER *length = (MMINTEGER *) s;
    int64_t end = net_now_ms() + timeout_ms;
    bool any = false;
    for (;;) {
        const int n = net_receive(&web_client, data, sizeof(data));
        if (n < 0) {
            web_client_close();
            break;
        }
        if (n > 0) {
            if (!any) end = net_now_ms() + 500;
            any = true;
            const int room = size - (int) *length, take = n < room ? n : room;
            memcpy(s + 8 + *length, data, (size_t) take);
            *length += take;
            continue;
        }
        if (net_now_ms() >= end) break;
        net_wait(web_client.fd);
    }
    if (!any) net_fail("No response from server");
}

static void client_send(const char *data, size_t size, int timeout_ms) {
    if (net_send(&web_client, data, size, timeout_ms, true)) return;
    char now[1];
    if (net_receive(&web_client, now, 1) < 0) web_client_close();
    net_fail("Send timeout");
}

static void client_request(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    need_client();
    if (argc != 3 && argc != 5) ERROR_SYNTAX;
    const char *request = getstring_kept(argv, argc, 0);
    int size;
    char *answer = long_string(argv[2], 2, &size);
    if (size < 8) net_fail("Array too small");
    const int timeout_ms = argc == 5 ? getint(argv[4], 1, 100000) : 5000;
    *(MMINTEGER *) answer = 0;
    char before[4096];
    int n;
    while ((n = net_receive(&web_client, before, sizeof(before))) > 0) { }  // no answer to this request
    if (n < 0) {
        web_client_close();
        net_fail("No connection");
    }
    client_send(request + 1, (unsigned char) *request, timeout_ms);
    client_receive(answer, size, timeout_ms);
}

static void client_read(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    need_client();
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    int size;
    char *answer = long_string(argv[0], 1, &size);
    if (size < 8) net_fail("Array too small");
    const int timeout_ms = argc == 3 ? getint(argv[2], 1, 100000) : 5000;
    *(MMINTEGER *) answer = 0;
    client_receive(answer, size, timeout_ms);
}

static void client_write(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    need_client();
    if (argc != 1 && argc != 3) ERROR_SYNTAX;
    const int timeout_ms = argc == 3 ? getint(argv[2], 1, 100000) : 10000;
    size_t length;
    const char *data = long_string_data(argv[0], 1, &length);
    client_send(data, length, timeout_ms);
}

/** The variable of an argument that is written to in the background. */
static int global_integer(const char *p, int number) {
    (void) findvar(p, V_FIND | V_NOFIND_ERR);
    const struct s_vartbl *var = vartbl + VarIndex;
    if (!(var->type & T_INT) || (var->type & (T_CONST | T_PTR)) || var->dims[0] != 0) {
        net_fail("Argument %d must be an integer", number);
    }
    if (vartbl_level(var) != 0) net_fail("Argument %d must be a global variable", number);
    return VarIndex;
}

static void client_stream(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    need_client();
    if (!client_is_stream) net_fail("Not opened with WEB OPEN TCP STREAM or TLS STREAM");
    if (argc != 7) ERROR_SYNTAX;
    const char *request = getstring_kept(argv, argc, 0);
    int size;
    char *data = long_string(argv[2], 2, &size);
    const int data_index = VarIndex;
    if (size < 8) net_fail("Array too small");
    if (vartbl_level(vartbl + data_index) != 0 || vartbl[data_index].val.s != data) {
        net_fail("Argument 2 must be a global variable");
    }
    const int read_index = global_integer(argv[4], 3);
    const int write_index = global_integer(argv[6], 4);
    client_send(request + 1, (unsigned char) *request, 5000);
    *(MMINTEGER *) data = 0;
    web_client_stream(data_index, read_index, write_index, data + 8, size);
}

static void web_tls(const char *p) {
    const char *tp;
    if ((tp = checkstring(p, "NOVERIFY"))) {
        if (!parse_is_end(tp)) ERROR_SYNTAX;
    } else if (!(tp = checkstring(p, "CA"))) {
        ERROR_SYNTAX;
    }
    if (web_client.curl) net_fail("Close the TLS client connection first");
    if (mqtt_is_tls()) net_fail("Close the MQTT connection first");
    if (parse_is_end(tp) && checkstring(p, "NOVERIFY")) {
        net_set_ca("");
        if (!web_quiet) say("TLS: peer verification DISABLED\r\n");
        return;
    }
    if (parse_is_end(tp)) net_fail("Filename required");
    char path[PATH_MAX], text[8192];
    ON_FAILURE_ERROR(parse_filename(tp, path, sizeof(path)));
    FILE *f = fopen(path, "rb");
    if (!f) net_fail("Cannot find file");
    bool empty = true, good = false;
    while (fgets(text, sizeof(text), f)) {
        empty = false;
        if (strstr(text, "-----BEGIN CERTIFICATE-----")) good = true;
    }
    fclose(f);
    if (empty) net_fail("Empty CA file");
    if (!good) net_fail("Failed to parse CA bundle");
    net_set_ca(path);
    if (!web_quiet) say("TLS: CA bundle loaded, peer verification REQUIRED\r\n");
}

/*********************************************************************************
 WEB TCP and WEB TRANSMIT: the server
**********************************************************************************/

static int connection_number(const char *p) {
    return getint(p, 1, WEB_CONNECTIONS);
}

static void set_interrupt(const char *p, InterruptType type) {
    getargs(&p, 1, DELIM_COMMA);
    if (argc != 1) ERROR_SYNTAX;
    interrupt_enable(type, checkstring(argv[0], "0") ? NULL : GetIntAddress(argv[0]));
}

static void server_read(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_SYNTAX;
    web_need_server();
    const int number = connection_number(argv[0]);
    int size;
    char *s = long_string(argv[2], 2, &size);
    int length = 0;
    *(MMINTEGER *) s = 0;
    if (!web_request_waits(number)) {
        memset(s, 0, (size_t) size + 8);
        return;
    }
    if (web_request_length(number) > size) net_fail("Array too small");
    memcpy(s + 8, web_request_read(number, &length), (size_t) web_request_length(number));
    *(MMINTEGER *) s = length;
}

static void server_send(const char *p) {
    getargs(&p, 3, DELIM_COMMA);
    if (argc != 3) ERROR_SYNTAX;
    web_need_server();
    const int number = connection_number(argv[0]);
    size_t length;
    const char *data = long_string_data(argv[2], 2, &length);
    web_reply(number, data, length);
}

static void send_text(int number, const char *text) {
    web_reply(number, text, strlen(text));
}

static void send_header(int number, const char *type, long long length) {
    char header[STRINGSIZE * 2];
    snprintf(header, sizeof(header), "HTTP/1.1 200 OK\r\nServer:CPi\r\nConnection:close\r\nContent-type:%s\r\n"
             "Content-Length:%lld\r\n\r\n", type, length);
    send_text(number, header);
}

static FILE *transmitted = NULL;  // left open by a statement that Ctrl-C ended

/** Opens the file; without it the browser is told so and the connection is closed. */
static FILE *open_transmitted(const char *arg, int number, long long *size) {
    char path[PATH_MAX];
    struct stat info;
    const char *name = getCstring(arg);
    if (!*name) net_fail("Cannot find file");
    ON_FAILURE_ERROR_EX(parse_filename_of(name, path, sizeof(path)), NULL);
    if (transmitted) fclose(transmitted);
    transmitted = fopen(path, "rb");
    if (transmitted && (fstat(fileno(transmitted), &info) != 0 || !S_ISREG(info.st_mode))) {
        fclose(transmitted);
        transmitted = NULL;
    }
    if (!transmitted) {
        send_text(number, "HTTP/1.0 404\r\n\r\n");
        web_reply_end(number);
        return NULL;
    }
    *size = info.st_size;
    return transmitted;
}

static void transmit_file(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) ERROR_ARGUMENT_COUNT;
    const int number = connection_number(argv[0]);
    const char *type = getCstring(argv[4]);
    long long size;
    FILE *f = open_transmitted(argv[2], number, &size);
    if (!f) return;
    send_header(number, type, size);
    static char data[65536];
    size_t n;
    while (size > 0 && (n = fread(data, 1, size < (long long) sizeof(data) ? (size_t) size : sizeof(data), f)) > 0) {
        web_reply(number, data, n);
        size -= (long long) n;
    }
    fclose(f);
    transmitted = NULL;
    web_reply_end(number);
}

/** The value of an {expression} as text, its length first. The first two are working space of TKNBUF_SIZE. */
static void value_of(const char *expression, char *saved, char *st, char *result) {
    memcpy(saved, tknbuf, TKNBUF_SIZE);  // as EVAL() does it
    snprintf(inpbuf, INPBUF_SIZE, "r=%s", expression);
    tokenise(true);
    strcpy(st, tknbuf + 1 + tokensize(tokenEQUAL) + sizeof(CommandToken));
    memcpy(tknbuf, saved, TKNBUF_SIZE);
    MMFLOAT f = 0;
    MMINTEGER i = 0;
    char *s = NULL;
    int type = T_NOTYPE;
    const uint8_t outer = in_page;
    in_page = IN_PAGE_EXPRESSION | IN_PAGE_ANSWERED;  // a name the program does not have is 0 on a page
    const PageExpression here = { st, page_expression };
    page_expression = &here;
    evaluate(st, &f, &i, &s, &type, false);
    page_expression = here.outer;
    in_page = outer;
    if (type & T_STR) {
        Mstrcpy(result, s);
    } else {
        if (type & T_INT) IntToStr(result, i, 10); else FloatToStr(result, f, 0, STR_AUTO_PRECISION, ' ');
        CtoM(result);
    }
}

static void transmit_page(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 3 && argc != 5) ERROR_ARGUMENT_COUNT;
    const int number = connection_number(argv[0]);
    const int more = argc == 5 ? getint(argv[4], 0, INT_MAX / 4) : 4096;
    long long size;
    FILE *f = open_transmitted(argv[2], number, &size);
    if (!f) return;
    if (size > INT_MAX / 4) net_fail("Page too large for its buffer");
    char *page = GetTempMemory((size_t) size + 1);
    size = (long long) fread(page, 1, (size_t) size, f);
    fclose(f);  // before the expressions, which may end in an error
    transmitted = NULL;

    const size_t room = (size_t) size + (size_t) more;
    char *out = GetTempMemory(room + 4), expression[STRINGSIZE];
    char *saved = GetTempMemory(TKNBUF_SIZE), *st = GetTempMemory(TKNBUF_SIZE), *result = GetTempStrMemory();
    size_t n = 0;
    for (long long i = 0; i < size; ++i) {
        const char *put = page + i;
        size_t length = 1;
        if (page[i] == 26) continue;  // the end of a file that XMODEM brought
        if (page[i] == '{' && i + 1 < size && page[i + 1] == '{') {
            ++i;
        } else if (page[i] == '{') {
            size_t e = 0;
            for (++i; i < size && page[i] != '}'; ++i) {
                if (e >= STRINGSIZE - 3) net_fail("Expression too long in page");
                expression[e++] = page[i];
            }
            if (i >= size) net_fail("Missing } in page");
            expression[e] = '\0';
            value_of(expression, saved, st, result);
            put = result;
            length = (unsigned char) *put++;
        }
        if (n + length > room) net_fail("Page too large for its buffer");
        memcpy(out + n, put, length);
        n += length;
    }
    memcpy(out + n, "\r\n\r\n", 4);
    n += 4;
    send_header(number, "text/html", (long long) n);
    web_reply(number, out, n);
    web_reply_end(number);
}

static void web_transmit(const char *p) {
    const char *tp;
    web_need_server();
    if ((tp = checkstring(p, "CODE"))) {
        getargs(&tp, 3, DELIM_COMMA);
        if (argc != 3) ERROR_ARGUMENT_COUNT;
        const int number = connection_number(argv[0]);
        char answer[32];
        snprintf(answer, sizeof(answer), "HTTP/1.0 %d\r\n\r\n", (int) getint(argv[2], 100, 999));
        send_text(number, answer);
        web_reply_end(number);
    } else if ((tp = checkstring(p, "FILE"))) {
        transmit_file(tp);
    } else if ((tp = checkstring(p, "PAGE"))) {
        transmit_page(tp);
    } else {
        ERROR_SYNTAX;
    }
}

/*********************************************************************************
 WEB UDP, WEB MQTT
**********************************************************************************/

static void udp_send(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    if (argc != 5) ERROR_SYNTAX;
    const char *address = getCstring(argv[0]);
    const int port = getint(argv[2], 1, 65535);
    const char *data = getstring(argv[4]);
    const struct sockaddr_in there = { .sin_family = AF_INET, .sin_port = htons((uint16_t) port),
                                       .sin_addr = net_find(address, 5000) };
    const int fd = net_udp(0);
    if (fd == -1) net_fail("Failed to send UDP packet: %s", strerror(errno));
    const ssize_t n = sendto(fd, data + 1, (unsigned char) *data, 0, (const struct sockaddr *) &there, sizeof(there));
    const int error = errno;
    close(fd);
    if (n == -1) net_fail("Failed to send UDP packet: %s", strerror(error));
}

static void web_mqtt(const char *p) {
    const char *tp;
    if ((tp = checkstring(p, "CONNECT"))) {
        getargs(&tp, 9, DELIM_COMMA);
        if (argc != 7 && argc != 9) ERROR_SYNTAX;
        const char *address = getCstring(argv[0]), *user = getCstring(argv[4]), *password = getCstring(argv[6]);
        const int port = getint(argv[2], 1, 65535);
        mqtt_connect(address, port, user, password, argc == 9 ? GetIntAddress(argv[8]) : NULL, web_quiet);
    } else if ((tp = checkstring(p, "PUBLISH"))) {
        getargs(&tp, 7, DELIM_COMMA);
        if (argc < 3) ERROR_SYNTAX;
        const char *topic = getCstring(argv[0]), *message = getstring_kept(argv, argc, 2);
        const int qos = argc >= 5 && *argv[4] ? getint(argv[4], 0, 2) : 1;
        const int retain = argc == 7 ? getint(argv[6], 0, 1) : 1;
        mqtt_publish(topic, message + 1, (unsigned char) *message, qos, retain);
    } else if ((tp = checkstring(p, "SUBSCRIBE"))) {
        getargs(&tp, 3, DELIM_COMMA);
        if (argc != 1 && argc != 3) ERROR_SYNTAX;
        const char *topic = getCstring(argv[0]);
        const int qos = argc == 3 ? getint(argv[2], 0, 2) : 0;
        mqtt_subscribe(topic, qos);
    } else if ((tp = checkstring(p, "UNSUBSCRIBE"))) {
        mqtt_unsubscribe(getCstring(tp));
    } else if ((tp = checkstring(p, "CLOSE"))) {
        if (!parse_is_end(tp)) ERROR_SYNTAX;
        mqtt_close();
    } else {
        ERROR_SYNTAX;
    }
}

/*********************************************************************************
 WEB NTP, WEB PING, WEB TFTP: each has a socket of its own, which the next one closes if Ctrl-C ended the last
**********************************************************************************/

static int statement_fd = -1;
static FILE *statement_file = NULL;
static char statement_part[PATH_MAX];  // what WEB TFTP GET is writing

void web_statement_end(void) {
    if (statement_fd != -1) close(statement_fd);
    if (statement_file) fclose(statement_file);
    if (*statement_part) (void) unlink(statement_part);
    statement_fd = -1;
    statement_file = NULL;
    statement_part[0] = '\0';
}

static uint32_t big_endian(const uint8_t *p) {
    return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 8 | p[3];
}

/** A time stamp of NTP as nanoseconds since 1970; its seconds start again in 2036. */
static int64_t ntp_ns(const uint8_t *p) {
    int64_t s = big_endian(p);
    if (s < 0x80000000LL) s += 0x100000000LL;
    return (s - NTP_TO_UNIX_S) * 1000000000LL + (int64_t) (((uint64_t) big_endian(p + 4) * 1000000000ULL) >> 32);
}

static void web_ntp(const char *p) {
    getargs(&p, 5, DELIM_COMMA);
    // "WEB NTP , server$": the comma is then argv[0] itself.
    const int lead = argc > 0 && *argv[0] == ',';
    const int server = 2 - lead, timeout = 4 - lead;
    if (argc >= 1 && !lead && *argv[0]) net_fail("Time offset not allowed: use OPTION TIMEZONE");
    const char *name = server < argc && *argv[server] ? getCstring(argv[server]) : NTP_SERVER;
    const int timeout_ms = timeout < argc && *argv[timeout] ? getint(argv[timeout], 0, 100000) : 5000;
    const struct sockaddr_in there = { .sin_family = AF_INET, .sin_port = htons(NTP_PORT),
                                       .sin_addr = net_find(name, timeout_ms) };
    if (!web_quiet) say("ntp address %s\r\n", net_address(there.sin_addr));
    statement_fd = net_udp(0);
    if (statement_fd == -1) net_fail("ntp request failed: %s", strerror(errno));

    uint8_t packet[48] = { 4 << 3 | 3 }, answer[128];
    const int64_t sent_ns = mmtime_wall_ns();
    const uint32_t stamp[2] = { (uint32_t) (sent_ns / 1000000000LL + NTP_TO_UNIX_S), (uint32_t) sent_ns };
    for (int i = 0; i < 8; ++i) packet[40 + i] = (uint8_t) (stamp[i / 4] >> (24 - 8 * (i % 4)));
    if (sendto(statement_fd, packet, sizeof(packet), 0, (const struct sockaddr *) &there, sizeof(there)) == -1) {
        const int error = errno;
        web_statement_end();
        net_fail("ntp request failed: %s", strerror(error));
    }
    const int64_t end = net_now_ms() + timeout_ms;
    for (;;) {
        struct sockaddr_in from;
        socklen_t size = sizeof(from);
        const ssize_t n = recvfrom(statement_fd, answer, sizeof(answer), 0, (struct sockaddr *) &from, &size);
        const int64_t came_ns = mmtime_wall_ns();
        if (n > 0 && from.sin_addr.s_addr == there.sin_addr.s_addr && from.sin_port == there.sin_port) {
            // The answer to this request, from a server that knows the time.
            if (n < 48 || (answer[0] & 7) != 4 || answer[1] == 0 || memcmp(answer + 24, packet + 40, 8) != 0) {
                web_statement_end();
                net_fail("invalid ntp response");
            }
            const int64_t received_ns = ntp_ns(answer + 32), replied_ns = ntp_ns(answer + 40);
            const int64_t offset_ns = ((received_ns - sent_ns) + (replied_ns - came_ns)) / 2;
            // MMBasic's clock is moved to it, the computer's own is not touched.
            mmtime_move_clock_ns(mmtime_wall_ns() + offset_ns - mmtime_clock_ns());
            web_statement_end();
            const time_t now = (time_t) (mmtime_clock_ns() / 1000000000LL);
            struct tm utc;
            gmtime_r(&now, &utc);
            if (!web_quiet) {
                say("got ntp response: %02d/%02d/%04d %02d:%02d:%02d\r\n", utc.tm_mday, utc.tm_mon + 1,
                    utc.tm_year + 1900, utc.tm_hour, utc.tm_min, utc.tm_sec);
            }
            return;
        }
        if (net_now_ms() >= end) {
            web_statement_end();
            net_fail("NTP timeout");
        }
        net_wait(statement_fd);
    }
}

static uint16_t icmp_sum(const uint8_t *p, size_t size) {
    uint32_t sum = 0;
    for (size_t i = 0; i < size; i += 2) sum += (uint32_t) (p[i] << 8 | (i + 1 < size ? p[i + 1] : 0));
    while (sum >> 16) sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t) ~sum;
}

/** One ping: its time in nanoseconds, or -1. */
static int64_t ping_once(const struct sockaddr_in *there, int seq, int timeout_ms) {
    static uint16_t id = 0;
    if (!id) id = (uint16_t) (getpid() | 1);
    uint8_t packet[40] = { 8, 0, 0, 0, (uint8_t) (id >> 8), (uint8_t) id, (uint8_t) (seq >> 8), (uint8_t) seq };
    for (size_t i = 8; i < sizeof(packet); ++i) packet[i] = (uint8_t) (i ^ (size_t) id);
    const uint16_t sum = icmp_sum(packet, sizeof(packet));
    packet[2] = (uint8_t) (sum >> 8);
    packet[3] = (uint8_t) sum;
    const int64_t sent_ns = mmtime_now_ns(), end_ns = sent_ns + timeout_ms * 1000000LL;
    (void) sendto(statement_fd, packet, sizeof(packet), 0, (const struct sockaddr *) there, sizeof(*there));
    for (;;) {
        uint8_t answer[512];
        struct sockaddr_in from;
        socklen_t size = sizeof(from);
        const ssize_t n = recvfrom(statement_fd, answer, sizeof(answer), 0, (struct sockaddr *) &from, &size);
        const int64_t now_ns = mmtime_now_ns();
        if (n > 0) {
            // A Mac gives the IP header too; Linux gives the packet an id of its own.
            const size_t head = (answer[0] >> 4) == 4 && n > 20 ? (size_t) (answer[0] & 15) * 4 : 0;
            if ((size_t) n >= head + sizeof(packet) && answer[head] == 0
                    && from.sin_addr.s_addr == there->sin_addr.s_addr
                    && answer[head + 6] == packet[6] && answer[head + 7] == packet[7]
                    && memcmp(answer + head + 8, packet + 8, sizeof(packet) - 8) == 0) {
                return now_ns - sent_ns;
            }
            continue;
        }
        if (now_ns >= end_ns) return -1;
        net_wait(statement_fd);
    }
}

static void web_ping(const char *p) {
    getargs(&p, 7, DELIM_COMMA);
    if (argc != 1 && argc != 3 && argc != 5 && argc != 7) ERROR_SYNTAX;
    const char *name = getCstring(argv[0]);
    const int count = argc >= 3 && *argv[2] ? getint(argv[2], 1, 100) : 4;
    const int timeout_ms = argc >= 5 && *argv[4] ? getint(argv[4], 100, 10000) : 1000;
    MMFLOAT *average = NULL;
    if (argc == 7) {
        average = findvar(argv[6], V_FIND);
        if (!(vartbl[VarIndex].type & T_NBR)) ERROR_INVALID_VARIABLE;
        if (vartbl[VarIndex].type & T_CONST) ERROR_CANNOT_CHANGE_A_CONSTANT;
    }
    const struct sockaddr_in there = { .sin_family = AF_INET, .sin_addr = net_find(name, 5000) };
    statement_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_ICMP);
    if (statement_fd == -1) net_fail("This system does not allow WEB PING: %s", strerror(errno));
    (void) fcntl(statement_fd, F_SETFL, fcntl(statement_fd, F_GETFL) | O_NONBLOCK);
    (void) fcntl(statement_fd, F_SETFD, FD_CLOEXEC);

    int got = 0;
    int64_t total_ns = 0;
    for (int seq = 1; seq <= count; ++seq) {
        const int64_t time_ns = ping_once(&there, seq, timeout_ms);
        if (time_ns >= 0) {
            got++;
            total_ns += time_ns;
        }
        if (!web_quiet) {
            if (time_ns >= 0) {
                say("Reply from %s: seq=%d time=%.3fms\r\n", net_address(there.sin_addr), seq, (double) time_ns / 1e6);
            } else {
                say("Request timed out: seq=%d\r\n", seq);
            }
        }
        const int64_t next = net_now_ms() + 250;
        while (seq < count && net_now_ms() < next) net_wait(-1);
    }
    web_statement_end();
    const double average_ms = got ? (double) total_ns / got / 1e6 : -1.0;
    if (!web_quiet) {
        if (got) {
            say("Ping statistics for %s: sent=%d received=%d lost=%d average=%.3fms\r\n",
                net_address(there.sin_addr), count, got, count - got, average_ms);
        } else {
            say("Ping statistics for %s: sent=%d received=0\r\n", net_address(there.sin_addr), count);
        }
    }
    if (average) *average = average_ms;
}

/*********************************************************************************
 WEB TFTP (RFC 1350)
**********************************************************************************/

enum { TFTP_READ = 1, TFTP_WRITE, TFTP_DATA, TFTP_ACK, TFTP_ERROR };

static void tftp_error(const struct sockaddr_in *to, int code, const char *message) {
    uint8_t packet[64] = { 0, TFTP_ERROR, 0, (uint8_t) code };
    const size_t n = strlen(message) + 1;
    memcpy(packet + 4, message, n);
    (void) sendto(statement_fd, packet, 4 + n, 0, (const struct sockaddr *) to, sizeof(*to));
}

/** The next block of the file for PUT. ASCII sends a line's end as CR LF, and a CR of its own as CR NUL. */
static size_t tftp_next_block(uint8_t *block, bool ascii) {
    static int before, rest;  // the byte before of the file, and one that did not fit; -1 for none
    if (!block) {
        before = rest = -1;
        return 0;
    }
    if (!ascii) return fread(block, 1, TFTP_BLOCK, statement_file);
    size_t n = 0;
    while (n < TFTP_BLOCK) {
        if (rest != -1) {
            block[n++] = (uint8_t) rest;
            rest = -1;
            continue;
        }
        const int c = getc(statement_file);
        if (c == EOF) {
            if (before == '\r') block[n++] = 0;
            before = -1;
            break;
        }
        const int first = before == '\r' && c != '\n' ? 0 : before != '\r' && c == '\n' ? '\r' : -1;
        before = c;
        if (first != -1) {
            block[n++] = (uint8_t) first;
            rest = c;
        } else {
            block[n++] = (uint8_t) c;
        }
    }
    return n;
}

static void web_tftp(const char *p) {
    const char *tp;
    const bool put = (tp = checkstring(p, "PUT")) != NULL;
    if (!put && !(tp = checkstring(p, "GET"))) ERROR_SYNTAX;
    getargs(&tp, 7, DELIM_COMMA);
    const bool ascii = argc >= 5 && checkstring(argv[argc - 1], "ASCII");
    if (ascii) argc -= 2;
    if (argc != 3 && argc != 5) ERROR_SYNTAX;
    const char *server = getCstring(argv[0]), *source = getCstring(argv[2]);
    const char *target = argc == 5 ? getCstring(argv[4]) : source;
    if (argc == 3) {
        for (const char *s = source; *s; ++s) {
            if (*s == '/' || *s == '\\' || *s == ':') target = s + 1;
        }
    }
    const char *remote = put ? target : source, *local = put ? source : target;
    if (!*remote || !*local) net_fail("No file name");
    struct sockaddr_in there = { .sin_family = AF_INET, .sin_port = htons(TFTP_PORT),
                                 .sin_addr = net_find(server, 5000) };

    char path[PATH_MAX], part[PATH_MAX + 8];
    ON_FAILURE_ERROR(path_munge(local, path, sizeof(path)));
    snprintf(part, sizeof(part), "%s.part", path);
    if (strlen(part) >= PATH_MAX) ERROR_PATH_TOO_LONG;
    errno = 0;
    statement_file = fopen(put ? path : part, put ? "rb" : "wb");
    if (!statement_file) error_throw(errno);
    if (!put) strcpy(statement_part, part);
    statement_fd = net_udp(0);
    if (statement_fd == -1) {
        const int error = errno;
        web_statement_end();
        net_fail("WEB TFTP: %s", strerror(error));
    }

    uint8_t out[TFTP_BLOCK + 4 + STRINGSIZE] = { 0, put ? TFTP_WRITE : TFTP_READ };
    size_t out_size = 2 + (size_t) snprintf((char *) out + 2, STRINGSIZE, "%s", remote) + 1;
    out_size += (size_t) snprintf((char *) out + out_size, 16, "%s", ascii ? "netascii" : "octet") + 1;
    (void) tftp_next_block(NULL, ascii);
    uint16_t block = 0;                       // the one written last, or acknowledged last
    bool answered = false, last = false, done = false, after_cr = false;
    int resends = 0;
    char why[STRINGSIZE] = "";                // it failed
    int64_t sent_ms = net_now_ms();
    (void) sendto(statement_fd, out, out_size, 0, (const struct sockaddr *) &there, sizeof(there));
    while (!done && !*why) {
        if (SDL_AtomicGet(&MMAbort)) tftp_error(&there, 0, "Cancelled");  // net_wait() leaves
        uint8_t in[TFTP_BLOCK + 5];
        struct sockaddr_in from;
        socklen_t size = sizeof(from);
        const ssize_t got = recvfrom(statement_fd, in, sizeof(in), 0, (struct sockaddr *) &from, &size);
        if (got < 0) {
            if (net_now_ms() - sent_ms >= TFTP_RESEND_MS) {
                if (resends++ == TFTP_RESENDS) {
                    strcpy(why, "TFTP timeout");
                    break;
                }
                (void) sendto(statement_fd, out, out_size, 0, (const struct sockaddr *) &there, sizeof(there));
                sent_ms = net_now_ms();
            }
            net_wait(statement_fd);
            continue;
        }
        // The server answers from a port of its own; its first answer says which.
        if (from.sin_addr.s_addr != there.sin_addr.s_addr || (answered && from.sin_port != there.sin_port)) {
            tftp_error(&from, 5, "Unknown transfer ID");
            continue;
        }
        if (got < 4 || in[0] != 0) continue;
        there.sin_port = from.sin_port;
        answered = true;
        const uint16_t number = (uint16_t) (in[2] << 8 | in[3]);
        size_t n = (size_t) got - 4;
        if (in[1] == TFTP_ERROR) {
            if (n > 0 && in[4]) {
                snprintf(why, sizeof(why), "TFTP server error: %.*s", (int) (n > 200 ? 200 : n), (const char *) in + 4);
            } else {
                snprintf(why, sizeof(why), "TFTP server error: code %d", number);
            }
        } else if (!put && in[1] == TFTP_DATA && n <= TFTP_BLOCK) {
            if (number == (uint16_t) (block + 1)) {
                done = n < TFTP_BLOCK;
                size_t w = 0;
                for (size_t i = 0; i < n; ++i) {  // ASCII: the NUL after a CR goes
                    if (!(ascii && after_cr && in[4 + i] == 0)) in[4 + w++] = in[4 + i];
                    after_cr = in[4 + i] == '\r';
                }
                if (fwrite(in + 4, 1, w, statement_file) != w || (done && fflush(statement_file) != 0)) {
                    snprintf(why, sizeof(why), "%s", strerror(errno));
                    tftp_error(&there, 3, "Write failed");
                    break;
                }
                block = number;
            } else if (number != block) {
                continue;
            }
            const uint8_t ack[4] = { 0, TFTP_ACK, (uint8_t) (block >> 8), (uint8_t) block };
            memcpy(out, ack, out_size = 4);
            resends = 0;
            sent_ms = net_now_ms();
            (void) sendto(statement_fd, out, out_size, 0, (const struct sockaddr *) &there, sizeof(there));
        } else if (put && in[1] == TFTP_ACK && number == block) {
            if (last) {
                done = true;
                continue;
            }
            n = tftp_next_block(out + 4, ascii);
            if (ferror(statement_file)) {
                strcpy(why, "Read failed");
                tftp_error(&there, 0, why);
                break;
            }
            block++;
            out[1] = TFTP_DATA;
            out[2] = (uint8_t) (block >> 8);
            out[3] = (uint8_t) block;
            out_size = n + 4;
            last = n < TFTP_BLOCK;
            resends = 0;
            sent_ms = net_now_ms();
            (void) sendto(statement_fd, out, out_size, 0, (const struct sockaddr *) &there, sizeof(there));
        }
    }
    if (done && !put) {
        const int failed = fclose(statement_file) != 0 || rename(statement_part, path) != 0;
        statement_file = NULL;
        if (failed) snprintf(why, sizeof(why), "%s", strerror(errno)); else statement_part[0] = '\0';
    }
    web_statement_end();
    if (*why) net_fail("%s", why);
}

/*********************************************************************************
 WEB CONNECT, WEB SCAN
**********************************************************************************/

static void web_connect(const char *p) {
    getargs(&p, 13, DELIM_COMMA);
    // The network's name and password as on a device: looked at, and not used.
    if (argc != 0 && argc != 3 && argc != 5 && argc != 7 && argc != 11 && argc != 13) ERROR_SYNTAX;
    for (int i = 0; i < argc; i += 2) {
        if (*argv[i]) (void) getCstring(argv[i]);
    }
    if (strcmp(net_own_address(), "0.0.0.0") == 0) net_fail("WIFI not connected");
}

#if !defined(__APPLE__)

/** Puts the next field of nmcli's line into 'out': fields end with ':', and '\\' comes before one that is part of them. */
static const char *scan_field(const char *p, char *out, size_t size) {
    size_t n = 0;
    while (*p && *p != ':' && *p != '\n') {
        if (*p == '\\' && p[1]) ++p;
        if (n + 1 < size) out[n++] = *p;
        ++p;
    }
    out[n] = '\0';
    return *p == ':' ? p + 1 : p;
}

#endif

static void web_scan(const char *p) {
    char *list = NULL;
    int size = 0;
    if (!parse_is_end(p)) {
        list = long_string(p, 1, &size);
        if (size < 8) net_fail("Array too small");
        memset(list, 0, 16);
    }
#if defined(__APPLE__)
    net_fail("macOS does not tell programs the names of WiFi networks");
#else
    display_puts("\nPerforming wifi scan\r\n");
    int ends[2];
    if (pipe(ends) == -1) net_fail("Failed to start scan: %s", strerror(errno));
    const pid_t pid = fork();
    if (pid == 0) {
        (void) dup2(ends[1], STDOUT_FILENO);
        const int nothing = open("/dev/null", O_RDWR);
        (void) dup2(nothing, STDIN_FILENO);
        (void) dup2(nothing, STDERR_FILENO);
        close(ends[0]);
        close(ends[1]);
        setenv("LC_ALL", "C", 1);
        execlp("nmcli", "nmcli", "-t", "-f", "BSSID,SIGNAL,CHAN,SECURITY,SSID", "device", "wifi", "list", (char *) NULL);
        _exit(127);
    }
    close(ends[1]);
    if (pid == -1) {
        close(ends[0]);
        net_fail("Failed to start scan: %s", strerror(errno));
    }
    statement_fd = ends[0];
    (void) fcntl(statement_fd, F_SETFL, fcntl(statement_fd, F_GETFL) | O_NONBLOCK);
    (void) fcntl(statement_fd, F_SETFD, FD_CLOEXEC);
    char *text = GetTempMemory(65536);
    size_t length = 0;
    for (;;) {
        const ssize_t n = read(statement_fd, text + length, 65535 - length);
        if (n == 0) break;  // its end, or no more room
        if (n > 0) length += (size_t) n; else net_wait(statement_fd);
    }
    web_statement_end();
    int status = 0;
    (void) waitpid(pid, &status, 0);
    if (WIFEXITED(status) && WEXITSTATUS(status) == 127) net_fail("WEB SCAN needs nmcli, NetworkManager's program");
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) net_fail("Failed to start scan: nmcli failed");
    text[length] = '\0';
    for (const char *line = text; *line; ) {
        char mac[24], signal[8], channel[8], security[64], name[64], out[STRINGSIZE];
        const char *q = scan_field(line, mac, sizeof(mac));
        q = scan_field(q, signal, sizeof(signal));
        q = scan_field(q, channel, sizeof(channel));
        q = scan_field(q, security, sizeof(security));
        q = scan_field(q, name, sizeof(name));
        while (*q && *q != '\n') ++q;
        line = *q ? q + 1 : q;
        for (char *c = mac; *c; ++c) if (*c >= 'A' && *c <= 'F') *c += 'a' - 'A';
        // The devices' number: 1 for WEP, 2 for WPA, 4 for WPA2 and later. NetworkManager gives per cent, not dBm.
        const int kind = (strstr(security, "WEP") ? 1 : 0) | (strstr(security, "WPA1") ? 2 : 0)
                | (strstr(security, "WPA2") || strstr(security, "WPA3") ? 4 : 0);
        snprintf(out, sizeof(out), "ssid: %-32s rssi: %4d chan: %3d mac: %s sec: %d\r\n",
                 name, atoi(signal) / 2 - 100, atoi(channel), mac, kind);
        if (!list) {
            display_puts(out);
            continue;
        }
        MMINTEGER *used = (MMINTEGER *) list;
        const size_t n = strlen(out);
        if (*used + (MMINTEGER) n > size) net_fail("Array too small");
        memcpy(list + 8 + *used, out, n);
        *used += (MMINTEGER) n;
    }
#endif
}

void cmd_web(void) {
    static const struct {
        const char *name;
        bool tls, stream;
    } opens[] = { { "OPEN TCP CLIENT", false, false }, { "OPEN TCP STREAM", false, true },
                  { "OPEN TLS CLIENT", true, false }, { "OPEN TLS STREAM", true, true } };
    const char *p;
    web_statement_end();
    web_begin();
    for (size_t i = 0; i < sizeof(opens) / sizeof(opens[0]); ++i) {
        if ((p = checkstring(cmdline, opens[i].name))) {
            web_open(p, opens[i].tls, opens[i].stream);
            return;
        }
    }
    if ((p = checkstring(cmdline, "TCP CLIENT REQUEST"))) {
        client_request(p);
    } else if ((p = checkstring(cmdline, "TCP CLIENT READ"))) {
        client_read(p);
    } else if ((p = checkstring(cmdline, "TCP CLIENT WRITE"))) {
        client_write(p);
    } else if ((p = checkstring(cmdline, "TCP CLIENT STREAM"))) {
        client_stream(p);
    } else if ((p = checkstring(cmdline, "CLOSE TCP CLIENT"))) {
        if (!parse_is_end(p)) ERROR_SYNTAX;
        if (!web_client_opened) net_fail("No connection");
        web_client_close();
        web_client_opened = false;
    } else if ((p = checkstring(cmdline, "TLS"))) {
        web_tls(p);
    } else if ((p = checkstring(cmdline, "TCP INTERRUPT"))) {
        web_need_server();
        set_interrupt(p, kInterruptWebTcp);
    } else if ((p = checkstring(cmdline, "TCP READ"))) {
        server_read(p);
    } else if ((p = checkstring(cmdline, "TCP SEND"))) {
        server_send(p);
    } else if ((p = checkstring(cmdline, "TCP CLOSE"))) {
        web_need_server();
        web_reply_end(connection_number(p));
    } else if ((p = checkstring(cmdline, "TRANSMIT"))) {
        web_transmit(p);
    } else if ((p = checkstring(cmdline, "UDP INTERRUPT"))) {
        web_need_udp();
        set_interrupt(p, kInterruptWebUdp);
    } else if ((p = checkstring(cmdline, "UDP SEND"))) {
        udp_send(p);
    } else if ((p = checkstring(cmdline, "MQTT"))) {
        web_mqtt(p);
    } else if ((p = checkstring(cmdline, "NTP"))) {
        web_ntp(p);
    } else if ((p = checkstring(cmdline, "PING"))) {
        web_ping(p);
    } else if ((p = checkstring(cmdline, "TFTP"))) {
        web_tftp(p);
    } else if ((p = checkstring(cmdline, "CONNECT"))) {
        web_connect(p);
    } else if ((p = checkstring(cmdline, "SCAN"))) {
        web_scan(p);
    } else {
        ERROR_SYNTAX;
    }
}

/*********************************************************************************
 MM.MESSAGE$, MM.TOPIC$, MM.ADDRESS$
**********************************************************************************/

static void give(const char *text) {
    g_string_rtn = GetTempStrMemory();
    Mstrcpy(g_string_rtn, text);
    g_rtn_type = T_STR;
}

void fun_mmmessage(void) {
    give(web_message);
}

void fun_mmtopic(void) {
    give(web_topic);
}

void fun_mmaddress(void) {
    give(web_address);
}
