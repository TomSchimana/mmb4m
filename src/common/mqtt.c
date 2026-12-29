/*-*****************************************************************************

MMBasic for Linux (MMB4L)

mqtt.c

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

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>

#include "display.h"
#include "interrupt.h"
#include "mmb4l.h"
#include "mmtime.h"
#include "mqtt.h"
#include "net.h"
#include "web.h"

// Packet types of MQTT 3.1.1, chapter 2.2.1.
enum { CONNECT = 1, CONNACK, PUBLISH, PUBACK, PUBREC, PUBREL, PUBCOMP, SUBSCRIBE, SUBACK, UNSUBSCRIBE, UNSUBACK,
       PINGREQ, PINGRESP, DISCONNECT };

#define KEEP_ALIVE_S  100
#define SEND_MS       2000
#define ANSWER_MS     4000
#define MOST_WAITING  1000  // messages that wait for the program; the oldest goes then

typedef struct Message {
    struct Message *next;
    char topic[STRINGSIZE];    // MMBasic strings: the length first
    char message[STRINGSIZE];
} Message;

static NetConnection connection = NET_CLOSED;
static char broker[INET_ADDRSTRLEN];
static uint8_t *received;
static size_t received_size, received_room;
static uint16_t last_id;
static int64_t sent_at_ms, heard_at_ms;
static int answer_type, answer_id, answer_code;  // what a statement waits for; the code is -1 until it comes
static uint16_t open_ids[64];                    // messages of QoS 2 taken, whose PUBREL is still to come
static Message *first, *last;
static int waiting;

bool mqtt_is_open(void) {
    return net_is_open(&connection);
}

bool mqtt_is_tls(void) {
    return connection.curl != NULL;
}

static void drop_first(void) {
    Message *message = first;
    first = message->next;
    if (!first) last = NULL;
    waiting--;
    free(message);
}

static void lost(void) {
    net_close(&connection);
    received_size = 0;
}

void mqtt_close(void) {
    if (net_is_open(&connection)) {
        static const uint8_t packet[] = { DISCONNECT << 4, 0 };
        (void) net_send(&connection, packet, sizeof(packet), 100, false);
    }
    lost();
    while (first) drop_first();
    memset(open_ids, 0, sizeof(open_ids));
    free(received);
    received = NULL;
    received_room = 0;
}

/** Sends a packet: its first byte, and the parts of its body. */
static bool send_packet(uint8_t type, const uint8_t *body, size_t size) {
    static uint8_t packet[5 + 5 * STRINGSIZE];
    size_t n = 0, rest = size;
    packet[n++] = type;
    do {
        packet[n++] = (uint8_t) (rest % 128 | (rest > 127 ? 128 : 0));
        rest /= 128;
    } while (rest);
    memcpy(packet + n, body, size);
    sent_at_ms = net_now_ms();
    if (net_send(&connection, packet, n + size, SEND_MS, false)) return true;
    lost();
    return false;
}

static size_t put_text(uint8_t *p, const char *text, size_t length) {
    p[0] = (uint8_t) (length >> 8);
    p[1] = (uint8_t) length;
    memcpy(p + 2, text, length);
    return length + 2;
}

static uint16_t next_id(void) {
    if (++last_id == 0) last_id = 1;
    return last_id;
}

static void need_client(void) {
    if (!net_is_open(&connection)) net_fail("MQTT not connected");
}

static void answer(int type, uint16_t id) {
    const uint8_t body[2] = { (uint8_t) (id >> 8), (uint8_t) id };
    (void) send_packet((uint8_t) (type << 4 | (type == PUBREL ? 2 : 0)), body, 2);
}

