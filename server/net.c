/*******************************************************************************
 *
 * Copyright (c) 2004-2012 Guillaume Cottenceau
 *
 * Portions from Mandriva's stage1.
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

/*
 * this file holds network transmission operations.
 * it should be as far away as possible from game considerations
 */

#include <stdlib.h>
#include <errno.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <sys/time.h>
#include <time.h>
#include <signal.h>

#include "win32_compat.h"
#ifndef _WIN32
#  include <unistd.h>
#  include <sys/socket.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <poll.h>
#  include <sys/utsname.h>
#  include <pwd.h>
#  include <regex.h>
#endif

#include <glib.h>

#include "game.h"
#include "account.h"
#include "tournament.h"
#include "tools.h"
#include "log.h"
#include "net.h"
#include "ws.h"
#include "geoip.h"

/* this is set in game.c and used here for answering with
 * the requested command without passing this additional arg */
char* current_command;

const int proto_major = 1;
/* 1.4 adds the PLATFORM command and the per-player platform tag it appends to
 * each LIST entry (see append_player_list_tags, game.c). Clients gate the
 * command on this minor so a new client talking to an older server stays
 * silent instead of collecting an UNKNOWN_COMMAND warning.
 * 1.5 adds the WEEKLY command (the lobby's weekly rankings, see
 * weekly_command in game.c), gated client-side the same way.
 * 1.6 adds AUTH/AUTHSIG, account sign-in (see account.h); the weekly
 * rankings count only signed-in connections from then on.
 * 1.7 adds HISCORE/HISCORES, the world board for single-player runs (see
 * hiscores.h and hiscore_command in game.c). */
const int proto_minor = 8;

static char greets_msg_base[] = "SERVER_READY %s %s";
static char* servername = NULL;
static char* serverlanguage = NULL;

const char* net_servername(void)
{
        return (servername && *servername) ? servername : "this server";
}

static char ok_generic[] = "OK";

static char fl_client_nolf[] = "NO_LF_WITHIN_TOO_MUCH_DATA (I bet you're not a regular FB client, hu?)";
static char fl_client_nulbyte[] = "NUL_BYTE_BEFORE_NEWLINE (I bet you're not a regular FB client, hu?)";
static char fl_server_full[] = "SERVER_IS_FULL";
static char fl_server_overloaded[] = "SERVER_IS_OVERLOADED";
static char fl_client_noactivity[] = "NO_ACTIVITY_WITHIN_GRACETIME";
static char fl_client_blacklisted[] = "YOU_ARE_BLACKLISTED";

static double date_amount_transmitted_reset;

/* Ceiling on a body this server will accept from the master server. The real
   payloads are a server list of a few kilobytes; this only has to be generous
   enough never to reject a legitimate one while keeping an attacker-supplied
   Content-Length away from the arithmetic that sizes the receive buffer. */
#define HTTP_GET_MAX_BODY (4 * 1024 * 1024)

#define DEFAULT_PORT 1511  // a.k.a 0xF 0xB thx misc
#define DEFAULT_MAX_USERS 255
#define DEFAULT_INTERVAL_REREGISTER 60
#define DEFAULT_MAX_TRANSMISSION_RATE 100000
#define DEFAULT_OUTPUT "INFO"
#define DEFAULT_GRACETIME 900
// A bot is an ordinary connection running unattended, so -m's cap on total
// users already bounds it indirectly -- this is a second, tighter knob for
// it specifically. A bot costs the operator CPU (level generation, malus,
// chain reactions) that a lobby-only connection never touches, and an
// operator worried about that resource wants to cap it separately from
// "how many people can be on the server," which they may want left high.
#define DEFAULT_MAX_BOTS 20
static int port = DEFAULT_PORT;
static int max_users = DEFAULT_MAX_USERS;
int interval_reregister = DEFAULT_INTERVAL_REREGISTER;
static int max_transmission_rate = DEFAULT_MAX_TRANSMISSION_RATE;
static int gracetime = DEFAULT_GRACETIME;
int max_bots = DEFAULT_MAX_BOTS;

static int lan_game_mode = 0;

static int tcp_server_socket;
static int udp_server_socket = -1;
/* Set once LAN mode has torn down its listeners because a game started. This
 * is deliberately separate from `udp_server_socket == -1`: that sentinel also
 * covers "discovery was never available", and the two must not be confused —
 * the last-client-exit shutdown below is only correct for the retired case. */
static int lan_listeners_retired = 0;

static int quiet = 0;

static char* external_hostname = "DISTANT_END";
static int external_port = -1;

static char* blacklisted_IPs = NULL;
char* pidfile = NULL;
char* user_to_switch = NULL;

static char* alert_words_file = NULL;
GList * alert_words = NULL;

static GList * conns = NULL;
static GList * conns_prio = NULL;

#define INCOMING_DATA_BUFSIZE 16384
static char * incoming_data_buffers[FB_MAX_FDS];
static int incoming_data_buffers_count[FB_MAX_FDS];
/* WebSocket classification state for newly accepted connections.
 * 1 = pending (not yet known whether WebSocket or plain TCP).
 * Replaces the synchronous 50 ms accept-time sniff with event-loop
 * upgrade detection. */
static int ws_pending[FB_MAX_FDS];
static int ws_pending_count;

/* For WebSocket fds: partial WS frame bytes waiting for the rest of the frame.
 * Kept separate from incoming_data_buffers, which may hold already-decoded game bytes. */
static char * ws_raw_frame_buf[FB_MAX_FDS];
static int    ws_raw_frame_len[FB_MAX_FDS];
static time_t last_data_in[FB_MAX_FDS];
static time_t minute_for_talk_flood[FB_MAX_FDS];
int amount_talk_flood[FB_MAX_FDS];
static int prio[FB_MAX_FDS];

// Hoisted above the output-queue block below, which needs it -- was
// otherwise declared much further down, right before its first use at the
// time (inside handle_incoming_data_generic()).
static int prio_processed;
static time_t current_time;

/* --- Per-fd output queue (audit finding BUG-007) ---------------------------
 *
 * Every accepted fd is read non-blockingly throughout this file (recv() is
 * always called with MSG_DONTWAIT), but until now nothing on the write side
 * matched that: send_line()'s plain-TCP branch called a bare blocking
 * send(), and ws_send() looped calling send() until a WebSocket frame was
 * either fully out or the socket hard-errored. Both are blocking sends on a
 * blocking-mode socket (accept() never sets O_NONBLOCK on these fds) -- so a
 * single peer whose TCP receive window fills up (deliberately or not: a
 * background browser tab, a client that hung, a hostile one) could stall
 * either call for as long as the peer's window stayed full. Since this is a
 * single-threaded select() loop, that stall isn't scoped to the stuck peer --
 * it freezes service to every other connected player for the duration.
 *
 * Fix: every send in this file now goes through net_queue_send() (directly,
 * or via ws_send(), which frames the WebSocket header/payload and then
 * queues the framed bytes the same way). It always makes one non-blocking
 * attempt; whatever doesn't fit is appended to a per-fd byte queue instead
 * of being waited for. connections_manager()'s select() call also watches
 * writability for any fd with a non-empty queue (so it wakes up promptly
 * once space frees), and handle_incoming_data_generic() drains each
 * connection's queue once per loop tick regardless -- the same per-fd pass
 * that already handles reads and the gracetime check, reusing its existing,
 * already-safe conn_terminated()-from-deep-in-a-callback pattern rather than
 * adding a new one.
 *
 * A queue is not allowed to grow or age without limit: a peer whose backlog
 * exceeds OUTQUEUE_MAX_BYTES, or that has had anything unsent for longer
 * than OUTQUEUE_MAX_AGE_SECONDS, gets dropped. This is the same trade-off
 * game.c's process_msg_prio_() already made for real-time gameplay messages
 * on the plain-TCP path (a peer that has genuinely stopped reading cannot be
 * kept indefinitely without starving everyone else) -- applied uniformly
 * here, for every kind of traffic on both transports, instead of being one
 * path's ad hoc policy.
 */
#define OUTQUEUE_MAX_BYTES (256 * 1024)
#define OUTQUEUE_MAX_AGE_SECONDS 30

static GByteArray * outqueue[FB_MAX_FDS];
static time_t outqueue_since[FB_MAX_FDS];  // when outqueue[fd] first became non-empty; 0 while empty

static void outqueue_reset(int fd)
{
        if (outqueue[fd]) {
                g_byte_array_free(outqueue[fd], TRUE);
                outqueue[fd] = NULL;
        }
        outqueue_since[fd] = 0;
}

/* Drains as much of fd's queue as the socket will currently accept, without
 * blocking. Safe to call whether or not anything is queued. Returns -1 only
 * on a hard send error (peer gone); the caller decides whether/how to drop
 * the connection, matching every other fatal socket error in this file.
 * Leaves outqueue[fd] fully freed once drained. */
static int outqueue_flush(int fd)
{
        if (!outqueue[fd] || outqueue[fd]->len == 0)
                return 0;
        while (outqueue[fd]->len > 0) {
                ssize_t n = send(fd, outqueue[fd]->data, outqueue[fd]->len, MSG_NOSIGNAL | MSG_DONTWAIT);
                if (n > 0) {
                        g_byte_array_remove_range(outqueue[fd], 0, (guint)n);
                        continue;
                }
                if (n < 0 && errno == EINTR)
                        continue;
                if (n < 0 && SOCK_EAGAIN)
                        return 0;  // still full -- try again once writable
                return -1;  // hard error
        }
        outqueue_reset(fd);
        return 0;
}

/* Send-or-queue: the single point every write in this file (and ws.c, via
 * ws_send()) ultimately goes through. Never blocks. Returns len on success
 * (sent immediately, or queued for later -- both count as "handled", the
 * same contract send() itself had for its caller), -1 only if the first,
 * immediate attempt hard-errors. A backlog that grows or ages past the caps
 * above is *not* a failure here -- outqueue_flush()'s caller in
 * handle_incoming_data_generic() is what notices and drops the connection,
 * once per loop tick; this function's only job is queuing correctly. */
