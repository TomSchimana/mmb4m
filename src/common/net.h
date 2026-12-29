/*-*****************************************************************************

MMBasic for Linux (MMB4L)

net.h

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

#if !defined(MMB4L_NET_H)
#define MMB4L_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <netinet/in.h>

/** What the network commands of WEB share. IPv4, as on the devices. */

/** A TCP connection, plain or with TLS. */
typedef struct {
    int fd;      // -1: none
    void *curl;  // the libcurl handle that speaks TLS over it, or NULL
} NetConnection;

#define NET_CLOSED  { -1, NULL }

/** Ends the statement with this message. */
void net_fail(const char *format, ...) __attribute__((noreturn, format(printf, 1, 2)));

/** What a program does while a statement waits; waits up to 5 ms for something to read from fd, -1: for nothing. */
void net_wait(int fd);

int64_t net_now_ms(void);

/** The address of a name, or of numbers; the statement ends with an error after timeout_ms. */
struct in_addr net_find(const char *name, int timeout_ms);

/** The address as numbers, in a buffer of its own. */
const char *net_address(struct in_addr address);

/** Address of this computer in its network, "0.0.0.0" if it has none. */
const char *net_own_address(void);

/** Connects, or ends the statement with an error. */
void net_open(NetConnection *c, const char *name, int port, int timeout_ms, bool tls);

bool net_is_open(const NetConnection *c);

/** Up to size bytes that are there: their number, 0 if none are, -1 if the other side has closed. */
int net_receive(NetConnection *c, void *data, size_t size);

/**
 * Sends all of it; false if it is closed, or if nothing went out for idle_ms.
 *
 * @param background  run the background tasks while it waits; an error of theirs leaves from here.
 */
bool net_send(NetConnection *c, const void *data, size_t size, int idle_ms, bool background);

void net_close(NetConnection *c);

/** WEB TLS CA: the certificates that a server's has to be signed by, "" for no check. */
void net_set_ca(const char *filename);

/** A socket for datagrams, of the port if that is not 0. Returns -1 with errno set. */
int net_udp(int port);

/** What a server listens on: every address of this computer, or with MMB4M_LOCALHOST in the environment, as the tests set it, only itself. */
struct sockaddr_in net_listen_address(int port);

#endif