static void take_message(const uint8_t *p, size_t size, int flags) {
    if (size < 2) return;
    const size_t topic = (size_t) (p[0] << 8 | p[1]);
    const int qos = flags >> 1 & 3;
    size_t at = 2 + topic;
    if (at + (qos ? 2 : 0) > size) return;
    uint16_t id = 0;
    if (qos) {
        id = (uint16_t) (p[at] << 8 | p[at + 1]);
        at += 2;
    }
    bool again = false;
    if (qos == 2) {
        int free_place = -1;
        for (int i = 0; i < (int) (sizeof(open_ids) / sizeof(open_ids[0])); ++i) {
            if (open_ids[i] == id) again = true;
            if (!open_ids[i]) free_place = i;
        }
        if (!again && free_place >= 0) open_ids[free_place] = id;
    }
    Message *message = again ? NULL : calloc(1, sizeof(*message));
    if (message) {
        message->topic[0] = (char) (topic > 255 ? 255 : topic);
        memcpy(message->topic + 1, p + 2, (uint8_t) message->topic[0]);
        message->message[0] = (char) (size - at > 255 ? 255 : size - at);
        memcpy(message->message + 1, p + at, (uint8_t) message->message[0]);
        if (last) last->next = message; else first = message;
        last = message;
        if (++waiting > MOST_WAITING) drop_first();
    }
    if (qos) answer(qos == 1 ? PUBACK : PUBREC, id);
}

static void take_packet(int first_byte, const uint8_t *p, size_t size) {
    const int type = first_byte >> 4;
    const uint16_t id = size >= 2 ? (uint16_t) (p[0] << 8 | p[1]) : 0;
    switch (type) {
        case CONNACK:
            if (answer_type == type && size >= 2) answer_code = p[1];
            break;
        case PUBLISH:
            take_message(p, size, first_byte & 15);
            break;
        case PUBREC:
            answer(PUBREL, id);
            break;
        case PUBREL:
            for (size_t i = 0; i < sizeof(open_ids) / sizeof(open_ids[0]); ++i) {
                if (open_ids[i] == id) open_ids[i] = 0;
            }
            answer(PUBCOMP, id);
            break;
        case SUBACK:
        case UNSUBACK:
            if (answer_type == type && answer_id == id) answer_code = size >= 3 ? p[2] : 0;
            break;
        default:
            break;  // PUBACK, PUBCOMP, PINGRESP: nothing waits for them
    }
}

/** Takes the packets that have come. */
static void receive(void) {
    while (net_is_open(&connection)) {
        if (received_room - received_size < 4096) {
            uint8_t *bigger = realloc(received, received_room + 65536);
            if (!bigger) return;
            received = bigger;
            received_room += 65536;
        }
        const int n = net_receive(&connection, received + received_size, received_room - received_size);
        if (n == 0) return;
        if (n < 0) {
            lost();
            return;
        }
        heard_at_ms = net_now_ms();
        received_size += (size_t) n;
        size_t at = 0;
        while (received_size - at >= 2) {
            size_t size = 0, head = 1;
            int shift = 0;
            bool whole = false;
            while (head < 5 && at + head < received_size) {
                const uint8_t c = received[at + head++];
                size |= (size_t) (c & 127) << shift;
                shift += 7;
                if (!(c & 128)) {
                    whole = true;
                    break;
                }
            }
            if (!whole || received_size - at < head + size) break;
            take_packet(received[at], received + at + head, size);
            if (!net_is_open(&connection)) return;
            at += head + size;
        }
        memmove(received, received + at, received_size - at);
        received_size -= at;
    }
}

void mqtt_background(void) {
    if (net_is_open(&connection)) {
        receive();
        const int64_t now = net_now_ms();
        if (net_is_open(&connection) && now - sent_at_ms > KEEP_ALIVE_S * 500) {
            (void) send_packet(PINGREQ << 4, NULL, 0);
        }
        if (net_is_open(&connection) && now - heard_at_ms > KEEP_ALIVE_S * 1500) lost();
    }
    // One message at a time: the program reads it in its interrupt.
    if (first && web_may_deliver(kInterruptWebMqtt)) {
        web_deliver(kInterruptWebMqtt, first->topic, first->message, broker);
        drop_first();
    }
}