ssize_t net_queue_send(int fd, const char* data, size_t len)
{
        if (len == 0)
                return 0;

        // Preserve ordering: anything already queued has to stay ahead of
        // this write, so a fresh immediate-send attempt here would risk the
        // peer seeing bytes out of order the moment this one's attempt beat
        // the queue to the socket.
        if (outqueue[fd] && outqueue[fd]->len > 0) {
                g_byte_array_append(outqueue[fd], (const guint8*)data, (guint)len);
                return (ssize_t)len;
        }

        ssize_t sent = send(fd, data, len, MSG_NOSIGNAL | MSG_DONTWAIT);
        if (sent == (ssize_t)len)
                return sent;  // common case: went straight out
        if (sent < 0 && !(errno == EINTR || SOCK_EAGAIN))
                return -1;  // hard error

        size_t already = sent > 0 ? (size_t)sent : 0;
        if (!outqueue[fd]) {
                outqueue[fd] = g_byte_array_new();
                outqueue_since[fd] = current_time;
        }
        g_byte_array_append(outqueue[fd], (const guint8*)(data + already), (guint)(len - already));
        return (ssize_t)len;
}

/* The event loop's view of which descriptors are ready: one byte per
 * descriptor, filled from poll()'s results. A plain fd_set could not hold
 * a descriptor past FD_SETSIZE, so select() capped the server at 256. */
typedef struct { unsigned char on[FB_MAX_FDS]; } fb_fdset;
#define FB_ISSET(fd, set) ((fd) >= 0 && (fd) < FB_MAX_FDS && ((const fb_fdset *)(set))->on[fd])
#define FB_SET(fd, set) do { if ((fd) >= 0 && (fd) < FB_MAX_FDS) (set)->on[fd] = 1; } while (0)

static void fill_write_set_if_pending(gpointer data, gpointer user_data)
{
        int fd = GPOINTER_TO_INT(data);
        if (outqueue[fd] && outqueue[fd]->len > 0)
                FB_SET(fd, (fb_fdset *) user_data);
}

/* send line adding the protocol in front of the supplied msg */
static ssize_t send_line(int fd, char* msg)
{
        static char buf[16384] __attribute__((aligned(4096)));
        int size;
        if (current_command)
                size = snprintf(buf, sizeof(buf), "FB/%d.%d %s: %s\n", proto_major, proto_minor, current_command, msg);
        else
                size = snprintf(buf, sizeof(buf), "FB/%d.%d ???: %s\n", proto_major, proto_minor, msg);
        if (size > (int)(sizeof(buf)-1)) {
                size = (int)(sizeof(buf)-1);
                buf[sizeof(buf)-2] = '\n';
        }
        if (size > 0) {
                if (ws_is_websocket(fd))
                        return ws_send(fd, buf, size);
                return net_queue_send(fd, buf, (size_t)size);
        } else {
                l2(OUTPUT_TYPE_ERROR, "[%d] Format failure, impossible to send message '%s'", fd, msg);
                return 0;
        }
}

ssize_t send_line_log(int fd, char* dest_msg, char* inco_msg)
{
        l3(OUTPUT_TYPE_DEBUG, "[%d] %s -> %s", fd, inco_msg, dest_msg);
        return send_line(fd, dest_msg);
}

ssize_t send_line_log_push(int fd, char* dest_msg)
{
        // drop pre-prio messages for connections in prio mode; there can be some remaining uninteresting
        // messages arriving right in between (TALK)
        if (prio[fd])
                return 0;
        else {
                char * tmp = current_command;
                ssize_t b;
                current_command = "PUSH";
                l2(OUTPUT_TYPE_DEBUG, "[%d] PUSH %s", fd, dest_msg);
                b = send_line(fd, dest_msg);
                current_command = tmp;
                return b;
        }
}

ssize_t send_line_log_push_binary(int fd, char* dest_msg, char* printable_msg)
{
        char * tmp = current_command;
        ssize_t b;
        current_command = "PUSH";
        l2(OUTPUT_TYPE_DEBUG, "[%d] PUSH (binary message) %s", fd, printable_msg);
        b = send_line(fd, dest_msg);
        current_command = tmp;
        return b;
}

ssize_t send_ok(int fd, char* inco_msg)
{
        return send_line_log(fd, ok_generic, inco_msg);
}


static void fill_conns_set(gpointer data, gpointer user_data)
{
        FB_SET(GPOINTER_TO_INT(data), (fb_fdset *) user_data);
}

/* poll() over every descriptor marked in `want_read`/`want_write`, then
 * rewrites `want_read` to the ones readable (or hung up or in error, which
 * a read then reports) and `want_write` to the ones writable -- select()'s
 * in-place contract, so the loop below reads the results exactly as it did
 * select()'s. Returns poll()'s result. */
static int poll_sets(fb_fdset *want_read, fb_fdset *want_write, int timeout_ms)
{
        static struct pollfd pfds[FB_MAX_FDS];
        int n = 0, fd, i, retval;
        for (fd = 0; fd < FB_MAX_FDS; fd++) {
                short ev = (want_read->on[fd] ? POLLIN : 0) | (want_write->on[fd] ? POLLOUT : 0);
                if (!ev) continue;
                pfds[n].fd = fd;
                pfds[n].events = ev;
                pfds[n].revents = 0;
                n++;
        }
        retval = poll(pfds, (nfds_t)n, timeout_ms);
        memset(want_read, 0, sizeof(*want_read));
        memset(want_write, 0, sizeof(*want_write));
        if (retval <= 0) return retval;
        for (i = 0; i < n; i++) {
                if (pfds[i].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL))
                        want_read->on[pfds[i].fd] = 1;
                if (pfds[i].revents & POLLOUT)
                        want_write->on[pfds[i].fd] = 1;
        }
        return retval;
}

static int recalculate_list_games = 0;
static GList * new_conns;
static int iterating_connections; /* 0 idle, 1 priority, 2 lobby */
static int interrupt_loop_processing = 0;
void conn_terminated(int fd, char* reason)
{
        if (g_list_find(new_conns, GINT_TO_POINTER(fd))) {  // we can be recursively called if two players disconnect at the exact same time
                l2(OUTPUT_TYPE_CONNECT, "[%d] Closing connection: %s", fd, reason);
                game_flush_pending_for(fd);   // before its account and tags are cleared below
                SOCKET_CLOSE(fd);
                ws_reset(fd);
                if (ws_pending[fd]) {
                        ws_pending[fd] = 0;
                        ws_pending_count--;
                }
                free(incoming_data_buffers[fd]);
                free(ws_raw_frame_buf[fd]);
                ws_raw_frame_buf[fd] = NULL;
                ws_raw_frame_len[fd] = 0;
                outqueue_reset(fd);  // BUG-007: drop any unsent backlog along with everything else
                if (nick[fd] != NULL) {
                        FILE *jf = fopen("joiners.log", "a");
                        if (jf) {
                                time_t now = time(NULL);
                                struct tm *tm_info = gmtime(&now);
                                char tbuf[32];
                                strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S UTC", tm_info);
                                fprintf(jf, "%s  %-15s  %s  DISCONNECT\n", tbuf, IP[fd] ? IP[fd] : "unknown", nick[fd]);
                                fclose(jf);
                        }
                        free(nick[fd]);
                        nick[fd] = NULL;
                }
                if (geoloc[fd] != NULL) {
                        free(geoloc[fd]);
                        geoloc[fd] = NULL;
                }
                platform_tag[fd] = 0;
                input_tag[fd] = 0;
                country_tag[fd][0] = '\0';
                join_alert_deferred[fd] = 0;
                account_reset(fd);
                free(IP[fd]);
                IP[fd] = NULL;
                if (is_bot[fd]) {
                        is_bot[fd] = 0;
                        bots_connected--;
                }
                new_conns = g_list_remove(new_conns, GINT_TO_POINTER(fd));
                player_part_game(fd);                       // this is where the recursive call can come from (process_msg_prio with a failed send)
                player_disconnects(fd);
                recalculate_list_games = 1;
                interrupt_loop_processing = 1;
                if (lan_game_mode && g_list_length(new_conns) == 0 && lan_listeners_retired) {
                        l0(OUTPUT_TYPE_INFO, "LAN game mode server exiting on last client exit.");
                        exit(EXIT_SUCCESS);
                }
        }
}

/* Has fd sent us anything within the last few seconds? Lobby clients poll
 * LIST every 500ms (see mainmenu_netpanel.cpp), so a genuinely live
 * connection has very recent traffic *once it reaches the lobby list
 * screen*; a connection that's gone silent for longer than this is almost
 * certainly a stale ghost from an unclean disconnect rather than a
 * still-open second session. Used by the NICK handler to decide whether a
 * same-nickname collision is a real duplicate live client (reject the new
 * one) or a ghost to evict.
 *
 * 2026-09-11: widened from 2s to 10s after a report of "half the players in
 * a local 4-instance tournament immediately left." Several app instances
 * launched close together all default to the same nickname (one shared
 * SDL_GetPrefPath() prefs file per machine) and race to send NICK before
 * every instance's 500ms LIST polling has ramped up -- screen transitions,
 * asset loading, or simply the user still clicking through menus on the
 * other windows can leave a genuinely live connection quiet for longer than
 * 2s before its first poll. A false "stale" verdict here doesn't reject the
 * newcomer, it silently conn_terminated()s the real, still-connected
 * player -- exactly what "immediately left" looks like from their side. 10s
 * is a wide enough margin to absorb that startup jitter while still being
 * far shorter than the many seconds a person actually takes to notice a
 * real disconnect and relaunch, so genuine ghost cleanup on reconnect is
 * unaffected. See tests/server_discordalert_test.py's
 * test_reconnect_replacing_a_ghost_does_not_re_announce. */
int conn_recently_active(int fd)
{
        return (current_time - last_data_in[fd]) < 10;
}

static char * get_greets_msg(void);

