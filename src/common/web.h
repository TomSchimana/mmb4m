/*-*****************************************************************************

MMBasic for Linux (MMB4L)

web.h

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

#if !defined(MMB4L_WEB_H)
#define MMB4L_WEB_H

#include <stdbool.h>
#include <stdint.h>

#include "interrupt.h"
#include "net.h"

/** WEB: the server and the client of the program running, and what they do in the background. */

#define WEB_CONNECTIONS  8  // MM.INFO(MAX CONNECTIONS), as on the devices

/** OPTION WEB MESSAGES OFF, until the program ends. */
extern bool web_quiet;

/** What MM.MESSAGE$, MM.TOPIC$ and MM.ADDRESS$ give: MMBasic strings. */
extern char web_message[], web_topic[], web_address[];

/** May the next message be handed over? Not while the program has not read the last one. */
bool web_may_deliver(InterruptType type);

/** Hands a message to the program and calls its interrupt; topic may be NULL. */
void web_deliver(InterruptType type, const char *topic, const char *message, const char *address);

/** WEB OPEN TCP|TLS CLIENT|STREAM and what follows it. */
extern NetConnection web_client;

/** From WEB OPEN to WEB CLOSE TCP CLIENT, also when the server has closed in between. */
extern bool web_client_opened;

/** WEB TCP CLIENT STREAM: what comes goes into data, and the two variables follow. */
void web_client_stream(int data_index, int read_index, int write_index, char *data, int size);
void web_client_close(void);

/** Starts listening on the ports of OPTION TCP SERVER PORT and UDP SERVER PORT, if it does not yet. */
void web_listen(void);

/** Each WEB statement starts with it. */
void web_begin(void);

/** Gives back what a statement that Ctrl-C or an error ended has left, a file half written too. In cmd_web.c. */
void web_statement_end(void);

/** A statement has waited for ms: the program could not answer then, so that is not counted for its requests. */
void web_hold_requests(int64_t ms);

/** The same, and the statement ends with an error if it cannot. */
void web_need_server(void);
void web_need_udp(void);

/** Stops listening: the ports have changed. */
void web_stop_listening(void);

/** A connection of the server, 1 to WEB_CONNECTIONS: has a request come that has not been read? */
bool web_request_waits(int number);

/** The length of the request that waits. */
int web_request_length(int number);

/** Its request, *length bytes, and it counts as read; NULL if none waits. */
const char *web_request_read(int number, int *length);

/** Sends to it; nothing if it has been closed. */
void web_reply(int number, const void *data, size_t size);

/** Closes it when all has been sent. */
void web_reply_end(int number);

/** Closes everything and forgets the interrupts: for RUN and NEW. */
void web_clear(void);

/** For background_tasks(). */
void web_background(void);

#endif