/** Waits for the packet a statement needs. Returns its code, or -1. */
static int wait_for_answer(int type, int id, int timeout_ms) {
    answer_type = type;
    answer_id = id;
    answer_code = -1;
    const int64_t end = net_now_ms() + timeout_ms;
    while (net_is_open(&connection) && answer_code == -1 && net_now_ms() < end) {
        receive();
        if (answer_code == -1) net_wait(connection.fd);
    }
    answer_type = 0;
    return answer_code;
}

void mqtt_connect(const char *address, int port, const char *user, const char *password, const char *interrupt, bool quiet) {
    if (net_is_open(&connection)) net_fail("Already connected");
    mqtt_close();
    interrupt_enable(kInterruptWebMqtt, interrupt);
    struct in_addr numbers = net_find(address, 5000);
    snprintf(broker, sizeof(broker), "%s", net_address(numbers));
    if (!quiet) {
        char line[STRINGSIZE];
        snprintf(line, sizeof(line), "Connecting to %s port %d%s\r\n", broker, port, port == 8883 ? " (TLS)" : "");
        display_puts(line);
    }
    // Before it is open: while it waits, mqtt_background() looks at the connection already.
    sent_at_ms = heard_at_ms = net_now_ms();
    net_open(&connection, address, port, 5000, port == 8883);
    heard_at_ms = net_now_ms();

    char id[32];
    snprintf(id, sizeof(id), "MMB4M%llx", (unsigned long long) (mmtime_wall_ns() / 1000));
    uint8_t body[16 + 4 * STRINGSIZE];
    size_t n = put_text(body, "MQTT", 4);
    body[n++] = 4;  // MQTT 3.1.1
    body[n++] = (uint8_t) (2 | (*user ? 128 : 0) | (*user && *password ? 64 : 0));
    body[n++] = 0;
    body[n++] = KEEP_ALIVE_S;
    n += put_text(body + n, id, strlen(id));
    if (*user) n += put_text(body + n, user, strlen(user));
    if (*user && *password) n += put_text(body + n, password, strlen(password));
    const int code = send_packet(CONNECT << 4, body, n) ? wait_for_answer(CONNACK, 0, 5000) : -1;
    if (code != 0) {
        static const char *const reasons[] = { "", "bad proto ver", "bad client id", "server unavail",
                                               "bad user/pass", "not authorized" };
        mqtt_close();
        net_fail("MQTT fail: %s", code < 0 ? "no reply" : code < 6 ? reasons[code] : "unknown");
    }
    if (!quiet) display_puts("Connected\r\n");
}

void mqtt_publish(const char *topic, const char *message, int length, int qos, bool retain) {
    need_client();
    uint8_t body[8 + 2 * STRINGSIZE];
    size_t n = put_text(body, topic, strlen(topic));
    if (qos) {
        const uint16_t id = next_id();
        body[n++] = (uint8_t) (id >> 8);
        body[n++] = (uint8_t) id;
    }
    memcpy(body + n, message, (size_t) length);
    if (!send_packet((uint8_t) (PUBLISH << 4 | qos << 1 | retain), body, n + (size_t) length)) {
        net_fail("MQTT not connected");
    }
}

static bool ask(int type, const char *topic, int qos) {
    need_client();
    const uint16_t id = next_id();
    uint8_t body[8 + STRINGSIZE] = { (uint8_t) (id >> 8), (uint8_t) id };
    size_t n = 2 + put_text(body + 2, topic, strlen(topic));
    if (type == SUBSCRIBE) body[n++] = (uint8_t) qos;
    if (!send_packet((uint8_t) (type << 4 | 2), body, n)) net_fail("MQTT not connected");
    const int code = wait_for_answer(type + 1, id, ANSWER_MS);
    return code >= 0 && code < 128;
}

void mqtt_subscribe(const char *topic, int qos) {
    if (!ask(SUBSCRIBE, topic, qos)) net_fail("Failed to subscribe to %s", topic);
}

void mqtt_unsubscribe(const char *topic) {
    if (!ask(UNSUBSCRIBE, topic, 0)) net_fail("Failed to unsubscribe to %s", topic);
}