static int need_another_run;
static void handle_incoming_data_generic(gpointer data, gpointer user_data, int prio)
{
        int fd = GPOINTER_TO_INT(data);

        /* Drain this connection's pending output before anything else this
         * tick (BUG-007 -- see the long comment above net_queue_send()). A
         * hard error while flushing, or a backlog that has grown or aged
         * past the caps, means this peer has effectively stopped reading;
         * terminate it the same way a read error would, reusing the exact
         * conn_terminated()-then-return pattern already used throughout the
         * rest of this function rather than adding a new one. */
        if (outqueue[fd]) {
                if (outqueue_flush(fd) < 0) {
                        conn_terminated(fd, "system error on send");
                        return;
                }
                if (outqueue[fd] &&
                    (outqueue[fd]->len >= OUTQUEUE_MAX_BYTES ||
                     current_time - outqueue_since[fd] > OUTQUEUE_MAX_AGE_SECONDS)) {
                        l2(OUTPUT_TYPE_INFO,
                           "[%d] Output backlog stalled (%u bytes unsent) -- destination is not reading data "
                           "(illegal FB client) or our upload bandwidth is saturated, closing connection",
                           fd, outqueue[fd]->len);
                        conn_terminated(fd, "output queue stalled -- peer not reading");
                        return;
                }
        }

        /* Classify newly accepted connections: WebSocket upgrade or plain TCP.
         * Moves the detection out of the synchronous accept path into the
         * event loop so accept never blocks (IMP-011). */
        if (ws_pending[fd]) {
                if (!interrupt_loop_processing
                    && FB_ISSET(fd, user_data)) {
                        /* Data arrived — accumulate and try WebSocket upgrade.
                         * incoming_data_buffers[fd] is unused before classification
                         * completes — reuse it as scratch for the handshake
                         * accumulator. Read new bytes directly after the old ones. */
                        int acc_len = incoming_data_buffers_count[fd];
                        ssize_t peeklen = recv(fd, incoming_data_buffers[fd] + acc_len,
                                               INCOMING_DATA_BUFSIZE - 1 - acc_len, MSG_DONTWAIT);
                        if (peeklen == 0) {
                                conn_terminated(fd, "peer shutdown during classification");
                                return;
                        }
                        if (peeklen < 0)
                                peeklen = 0;
                        int total = acc_len + (int)peeklen;
                        if (total >= INCOMING_DATA_BUFSIZE) {
                                conn_terminated(fd, "handshake data exceeds buffer");
                                return;
                        }
                        incoming_data_buffers[fd][total] = '\0';

                        int result = ws_try_upgrade_from_data(fd, incoming_data_buffers[fd], total);
                        if (result > 0) {
                                /* Upgrade completed — send greeting as WS frame.
                                 * Route leftover bytes (pipelined WS frames) to
                                 * ws_raw_frame_buf so ws_decode_inplace processes
                                 * them on the next read, preserving the invariant
                                 * that incoming_data_buffers holds only decoded bytes. */
                                ws_pending[fd] = 0;
                                ws_pending_count--;
                                incoming_data_buffers_count[fd] = 0;
                                /* A browser player's country, from the address nginx
                                 * forwarded. Only the two-letter code is kept; a
                                 * COUNTRY the client sends later still replaces it. */
                                if (ws_forwarded_ip(fd)[0])
                                        geoip_lookup(ws_forwarded_ip(fd), country_tag[fd]);
                                send_line_log_push(fd, get_greets_msg());
                                if (total > result) {
                                        memcpy(ws_raw_frame_buf[fd],
                                               incoming_data_buffers[fd] + result,
                                               (size_t)(total - result));
                                        ws_raw_frame_len[fd] = total - result;
                                }
                                return;
                        } else if (result == 0) {
                                /* Definitely not a WebSocket request (4+ bytes seen
                                 * that don't start with "GET "). Classify as plain
                                 * TCP, send greeting. Data is already in
                                 * incoming_data_buffers; fall through so the
                                 * normal path below runs its complete lines
                                 * now. Returning here left them waiting for
                                 * the next select() wakeup -- up to the 30s
                                 * idle timeout on a quiet server, which is
                                 * how long a room bot (NICK/BOT/JOIN sent
                                 * with the connect) took to appear. */
                                ws_pending[fd] = 0;
                                ws_pending_count--;
                                incoming_data_buffers_count[fd] = total;
                                send_line_log_push(fd, get_greets_msg());
                        } else {
                                /* result == -1: incomplete — handshake looks like
                                 * WebSocket but \r\n\r\n hasn't arrived yet. Data
                                 * is already in incoming_data_buffers[fd] at the
                                 * next read offset. Leave ws_pending set so the
                                 * next read for this fd retries with more data. */
                                incoming_data_buffers_count[fd] = total;
                                /* Cap accumulation so a stalled partial header
                                 * doesn't grow forever. */
                                if (total > 4096) {
                                        conn_terminated(fd, "WebSocket handshake too large");
                                        return;
                                }
                                return;
                        }
                } else {
                        /* No data yet. If we already have accumulated handshake
                         * bytes (incomplete WS upgrade in progress), don't
                         * classify yet — wait for more data on the next pass. */
                        if (incoming_data_buffers_count[fd] > 0)
                                return;
                        /* Native TCP client waiting for greeting */
                        ws_pending[fd] = 0;
                        ws_pending_count--;
                        send_line_log_push(fd, get_greets_msg());
                        return;
                }
        }

        if (!interrupt_loop_processing
            && (FB_ISSET(fd, user_data)
                || (incoming_data_buffers_count[fd] > 0 && incoming_data_buffers[fd][incoming_data_buffers_count[fd]-1] == '\n'))) {
                char buf[INCOMING_DATA_BUFSIZE];
                ssize_t len;

                /* incoming_data_buffers[fd] holds decoded game bytes from non-prio buffering.
                 * ws_raw_frame_buf[fd] holds raw partial WS frame bytes from the last recv.
                 * These two are kept strictly separate so ws_decode_inplace is never called
                 * on already-decoded game protocol text. */
                ssize_t offset = incoming_data_buffers_count[fd];
                incoming_data_buffers_count[fd] = 0;
                memcpy(buf, incoming_data_buffers[fd], offset);

                /* For WebSocket fds: put any pending raw frame bytes right after the decoded
                 * prefix, so recv() appends new raw data immediately after them. */
                ssize_t ws_prefix = 0;
                if (ws_is_websocket(fd)) {
                        ws_prefix = ws_raw_frame_len[fd];
                        ws_raw_frame_len[fd] = 0;
                        memcpy(buf + offset, ws_raw_frame_buf[fd], ws_prefix);
                }

                len = recv(fd, buf + offset + ws_prefix, INCOMING_DATA_BUFSIZE - 1 - offset - ws_prefix, MSG_DONTWAIT);
                if (len == -1 && !SOCK_EAGAIN) {
                        l2(OUTPUT_TYPE_DEBUG, "[%d] System error on recv: %s", fd, strerror(errno));
                        conn_terminated(fd, "system error on recv");
                        return;

                } else if (len == 0) {
                        conn_terminated(fd, "peer shutdown");
                        return;

                } else {

                        char* ptr;
                        char* eol;

                        if (len == -1)
                                len = 0;

                        last_data_in[fd] = current_time;
                        if (minute_for_talk_flood[fd] != current_time/60) {
                                minute_for_talk_flood[fd] = current_time/60;
                                amount_talk_flood[fd] = 0;
                        }

                        len += offset + ws_prefix;

                        /* For WebSocket connections: decode only the raw portion of the buffer
                         * (ws_prefix raw frame bytes + new recv bytes, starting at buf+offset).
                         * buf[0..offset-1] already contains decoded game bytes — never re-decode them. */
                        if (ws_is_websocket(fd) && len > offset) {
                                int raw_total = (int)(len - offset);
                                int decoded_out = ws_decode_inplace(buf + offset, &raw_total);
                                if (decoded_out < 0) {
                                        conn_terminated(fd, "websocket protocol error");
                                        return;
                                }
                                /* buf[offset..offset+decoded_out-1]          = newly decoded game payload
                                 * buf[offset+decoded_out..offset+raw_total-1] = raw partial WS frame (if any) */
                                int raw_partial = raw_total - decoded_out;
                                if (raw_partial > 0) {
                                        memcpy(ws_raw_frame_buf[fd], buf + offset + decoded_out, (size_t)raw_partial);
                                        ws_raw_frame_len[fd] = raw_partial;
                                }
                                len = offset + decoded_out;
                                if (len == 0) return;  /* only partial frame(s), nothing to process yet */
                        }

                        // If we don't have a newline, it means we are seeing a partial send. Buffer
                        // them, since we can't synchronously wait for newline now or else we'd offer a
                        // nice easy shot for DOS (and beside, this would slow down the whole rest).
                        if (len == 0 || buf[len-1] != '\n') {
                                if (len == INCOMING_DATA_BUFSIZE - 1) {
                                        send_line_log_push(fd, fl_client_nolf);
                                        conn_terminated(fd, "too much data without LF");
                                        return;
                                }
                                l2(OUTPUT_TYPE_DEBUG, "[%d] buffering %zd bytes (this is normal)", fd, len);
                                memcpy(incoming_data_buffers[fd], buf, len);
                                incoming_data_buffers_count[fd] = len;
                                return;
                        }

                        /* string operations will need a NULL conn_terminated string */
                        buf[len] = '\0';
                        ptr = buf;

                        while (1) {
                                if (!(eol = strchr(ptr, '\n'))) {
                                        // the bad bad guy sent a 0 byte before the \n
                                        if (!prio)
                                                send_line_log_push(fd, fl_client_nulbyte);
                                        conn_terminated(fd, "NUL byte before newline");
                                        return;
                                }

                                if (prio) {
                                        // prio e.g. in game; we split messages because p and ! must be treated specially (see game::process_msg_prio)
                                        // Text protocol commands (FB/x.y CMD) from a prio connection must be handled
                                        // as text — not broadcast to other players. This allows PART to work mid-game.
                                        if (strncmp(ptr, "FB/", 3) == 0) {
                                                eol[0] = '\0';
                                                if (process_msg(fd, ptr)) {
                                                        conn_terminated(fd, "process_msg said to shutdown this connection");
                                                        return;
                                                }
                                                if (interrupt_loop_processing) return;
                                                ssize_t remaining = len - (eol + 1 - ptr);
                                                if (remaining > 0) {
                                                        memcpy(incoming_data_buffers[fd], eol + 1, (size_t)remaining);
                                                        incoming_data_buffers_count[fd] = remaining;
                                                        need_another_run = 1;
                                                }
                                                break;
                                        }
                                        process_msg_prio(fd, ptr, eol - ptr + 1);
                                        len -= eol - ptr + 1;
                                        if (len == 0) {
                                                prio_processed = 1;
                                                break;
                                        }
                                        ptr = eol + 1;

                                } else {
                                        eol[0] = '\0';
                                        if (process_msg(fd, ptr)) {
                                                conn_terminated(fd, "process_msg said to shutdown this connection");
                                                return;
                                        }

                                        // process_msg > talk (flooding) > conn_terminated
                                        if (interrupt_loop_processing)
                                            return;

                                        if (eol + 1 - ptr < len) {
                                                ssize_t remaining = len - (eol + 1 - ptr);
                                                l2(OUTPUT_TYPE_DEBUG, "multiple non-prio messages for %d, buffering (%zd bytes)", fd, remaining);
                                                memcpy(incoming_data_buffers[fd], eol + 1, remaining);
                                                incoming_data_buffers_count[fd] = remaining;
                                                need_another_run = 1;
                                        }
                                        /* must handle only one message, because we might have multiple and subsequent might need to be
                                           treated as prio message if the one before is about starting the game */
                                        break;
                                }
                        }
                }
                return;
        }
        if (prio) {
                // 5 seconds is in game gracetime after which player is kicked out
                if (current_time - last_data_in[fd] > 5) {
                        conn_terminated(fd, "no activity within gracetime (during game, gracetime of 5 secs)");
                }
        } else {
                if (current_time - last_data_in[fd] > gracetime) {
                        send_line_log_push(fd, fl_client_noactivity);
                        conn_terminated(fd, "no activity within gracetime (not during game)");
                }
        }
}

