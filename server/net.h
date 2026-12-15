/*******************************************************************************
 *
 * Copyright (c) 2004 Guillaume Cottenceau
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2, as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 *
 ******************************************************************************/

#include <sys/types.h>
#include <sys/socket.h>
#include <stdlib.h>
#include <unistd.h>

#include <glib.h>
#include "fdlimit.h"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

extern const int proto_major;
extern const int proto_minor;

extern char* current_command;
extern char* pidfile;
extern char* user_to_switch;
extern GList* alert_words;
extern int interval_reregister;
extern int max_bots;  // -b; how many BOT-registered connections may be live at once, server-wide

extern int amount_talk_flood[FB_MAX_FDS];

ssize_t send_line_log(int fd, char* dest_msg, char* inco_msg);
ssize_t send_line_log_push(int fd, char* dest_msg);
ssize_t send_line_log_push_binary(int fd, char* dest_msg, char* printable_msg);
ssize_t send_ok(int fd, char* inco_msg);

/* Non-blocking send-or-queue (BUG-007, see the long comment above its
 * definition in net.c). Every write to a client fd -- ws_send()'s framed
 * WebSocket output included -- goes through this rather than a bare send(),
 * so a peer that has stopped reading can no longer stall the whole
 * single-threaded event loop. Returns len on success (sent immediately, or
 * queued for later delivery -- both count as "handled"), -1 only if the
 * first, immediate attempt hard-errors. */
ssize_t net_queue_send(int fd, const char* data, size_t len);

void connections_manager(void);
void conn_terminated(int fd, char* reason);
int conn_recently_active(int fd);
void create_server(int argc, char **argv);
void register_server(int silent);
void unregister_server(void);
void register_server_async(void);
void close_server(void);
void reread(void);

int conns_nb(void);
void add_prio(int fd);
void remove_prio(int fd);  /* Move fd from prio (in-game) back to normal lobby mode */

/* This server's display name (the -n flag, or the sanitized hostname if unset).
 * Exposed so notify.c can put a recognizable name in a push notification body
 * without needing to know how net.c resolved it. Never NULL or empty. */
const char* net_servername(void);

#ifdef DEBUG
void net_debug(void);
#endif