static void handle_incoming_data(gpointer data, gpointer user_data)
{
        handle_incoming_data_generic(data, user_data, 0);
}
static void handle_incoming_data_prio(gpointer data, gpointer user_data)
{
        handle_incoming_data_generic(data, user_data, 1);
}

static void handle_udp_request(void)
{
        static char ok_input_beginning_base[] = "FB/%d.";
        static char * ok_input_beginning = NULL;
        static char ok_input_end[] = " SERVER PROBE";
        static char fl_unrecognized_base[] = "FB/%d.%d You don't exist, go away.\n";
        static char * fl_unrecognized = NULL;
        static char ok_answer_base[] = "FB/%d.%d SERVER HERE AT PORT %d";
        static char * ok_answer = NULL;
        int n;
        char msg[128];
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        char * answer;

        if (!ok_input_beginning)   // C sux
                ok_input_beginning = asprintf_(ok_input_beginning_base, proto_major);
        if (!ok_answer)
                ok_answer = asprintf_(ok_answer_base, proto_major, proto_minor, port);
        if (!fl_unrecognized)
                fl_unrecognized = asprintf_(fl_unrecognized_base, proto_major, proto_minor);

        memset(msg, 0, sizeof(msg));
        /* Reserve the last byte for the terminator: recvfrom does not NUL-terminate,
           so a full-length datagram would overwrite every zero left by the memset and
           the unbounded strstr below would then read past the end of this buffer. */
        n = recvfrom(udp_server_socket, msg, sizeof(msg) - 1, 0, (struct sockaddr *) &client_addr, &client_len);
        if (n == -1) {
                l1(OUTPUT_TYPE_ERROR, "recvfrom: %s", strerror(errno));
                return;
        }
        msg[n] = '\0';

        l2(OUTPUT_TYPE_DEBUG, "UDP server receives %d bytes from %s.", n, inet_ntoa(client_addr.sin_addr));
        if (strncmp(msg, ok_input_beginning, strlen(ok_input_beginning)) || !strstr(msg, ok_input_end) || (lan_game_mode && g_list_length(conns_prio) > 0)) {
                answer = fl_unrecognized;
                l0(OUTPUT_TYPE_DEBUG, "Unrecognized/full.");
        } else {
                answer = ok_answer;
                l0(OUTPUT_TYPE_DEBUG, "Valid FB server probe, answering.");
        }

        if (sendto(udp_server_socket, answer, strlen(answer), 0, (struct sockaddr *) &client_addr, sizeof(client_addr)) != (ssize_t)strlen(answer)) {
                l1(OUTPUT_TYPE_ERROR, "sendto: %s", strerror(errno));
        }
}

static char * greets_msg = NULL;
static char * get_greets_msg(void)
{
        if (!greets_msg) {
                greets_msg = asprintf_(greets_msg_base, servername, serverlanguage);
        }
        return greets_msg;
}

static char * http_get(char* host, int port, char* path);

/* The master server is fetched on a worker thread, never on the event loop:
 * http_get() resolves a name, connects with no timeout and then waits up to
 * 20s per read, so a slow or unreachable www.frozen-bubble.org used to freeze
 * every game on the server for as long as it took (an ADMIN_REREAD, or a
 * Windows server's periodic re-registration). One worker at a time
 * (http_busy), since gethostbyname() is not thread-safe; a fetch asked for
 * while one is running is dropped, and the next reread asks again. The
 * downloaded list is handed back through blacklist_pending and installed by
 * the loop itself (install_pending_blacklist()), so blacklisted_IPs is only
 * ever touched on the main thread. */
static gint http_busy = 0;
static GMutex blacklist_mutex;
static char* blacklist_pending = NULL;

static gpointer blacklist_worker(gpointer data)
{
        (void)data;
        char* doc = http_get("www.frozen-bubble.org", 80, "/servers/blacklisted_IPs");
        if (doc) {
                g_mutex_lock(&blacklist_mutex);
                free(blacklist_pending);
                blacklist_pending = doc;
                g_mutex_unlock(&blacklist_mutex);
        }
        g_atomic_int_set(&http_busy, 0);
        return NULL;
}

static gpointer register_worker(gpointer data)
{
        (void)data;
        register_server(1);
        g_atomic_int_set(&http_busy, 0);
        return NULL;
}

static void start_http_worker(GThreadFunc func, const char* name)
{
        if (!g_atomic_int_compare_and_exchange(&http_busy, 0, 1)) {
                l1(OUTPUT_TYPE_INFO, "Master server busy, skipping %s.", name);
                return;
        }
        GThread* t = g_thread_try_new(name, func, NULL, NULL);
        if (t)
                g_thread_unref(t);
        else
                g_atomic_int_set(&http_busy, 0);
}

static void download_blacklisted_IPs(void)
{
        start_http_worker(blacklist_worker, "blacklist");
}

void register_server_async(void)
{
        start_http_worker(register_worker, "register");
}

static void install_pending_blacklist(void)
{
        char* doc;
        g_mutex_lock(&blacklist_mutex);
        doc = blacklist_pending;
        blacklist_pending = NULL;
        g_mutex_unlock(&blacklist_mutex);
        if (doc) {
                free(blacklisted_IPs);
                blacklisted_IPs = asprintf_(",%s", doc);
                free(doc);
        }
}

static volatile sig_atomic_t shutdown_requested = 0;

void connections_manager(void)
{
        struct sockaddr_in client_addr;
        socklen_t len = sizeof(client_addr);
        struct timeval tv;
        double now, delta, rate;

        if (!quiet)
                download_blacklisted_IPs();
        date_amount_transmitted_reset = get_current_time_exact();

        while (1) {
                if (shutdown_requested) {
                        l0(OUTPUT_TYPE_INFO, "Received SIGTERM, terminating.");
                        close_server();
                        unregister_server();
                        exit(EXIT_SUCCESS);
                }
                int fd;
                int retval;
                // Static: the skip-select fast path below reuses the last
                // pass's readable set.
                static fb_fdset conns_set;
                static fb_fdset write_set;  // fds with a non-empty output queue (BUG-007)

                tournament_tick(g_get_monotonic_time() / G_USEC_PER_SEC);
                game_tick(g_get_monotonic_time());
                reregister_server_if_needed();
                install_pending_blacklist();

                if (recalculate_list_games)
                        calculate_list_games();
                recalculate_list_games = 0;

                // Whether this iteration ran a fresh select() (vs. reusing the stale
                // conns_set from need_another_run's skip-select fast path below). Only a
                // fresh select() can be trusted for the listening sockets: accept() and
                // recvfrom() are both blocking calls with no fd to select()/EAGAIN out of,
                // so acting on a stale "readable" bit here -- left over from an earlier
                // iteration that already consumed the one pending connection -- hangs the
                // entire single-threaded event loop forever waiting for a connection that
                // isn't actually there. (The per-client handle_incoming_data* reads below
                // are unaffected: recv() there uses MSG_DONTWAIT, so a stale bit at worst
                // costs a harmless EAGAIN.)
                int did_select = !need_another_run;

                if (!need_another_run) {
                        memset(&conns_set, 0, sizeof(conns_set));
                        memset(&write_set, 0, sizeof(write_set));
                        g_list_foreach(conns, fill_conns_set, &conns_set);
                        g_list_foreach(conns_prio, fill_conns_set, &conns_set);
                        if (tcp_server_socket != -1)
                                FB_SET(tcp_server_socket, &conns_set);
                        if (udp_server_socket != -1)
                                FB_SET(udp_server_socket, &conns_set);

                        // Also wake up as soon as a backlogged connection's socket
                        // becomes writable again, rather than only on the next read
                        // activity from *some* connection or the 30s/200ms timeout
                        // below. handle_incoming_data_generic() is what actually
                        // drains a queue once woken (see BUG-007 above); this only
                        // decides how promptly select() returns to let it do that --
                        // the flush itself never depends on this bit being set, since
                        // a non-blocking send() that isn't actually ready just costs
                        // a harmless EAGAIN.
                        g_list_foreach(conns, fill_write_set_if_pending, &write_set);
                        g_list_foreach(conns_prio, fill_write_set_if_pending, &write_set);

                        /* When connections are waiting for WebSocket-vs-TCP
                         * classification, use a short timeout so native clients
                         * receive the server greeting promptly instead of waiting
                         * for the full gracetime interval. */
                        if (ws_pending_count > 0 || tournament_has_running() ||
                            games_have_pending_stats()) {
                                tv.tv_sec = 0;
                                tv.tv_usec = 200000;
                        } else {
                                tv.tv_sec = 30;
                                tv.tv_usec = 0;
                        }

                        if ((retval = poll_sets(&conns_set, &write_set,
                                                (int)(tv.tv_sec * 1000 + tv.tv_usec / 1000))) == -1) {
                                if (errno == EINTR)
                                        continue;
                                l1(OUTPUT_TYPE_ERROR, "poll: %s", strerror(errno));
                                exit(EXIT_FAILURE);
                        }

                        // timeout — still check gracetime for all idle connections
                        // (stale/half-open TCP connections are only evicted here)
                        if (!retval) {
                                current_time = get_current_time();
                                // conns_set is empty after timeout; FD_ISSET will be false for all
                                // fds, so handle_incoming_data_generic falls through to gracetime check
                                iterating_connections = 2;
                new_conns = g_list_copy(conns);
                                g_list_foreach(conns, handle_incoming_data, &conns_set);
                                g_list_free(conns);
                                conns = new_conns;
                iterating_connections = 0;
                                iterating_connections = 1;
                new_conns = g_list_copy(conns_prio);
                                g_list_foreach(conns_prio, handle_incoming_data_prio, &conns_set);
                                g_list_free(conns_prio);
                                conns_prio = new_conns;
                iterating_connections = 0;
                                continue;
                        }
                }

                current_time = get_current_time();  // a bit of caching
                prio_processed = 0;
                interrupt_loop_processing = 0;
                need_another_run = 0;
                iterating_connections = 1;
                new_conns = g_list_copy(conns_prio);
                g_list_foreach(conns_prio, handle_incoming_data_prio, &conns_set);
                g_list_free(conns_prio);
                conns_prio = new_conns;
                iterating_connections = 0;

                // prio has higher priority (astounding statement, eh?)
                if (prio_processed || interrupt_loop_processing)
                        continue;

                iterating_connections = 2;
                new_conns = g_list_copy(conns);
                g_list_foreach(conns, handle_incoming_data, &conns_set);
                g_list_free(conns);
                conns = new_conns;
                iterating_connections = 0;

                if (did_select && tcp_server_socket != -1 && FB_ISSET(tcp_server_socket, &conns_set)) {
                        len = sizeof(client_addr);
                        if ((fd = accept(tcp_server_socket, (struct sockaddr *) &client_addr, &len)) == -1) {
                                l1(OUTPUT_TYPE_ERROR, "accept: %s", strerror(errno));
                                continue;
                        }

                        l2(OUTPUT_TYPE_CONNECT, "Accepted connection from %s: fd %d", inet_ntoa(client_addr.sin_addr), fd);
                        if (fd >= FB_MAX_FDS || conns_nb() >= max_users || (lan_game_mode && g_list_length(conns_prio) > 0)) {
                                // don't overrun prio in send_line_log_push
                                if (fd < FB_MAX_FDS) {
                                        send_line_log_push(fd, fl_server_full);
                                }
                                l1(OUTPUT_TYPE_INFO, "[%d] Closing connection (server full)", fd);
                                SOCKET_CLOSE(fd);
                                continue;
                        }

                        if (blacklisted_IPs != NULL) {
                                char* blacklist_search = asprintf_(",%s", inet_ntoa(client_addr.sin_addr));
                                if (strstr(blacklisted_IPs, blacklist_search) != NULL) {
                                        send_line_log_push(fd, fl_client_blacklisted);
                                        l2(OUTPUT_TYPE_INFO, "[%d] Blacklisted client (%s)", fd, inet_ntoa(client_addr.sin_addr));
                                        SOCKET_CLOSE(fd);
                                        free(blacklist_search);
                                        continue;
                                }
                                free(blacklist_search);
                        }

                        now = get_current_time_exact();
                        delta = now - date_amount_transmitted_reset;
                        if (delta > 0) {
                                rate = get_reset_amount_transmitted() / delta;
                                l1(OUTPUT_TYPE_DEBUG, "Transmission rate: %.2f bytes/sec", rate);
                        } else {
                                rate = 0;
                        }
                        date_amount_transmitted_reset = now;
                        if (rate > max_transmission_rate) {
                                send_line_log_push(fd, fl_server_overloaded);
                                l1(OUTPUT_TYPE_INFO, "[%d] Closing connection (maximum transmission rate reached)", fd);
                                SOCKET_CLOSE(fd);
                                continue;
                        }

                        // Enable TCP keepalive so a peer that vanishes without a clean
                        // FIN/RST (network drop, laptop sleep, OOM-killed client) gets
                        // detected by the kernel well before the gracetime backstop
                        // would otherwise catch it - left at OS defaults (commonly ~2
                        // hours idle) this is the single biggest source of long-lived
                        // "ghost" entries in the online/room lists.
                        {
                                int ka = 1;
                                setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, (const char*)&ka, sizeof(ka));
#ifndef _WIN32
                                int idle = 15;
#ifdef __APPLE__
                                setsockopt(fd, IPPROTO_TCP, TCP_KEEPALIVE, &idle, sizeof(idle));
#else
                                int intvl = 5, cnt = 3;
                                setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
                                setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
                                setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof(cnt));
#endif
#endif
                        }

                        // We've really accepted this new connection. Init data.
                        last_data_in[fd] = current_time;
                        minute_for_talk_flood[fd] = current_time/60;
                        amount_talk_flood[fd] = 0;
                        nick[fd] = NULL;
                        geoloc[fd] = NULL;
                        platform_tag[fd] = 0;
                        input_tag[fd] = 0;
                        country_tag[fd][0] = '\0';
                        join_alert_deferred[fd] = 0;
                        account_reset(fd);
                        IP[fd] = strdup_(inet_ntoa(client_addr.sin_addr));
                        prio[fd] = 0;
                        // Defensive: conn_terminated() already resets this when the
                        // previous connection on this fd number closed, but a fd
                        // number is only ever reused by the OS, never guaranteed
                        // clean by this program's own bookkeeping alone.
                        outqueue_reset(fd);
                        remote_proto_minor[fd] = -1;
                        // Defer WebSocket detection to the event loop so the
                        // accept path never blocks. Browser clients send their
                        // HTTP upgrade immediately and will be picked up on the
                        // next select() pass; native TCP clients wait for the
                        // greeting, which is sent on the first gracetime pass.
                        ws_pending[fd] = 1;
                        ws_pending_count++;
                        conns = g_list_append(conns, GINT_TO_POINTER(fd));
                        player_connects(fd);
                        incoming_data_buffers[fd] = malloc_(sizeof(char) * INCOMING_DATA_BUFSIZE);
                        incoming_data_buffers_count[fd] = 0;
                        ws_raw_frame_buf[fd] = malloc_(sizeof(char) * INCOMING_DATA_BUFSIZE);
                        ws_raw_frame_len[fd] = 0;
                        admin_authorized[fd] = streq("127.0.0.1", inet_ntoa(client_addr.sin_addr));
                        recalculate_list_games = 1;
                }

                if (did_select && udp_server_socket != -1 && FB_ISSET(udp_server_socket, &conns_set))
                        handle_udp_request();
        }
}


int conns_nb(void)
{
        return g_list_length(conns_prio) + g_list_length(conns);
}

void add_prio(int fd)
{
        /* Same hazard remove_prio() documents above: a tournament can start
         * a room straight from the idle tick (iterating_connections == 0,
         * via tournament_tick() -> game_tournament_start()), not just from
         * a normal OK_GAME_START while conns is being iterated
         * (iterating_connections == 2). new_conns is a fresh copy of conns
         * only during that second case; at idle it's just a stale alias of
         * conns itself (or, mid-game, of conns_prio) left over from the
         * previous segment. Removing fd from it there mutates conns's own
         * nodes without conns ever being reassigned to the result -- if fd
         * was the list head, conns is left pointing at freed storage.
         * Guarding on prio[fd] also prevents double-appending fd into
         * conns_prio if it's already been promoted. */
        if (prio[fd])
                return;
        GList **source = iterating_connections == 2 ? &new_conns : &conns;
        *source = g_list_remove(*source, GINT_TO_POINTER(fd));
        conns_prio = g_list_append(conns_prio, GINT_TO_POINTER(fd));
        prio[fd] = 1;
        if (lan_game_mode && g_list_length(conns_prio) > 0 && !lan_listeners_retired) {
                if (tcp_server_socket != -1)
                        SOCKET_CLOSE(tcp_server_socket);
                if (udp_server_socket != -1)
                        SOCKET_CLOSE(udp_server_socket);
                tcp_server_socket = udp_server_socket = -1;
                lan_listeners_retired = 1;
        }
}

/* Move fd from prio (in-game) mode back to normal lobby (conns) mode.
 * Called when a player voluntarily sends PART while in-game, so subsequent
 * lobby commands (LIST, JOIN, CREATE) are processed with the normal gracetime
 * instead of the 5-second in-game gracetime.  Also prevents duplicate entries
 * in conns_prio if the same fd later calls add_prio for a new game.
 *
 * PART is also legal for a player who created/joined a room but never
 * actually started it (add_prio is only called on STARTing gameplay), in
 * which case fd was never moved into conns_prio and is already sitting in
 * the regular conns list being iterated as this tick's `new_conns` copy.
 * Blindly removing fd from `new_conns` and re-appending it to `conns` in
 * that case strips it from *every* list the main loop polls — the
 * re-append is clobbered when `conns = new_conns` runs at the end of the
 * current g_list_foreach(conns, ...) pass, so the connection silently
 * stops being serviced forever. Guard on prio[fd] so this is a no-op
 * unless the fd was actually promoted to conns_prio in the first place. */
void remove_prio(int fd)
{
        if (!prio[fd])
                return;
        /* A tournament can retire two rooms from a timer, a lobby command,
         * or a priority report. Mutate the copy of whichever list is active. */
        GList **source = iterating_connections == 1 ? &new_conns : &conns_prio;
        GList **dest = iterating_connections == 2 ? &new_conns : &conns;
        *source = g_list_remove(*source, GINT_TO_POINTER(fd));
        prio[fd] = 0;
        if (!g_list_find(*dest, GINT_TO_POINTER(fd))) *dest = g_list_append(*dest, GINT_TO_POINTER(fd));
}

void close_server(void) {
        if (tcp_server_socket != -1) {
                SOCKET_CLOSE(tcp_server_socket);
        }
        if (udp_server_socket != -1) {
                SOCKET_CLOSE(udp_server_socket);
        }
        tcp_server_socket = udp_server_socket = -1;
}

static void help(void)
{
        printf("Usage: fb-server [OPTION]...\n");
        printf("\n");
        printf("     -a lang                   set the preferred language of the server (it is just an indication used by players when choosing a server, so that they can chat using their native language - you can choose none with -z)\n");
        printf("     -A alert_words_file       set the file containing alert words (one POSIX regexp by line) - this file is reread when receiving the ADMIN_REREAD command from 127.0.0.1\n");
        printf("     -b max_bots               set the maximum number of bots (clients that identify themselves as one with the BOT command) connected at once, across every room; further bots are refused BOT_LIMIT_REACHED (defaults to %d; 0 disables bots entirely)\n", DEFAULT_MAX_BOTS);
        printf("     -c conffile               specify the path of the configuration file\n");
        printf("     -d                        debug mode: do not daemonize, and log on STDERR rather than through syslog (implies -q)\n");
        printf("     -f pidfile                set the file in which the pid of the daemon must be written\n");
        printf("     -g gracetime              set the gracetime after which a client with no network activity is terminated (in seconds, defaults to %d)\n", DEFAULT_GRACETIME);
        printf("     -h                        display this help then exits\n");
        printf("     -H host                   set the hostname (or IP) as seen from outside (by default, when registering the server to www.frozen-bubble.org, the distant end at IP level will be used)\n");
        printf("     -i minutes                set the minutes interval for reregistering on the master server (except if -q is provided); use 0 to disable the feature; defaults to %d minutes)\n", DEFAULT_INTERVAL_REREGISTER);
        printf("     -l                        LAN mode: create an UDP server (on port %d) to answer broadcasts of clients discovering where are the servers\n", DEFAULT_PORT);
        printf("     -L                        LAN/game mode: create an UDP server as above, but limit number of games to 1 (this is for an FB client hosting a LAN server)\n");
        printf("     -m max_users              set the maximum of connected users (defaults to %d, at most %d; raise the open-files limit to match)\n", DEFAULT_MAX_USERS, FB_MAX_FDS - 16);
        printf("     -n name                   set the server name presented to players (if unset, defaults to hostname)\n");
        printf("     -o outputtype             set the output type; can be DEBUG, CONNECT, INFO, ERROR; each level includes messages of next level; defaults to INFO\n");
        printf("     -p port                   set the server port (defaults to %d)\n", DEFAULT_PORT);
        printf("     -P port                   set the server port as seen from outside (defaults to the port specified with -p)\n");
        printf("     -q                        \"quiet\" mode: don't automatically register the server to www.frozen-bubble.org\n");
        printf("     -t max_transmission_rate  set the maximum transmission rate, in bytes per second (defaults to %d)\n", DEFAULT_MAX_TRANSMISSION_RATE);
        printf("     -u user                   switch daemon to specified user\n");
        printf("     -z                        set that there is no preferred language for the server (see -a)\n");
        printf("\n");
        printf("   Environment:\n");
        printf("     FB_SERVER_STATS_FILE      path to the persistent stats file; overrides the\n");
        printf("                               default of $HOME/.fb-server/stats.dat. Set this for\n");
        printf("                               sandboxed, containerized or CI runs — the default is\n");
        printf("                               absolute, so running from a scratch directory does\n");
        printf("                               not isolate it the way it does joiners.log.\n");
}

static void create_udp_server(void)
{
        struct sockaddr_in server_addr;

        printf("-l: creating UDP server for answering broadcast server discover, on default port %d\n", DEFAULT_PORT);

        /* Discovery is a convenience, not a precondition for serving games:
         * clients can always connect by address. Failing to open it must not
         * take the whole server down. It previously called exit(EXIT_FAILURE),
         * so a single stale process holding UDP 1511 — an orphaned test server,
         * or a second copy of this one — killed every subsequent `fb-server -l`
         * on the host at startup, including start-server.sh and the client's
         * own StartLocalServer path (audit finding REL-002).
         *
         * The port itself stays fixed: the client broadcasts to 1511
         * unconditionally (src/networkclient.cpp), so it is a well-known port
         * rather than something -p may move. */
        udp_server_socket = socket(AF_INET, SOCK_DGRAM, 0);
        if (udp_server_socket < 0) {
                l1(OUTPUT_TYPE_ERROR, "-l: could not create the LAN discovery socket (%s). "
                   "Continuing without broadcast discovery; clients must connect by address.",
                   strerror(errno));
                return;
        }

        server_addr.sin_family = AF_INET;
        server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
        server_addr.sin_port = htons(DEFAULT_PORT);
        if (bind(udp_server_socket, (struct sockaddr *) &server_addr, sizeof(server_addr)) < 0) {
                l4(OUTPUT_TYPE_ERROR, "-l: could not bind UDP port %d for LAN discovery (%s). "
                   "Another process is most likely already listening on it — check for a stale "
                   "fb-server with: lsof -iUDP:%d  (or: ss -lunp sport = :%d). Continuing without "
                   "broadcast discovery; clients can still connect by address.",
                   DEFAULT_PORT, strerror(errno), DEFAULT_PORT, DEFAULT_PORT);
                SOCKET_CLOSE(udp_server_socket);
                udp_server_socket = -1;
                return;
        }
}

static void cleanup_alert_words(gpointer data, gpointer user_data)
{
        (void)user_data;
        regex_t* preg = data;
        regfree(preg);
        free(preg);
}

static char* read_alert_words(char* file)
{
        char buf[512];
        FILE* f;
        if (alert_words) {
                g_list_foreach(alert_words, cleanup_alert_words, NULL);
                g_list_free(alert_words);
                alert_words = NULL;
        }
        f = fopen(file, "r");
        if (!f) {
                return asprintf_("Error opening file");
        } else {
                while (fgets(buf, sizeof(buf), f)) {
                        char errbuf[512];
                        int errcode;
                        regex_t* preg = (regex_t*) malloc_(sizeof(regex_t));
                        if (buf[strlen(buf)-1] == '\n')
                                buf[strlen(buf)-1] = '\0';
                        if ((errcode = regcomp(preg, buf, REG_EXTENDED|REG_ICASE)) != 0) {
                                regerror(errcode, preg, errbuf, sizeof(errbuf));
                                free(preg);
                                fclose(f);
                                return asprintf_("Problem compiling '%s': %s", buf, errbuf);
                        } else {
                                alert_words = g_list_append(alert_words, preg);
                        }
                }
                if (ferror(f)) {
                        fclose(f);
                        return asprintf_("Error reading file");
                }
                fclose(f);
        }
        return NULL;
}

void reread(void)
{
        if (alert_words_file) {
                char* response;
                l1(OUTPUT_TYPE_INFO, "Rereading alert words file '%s'.", alert_words_file);
                response = read_alert_words(alert_words_file);
                if (response) {
                        l1(OUTPUT_TYPE_ERROR, "Error rereading alert words file: '%s'\n", response);
                        free(response);
                }
        }

        l0(OUTPUT_TYPE_INFO, "Downloading latest blacklisted IPs.");
        download_blacklisted_IPs();
}

static void handle_parameter(char command, char * param) {
        char* response;
        switch (command) {
        case 'a':
                if (streq(param, "af") || streq(param, "ar") || streq(param, "az") || streq(param, "bg") || streq(param, "br")
                    || streq(param, "bs") || streq(param, "ca") || streq(param, "cs") || streq(param, "cy") || streq(param, "da")
                    || streq(param, "de") || streq(param, "el") || streq(param, "en") || streq(param, "eo") || streq(param, "eu")
                    || streq(param, "es") || streq(param, "fi") || streq(param, "fr") || streq(param, "ga") || streq(param, "gl")
                    || streq(param, "hr") || streq(param, "hu") || streq(param, "id") || streq(param, "ir") || streq(param, "is") || streq(param, "it")
                    || streq(param, "ja") || streq(param, "ko") || streq(param, "lt") || streq(param, "lv") || streq(param, "mk")
                    || streq(param, "ms") || streq(param, "nl") || streq(param, "ne") || streq(param, "no") || streq(param, "pl") || streq(param, "pt")
                    || streq(param, "pt_BR") || streq(param, "ro") || streq(param, "ru") || streq(param, "sk") || streq(param, "sl")
                    || streq(param, "sq") || streq(param, "sv") || streq(param, "tg") || streq(param, "tr") || streq(param, "uk")
                    || streq(param, "uz") || streq(param, "vi") || streq(param, "wa") || streq(param, "zh_CN") || streq(param, "zh_TW")) {
                        serverlanguage = strdup(param);
                        printf("-a: setting preferred language for users of the server to '%s'\n", serverlanguage);
                } else {
                        fprintf(stderr, "-a: '%s' not a valid language, ignoring\n", param);
                        fprintf(stderr, "    valid languages are: af, ar, az, bg, br, bs, ca, cs, cy, da, de, el, en, eo, eu, es, fi, fr, ga, gl, hr, hu, id, ir, is, it, ja, ko, lt, lv, mk, ms, nl, ne, no, pl, pt, pt_BR, ro, ru, sk, sl, sq, sv, tg, tr, uk, uz, vi, wa, zh_CN, zh_TW\n" );
                }
                break;
        case 'b': {
                // charstar_to_int returns 0 both for a genuine "0" and for
                // anything non-numeric, and 0 is a real, meaningful value
                // here (no bots at all) rather than an error case to fall
                // back from -- unlike -g/-m, which never accept 0. Validate
                // the digits first so a typo cannot silently mean "disable
                // bots" and a deliberate "-b 0" is not silently ignored.
                int valid = param[0] != '\0';
                for (const char *p = param; valid && *p; p++)
                        valid = isdigit((unsigned char)*p);
                if (valid) {
                        max_bots = charstar_to_int(param);
                        printf("-b: setting maximum concurrent bots to '%d'\n", max_bots);
                } else {
                        fprintf(stderr, "-b: '%s' not convertible to a non-negative int, ignoring\n", param);
                        max_bots = DEFAULT_MAX_BOTS;
                }
                break;
        }
        case 'A':
                response = read_alert_words(param);
                if (response) {
                        fprintf(stderr, "-A: error reading alert words file '%s': %s\n", param, response);
                        free(response);
                } else {
                        printf("-A: successfully read alert words file '%s'\n", param);
                        alert_words_file = strdup(param);
                }
                break;
        case 'd':
                printf("-d: debug mode on: will not daemonize and will display log messages on STDERR\n");
                debug_mode = TRUE;
                quiet = TRUE;
                break;
        case 'f':
                printf("-f: will store pid of daemon into file '%s'\n", param);
                pidfile = strdup(param);
                break;
        case 'g':
                gracetime = charstar_to_int(param);
                if (gracetime != 0)
                        printf("-g: setting gracetime to '%d' seconds (equals '%d' minutes)\n", gracetime, gracetime/60);
                else {
                        fprintf(stderr, "-g: '%s' not convertible to int, ignoring\n", param);
                        gracetime = DEFAULT_GRACETIME;
                }
                break;
        case 'h':
                help();
                exit(EXIT_SUCCESS);
        case 'H':
                printf("-H: setting hostname as seen from outside to '%s'\n", param);
                external_hostname = strdup(param);
                break;
        case 'i':
                interval_reregister = charstar_to_int(param);
                if (interval_reregister > 0) {
                        printf("-i: setting interval for re-registering to master server to %s minutes\n", param);
                } else {
                        printf("-i: interval for re-registering to master server set to 0, e.g. disabled\n");
                }
                break;
        case 'l':
                create_udp_server();
                break;
        case 'L':
                create_udp_server();
                lan_game_mode = 1;
                break;
        case 'm':
                max_users = charstar_to_int(param);
                if (max_users > 0 && max_users <= FB_MAX_FDS - 16)
                        printf("-m: setting maximum users to '%d'\n", max_users);
                else {
                        fprintf(stderr, "-m: '%s' not convertible to int or not in 1..%d, ignoring\n", param, FB_MAX_FDS - 16);
                        max_users = DEFAULT_MAX_USERS;
                }
                break;
        case 'n':
                if (strlen(param) > 12) {
                        fprintf(stderr, "-n: name is too long, maximum is 12 characters\n");
                        exit(EXIT_FAILURE);
                } else {
                        size_t i;
                        for (i = 0; i < strlen(param); i++) {
                                if (!((param[i] >= 'a' && param[i] <= 'z')
                                      || (param[i] >= 'A' && param[i] <= 'Z')
                                      || (param[i] >= '0' && param[i] <= '9')
                                      || param[i] == '.' || param[i] == '-')) {
                                        fprintf(stderr, "-n: name must contain only chars in [a-zA-Z0-9.-]\n");
                                        exit(EXIT_FAILURE);
                                }
                        }
                        printf("-n: setting servername to '%s'\n", param);
                        servername = strdup(param);
                }
                break;
        case 'o':
                if (streq(param, "DEBUG")) {
                        printf("-o: setting output type to DEBUG\n");
                        output_type = OUTPUT_TYPE_DEBUG;
                } else if (streq(param, "CONNECT")) {
                        printf("-o: setting output type to CONNECT\n");
                        output_type = OUTPUT_TYPE_CONNECT;
                } else if (streq(param, "INFO")) {
                        printf("-o: setting output type to INFO\n");
                        output_type = OUTPUT_TYPE_INFO;
                } else if (streq(param, "ERROR")) {
                        printf("-o: setting output type to ERROR\n");
                        output_type = OUTPUT_TYPE_ERROR;
                }
                break;
        case 'p':
                port = charstar_to_int(param);
                if (port != 0) {
                        printf("-p: setting port to '%d'\n", port);
                        if (external_port == -1)
                                external_port = port;
                } else {
                        port = DEFAULT_PORT;
                        fprintf(stderr, "-p: '%s' not convertible to int, ignoring\n", param);
                }
                break;
        case 'P':
                external_port = charstar_to_int(param);
                if (external_port != 0)
                        printf("-P: setting port as seen from outside to '%d'\n", port);
                else {
                        fprintf(stderr, "-P: '%s' not convertible to int, ignoring\n", param);
                        external_port = -1;
                }
                break;
        case 'q':
                printf("-q: quiet mode: will not register to www.frozen-bubble.org\n");
                quiet = TRUE;
                break;
        case 't':
                max_transmission_rate = charstar_to_int(param);
                if (max_transmission_rate != 0)
                        printf("-t: setting maximum transmission rate to '%d' bytes/sec\n", max_transmission_rate);
                else {
                        fprintf(stderr, "-t: '%s' not convertible to int, ignoring\n", param);
                        max_transmission_rate = DEFAULT_MAX_TRANSMISSION_RATE;
                }
                break;
        case 'u':
                if (getpwnam(param) != NULL) {
                        printf("-u: will switch user of daemon to '%s'\n", param);
                        user_to_switch = strdup(param);
                } else {
                        fprintf(stderr, "-u: '%s' is not a valid user, ignoring\n", param);
                }
                break;
        case 'z':
                printf("-z: no preferred language for users of the server\n");
                serverlanguage = "zz";
                break;
        default:
                fprintf(stderr, "unrecognized option '%c', ignoring\n", command);
        }
}

void sigterm_catcher(int signum) {
        (void)signum;
        shutdown_requested = 1;
}

void create_server(int argc, char **argv)
{
        struct sockaddr_in client_addr;
        int valone = 1;

        while (1) {
                int c = getopt(argc, argv, "a:A:b:c:df:g:hH:i:lLm:n:o:p:P:qt:u:z");
                if (c == -1)
                        break;

                if (c == 'c') {
                        FILE* f;
                        printf("-c: reading configuration file %s\n", optarg);
                        f = fopen(optarg, "r");
                        if (!f) {
                                fprintf(stderr, "-c: error opening %s, ignoring\n", optarg);
                        } else {
                                char buf[8192];
                                while (fgets(buf, sizeof(buf), f)) {
                                        char command, param[256];
                                        if (buf[0] == '#' || buf[0] == '\n' || buf[0] == '\r')
                                                continue;
                                        if (sscanf(buf, "%c %255s\n", &command, param) == 2) {
                                                handle_parameter(command, param);
                                        } else if (sscanf(buf, "%c\n", &command) == 1) {
                                                handle_parameter(command, NULL);
                                        } else {
                                                fprintf(stderr, "-c: ignoring line %s\n", buf);
                                        }
                                }
                                if (ferror(f)) {
                                        fprintf(stderr, "-c: error reading %s\n", optarg);
                                }
                                fclose(f);
                        }

                } else {
                        handle_parameter(c, optarg);
                }
        }

        if (external_port == -1)
                external_port = port;

        if (!servername) {
                // Fallback to hostname
                char hostname[128];
                if (!gethostname(hostname, 127)) {
                        size_t i;
                        hostname[127] = '\0';  // manpage says "It is unspecified whether the truncated hostname will be null-terminated"
                        servername = g_strndup(hostname, 12);
                        for (i = 0; i < strlen(servername); i++) {
                                if (!((servername[i] >= 'a' && servername[i] <= 'z')
                                      || (servername[i] >= 'A' && servername[i] <= 'Z')
                                      || (servername[i] >= '0' && servername[i] <= '9')
                                      || servername[i] == '-')) {
                                        servername[i] = '.';
                                }
                        }
                        printf("Notice: no -n parameter, using hostname as server name presented to players: %s\n", servername);
                } else {
                        fprintf(stderr, "gethostname: %s\n", strerror(errno));
                        exit(EXIT_FAILURE);
                }
        }

        if (!serverlanguage) {
                fprintf(stderr, "Must set the preferred language of users of the server with -a <language> or specify there is none with -z.\n");
                exit(EXIT_FAILURE);
        }

        tcp_server_socket = socket(AF_INET, SOCK_STREAM, 0);
        if (tcp_server_socket < 0) {
                fprintf(stderr, "creating socket: %s\n", strerror(errno));
                exit(EXIT_FAILURE);
        }

        setsockopt(tcp_server_socket, SOL_SOCKET, SO_REUSEADDR, &valone, sizeof(valone));

        client_addr.sin_family = AF_INET;
        client_addr.sin_addr.s_addr = htonl(INADDR_ANY);
        client_addr.sin_port = htons(port);
        if (bind(tcp_server_socket, (struct sockaddr *) &client_addr, sizeof(client_addr))) {
                fprintf(stderr, "binding port %d: %s\n", port, strerror(errno));
                exit(EXIT_FAILURE);
        }

        if (listen(tcp_server_socket, 1000) < 0) {
                fprintf(stderr, "listen: %s\n", strerror(errno));
                exit(EXIT_FAILURE);
        }

        // Binded correctly, now we can init logging specifying the port (useful for multiple servers)
        logging_init(port);

        l4(OUTPUT_TYPE_INFO, "fb-server v" VERSION " (protocol FB/%d.%d) started on port %d. Servername is '%s'.", proto_major, proto_minor, port, servername);

        signal(SIGTERM, sigterm_catcher);
}

static int mygethostbyname(char * name, struct in_addr * addr)
{
        struct hostent * h;

        h = gethostbyname(name);
        if (!h) {
                l1(OUTPUT_TYPE_DEBUG, "Unknown host %s", name);
                return -1;

        } else if (h->h_addr_list && (h->h_addr_list)[0]) {
                memcpy(addr, (h->h_addr_list)[0], sizeof(*addr));
                l2(OUTPUT_TYPE_DEBUG, "%s is at %s", name, inet_ntoa(*addr));
                return 0;
        }
        return -1;
}

static char * http_get(char * host, int port, char * path)
{
        char * buf, * ptr, * user_agent;
        char headers[4096];
        char * nextChar = headers;
        int checkedCode;
        struct in_addr serverAddress;
        struct pollfd polls;
        int sock;
        int size, bufsize, dlsize;
        int rc;
        ssize_t bytes;
        struct sockaddr_in destPort;
        char * header_content_length = "Content-Length: ";
        struct utsname uname_;

        l3(OUTPUT_TYPE_DEBUG, "HTTP_GET: retrieving http://%s:%d%s", host, port, path);

        if ((rc = mygethostbyname(host, &serverAddress))) {
                l1(OUTPUT_TYPE_ERROR, "HTTP_GET: cannot resolve %s", host);
                return NULL;
        }

        sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
        if (sock < 0) {
                l2(OUTPUT_TYPE_ERROR, "HTTP_GET: cannot create socket for connection to %s:%d", host, port);
                return NULL;
        }

        destPort.sin_family = AF_INET;
        destPort.sin_port = htons(port);
        destPort.sin_addr = serverAddress;

        if (connect(sock, (struct sockaddr *) &destPort, sizeof(destPort))) {
                SOCKET_CLOSE(sock);
                l2(OUTPUT_TYPE_ERROR, "HTTP_GET: cannot connect to %s:%d", host, port);
                return NULL;
        }

        uname(&uname_);
        user_agent = asprintf_("Frozen-Bubble server version %s (protocol version %d.%d) on %s/%s\n", VERSION, proto_major, proto_minor, uname_.sysname, uname_.machine);
        buf = asprintf_("GET %s HTTP/0.9\r\nHost: %s\r\nUser-Agent: %s\r\n\r\n", path, host, user_agent);
        free(user_agent);
        if (send(sock, buf, strlen(buf), 0) != (ssize_t)strlen(buf)) {
                SOCKET_CLOSE(sock);
                free(buf);
                l2(OUTPUT_TYPE_ERROR, "HTTP_GET: cannot write to socket for connection to %s:%d", host, port);
                return NULL;
        }
        free(buf);

        /* This is fun (well, fun for ewt); read the response a character at a time until we:

           1) Get our first \r\n; which lets us check the return code
           2) Get a \r\n\r\n, which means we're done */

        *nextChar = '\0';
        checkedCode = 0;
        while (!strstr(headers, "\r\n\r\n")) {
                polls.fd = sock;
                polls.events = POLLIN;
                rc = poll(&polls, 1, 20*1000);

                if (rc == 0) {
                        SOCKET_CLOSE(sock);
                        l3(OUTPUT_TYPE_ERROR, "HTTP_GET: timeout retrieving http://%s:%d%s", host, port, path);
                        return NULL;
                } else if (rc < 0) {
                        SOCKET_CLOSE(sock);
                        l3(OUTPUT_TYPE_ERROR, "HTTP_GET: I/O error retrieving http://%s:%d%s", host, port, path);
                        return NULL;
                }

                if (recv(sock, nextChar, 1, 0) != 1) {
                        SOCKET_CLOSE(sock);
                        l3(OUTPUT_TYPE_ERROR, "HTTP_GET: I/O error retrieving http://%s:%d%s", host, port, path);
                        return NULL;
                }

                nextChar++;
                *nextChar = '\0';

                if (nextChar + 1 - headers == sizeof(headers)) {
                        SOCKET_CLOSE(sock);
                        l3(OUTPUT_TYPE_ERROR, "HTTP_GET: I/O error retrieving http://%s:%d%s", host, port, path);
                        return NULL;
                }

                if (!checkedCode && strstr(headers, "\r\n")) {
                        char * start, * end;

                        checkedCode = 1;
                        start = headers;
                        while (!isspace(*start) && *start)
                                start++;
                        if (!*start) {
                                SOCKET_CLOSE(sock);
                                l3(OUTPUT_TYPE_ERROR, "HTTP_GET: I/O error retrieving http://%s:%d%s", host, port, path);
                                return NULL;
                        }
                        start++;

                        end = start;
                        while (!isspace(*end) && *end)
                                end++;
                        if (!*end) {
                                SOCKET_CLOSE(sock);
                                l3(OUTPUT_TYPE_ERROR, "HTTP_GET: I/O error retrieving http://%s:%d%s", host, port, path);
                                return NULL;
                        }

                        *end = '\0';
                        l1(OUTPUT_TYPE_DEBUG, "HTTP_GET: server response '%s'", start);
                        if (strcmp(start, "200")) {
                                SOCKET_CLOSE(sock);
                                l4(OUTPUT_TYPE_ERROR, "HTTP_GET: bad server response %s retrieving http://%s:%d%s", start, host, port, path);
                                return NULL;
                        }

                        *end = ' ';
                }
        }

        if ((buf = strstr(headers, header_content_length))) {
                size = charstar_to_int(buf + strlen(header_content_length));
                /* Content-Length comes from the remote end. charstar_to_int
                   yields an int, so a large decimal wraps: "4294967295" lands on
                   exactly -1, which makes bufsize 0 and turns the recv length
                   below -- bufsize - (ptr - buf) - 1 -- into (size_t)-1 against a
                   zero-sized allocation. -1 is also this function's sentinel for
                   "no Content-Length", so it must never arrive from the header.
                   Bound it on both ends before it is used for arithmetic. */
                if (size < 0 || size > HTTP_GET_MAX_BODY) {
                        SOCKET_CLOSE(sock);
                        l3(OUTPUT_TYPE_ERROR, "HTTP_GET: refusing implausible Content-Length %d retrieving http://%s%s", size, host, path);
                        return NULL;
                }
                bufsize = size + 1;
        } else {
                size = -1;
                bufsize = 4096;
        }

        dlsize = 0;
        buf = ptr = malloc_(bufsize);
        while (1) {
                bytes = recv(sock, ptr, bufsize - (ptr - buf) - 1, 0);
                if (bytes == -1) {
                        l1(OUTPUT_TYPE_ERROR, "HTTP_GET: read: %s", strerror(errno));
                        SOCKET_CLOSE(sock);
                        free(buf);
                        return NULL;
                } else if (bytes == 0) {
                        // 0 == EOF
                        ptr[0] = '\0';
                        buf = realloc_(buf, dlsize + 1);
                        SOCKET_CLOSE(sock);
                        return buf;
                } else {
                        l1(OUTPUT_TYPE_DEBUG, "HTTP_GET: read %zd bytes", bytes);
                        dlsize += bytes;
                        ptr = buf + dlsize;
                        if (size > -1 && dlsize == size) {
                                ptr[0] = '\0';
                                buf = realloc_(buf, dlsize + 1);
                                SOCKET_CLOSE(sock);
                                return buf;
                        }
                        if (bufsize - (ptr - buf) - 1 < 2048) {
                                bufsize += 4096;
                                if (bufsize >= 1024*1024*1024) {
                                        l0(OUTPUT_TYPE_ERROR, "HTTP_GET: maximum download size of 1024*1024*1024 reached");
                                        ptr[0] = '\0';
                                        buf = realloc_(buf, dlsize + 1);
                                        SOCKET_CLOSE(sock);
                                        return buf;
                                }
                                buf = realloc_(buf, bufsize);
                                ptr = buf + dlsize;
                        }
                        l2(OUTPUT_TYPE_DEBUG, "HTTP_GET: dlsize %d bytes, bufsize %d bytes", dlsize, bufsize);
                }
        }
}

void register_server(int silent) {
        if (!quiet && !lan_game_mode) {
                char* path = asprintf_("/servers/servers.php?server-add=%s&server-add-port=%d", external_hostname, external_port);
                char* doc = http_get("www.frozen-bubble.org", 80, path);
                free(path);
                if (doc != NULL) {
                        if (silent) {
                                free(doc);
                                return;
                        }
                        if (strstr(doc, "FB_TAG_SERVER_ADDED")) {
                                if (streq(external_hostname, "DISTANT_END")) {
                                        // don't confuse admin printing a cryptic DISTANT_END hostname
                                        l1(OUTPUT_TYPE_INFO, "Successfully registered server (port:%d) to 'www.frozen-bubble.org'.", external_port);
                                } else {
                                        l2(OUTPUT_TYPE_INFO, "Successfully registered server (host:%s port:%d) to 'www.frozen-bubble.org'.", external_hostname, external_port);
                                }
                        } else {
                                char * ptr = doc;
                                l2(OUTPUT_TYPE_ERROR, "Problem registering server (host:%s port:%d) to 'www.frozen-bubble.org'.", external_hostname, external_port);
                                l0(OUTPUT_TYPE_ERROR, "Notice: for successful registering, using the said host and port from outside must reach this server!");
                                while ((ptr = strstr(doc, "FB_TAG_"))) {
                                        char * end = strchr(ptr, ' ');
                                        if (end) {
                                                *end = '\0';
                                                l1(OUTPUT_TYPE_ERROR, "-> %s", ptr + 7);
                                                ptr = end + 1;
                                        } else {
                                                break;
                                        }
                                }
                        }
                        free(doc);
                }
        }
}

void unregister_server(void) {
        if (!quiet && !lan_game_mode) {
                char* path = asprintf_("/servers/servers.php?server-remove=%s&server-remove-port=%d", external_hostname, external_port);
                char* doc = http_get("www.frozen-bubble.org", 80, path);
                free(path);
                if (doc != NULL) {
                        if (strstr(doc, "FB_TAG_SERVER_REMOVED")) {
                                if (streq(external_hostname, "DISTANT_END")) {
                                        // don't confuse admin printing a cryptic DISTANT_END hostname
                                        l1(OUTPUT_TYPE_INFO, "Successfully unregistered server (port:%d) to 'www.frozen-bubble.org'.", external_port);
                                } else {
                                        l2(OUTPUT_TYPE_INFO, "Successfully unregistered server (host:%s port:%d) to 'www.frozen-bubble.org'.", external_hostname, external_port);
                                }
                        } else {
                                char * ptr = doc;
                                l0(OUTPUT_TYPE_ERROR, "Problem unregistering server to 'www.frozen-bubble.org'.");
                                while ((ptr = strstr(doc, "FB_TAG_"))) {
                                        char * end = strchr(ptr, ' ');
                                        if (end) {
                                                *end = '\0';
                                                l1(OUTPUT_TYPE_ERROR, "-> %s", ptr + 7);
                                                ptr = end + 1;
                                        } else {
                                                break;
                                        }
                                }
                        }
                        free(doc);
                }
        }
}
