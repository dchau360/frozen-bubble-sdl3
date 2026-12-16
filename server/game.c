/*******************************************************************************
 *
 * Copyright (c) 2004-2012 Guillaume Cottenceau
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
 * this file holds game operations: create, join, list etc.
 * it should be as far away as possible from network operations
 */

#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <sys/socket.h>
#include <regex.h>
#include <time.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <glib.h>

#include "net.h"
#include "account.h"
#include "ws.h"
#include "tools.h"
#include "log.h"
#include "game.h"
#include "stats.h"
#include "weeklystats.h"
#include "hiscores.h"
#include "links.h"
#include "discordalert.h"
#include "tournament.h"

enum game_status { GAME_STATUS_OPEN, GAME_STATUS_CLOSED, GAME_STATUS_PLAYING };

#define MAX_PLAYERS_PER_GAME 20

/* Deferred Discord round-result post (see struct game's stats_pending and
 * process_msg_prio_'s 'F'/'S' handling below). PENDING_STATS_TIMEOUT_SECS
 * matches the 2s precedent already used for the client's own replay
 * result-tail (docs/REPLAY_PLAN.md's R4a design). MAX_POPS_PER_SHOT is the
 * whole board's capacity -- 13 rows, up to 8 wide (src/bubblegame_level.cpp:173,
 * 218, 272; src/bubblegame.h:331) -- i.e. the most any single shot's
 * cluster-pop-plus-cascade could ever clear, deliberately the theoretical
 * max rather than a tuned "typical" number, so the plausibility ceiling it
 * feeds only ever catches obviously-impossible claims. POP_CEILING_GRACE is
 * a flat allowance on top of that for round-boundary/timing slop. */
#define PENDING_STATS_TIMEOUT_SECS 2

/* PENDING_STATS_TIMEOUT_SECS, unless FB_SERVER_PENDING_STATS_TIMEOUT_SECS
 * overrides it. The override exists for tests/server_discordalert_test.py:
 * its "not fired yet" assertions race this deadline, and under ASan the
 * steps between 'F' and those assertions can take long enough to lose. An
 * operator has no reason to set it. Read once; in microseconds, since the
 * deadline is compared against g_get_monotonic_time() directly -- a
 * whole-second deadline truncated 'now' and fired anywhere from 1s to 2s
 * after 'F'. */
static int64_t pending_stats_timeout_us(void)
{
        static int64_t cached = -1;
        if (cached < 0) {
                const char* env = getenv("FB_SERVER_PENDING_STATS_TIMEOUT_SECS");
                int secs = env ? atoi(env) : 0;
                cached = (int64_t)(secs > 0 ? secs : PENDING_STATS_TIMEOUT_SECS) * G_USEC_PER_SEC;
        }
        return cached;
}
#define MAX_POPS_PER_SHOT 104
#define POP_CEILING_GRACE 10

struct game
{
        enum game_status status;
        int tournament_id, tournament_match, tournament_round;
        int players_number;
        int max_players;
        int players_conn[MAX_PLAYERS_PER_GAME];
        char* players_nick[MAX_PLAYERS_PER_GAME];
        int players_started[MAX_PLAYERS_PER_GAME];
        /* Per-game wire id for each player: 'A' + join order, monotonically
         * assigned and never reused within a game. Replaces the raw fd in
         * GAME_CAN_START and the synthesized leave message -- fds 10/13/44
         * collide with the \n/\r/, framing and corrupt the client's parse. */
        int players_id[MAX_PLAYERS_PER_GAME];
        int next_player_id;

        /* For the Discord match-result alert (discordalert_fire_result_event,
         * fired from a sniffed 'F' in process_msg_prio_). None of these
         * change anything about how the game is played -- all three are
         * read back, never acted on. */
        int game_mode;      /* raw GAMEMODE:%d from the room's last SETOPTIONS,
                              * or 0 (Classic) if none was ever set -- see
                              * setoptions() below. */
        int result_posted;  /* guards against posting the same round twice;
                              * reset on 'n' (ready for next round). */
        int round_number;   /* how many rounds this room has completed,
                              * incremented once per posted result (see the
                              * 'F' sniff in process_msg_prio_) -- purely for
                              * labelling the Discord alert with "Round N",
                              * same read-only relationship to gameplay as
                              * game_mode/result_posted above. */
        int victories_limit; /* raw VICTORIESLIMIT:%d from the room's last
                              * SETOPTIONS (src/networkclient.cpp's
                              * SendOptions always sends it), or 0 if none
                              * was ever set -- 0 means "no limit" (see
                              * currentSettings.victoriesLimit's own 0 =
                              * unlimited sentinel client-side), in which
                              * case no round is ever treated as ending the
                              * match. Used only to detect a match-over
                              * champion for the Discord alert below; the
                              * server never enforces it against gameplay. */

        /* Rounds won so far this room, and each seat's team -- both indexed
         * the same as players_nick[]/players_id[] and shifted the same way
         * on departure (see player_part_game_). Used by report_round_result()
         * below to announce win-counts, top scorers and team wins to the
         * lobby; never read by anything that affects actual gameplay. */
        int players_wins[MAX_PLAYERS_PER_GAME];
        int team_count;               /* TEAMCOUNT from the room's last SETOPTIONS,
                                        * or 0 if none was ever set (no teams). */
        int players_team[MAX_PLAYERS_PER_GAME]; /* kNoTeam(0) or 1..5; only slots
                                        * 0-4 are ever set by parse_teams() below --
                                        * SETOPTIONS has no PLAYERTEAM_Pn field past
                                        * P5, same cap NUMCOLORS_Pn/AIMGUIDE_Pn already
                                        * have (src/mainmenu_teampanel.cpp). */

        /* Bubbles-popped stat for the Discord round-result alert, and the
         * plausibility check that guards it -- see build_popped_csv() and
         * the 'f'/'S' sniffs in process_msg_prio_. All four are per-seat,
         * indexed and shifted exactly like players_wins[]/players_team[]
         * above, and are reset together (not on 'n' -- see
         * maybe_fire_pending_result()) once this round's deferred Discord
         * post actually fires, since a slow-to-report 'S' can still be
         * arriving after 'n' already reset other per-round bookkeeping. */
        int players_fire_count[MAX_PLAYERS_PER_GAME];      /* server-observed 'f' tally, this round */
        int players_popped[MAX_PLAYERS_PER_GAME];          /* clamped self-reported 'S' popped count */
        int players_popped_reported[MAX_PLAYERS_PER_GAME]; /* has this seat's 'S' arrived yet? */
        int players_popped_flagged[MAX_PLAYERS_PER_GAME];  /* was the report clamped? */

        /* The Discord round-result post for the round that just ended
         * (msg[1]=='F') is deferred until every currently-seated player has
         * reported its own popped-bubbles stat, or PENDING_STATS_TIMEOUT_SECS
         * passes -- whichever comes first (maybe_fire_pending_result()).
         * Everything else 'F' does (round_number, report_round_result(), the
         * lobby's own instant broadcast, result_posted) stays synchronous;
         * only the Discord datagram itself waits, so it can carry every
         * seat's popped count instead of firing before most have arrived. */
        int stats_pending;       /* a round's 'F' arrived; Discord post is deferred */
        int64_t stats_deadline;  /* g_get_monotonic_time() deadline, microseconds */
        char pending_winner[32]; /* snapshot of the 'F' payload for the deferred post */
        int pending_match_fire;  /* does this round's deferred post also need a MATCH event? */
        int pending_match_wins;

        /* Round length for the Discord round-result alert ("Round 3 · 1:01").
         * round_started_us is stamped when the round begins -- real_start_game()
         * for a match's first round, and the first 'n' ("ready for next round")
         * after an 'F' for every round after it, since the other seats
         * auto-answer that first 'n' immediately (src/bubblegame_net.cpp) and
         * the next round starts right behind it. pending_duration_secs is the
         * elapsed time captured at 'F', not at the deferred post, so the up-to-
         * PENDING_STATS_TIMEOUT_SECS wait for 'S' reports never inflates it.
         * Measured by the server's own clock, so unlike popped it needs no
         * trust caveat; read back only, never affects gameplay. 0 = unknown. */
        int64_t round_started_us;
        int pending_duration_secs;

        int game_id;        /* opaque, monotonically-assigned key identifying
                              * this room to the relay across every round it
                              * plays -- see next_game_id() below. Lets the
                              * relay group a room's round-result alerts into
                              * one Discord thread without relying on
                              * players_nick[0], which is not a stable room
                              * name: it is CREATE's argument, but a departure
                              * shifts the whole players_nick[] array down
                              * (see player leave handling), so it can change
                              * mid-room. */
};

static GList * games = NULL;
static GList * open_players = NULL;

static ssize_t amount_transmitted = 0;

static char ok_pong[] = "PONG";
static char ok_player_joined[] = "JOINED: %s";
static char ok_player_parted[] = "PARTED: %s";
static char ok_player_kicked[] = "KICKED: %s";
static char ok_talk[] = "TALK: %s: %s";
static char ok_can_start[] = "GAME_CAN_START: %s";

static char wn_unknown_command[] = "UNKNOWN_COMMAND";
static char wn_missing_arguments[] = "MISSING_ARGUMENTS";
static char wn_nick_invalid[] = "INVALID_NICK";
static char wn_platform_invalid[] = "INVALID_PLATFORM";
static char wn_country_invalid[] = "INVALID_COUNTRY";
static char wn_nick_in_use[] = "NICK_IN_USE";
static char wn_no_such_game[] = "NO_SUCH_GAME";
static char wn_game_full[] = "GAME_FULL";
static char wn_already_in_game[] = "ALREADY_IN_GAME";
static char wn_max_open_games[] = "ALREADY_MAX_OPEN_GAMES";
static char wn_not_started[] = "NOT_STARTED";
static char wn_already_ok_started[] = "ALREADY_OK_STARTED";
static char wn_not_in_game[] = "NOT_IN_GAME";
static char wn_alone_in_the_dark[] = "ALONE_IN_THE_DARK";
static char wn_not_creator[] = "NOT_CREATOR";
static char wn_no_such_player[] = "NO_SUCH_PLAYER";
static char wn_denied[] = "DENIED";
static char wn_flooding[] = "FLOODING";
static char wn_others_not_ready[] = "OTHERS_NOT_READY";
static char wn_report_failed[] = "REPORT_FAILED";
static char wn_bot_limit_reached[] = "BOT_LIMIT_REACHED";

/* Absolute path for the abuse-report log. The server daemonizes with cwd="/"
 * (see net.c), so a bare relative fopen() lands in the filesystem root and
 * fails on any sane install -- which would silently drop every report while
 * still telling the reporter it was filed. Same precedence as notify.c and
 * stats.c: explicit env var, then $HOME, then a system-wide path. Resolved
 * once and cached; the directory is created by whichever of those modules
 * gets there first, and fopen() failing is handled by the caller either way. */
static const char* report_file_path(void)
{
        static char* path = NULL;
        if (path) return path;

        const char* explicit_path = getenv("FB_SERVER_REPORT_FILE");
        const char* home = getenv("HOME");
        if (explicit_path && *explicit_path) {
                path = g_strdup(explicit_path);
        } else if (home) {
                path = g_strdup_printf("%s/.fb-server/reports.log", home);
        } else {
                path = g_strdup("/var/lib/fb-server/reports.log");
        }

        /* mkdir the containing directory rather than assuming notify_init()
         * already did: reports must work on a server with the follow feature
         * entirely unconfigured. */
        char* dir = g_strdup(path);
        char* last_slash = strrchr(dir, '/');
        if (last_slash && last_slash != dir) {
                *last_slash = '\0';
                mkdir(dir, 0755);
        }
        g_free(dir);

        l1(OUTPUT_TYPE_INFO, "Abuse report file: %s", path);
        return path;
}

/* reports.log is one record per line and is read by a human deciding whether
 * to act on a player. Both the reported nick and the reason are attacker-
 * chosen -- this is a raw line protocol, so nothing stops a hand-rolled client
 * from putting a newline in either and forging extra entries that frame an
 * innocent player or invent a reporter. Fold anything non-printable to '.' so
 * one report can only ever be one line. */
static void sanitize_report_field(const char* in, char* out, size_t outsz)
{
        size_t i = 0;
        for (; in[i] && i + 1 < outsz; i++) {
                unsigned char c = (unsigned char)in[i];
                out[i] = (c < 0x20 || c == 0x7f) ? '.' : in[i];
        }
        out[i] = '\0';
}

static char fl_line_unrecognized[] = "MISSING_FB_PROTOCOL_TAG";
static char fl_proto_mismatch[] = "INCOMPATIBLE_PROTOCOL";

char* nick[FB_MAX_FDS];
char* geoloc[FB_MAX_FDS];
char* IP[FB_MAX_FDS];
int remote_proto_minor[FB_MAX_FDS];
int admin_authorized[FB_MAX_FDS];
// Set by the BOT command; cleared and counted back down in conn_terminated
// (net.c), the same place nick[]/geoloc[]/IP[] are torn down for this fd.
int is_bot[FB_MAX_FDS];
int bots_connected = 0;

/* Which OS the client runs on (PLATFORM command) and which device its player
 * is currently shooting with ('i' opcode, sniffed in process_msg_prio_).
 * Both are self-reported and carry exactly BOT's trust posture -- a modified
 * client can claim anything, so neither may ever gate anything; they exist to
 * label a player in the lobby, on the in-game board, and in the operator's
 * Discord channel. Cleared alongside nick[]/geoloc[]/IP[] in conn_terminated
 * (net.c). 0 means "never reported", which every consumer renders as nothing
 * at all rather than guessing. */
char platform_tag[FB_MAX_FDS];
char input_tag[FB_MAX_FDS];
char country_tag[FB_MAX_FDS][3];

/* Set when a connection's first NICK arrives while its AUTH challenge is still
 * outstanding (the client sends AUTH, PLATFORM and NICK back to back), so the
 * Discord join alert waits for AUTHSIG and can carry the account's weekly
 * line. Cleared in conn_terminated (net.c). */
int join_alert_deferred[FB_MAX_FDS];

/* A player's name as the Discord posts show it: "bob#7f3a" when fd has
 * signed in to an account (the same tag the weekly lists use), bare "bob"
 * otherwise. The relay only displays these names, never matches them, so
 * the tag can ride inside the existing name fields without a datagram
 * format change. */
static void discord_name(int fd, const char* n, char* out, size_t outsz)
{
        const char* id = account_id(fd);
        if (id[0])
                snprintf(out, outsz, "%s#%.*s", n, WEEKLY_TAG_LEN, id);
        else
                snprintf(out, outsz, "%s", n);
}

static void fire_join_alert(int fd)
{
        char weekly[96], name[32];
        weekly_player_csv(account_id(fd), weekly, sizeof(weekly));
        discord_name(fd, nick[fd], name, sizeof(name));
        discordalert_fire_join_event(name, IP[fd], geoloc[fd], platform_tag[fd],
                                     country_tag[fd], weekly);
}

/* Two uppercase ASCII letters -- an ISO 3166-1 alpha-2 code as the client's
 * own geolocation lookup reported it. Not validated against a list of real
 * countries: this server has no business carrying one, the relay renders any
 * well-formed pair as a flag emoji, and a code that is not a country just
 * comes out as two letter glyphs. What the check is actually for is the same
 * thing is_platform_tag_ok's is -- keeping ':' and '|' out of the LIST line
 * and the relay datagrams. */
static int is_country_tag_ok(const char* s)
{
    return s && s[0] >= 'A' && s[0] <= 'Z' && s[1] >= 'A' && s[1] <= 'Z' && !s[2];
}

/* W=Windows M=macOS L=Linux A=Android I=iOS B=Browser(WASM). Rejecting
 * everything else is what lets these ride bare in the LIST line and in the
 * relay datagrams without escaping: neither ':' (LIST's own field separator)
 * nor '|' (the datagram's) can ever get in. */
static int is_platform_tag_ok(const char* s)
{
        return s && s[0] && !s[1] && strchr("WMLAIB", s[0]) != NULL;
}

/* K=keyboard M=mouse T=touch G=gamepad. Same closed set, same reason. */
static int is_input_tag_ok(char c)
{
        return c && strchr("KMTG", c) != NULL;
}

// calculate the list of players for a given game
static char* list_game(const struct game * g)
{
        char list_game_str[8192] = "";
        int i;
        for (i = 0; i < g->players_number; i++) {
                strconcat(list_game_str, g->players_nick[i], sizeof(list_game_str));
                if (i < g->players_number - 1)
                        strconcat(list_game_str, ",", sizeof(list_game_str));
        }
        return memdup(list_game_str, strlen(list_game_str) + 1);
}

/* Appends a player's optional trailing LIST fields to an entry that already
 * holds their nick: ":<geoloc>" as it always has, then ":<platform>" after it.
 *
 * The platform tag goes last, behind the two geoloc fields, because that is
 * the one spot both existing parsers already walk past: this project's own
 * client takes everything after the first ':' as the geoloc and sscanf's
 * "%f:%f" out of it, stopping at the tag (src/networkclient.cpp), and the
 * original Perl client's unanchored /([^:]+)(:([^:]+):([^:]+))?/ matches
 * nick/lat/lon and ignores whatever follows. Same "extend where the parsers
 * already skip" move the room-cap "[nick,nick]:20" suffix made.
 *
 * A player with a platform but no geoloc yet -- the common case, since
 * PLATFORM is sent with NICK while GEOLOC's lookup takes ~16s -- emits the
 * empty middle field as "NICK::W". Both parsers degrade correctly there too:
 * "%f:%f" fails and draws no map dot, exactly as a geoloc-less player does
 * today, and the Perl regex's optional group cannot match an empty [^:]+ so
 * it comes back with the bare nick. */
static void append_player_list_tags(char* out, size_t outsz, int fd)
{
        const char* geo = geoloc[fd];
        char plat = platform_tag[fd];
        if (geo == NULL && !plat)
                return;
        strconcat(out, ":", outsz);
        if (geo != NULL)
                strconcat(out, geo, outsz);
        if (plat) {
                char suffix[3] = { ':', plat, '\0' };
                strconcat(out, suffix, outsz);
        }
}

// calculate the list of players for a given game with geolocation
static char* list_game_with_geolocation(const struct game * g)
{
        char list_game_str[8192] = "";
        int i;
        for (i = 0; i < g->players_number; i++) {
                strconcat(list_game_str, g->players_nick[i], sizeof(list_game_str));
                append_player_list_tags(list_game_str, sizeof(list_game_str), g->players_conn[i]);
                if (i < g->players_number - 1)
                        strconcat(list_game_str, ",", sizeof(list_game_str));
        }
        return memdup(list_game_str, strlen(list_game_str) + 1);
}

static char list_games_str[16384] __attribute__((aligned(4096))) = "";
static char list_playing_geolocs_str[16384] __attribute__((aligned(4096))) = "";
static int players_in_game;
/* Players seated in rooms that have not started. Counted separately from
 * players_in_game, which feeds the `playing:` field and must keep meaning
 * "in a running game" — but both have to come off the `free:` count, which
 * previously subtracted only players_in_game and so reported everyone waiting
 * in an open room as free, contradicting the open-player list in the same
 * message (audit finding BUG-050). */
static int players_seated_open;
static int games_open;
static int games_running;
static void list_open_nicks_aux(gpointer data, gpointer user_data)
{
        (void)user_data;
        char* n = nick[GPOINTER_TO_INT(data)];
        if (n == NULL)
                return;
        strconcat(list_games_str, n, sizeof(list_games_str));
        append_player_list_tags(list_games_str, sizeof(list_games_str), GPOINTER_TO_INT(data));
        strconcat(list_games_str, ",", sizeof(list_games_str));
}
static void list_games_aux(gpointer data, gpointer user_data)
{
        (void)user_data;
        const struct game* g = data;
        if (g->status == GAME_STATUS_OPEN) {
                char* game;
                char* cap;
                games_open++;
                players_seated_open += g->players_number;
                strconcat(list_games_str, "[", sizeof(list_games_str));
                game = list_game(g);
                strconcat(list_games_str, game, sizeof(list_games_str));
                free(game);
                strconcat(list_games_str, "]", sizeof(list_games_str));
                /* Room cap after the bracket: "[nick,nick]:20". Sits in the
                 * inter-bracket gap every known LIST parser (Perl regex, C++
                 * bracket scan) already skips, so legacy clients ignore it. */
                cap = asprintf_(":%d", g->max_players);
                strconcat(list_games_str, cap, sizeof(list_games_str));
                free(cap);
        } else {
                int i;
                char* geo;
                players_in_game += g->players_number;
                games_running++;
                for (i = 0; i < g->players_number; i++) {
                        geo = geoloc[g->players_conn[i]];
                        if (geo != NULL) {
                                strconcat(list_playing_geolocs_str, geo, sizeof(list_playing_geolocs_str));
                                strconcat(list_playing_geolocs_str, ",", sizeof(list_playing_geolocs_str));
                        }
                }
                return;
        }
}
/* WEEKLY (protocol 1.5): this week's rankings, for the online lobby's
 * weekly board. One line:
 *
 *   WEEKLY: <week_start> <wins> <losses> <popped> <me> <lobby>
 *
 * week_start is the week's Monday 00:00 UTC as a Unix time. Each list is
 * weekly_top_csv()'s "nick#tag=count,..." top WEEKLY_LOBBY_TOP_N, or "-" when
 * empty. me is the asking connection's own "W,L,P,rankW,rankL,rankP", or "-"
 * with no account or no rounds yet. lobby is "nick=rank,..." (live nicks, no
 * tag -- they are unique on this server already) -- the round-wins
 * rank of every player currently in the lobby (open_players) who has one,
 * for the rank badge beside each name in the lobby's Online sidebar -- or
 * "-". Deliberately no ':' after the "WEEKLY:"
 * prefix -- the client's response dispatch searches for "PUSH:"/"LIST:"
 * anywhere in a line, and a nick ending in either word followed by ':'
 * would otherwise be misread as that message. */
#define WEEKLY_LOBBY_TOP_N 10
static int is_nick_ok(char* nick);

static void spgame_command(int fd, char* args, char* msg_orig)
{
        char name[32];
        int count = 1;
        const char* id = account_id(fd);
        if (!id || !*id) {
                send_line_log(fd, (char*)"NOT_SIGNED_IN", msg_orig);
                return;
        }
        if (!args || sscanf(args, "%31s %d", name, &count) < 1 || !is_nick_ok(name) || count <= 0) {
                send_line_log(fd, (char*)"INVALID", msg_orig);
                return;
        }
        if (count > 100) count = 100;
        weekly_record_sp_games(id, name, count);
        send_line_log(fd, (char*)"OK", msg_orig);
}

static void playerstats_command(int fd, char* args, char* msg_orig)
{
        char nick_buf[32] = "", tag_buf[16] = "", bare[32] = "";
        int weekly[3] = {0, 0, 0}, ranks[3] = {0, 0, 0}, life[3] = {0, 0, 0};
        int tw = 0, tr = 0, sp = 0, found;
        const char* hash;
        char* line;
        if (!args || !*args) {
                send_line_log(fd, (char*)"-", msg_orig);
                return;
        }
        hash = strchr(args, '#');
        if (hash) {
                size_t nlen = (size_t)(hash - args);
                if (nlen >= sizeof(bare)) nlen = sizeof(bare) - 1;
                memcpy(bare, args, nlen);
                bare[nlen] = '\0';
        } else {
                snprintf(bare, sizeof(bare), "%s", args);
        }
        found = weekly_player_stats_by_tag(args, nick_buf, sizeof(nick_buf),
                                           tag_buf, sizeof(tag_buf), weekly, ranks, life, &sp);
        tournament_player_stats(found ? nick_buf : bare, &tw, &tr);
        if (!found && !tw && !tr) {
                send_line_log(fd, (char*)"-", msg_orig);
                return;
        }
        if (found) {
                line = asprintf_("%s#%s %d,%d,%d,%d,%d,%d %d,%d,%d %d,%d %d",
                                 nick_buf, tag_buf,
                                 weekly[0], weekly[1], weekly[2],
                                 ranks[0], ranks[1], ranks[2],
                                 life[0], life[1], life[2],
                                 tw, tr, sp);
        } else {
                line = asprintf_("%s 0,0,0,0,0,0 0,0,0 %d,%d 0", bare, tw, tr);
        }
        send_line_log(fd, line, msg_orig);
        free(line);
}

static void weekly_command(int fd, char* msg_orig)
{
        char wins[512], losses[512], popped[512], me[96], me_life[64], lobby[2048] = "";
        char* line;
        GList* it;
        size_t used = 0;
        weekly_top_csv(WEEKLY_WINS, WEEKLY_LOBBY_TOP_N, wins, sizeof(wins));
        weekly_top_csv(WEEKLY_LOSSES, WEEKLY_LOBBY_TOP_N, losses, sizeof(losses));
        weekly_top_csv(WEEKLY_POPPED, WEEKLY_LOBBY_TOP_N, popped, sizeof(popped));
        weekly_player_csv(account_id(fd), me, sizeof(me));
        weekly_player_lifetime_csv(account_id(fd), me_life, sizeof(me_life));
        for (it = open_players; it; it = it->next) {
                int ofd = GPOINTER_TO_INT(it->data);
                int r = nick[ofd] ? weekly_rank(account_id(ofd), WEEKLY_WINS) : 0;
                int w;
                if (r <= 0) continue;
                w = snprintf(lobby + used, sizeof(lobby) - used, "%s%s=%d",
                             used ? "," : "", nick[ofd], r);
                if (w < 0 || (size_t)w >= sizeof(lobby) - used) {
                        lobby[used] = '\0';  /* out of room: keep whole entries only */
                        break;
                }
                used += (size_t)w;
        }
        line = asprintf_("%ld %s %s %s %s %s %s", (long)weekly_week_start(),
                         wins[0] ? wins : "-", losses[0] ? losses : "-",
                         popped[0] ? popped : "-", me[0] ? me : "-",
                         lobby[0] ? lobby : "-", me_life[0] ? me_life : "-");
        send_line_log(fd, line, msg_orig);
        free(line);
}

/* HISCORE / HISCORES (protocol 1.7): the world board for classic
 * single-player runs -- see hiscores.h. The game opens its own short
 * connection for these (AUTH, AUTHSIG, then these, then close), never NICKs,
 * so it never shows up in the lobby or fires a join alert.
 *
 *   HISCORE <board> <level> <time_ms> <points> <nick> [<shots> [<version> [<os>]]]
 *     -> HISCORE: OK <alltime_rank> <week_rank> | NOT_SIGNED_IN | INVALID
 *   HISCORES <board>
 *     -> HISCORES: <week_start> <alltime> <week> <me> <alltime_days> <week_days>
 *                  <alltime_shots> <week_shots> <alltime_versions> <week_versions>
 *                  <alltime_os> <week_os>
 *
 * board is 0/1 furthest level (keyboard-gamepad/mouse-touch), 2/3 most
 * points (same tracks); points is 0 on 0/1. Each list is hiscore_top_csv()'s
 * "nick#tag=level/time_ms/points[/CC],..." or "-" (CC the country the
 * account's game last sent with COUNTRY before a HISCORE); me is hiscore_player_csv()'s
 * "arank,alevel,atime,apoints,wrank,wlevel,wtime,wpoints" or "-". The two
 * day lists give, in the same order as alltime/week, the UTC day index each
 * run was set (0 = unknown), or "-"; they come last because the game's and
 * the web page's older parsers read the first four fields and ignore the
 * rest -- a date added to each entry would have run into the country field.
 * The two shot lists work the same way: the shots each run took, 0 = not
 * counted (a run from a game, or a server, from before they were). shots on
 * HISCORE is optional and last for the same reason: an older server's
 * sscanf stops at the nick, and an older game just doesn't send it.
 * No ':' after the prefix, for the same reason as WEEKLY above. The nick is
 * checked with is_nick_ok() like any other, since it is listed publicly. */
#define HISCORE_TOP_N 10
static int is_nick_ok(char* nick);
static void hiscore_command(int fd, char* args, char* msg_orig)
{
        int board, level, time_ms, points, shots = 0;
        char name[32], version[HISCORE_VERSION_LEN] = "", os[HISCORE_OS_LEN] = "";
        char* line;
        const char* id = account_id(fd);
        if (!id || !*id) {
                send_line_log(fd, "NOT_SIGNED_IN", msg_orig);
                return;
        }
        if (!args || sscanf(args, "%d %d %d %d %31s %d %15s %23s", &board, &level, &time_ms, &points, name,
                            &shots, version, os) < 5
            || !is_nick_ok(name)) {
                send_line_log(fd, "INVALID", msg_orig);
                return;
        }
        /* The game drops a run on any reply but OK, so these never retry. */
        switch (hiscore_submit(id, name, country_tag[fd], board, level, time_ms, points, shots, version, os)) {
        case HISCORE_OK:
                break;
        case HISCORE_IMPLAUSIBLE:
                send_line_log(fd, "IMPLAUSIBLE", msg_orig);
                return;
        case HISCORE_BANNED:
                send_line_log(fd, "BANNED", msg_orig);
                return;
        default:
                send_line_log(fd, "INVALID", msg_orig);
                return;
        }
        line = asprintf_("OK %d %d", hiscore_rank(id, board, HISCORE_ALLTIME),
                         hiscore_rank(id, board, HISCORE_WEEK));
        send_line_log(fd, line, msg_orig);
        free(line);
}

static void hiscores_command(int fd, char* args, char* msg_orig)
{
        char alltime[1024], week[1024], me[128], alltime_days[256], week_days[256];
        char alltime_shots[256], week_shots[256];
        char alltime_versions[256], week_versions[256];
        char alltime_os[320], week_os[320];
        char* line;
        int board;
        if (!args || sscanf(args, "%d", &board) != 1 || board < 0 || board >= HISCORE_BOARDS) {
                send_line_log(fd, "INVALID", msg_orig);
                return;
        }
        hiscore_top_csv(board, HISCORE_ALLTIME, HISCORE_TOP_N, alltime, sizeof(alltime),
                        alltime_days, sizeof(alltime_days), alltime_shots, sizeof(alltime_shots),
                        alltime_versions, sizeof(alltime_versions), alltime_os, sizeof(alltime_os));
        hiscore_top_csv(board, HISCORE_WEEK, HISCORE_TOP_N, week, sizeof(week),
                        week_days, sizeof(week_days), week_shots, sizeof(week_shots),
                        week_versions, sizeof(week_versions), week_os, sizeof(week_os));
        hiscore_player_csv(account_id(fd), board, me, sizeof(me));
        line = asprintf_("%ld %s %s %s %s %s %s %s %s %s %s %s", (long)hiscore_week_start(),
                         alltime[0] ? alltime : "-", week[0] ? week : "-", me[0] ? me : "-",
                         alltime_days[0] ? alltime_days : "-", week_days[0] ? week_days : "-",
                         alltime_shots[0] ? alltime_shots : "-", week_shots[0] ? week_shots : "-",
                         alltime_versions[0] ? alltime_versions : "-", week_versions[0] ? week_versions : "-",
                         alltime_os[0] ? alltime_os : "-", week_os[0] ? week_os : "-");
        send_line_log(fd, line, msg_orig);
        free(line);
}

/* DELETEACCOUNT: the in-app "Delete account" (src/mainmenu_account.cpp).
 * Needs the connection signed in to the account it deletes -- the same proof
 * as HISCORE -- and drops that account's world-board runs and weekly line, the
 * only things this server keeps per account (see docs/PRIVACY_POLICY.md,
 * "Deleting your account"). There is no registry to remove it from: the code
 * that made the key is on the player's device, which starts a new one once
 * this answers OK. Answers OK even when there was nothing to drop, since the
 * end state the player asked for is the same.
 *   DELETEACCOUNT -> DELETEACCOUNT: OK | NOT_SIGNED_IN */
static void deleteaccount_command(int fd, char* msg_orig)
{
        const char* id = account_id(fd);
        int w, h;
        if (!id || !*id) {
                send_line_log(fd, "NOT_SIGNED_IN", msg_orig);
                return;
        }
        w = weekly_forget(id);
        h = hiscore_forget(id);
        links_forget(id);
        l3(OUTPUT_TYPE_INFO, "Account %.4s deleted (weekly line %d, hiscores %d)", id, w, h);
        send_line_log(fd, "OK", msg_orig);
}

/* SETPIN / LINKPIN (protocol 1.8): tie a second device to an account with
 * a name and a short PIN instead of its 16-character code -- see links.h.
 * Both need the connection signed in, like HISCORE, and come over the same
 * short connection the game's world-score submits use.
 *   SETPIN <pin> <name>  -> SETPIN: OK | NOT_SIGNED_IN | INVALID | NAME_TAKEN
 *   LINKPIN <name> <pin> -> LINKPIN: OK <id> | NOT_SIGNED_IN | INVALID
 *                           | WRONG_PIN | TOO_MANY_TRIES
 * On OK, LINKPIN folds what the connection's account had recorded into the
 * PIN's account and the connection carries on signed in as that one. */
static void setpin_command(int fd, char* args, char* msg_orig)
{
        char pin[16], name[32];
        const char* id = account_id(fd);
        if (!id || !*id) {
                send_line_log(fd, "NOT_SIGNED_IN", msg_orig);
                return;
        }
        if (!args || sscanf(args, "%15s %31s", pin, name) != 2 || !is_nick_ok(name)) {
                send_line_log(fd, "INVALID", msg_orig);
                return;
        }
        switch (links_set_pin(id, name, pin)) {
        case LINKS_OK:
                l2(OUTPUT_TYPE_INFO, "Account %.4s set a PIN for %s", id, name);
                send_line_log(fd, "OK", msg_orig);
                break;
        case LINKS_NAME_TAKEN:
                send_line_log(fd, "NAME_TAKEN", msg_orig);
                break;
        default:
                send_line_log(fd, "INVALID", msg_orig);
                break;
        }
}

static void linkpin_command(int fd, char* args, char* msg_orig)
{
        char pin[16], name[32], canon[ACCOUNT_ID_HEX_LEN + 1], self[ACCOUNT_ID_HEX_LEN + 1];
        char* line;
        const char* id = account_id(fd);
        if (!id || !*id) {
                send_line_log(fd, "NOT_SIGNED_IN", msg_orig);
                return;
        }
        if (!args || sscanf(args, "%31s %15s", name, pin) != 2 || !is_nick_ok(name)) {
                send_line_log(fd, "INVALID", msg_orig);
                return;
        }
        snprintf(self, sizeof(self), "%s", id);
        switch (links_link(self, name, pin, canon)) {
        case LINKS_OK:
                break;
        case LINKS_WRONG_PIN:
                send_line_log(fd, "WRONG_PIN", msg_orig);
                return;
        case LINKS_TOO_MANY_TRIES:
                send_line_log(fd, "TOO_MANY_TRIES", msg_orig);
                return;
        default:
                send_line_log(fd, "INVALID", msg_orig);
                return;
        }
        if (strcmp(self, canon) != 0) {
                int h = 0;
                if (!hiscore_banned(self))
                        h = hiscore_merge(self, canon);
                int w = weekly_merge(self, canon);
                account_set_id(fd, canon);
                l4(OUTPUT_TYPE_INFO, "Account %.4s linked to %.4s by PIN (hiscores %d, weekly %d)",
                   self, canon, h, w);
        }
        line = asprintf_("OK %s", canon);
        send_line_log(fd, line, msg_orig);
        free(line);
}

/* Game list is of the following scheme:
 * 1.4 protocol:
 * <list-of-open-players format="NICK|NICK:GEOLOC|NICK:GEOLOC:PLATFORM|NICK::PLATFORM"> [...] (as 1.1 otherwise; see append_player_list_tags)
 * 1.1 protocol:
 * <list-of-open-players format="NICK|NICK:GEOLOC"> [<list-of-open-games format=<list-of-players format="NICK">>] free:%d games:%d playing:%d at:<list-of-playing-geolocs>
 * 1.0 protocol:
 * <list-of-open-players format="NICK|NICK:GEOLOC"> [<list-of-open-games format=<list-of-players format="NICK">>] free:%d games:%d playing:%d
 */
void calculate_list_games(void)
{
        char * free_players;
        list_games_str[0] = '\0';
        list_playing_geolocs_str[0] = '\0';
        players_in_game = 0;
        players_seated_open = 0;
        games_open = 0;
        games_running = 0;
        g_list_foreach(open_players, list_open_nicks_aux, NULL);
        strconcat(list_games_str, " ", sizeof(list_games_str));
        g_list_foreach(games, list_games_aux, NULL);
        free_players = asprintf_(" free:%d games:%d playing:%d at:%s", conns_nb() - players_in_game - players_seated_open - 1, games_running, players_in_game, list_playing_geolocs_str);  // 1: don't count myself
        strconcat(list_games_str, free_players, sizeof(list_games_str));
        free(free_players);
}

/* Monotonic across the process's whole lifetime, never reused -- see
 * g->game_id's comment. A plain counter is fine here, unlike next_seat_id()'s
 * wraparound dance: this value never touches the wire protocol (it only ever
 * leaves the process in a RESULT datagram to the Discord relay), so it has
 * no framing bytes to avoid and no per-game cap to wrap within. */
static int next_game_id = 1;

static void create_game(int fd, char* nick, int max_players)
{
        struct game * g = malloc_(sizeof(struct game));
        g->tournament_id = g->tournament_match = g->tournament_round = 0;
        g->players_number = 1;
        g->players_conn[0] = fd;
        g->players_id[0] = 'A';
        g->next_player_id = 'A' + 1;
        g->players_nick[0] = nick;
        g->status = GAME_STATUS_OPEN;
        g->max_players = max_players;
        g->game_mode = 0;      /* Classic, until/unless SETOPTIONS says otherwise */
        g->result_posted = 0;
        g->round_number = 0;
        g->victories_limit = 0;
        {
                int k;
                for (k = 0; k < MAX_PLAYERS_PER_GAME; k++) {
                        g->players_wins[k] = 0;
                        g->players_team[k] = 0;
                        g->players_fire_count[k] = 0;
                        g->players_popped[k] = 0;
                        g->players_popped_reported[k] = 0;
                        g->players_popped_flagged[k] = 0;
                }
        }
        g->team_count = 0;
        g->stats_pending = 0;
        g->stats_deadline = 0;
        g->pending_winner[0] = '\0';
        g->pending_match_fire = 0;
        g->pending_match_wins = 0;
        g->round_started_us = 0;
        g->pending_duration_secs = 0;
        g->game_id = next_game_id++;
        games = g_list_append(games, g);
        open_players = g_list_remove(open_players, GINT_TO_POINTER(fd));
        calculate_list_games();
}

/* Allocate the next per-game seat id, wrapping within the printable
 * single-byte window ['A', 'z'] (65-122) and skipping any id still held
 * by a currently-seated player. g->next_player_id is monotonic over the
 * whole lifetime of the game object, which persists as long as >=1
 * player remains -- a long-lived room with a revolving cast of joiners
 * can rack up hundreds of cumulative joins, so a raw counter would
 * eventually wrap into a wire framing byte (0/'\n'/'\r'/',') or collide
 * with a still-present player's live id. This window structurally
 * excludes those framing bytes and never exceeds signed-char range, and
 * it holds 58 values versus the MAX_PLAYERS_PER_GAME cap of 20, so the
 * skip-scan below is always guaranteed to find a free id.
 */
static int next_seat_id(struct game * g)
{
        int id = g->next_player_id;
        int i;
        for (;;) {
                if (id > 'z')
                        id = 'A';
                for (i = 0; i < g->players_number; i++)
                        if (g->players_id[i] == id)
                                break;
                if (i == g->players_number)
                        break;   /* id is free */
                id++;
        }
        g->next_player_id = id + 1;
        return id;
}

static int add_player(struct game * g, int fd, char* nick)
{
        char joined_msg[1000];
        int i;
        if (g->max_players > 5 && remote_proto_minor[fd] < 3) {
                /* Legacy (pre-1.3) clients can't render a room shaped for >5
                 * players. Reject them here and let the JOIN handler reply with
                 * the existing wn_game_full ("GAME_FULL") string -- deliberate
                 * reuse, not a new wire message, since legacy clients only
                 * understand the warning strings that already existed in their
                 * build. */
                free(nick);
                return 0;   /* JOIN handler already replies wn_game_full */
        }
        if (g->players_number < g->max_players) {
                /* inform other players */
                snprintf(joined_msg, sizeof(joined_msg), ok_player_joined, nick);
                for (i = 0; i < g->players_number; i++)
                        send_line_log_push(g->players_conn[i], joined_msg);

                g->players_conn[g->players_number] = fd;
                g->players_id[g->players_number] = next_seat_id(g);
                g->players_nick[g->players_number] = nick;
                g->players_number++;
                open_players = g_list_remove(open_players, GINT_TO_POINTER(fd));
                calculate_list_games();
                return 1;
        } else {
                free(nick);
                return 0;
        }
}

static int find_game_by_nick_aux(gconstpointer game, gconstpointer nick)
{
        const struct game * g = game;
        if (g->status == GAME_STATUS_OPEN
            && streq(g->players_nick[0], (char *) nick))
                return 0;
        else
                return 1;
}
static struct game* find_game_by_nick(char* nick)
{
        return GListp2data(g_list_find_custom(games, nick, find_game_by_nick_aux));
}

static int find_game_by_fd_aux(gconstpointer game, gconstpointer fd)
{
        const struct game* g = game;
        int fd_ = GPOINTER_TO_INT(fd);
        int i;
        for (i = 0; i < g->players_number; i++)
                if (g->players_conn[i] == fd_)
                        return 0;
        return 1;
}
static struct game* find_game_by_fd(int fd)
{
        return GListp2data(g_list_find_custom(games, GINT_TO_POINTER(fd), find_game_by_fd_aux));
}

/* Is this game still in the games list, or has a re-entrant teardown freed it?
   Every site that frees a game removes it from `games` immediately beforehand,
   so list membership is the liveness test. Callers that relay to other players
   must use this before touching a game pointer again: a failed send terminates
   the destination connection, which re-enters player_part_game_ on the same
   game and can free it underneath the caller. */
static int game_is_live(const struct game *g)
{
        return g != NULL && g_list_find(games, g) != NULL;
}

/* Seat of this connection, or -1 if it does not hold one. Callers that can
   legitimately ask about a connection already removed from the game -- the
   departure relay does exactly that -- must use this rather than
   find_player_number, which treats absence as fatal. */
static int find_player_slot(const struct game *g, int fd)
{
        int i;
        for (i = 0; i < g->players_number; i++)
                if (g->players_conn[i] == fd)
                        return i;
        return -1;
}

int find_player_number(struct game *g, int fd)
{
        int i = find_player_slot(g, fd);
        if (i < 0) {
                l0(OUTPUT_TYPE_ERROR, "Internal error");
                exit(EXIT_FAILURE);
        }
        return i;
}

/* Comma-joined roster for the Discord match-result alert. Every name in
 * g->players_nick[] already passed through is_nick_ok() when its owner
 * connected or joined -- unlike the winner claim in a sniffed 'F' payload
 * (see process_msg_prio_), which is not validated at all. Bounded the same
 * way mapping_str is below: MAX_PLAYERS_PER_GAME nicks of at most 10 chars,
 * plus a 5-char "#tag" for signed-in players (discord_name()), comfortably
 * fit 512 bytes with room for the commas. */
static void build_roster_csv(struct game* g, char* out, size_t outsz)
{
        int i;
        char name[32];
        out[0] = '\0';
        for (i = 0; i < g->players_number; i++) {
                if (i > 0)
                        strconcat(out, ",", outsz);
                discord_name(g->players_conn[i], g->players_nick[i], name, sizeof(name));
                strconcat(out, name, outsz);
        }
}

/* Comma-joined win counts, index-aligned with build_roster_csv() above --
 * out[i] is g->players_wins[i], the same win count top_scorers_line() and
 * report_round_result() already maintain from the 'F' opcode. Lets the
 * Discord relay render a per-round win-count chart without fb-server
 * needing to know anything about charts, Discord, or markdown -- it just
 * hands over the numbers it already tracks, same division of labor as
 * every other discordalert field. Plain small ints, so no sanitization is
 * needed the way nicks/servername get. */
static void build_wins_csv(struct game* g, char* out, size_t outsz)
{
        int i;
        out[0] = '\0';
        for (i = 0; i < g->players_number; i++) {
                char n[16];
                if (i > 0)
                        strconcat(out, ",", outsz);
                snprintf(n, sizeof(n), "%d", g->players_wins[i]);
                strconcat(out, n, outsz);
        }
}

/* Comma-joined per-player tags, index-aligned with build_roster_csv() the same
 * way build_wins_csv() is -- one char per seat from platform_tag[]/input_tag[],
 * or an empty field for a player whose client never reported one. Both sets are
 * closed and checked on the way in (is_platform_tag_ok / is_input_tag_ok), so
 * like the win counts these need no sanitizing before hitting the datagram.
 *
 * An empty field is the honest answer for an older client that has never heard
 * of either feature, and the relay renders it as no badge rather than guessing
 * -- which is also what keeps a mixed room (one player on this build, one on
 * last release's) from silently mislabelling anyone. */
static void build_tags_csv(struct game* g, const char* tags, char* out, size_t outsz)
{
        int i;
        out[0] = '\0';
        for (i = 0; i < g->players_number; i++) {
                char t = tags[g->players_conn[i]];
                char field[2] = { t, '\0' };
                if (i > 0)
                        strconcat(out, ",", outsz);
                if (t)
                        strconcat(out, field, outsz);
        }
}

/* Same per-seat CSV as build_tags_csv(), for the two-char country codes.
 * Separate function rather than a width parameter: country_tag is a [256][3]
 * of strings where the other two are flat char arrays, so there is no single
 * indexing expression that covers both. */
static void build_country_csv(struct game* g, char* out, size_t outsz)
{
        int i;
        out[0] = '\0';
        for (i = 0; i < g->players_number; i++) {
                const char* c = country_tag[g->players_conn[i]];
                if (i > 0)
                        strconcat(out, ",", outsz);
                if (c[0])
                        strconcat(out, c, outsz);
        }
}

/* Comma-joined per-player popped-bubble counts, index-aligned with
 * build_roster_csv() the same way build_wins_csv() is. Unlike every other
 * per-round CSV here, this one is NOT purely fb-server's own bookkeeping --
 * it originates entirely from each client's self-reported 'S' opcode
 * (src/bubblegame_net.cpp), the same trust posture as the 'F' winner claim
 * (see the big comment on the 'F' sniff in process_msg_prio_): a modified
 * client could lie about its own popped count. What this server CAN verify
 * independently is how many actual shots ('f' opcodes) it relayed for that
 * seat this round (players_fire_count[], tallied in process_msg_prio_) --
 * so a reported count is clamped to MAX_POPS_PER_SHOT times that tally,
 * plus POP_CEILING_GRACE, before it ever reaches this CSV. A clamped field
 * carries a trailing '!'; a seat whose 'S' never arrived before this
 * round's deferred post fired is an empty field, not a "0" -- an honest
 * "we don't know," matching the empty-field convention build_tags_csv()
 * already uses for the same reason. */
static void build_popped_csv(struct game* g, char* out, size_t outsz)
{
        int i;
        out[0] = '\0';
        for (i = 0; i < g->players_number; i++) {
                char n[24];
                if (i > 0)
                        strconcat(out, ",", outsz);
                if (!g->players_popped_reported[i])
                        continue;
                snprintf(n, sizeof(n), "%d%s", g->players_popped[i],
                         g->players_popped_flagged[i] ? "!" : "");
                strconcat(out, n, outsz);
        }
}

static void real_start_game(struct game* g)
{
        int i;
        char mapping_str[4096] = "";
        char can_start_msg[1000];
        for (i = 0; i < g->players_number; i++) {
                size_t len = strlen(mapping_str);
                if (len >= sizeof(mapping_str)-1)
                        return;
                mapping_str[len] = g->players_id[i];
                mapping_str[len+1] = '\0';
                strconcat(mapping_str, g->players_nick[i], sizeof(mapping_str));
                if (i < g->players_number - 1)
                        strconcat(mapping_str, ",", sizeof(mapping_str));
        }
        snprintf(can_start_msg, sizeof(can_start_msg), ok_can_start, mapping_str);
        for (i = 0; i < g->players_number; i++) {
                send_line_log_push_binary(g->players_conn[i], can_start_msg, ok_can_start);
                g->players_started[i] = 0;
        }
        g->status = GAME_STATUS_PLAYING;
        g->round_started_us = g_get_monotonic_time();
}

static void start_game(int fd)
{
        struct game * g = find_game_by_fd(fd);
        if (g) {
                if (g->players_conn[0] == fd) {
                        if (g->players_number == 1) {
                                send_line_log(fd, wn_alone_in_the_dark, "START");
                                return;
                        }
                        send_ok(fd, "START");
                        real_start_game(g);
                        calculate_list_games();
                        l2(OUTPUT_TYPE_INFO, "running games increments to: %d (%d players)", games_running, players_in_game);
                } else {
                        send_line_log(fd, wn_not_creator, "START");
                }

        } else {
                l0(OUTPUT_TYPE_ERROR, "Internal error");
                exit(EXIT_FAILURE);
        }
}

static void close_game(int fd)
{
        struct game * g = find_game_by_fd(fd);
        if (g) {
                if (g->players_conn[0] == fd) {
                        if (g->players_number == 1) {
                                send_line_log(fd, wn_alone_in_the_dark, "CLOSE");
                                return;
                        }
                        send_ok(fd, "CLOSE");
                        g->status = GAME_STATUS_CLOSED;
                        calculate_list_games();
                } else {
                        send_line_log(fd, wn_not_creator, "CLOSE");
                }

        } else {
                l0(OUTPUT_TYPE_ERROR, "Internal error");
                exit(EXIT_FAILURE);
        }
}

static int min_protocol_level(struct game* g)
{
        int i;
        int minor = remote_proto_minor[g->players_conn[0]];
        for (i = 1; i < g->players_number; i++)
                minor = MIN(minor, remote_proto_minor[g->players_conn[i]]);
        return minor;
}

/* Pulls GAMEMODE:%d out of a SETOPTIONS string, purely for labelling the
 * Discord match-result alert -- the server has no other use for game mode
 * and does not otherwise interpret this string at all (setoptions() below
 * relays it to clients verbatim, same as always). Missing key or an
 * out-of-range value both fall back to 0 (Classic): a value this server
 * doesn't recognize should degrade to "unlabelled", not crash or read out
 * of the mode-name table's bounds. See src/gamemode.h for the 0-3 mapping. */
static int parse_game_mode(const char* options)
{
        const char* key = strstr(options, "GAMEMODE:");
        if (!key) return 0;
        int mode = atoi(key + strlen("GAMEMODE:"));
        return (mode >= 0 && mode <= 3) ? mode : 0;
}

/* Extract TEAMCOUNT and PLAYERTEAM_P1..P5 from the room's SETOPTIONS string
 * into g->team_count / g->players_team[0..4], the same way parse_game_mode()
 * above pulls out GAMEMODE. Both keys already ride along on every SETOPTIONS
 * (src/networkclient.cpp's SendOptions) -- the server has just never read
 * them before now, only relayed them opaquely to other clients, same as it
 * still does. A missing key or an out-of-range value both fall back to "no
 * teams"/"no team" (0/kNoTeam): a value this server doesn't recognize should
 * degrade to untracked, not crash or index players_team[] out of range. */
static void parse_teams(struct game* g, const char* options)
{
        const char* key = strstr(options, "TEAMCOUNT:");
        int tc = key ? atoi(key + strlen("TEAMCOUNT:")) : 0;
        g->team_count = (tc >= 0 && tc <= 5) ? tc : 0;

        int p;
        for (p = 0; p < 5; p++) {
                char name[16];
                snprintf(name, sizeof(name), "PLAYERTEAM_P%d:", p + 1);
                key = strstr(options, name);
                int t = key ? atoi(key + strlen(name)) : 0;
                g->players_team[p] = (t >= 0 && t <= 5) ? t : 0;
        }
}

/* Pulls VICTORIESLIMIT:%d out of a SETOPTIONS string, the same way
 * parse_game_mode() above pulls out GAMEMODE -- this key has always ridden
 * along too (src/networkclient.cpp's SendOptions), only ever relayed
 * opaquely until now. Missing key or an out-of-range value both fall back
 * to 0 ("no limit"/unlimited, matching the client's own vLimits[0]/
 * kVictoriesLimits[0] sentinel): a value this server doesn't recognize
 * should degrade to "never treat a round as ending the match", not guess. */
static int parse_victories_limit(const char* options)
{
        const char* key = strstr(options, "VICTORIESLIMIT:");
        if (!key) return 0;
        int limit = atoi(key + strlen("VICTORIESLIMIT:"));
        return (limit >= 0 && limit <= 100) ? limit : 0;
}

static void setoptions(int fd, char* options)
{
        struct game * g = find_game_by_fd(fd);
        if (g) {
                if (g->players_conn[0] == fd) {
                        int i;
                        char* msg;
                        g->game_mode = parse_game_mode(options);
                        parse_teams(g, options);
                        g->victories_limit = parse_victories_limit(options);
                        send_ok(fd, "SETOPTIONS");
                        msg = asprintf_("OPTIONS: %s,PROTOCOLLEVEL:%d", options, min_protocol_level(g));
                        for (i = 0; i < g->players_number; i++)
                                if (remote_proto_minor[g->players_conn[i]] >= 1)
                                        send_line_log_push(g->players_conn[i], msg);
                        free(msg);
                } else {
                        send_line_log(fd, wn_not_creator, "SETOPTIONS");
                }

        } else {
                l0(OUTPUT_TYPE_ERROR, "Internal error");
                exit(EXIT_FAILURE);
        }
}

static void leader_check_game_start(int fd)
{
        struct game * g = find_game_by_fd(fd);
        if (g) {
                if (g->status == GAME_STATUS_PLAYING) {
                        int i;
                        for (i = 0; i < g->players_number; i++) {
                                if (fd != g->players_conn[i]) {
                                        if (!g->players_started[i]) {
                                                send_line_log(fd, wn_others_not_ready, "LEADER_CHECK_GAME_START");
                                                return;
                                        }
                                }
                        }
                        send_ok(fd, "LEADER_CHECK_GAME_START");
                } else {
                        send_line_log(fd, wn_not_started, "LEADER_CHECK_GAME_START");
                }
        } else {
                l0(OUTPUT_TYPE_ERROR, "Internal error");
                exit(EXIT_FAILURE);
        }
}

static void ok_start_game(int fd)
{
        struct game * g = find_game_by_fd(fd);
        if (g) {
                if (g->status == GAME_STATUS_PLAYING) {
                        int i;
                        for (i = 0; i < g->players_number; i++) {
                                if (g->players_conn[i] == fd) {
                                        if (!g->players_started[i]) {
                                                if (remote_proto_minor[g->players_conn[i]] >= 1)
                                                        send_ok(fd, "OK_GAME_START");
                                                g->players_started[i] = 1;
                                                l1(OUTPUT_TYPE_DEBUG, "[%d] entering prio mode", g->players_conn[i]);
                                                add_prio(g->players_conn[i]);
                                        } else {
                                                send_line_log(fd, wn_already_ok_started, "OK_GAME_START");
                                        }
                                }
                        }
                } else {
                        send_line_log(fd, wn_not_started, "OK_GAME_START");
                }
        } else {
                l0(OUTPUT_TYPE_ERROR, "Internal error");
                exit(EXIT_FAILURE);
        }
}

static void kick_player(int fd, struct game * g, char * nick)
{
        int i;
        for (i = 0; i < g->players_number; i++) {
                if (g->players_conn[i] != fd && streq(g->players_nick[i], nick)) {
                        send_ok(fd, "KICK");
                        send_line_log_push(g->players_conn[i], "KICKED");
                        player_part_game_(g->players_conn[i], ok_player_kicked);
                        return;
                }
        }
        send_line_log(fd, wn_no_such_player, "KICK");
}

/* Per-connection rate limits for the commands that write to disk or burn
 * CPU (REPORT appends to the report file, HISCORE rewrites the hiscores
 * file, SETPIN/LINKPIN run a keyed hash and rewrite links.dat). Each has a
 * fixed one-minute window; past its cap the command answers
 * TOO_MANY_REQUESTS and does nothing. The caps sit far above what the game
 * ever sends in a minute (one report per player, at most four HISCOREs and
 * one PIN request per short session), so only a flood reaches them. Per
 * connection, not per address: browser players share nginx's address as
 * their TCP peer, and a client that reconnects to start over still pays a
 * handshake and a banner for every few commands. LINKPIN's own per-name
 * limit (5 wrong PINs an hour, links.c) still applies on top. */
enum { RL_REPORT, RL_HISCORE, RL_PIN, RL_KINDS };
static const int rl_caps[RL_KINDS] = { 5, 12, 6 };
#define RL_WINDOW_US (60 * G_USEC_PER_SEC)
static gint64 rl_window_start[FB_MAX_FDS][RL_KINDS];
static int rl_count[FB_MAX_FDS][RL_KINDS];

static int rate_limited(int fd, int kind, char* msg_orig)
{
        gint64 now = g_get_monotonic_time();
        if (rl_count[fd][kind] == 0 || now - rl_window_start[fd][kind] >= RL_WINDOW_US) {
                rl_window_start[fd][kind] = now;
                rl_count[fd][kind] = 0;
        }
        if (++rl_count[fd][kind] > rl_caps[kind]) {
                l2(OUTPUT_TYPE_INFO, "rate limit: %s from %s", msg_orig, IP[fd] ? IP[fd] : "?");
                send_line_log(fd, "TOO_MANY_REQUESTS", msg_orig);
                return 1;
        }
        return 0;
}

void player_connects(int fd)
{
        memset(rl_count[fd], 0, sizeof(rl_count[fd]));
        tournament_connect(fd);
        open_players = g_list_append(open_players, GINT_TO_POINTER(fd));
}

void player_disconnects(int fd)
{
        tournament_disconnect(fd);
        open_players = g_list_remove(open_players, GINT_TO_POINTER(fd));
}

static void talk_serverwide_aux(gpointer data, gpointer user_data)
{
        send_line_log_push(GPOINTER_TO_INT(data), user_data);
}

static gboolean check_match_alert_words(gconstpointer data, gconstpointer user_data)
{
        const regex_t* preg = data;
        const char* msg = user_data;
        if (regexec(preg, msg, 0, NULL, 0) == 0) {
                return TRUE;
        }
        return FALSE;
}

static void talk(int fd, char* msg)
{
        struct game * g = find_game_by_fd(fd);
        char talk_msg[1000];

        if (g_list_any(alert_words, check_match_alert_words, msg))
                l2(OUTPUT_TYPE_INFO, "message '%s' from %s matches alert words!", msg, IP[fd]);

        amount_talk_flood[fd]++;
        if (amount_talk_flood[fd] == 15) {
                l1(OUTPUT_TYPE_INFO, "'%s' is flooding!", IP[fd]);
                send_line_log(fd, wn_flooding, msg);
                conn_terminated(fd, "flooding");
                return;
        }

        snprintf(talk_msg, sizeof(talk_msg), ok_talk, nick[fd] ? nick[fd] : "?", msg);
        if (g) {
                // player is in a game, it's a game-only chat
                int i;
                for (i = 0; i < g->players_number; i++)
                        send_line_log_push(g->players_conn[i], talk_msg);
        } else {
                // player is not in a game, it's a server-wide chat
                g_list_foreach(open_players, talk_serverwide_aux, talk_msg);
        }
}

static void status(int fd, char* msg)
{
        struct game * g = find_game_by_fd(fd);
        if (g) {
                char* game = list_game(g);
                send_line_log(fd, game, msg);
                free(game);
        } else {
                send_line_log(fd, wn_not_in_game, msg);
        }
}

static void status_geo(int fd, char* msg)
{
        struct game * g = find_game_by_fd(fd);
        if (g) {
                char* game = list_game_with_geolocation(g);
                send_line_log(fd, game, msg);
                free(game);
        } else {
                send_line_log(fd, wn_not_in_game, msg);
        }
}

static void protocol_level(int fd, char* msg)
{
        // Find the smallest minor protocol level among players in game
        struct game * g = find_game_by_fd(fd);
        if (g) {
                char* response;
                int level = min_protocol_level(g);
                response = asprintf_("%d", level);
                send_line_log(fd, response, msg);
                free(response);
        } else {
                send_line_log(fd, wn_not_in_game, msg);
        }
}

static gboolean nick_available_aux(gconstpointer data, gconstpointer user_data)
{
        const struct game* g = data;
        const char* nick = user_data;
        int i;
        for (i = 0; i < g->players_number; i++)
                if (streq(g->players_nick[i], nick))
                        return TRUE;
        return FALSE;
}
static int nick_available(char* nick)
{
        return !g_list_any(games, nick_available_aux, nick);
}

static gboolean already_in_game_aux(gconstpointer data, gconstpointer user_data)
{
        const struct game* g = data;
        int fd = GPOINTER_TO_INT(user_data);
        int i;
        for (i = 0; i < g->players_number; i++)
                if (g->players_conn[i] == fd)
                        return TRUE;
        return FALSE;
}
static int already_in_game(int fd)
{
        return g_list_any(games, already_in_game_aux, GINT_TO_POINTER(fd));
}

static int is_nick_ok(char* nick)
{
        size_t i;
        /* An empty nick passed: the character loop below runs zero times and
         * falls through to success. `CREATE ` therefore allocated a room with an
         * empty name, which known LIST parsers cannot enumerate — the room
         * exists and occupies one of the 16 open slots but no client can see or
         * join it (audit finding BUG-009). Applies to NICK as well, which shares
         * this validator. */
        if (nick[0] == '\0')
                return 0;
        if (strlen(nick) > 10)
                return 0;
        for (i = 0; i < strlen(nick); i++) {
                if (!((nick[i] >= 'a' && nick[i] <= 'z')
                      || (nick[i] >= 'A' && nick[i] <= 'Z')
                      || (nick[i] >= '0' && nick[i] <= '9')
                      || nick[i] == '-' || nick[i] == '_')) {
                        return 0;
                }
        }
        return 1;
}

/* true return value indicates that connection must be closed */
int process_msg(int fd, char* msg)
{
        int client_proto_major;
        int client_proto_minor;
        char * args;
        char * ptr, * ptr2;
        char * msg_orig;

        /* check for leading protocol tag */
        if (!str_begins_static_str(msg, "FB/")
            || strlen(msg) < 8) {  // 8 stands for "FB/M.m f"(oo)
                /* A tournament match's room is torn down (game_tournament_retire
                 * -> remove_prio) the instant both sides' "TOUR REPORT" land,
                 * which can race a player's own trailing in-game byte for that
                 * same room (win-claim 'F', stats-sync 'S', ...) still in
                 * flight -- it arrives after this fd is back in plain/non-prio
                 * mode and lands here looking like garbage, tag and all,
                 * because the binary GAMEMSG format never had one. That is a
                 * structurally-expected side effect of one room per bracket
                 * round, not a hostile or broken client, so only disconnect
                 * over it while fd still belongs to a room; a stray non-FB/
                 * line with no game to route to is silently dropped instead.
                 * See mainmenu_tournament.cpp's victoriesLimit=1 comment for
                 * the fix that makes this race rare, and
                 * docs/ONLINE_TOURNAMENT_HANDOFF.md for the incident. */
                if (find_game_by_fd(fd)) {
                        send_line_log(fd, fl_line_unrecognized, msg);
                        return 1;
                }
                l2(OUTPUT_TYPE_DEBUG, "[%d] dropping non-FB/ line with no current game (likely a stale in-game byte): %s", fd, msg);
                return 0;
        }
    
        /* check if client protocol is compatible; for simplicity, we don't support client protocol more recent
         * than server protocol, we suppose that our servers are upgraded when a new release appears (but of
         * course client protocol older is supported within the major protocol) */
        client_proto_major = charstar_to_int(msg + 3);
        client_proto_minor = charstar_to_int(msg + 5);
        if (client_proto_major != proto_major
            || client_proto_minor > proto_minor) {
                send_line_log(fd, fl_proto_mismatch, msg);
                return 1;
        }

        if (remote_proto_minor[fd] == -1)
                remote_proto_minor[fd] = client_proto_minor;

        msg_orig = strdup(msg);

        /* after protocol, first word is command, then possible args */
        current_command = msg + 7; // 7 stands for "FB/M.m "
        if ((ptr = strchr(current_command, ' '))) {
                *ptr = '\0';
                args = current_command + strlen(current_command) + 1;
        } else
                args = NULL;

        if (streq(current_command, "TOUR")) {
                tournament_command(fd, args);
        } else if (tournament_active(fd) &&
            (streq(current_command, "CREATE") || streq(current_command, "JOIN") ||
             streq(current_command, "NICK") || streq(current_command, "BOT") ||
             streq(current_command, "SETOPTIONS") || streq(current_command, "START") ||
             streq(current_command, "CLOSE") || streq(current_command, "KICK"))) {
                send_line_log(fd, "TOURNAMENT_ACTIVE", msg_orig);
        } else if (streq(current_command, "PART") && tournament_active(fd)) {
                tournament_withdraw(fd);
                send_ok(fd, msg_orig);
        } else if (streq(current_command, "PING")) {
                send_line_log(fd, ok_pong, msg_orig);
        } else if (streq(current_command, "BOT")) {
                // Self-declared: a bot is otherwise an ordinary connection,
                // indistinguishable from a person at the protocol level, so
                // there is no way to enforce this against a client that lies
                // -- it exists so an honest client (this project's own) can
                // be capped, not as a security boundary. Idempotent: a
                // second BOT from the same fd is a no-op rather than
                // double-counting it against the cap.
                if (is_bot[fd]) {
                        send_ok(fd, msg_orig);
                } else if (bots_connected >= max_bots) {
                        send_line_log(fd, wn_bot_limit_reached, msg_orig);
                } else {
                        is_bot[fd] = 1;
                        bots_connected++;
                        send_ok(fd, msg_orig);
                }
        } else if (streq(current_command, "NICK")) {
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        if ((ptr = strchr(args, ' ')))
                                *ptr = '\0';
                        if (strlen(args) > 10)
                                args[10] = '\0';
                        if (!is_nick_ok(args)) {
                                send_line_log(fd, wn_nick_invalid, msg_orig);
                        } else {
                                // Refuse the nick if another connection currently holds it AND is
                                // still actively talking to us (two genuinely live clients — e.g.
                                // two instances on the same machine defaulting to the same OS
                                // username — must not be able to kill each other just by
                                // connecting). Only a same-nick connection that's gone quiet is
                                // treated as a stale ghost and evicted below; see the "ghost
                                // player fix" comment there for why eviction exists at all.
                                int live_collision_fd = -1;
                                {
                                        GList *iter = open_players;
                                        while (iter) {
                                                int other_fd = GPOINTER_TO_INT(iter->data);
                                                iter = iter->next;
                                                if (other_fd != fd && nick[other_fd] != NULL && streq(nick[other_fd], args)
                                                    && conn_recently_active(other_fd)) {
                                                        live_collision_fd = other_fd;
                                                        break;
                                                }
                                        }
                                }
                                if (live_collision_fd != -1) {
                                        send_line_log(fd, wn_nick_in_use, msg_orig);
                                } else {
                                        /* A connection's *first* accepted NICK is the moment a
                                         * player arrives: they now have a name and show up in
                                         * LIST for everyone in the lobby. A later NICK on the
                                         * same fd is a rename, which is not an arrival -- see
                                         * the Discord alert below. */
                                        int first_nick = (nick[fd] == NULL);
                                        int replaced_ghost = 0;
                                        if (nick[fd] != NULL) {
                                                free(nick[fd]);
                                        }
                                        nick[fd] = strdup(args);
                                        // Log nick + IP + timestamp to joiners file
                                        {
                                                FILE *jf = fopen("joiners.log", "a");
                                                if (jf) {
                                                        time_t now = time(NULL);
                                                        struct tm *tm_info = gmtime(&now);
                                                        char tbuf[32];
                                                        strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S UTC", tm_info);
                                                        fprintf(jf, "%s  %-15s  %s\n", tbuf, IP[fd] ? IP[fd] : "unknown", nick[fd]);
                                                        fclose(jf);
                                                }
                                        }
                                        // Evict any stale open_players entry with the same nick (ghost player fix).
                                        // When a player reconnects after a silent TCP drop, the old fd stays in
                                        // open_players until gracetime fires, causing duplicate entries in LIST.
                                        // Only genuinely-stale collisions reach here — a live collision already
                                        // branched away above.
                                        {
                                                GList *iter = open_players;
                                                while (iter) {
                                                        int other_fd = GPOINTER_TO_INT(iter->data);
                                                        iter = iter->next;
                                                        if (other_fd != fd && nick[other_fd] != NULL && streq(nick[other_fd], args)) {
                                                                conn_terminated(other_fd, "replaced by new connection with same nick");
                                                                replaced_ghost = 1;
                                                        }
                                                }
                                        }
                                        calculate_list_games();
                                        send_ok(fd, msg_orig);

                                        /* Tell the operator's Discord channel somebody showed up.
                                         *
                                         * This fires on arrival at the *server*, not on a room
                                         * join: a player alone in a room they just created is
                                         * exactly the person an alert should summon company for,
                                         * and by the time a second player has joined their room
                                         * the two have already found each other. The client's own
                                         * copy for the feature promises the same thing --
                                         * "alerts when online players connect".
                                         *
                                         * Two arrivals that aren't: a rename (same connection,
                                         * already announced) and a reconnect after a silent TCP
                                         * drop, which the eviction above has just identified by
                                         * finding this nick still seated on a dead fd. Without
                                         * that second guard a player on a flapping connection
                                         * redials the channel every time their link blinks.
                                         *
                                         * geoloc[fd] is essentially always NULL here -- GEOLOC
                                         * arrives after NICK, and the lookup behind it can take
                                         * ~16s. It stays in the datagram because the wire format
                                         * has the field and the relay discards it either way. */
                                        if (first_nick && !replaced_ghost) {
                                                if (account_pending(fd))
                                                        join_alert_deferred[fd] = 1;
                                                else
                                                        fire_join_alert(fd);
                                        }
                                }
                        }
                }
        } else if (streq(current_command, "AUTH")) {
                /* Account sign-in, protocol 1.6 -- see account.h for the
                 * exchange. Sent before NICK and PLATFORM by a client that
                 * has an account; everything works without it, the
                 * connection just isn't counted in the weekly rankings. */
                char reply[96];
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        if ((ptr = strchr(args, ' ')))
                                *ptr = '\0';
                        account_begin(fd, args, reply, sizeof(reply));
                        send_line_log(fd, reply, msg_orig);
                }
        } else if (streq(current_command, "AUTHSIG")) {
                char* line;
                if (args && (ptr = strchr(args, ' ')))
                        *ptr = '\0';
                if (account_finish(fd, args)) {
                        line = asprintf_("OK %s", account_id(fd));
                        send_line_log(fd, line, msg_orig);
                        free(line);
                } else {
                        send_line_log(fd, "INVALID_SIGNATURE", msg_orig);
                }
                /* Pass or fail, the join alert NICK held back for this can
                 * go now -- with the weekly line only if it passed. */
                if (join_alert_deferred[fd]) {
                        join_alert_deferred[fd] = 0;
                        if (nick[fd])
                                fire_join_alert(fd);
                }
        } else if (streq(current_command, "PLATFORM")) {
                /* Self-declared, exactly like BOT above: which OS the client
                 * is running on, so the lobby and the in-game boards can put
                 * a small badge next to a player's name and the operator's
                 * Discord channel can say what a joiner showed up from. A
                 * modified client can claim anything, so this must never gate
                 * anything -- it is a label, not a capability.
                 *
                 * Unlike GEOLOC, whose lookup takes ~16s and so almost never
                 * lands before the join alert fires, this is a compile-time
                 * constant on the client, which sends it immediately *before*
                 * NICK (src/networkclient.cpp's SendNick) -- deliberately, so
                 * that platform_tag[fd] is already set when the first accepted
                 * NICK fires the join alert. Nothing here requires a nick, so
                 * arriving first is legal; a client that sends it after just
                 * gets a badge from the next LIST instead of on arrival.
                 *
                 * Rejected rather than truncated on a bad tag, same as -n's
                 * servername check: a tag outside the closed set could carry
                 * a ':' or '|' into the LIST line or a relay datagram, and
                 * silently keeping a broken one would hide a client bug. */
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        if ((ptr = strchr(args, ' ')))
                                *ptr = '\0';
                        if (!is_platform_tag_ok(args)) {
                                send_line_log(fd, wn_platform_invalid, msg_orig);
                        } else {
                                platform_tag[fd] = args[0];
                                calculate_list_games();
                                send_ok(fd, msg_orig);
                        }
                }
        } else if (streq(current_command, "COUNTRY")) {
                /* The country half of what the client's geolocation lookup
                 * already found, as a bare ISO alpha-2 code.
                 *
                 * Deliberately a *separate* field from GEOLOC rather than
                 * something derived from it here, and deliberately not put
                 * into LIST beside the platform tag: this exists only for the
                 * operator's Discord channel. The lat/lon in GEOLOC still
                 * stops at this server and the lobby's world map, exactly as
                 * before -- see relay.py's build_message() for the standing
                 * decision that a channel the game recruits players into is
                 * not a place for anyone's coordinates, which this does not
                 * reopen.
                 *
                 * Arrives on the same ~16s-late path GEOLOC does (it comes
                 * from the same lookup), so unlike PLATFORM it usually misses
                 * its own join alert and first shows up on a round result. */
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        if ((ptr = strchr(args, ' ')))
                                *ptr = '\0';
                        if (!is_country_tag_ok(args)) {
                                send_line_log(fd, wn_country_invalid, msg_orig);
                        } else {
                                country_tag[fd][0] = args[0];
                                country_tag[fd][1] = args[1];
                                country_tag[fd][2] = '\0';
                                send_ok(fd, msg_orig);
                        }
                }
        } else if (streq(current_command, "GEOLOC")) {
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        if ((ptr = strchr(args, ' ')))
                                *ptr = '\0';
                        if (strlen(args) > 13)  // sign, 4 digits, dot, colon, sign, 4 digits, dot
                                args[13] = '\0';
                        int valid_geoloc = (args[0] != '\0');
                        for (const char *p = args; *p; p++) {
                                if (!((*p >= '0' && *p <= '9') || *p == '.' || *p == '-' || *p == ':')) {
                                        valid_geoloc = 0;
                                        break;
                                }
                        }
                        if (!valid_geoloc) {
                                send_line_log(fd, wn_missing_arguments, msg_orig);
                        } else {
                                if (geoloc[fd] != NULL) {
                                        free(geoloc[fd]);
                                }
                                geoloc[fd] = strdup(args);
                                calculate_list_games();
                                send_ok(fd, msg_orig);
                        }
                }
        } else if (streq(current_command, "CREATE")) {
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        int max_players = 5;  // legacy default: clients that don't ask get classic rooms
                        if ((ptr = strchr(args, ' '))) {
                                int mp = charstar_to_int(ptr + 1);
                                if (mp >= 2 && mp <= MAX_PLAYERS_PER_GAME)
                                        max_players = mp;
                                else if (mp > MAX_PLAYERS_PER_GAME) {
                                        max_players = MAX_PLAYERS_PER_GAME;
                                        l2(OUTPUT_TYPE_INFO, "CREATE room cap %d clamped to %d", mp, MAX_PLAYERS_PER_GAME);
                                }
                                else
                                        l1(OUTPUT_TYPE_INFO, "CREATE room cap %d ignored (minimum 2)", mp);
                                *ptr = '\0';
                        }
                        if (strlen(args) > 10)
                                args[10] = '\0';
                        if (!is_nick_ok(args)) {
                                send_line_log(fd, wn_nick_invalid, msg_orig);
                        } else if (!nick_available(args)) {
                                send_line_log(fd, wn_nick_in_use, msg_orig);
                        } else if (already_in_game(fd)) {
                                send_line_log(fd, wn_already_in_game, msg_orig);
                        } else if (games_open == 16) {  // FB client can display 16 max
                                send_line_log(fd, wn_max_open_games, msg_orig);
                        } else {
                                create_game(fd, strdup(args), max_players);
                                send_ok(fd, msg_orig);
                        }
                }
        } else if (streq(current_command, "JOIN")) {
                if (!args || !(ptr = strchr(args, ' '))) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        struct game * g;
                        char* joinnick = ptr + 1;
                        *ptr = '\0';
                        /* A client whose own name ended in a space sent
                         * "JOIN Huy  bot1-med" for its bots: skip the extra
                         * spaces rather than reading " bot1-med" as the nick.
                         * The strchr below used to search from ptr, the '\0'
                         * just written, so it never cut anything. */
                        while (*joinnick == ' ')
                                joinnick++;
                        if ((ptr2 = strchr(joinnick, ' ')))
                                *ptr2 = '\0';
                        if (strlen(joinnick) > 10)
                                joinnick[10] = '\0';
                        if (!is_nick_ok(joinnick)) {
                                send_line_log(fd, wn_nick_invalid, msg_orig);
                        } else if (!nick_available(joinnick)) {
                                send_line_log(fd, wn_nick_in_use, msg_orig);
                        } else if (already_in_game(fd)) {
                                send_line_log(fd, wn_already_in_game, msg_orig);
                        } else if (!(g = find_game_by_nick(args))) {
                                send_line_log(fd, wn_no_such_game, msg_orig);
                        } else {
                                if (add_player(g, fd, strdup(joinnick))) {
                                        /* Update the GLOBAL nick[fd] table so TALK uses the in-game
                                         * nick. The local was named `nick`, which shadowed the
                                         * global char* nick[256] table — so nick[fd] indexed the
                                         * local join-string (a char), not the table. Renamed to
                                         * joinnick so nick[fd] resolves to the global table. */
                                        if (nick[fd] != NULL)
                                                free(nick[fd]);
                                        nick[fd] = strdup(joinnick);
                                        send_ok(fd, msg_orig);
                                } else
                                        send_line_log(fd, wn_game_full, msg_orig);
                        }
                }
        } else if (streq(current_command, "KICK")) {
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        if ((ptr = strchr(args, ' ')))
                                *ptr = '\0';
                        if (strlen(args) > 10)
                                args[10] = '\0';
                        if (!already_in_game(fd)) {
                                send_line_log(fd, wn_not_in_game, msg_orig);
                        } else {
                                struct game * g = find_game_by_fd(fd);
                                if (g->players_conn[0] != fd) {
                                        send_line_log(fd, wn_not_creator, msg_orig);
                                } else {
                                        kick_player(fd, g, args);
                                }
                        }
                }
        } else if (streq(current_command, "PART")) {
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        player_part_game(fd);
                        remove_prio(fd);  /* return fd to lobby mode; prevents 5-sec prio gracetime and duplicate add_prio on rejoin */
                        send_ok(fd, msg_orig);
                }
        } else if (streq(current_command, "REPORT")) {
                /* Player-abuse report: "REPORT <nick> <reason>". Appended to a
                 * flat file for the operator to read, exactly like the
                 * joiners.log written on NICK above -- this server has no
                 * moderation tooling and inventing one here would be a much
                 * larger feature than the report path itself.
                 *
                 * Deliberately never acted on automatically. A nick is not an
                 * identity here (no accounts, chosen fresh every connect), so
                 * auto-kicking on report would hand every player a way to
                 * remove anyone they liked. The client-side block list is what
                 * gives the reporter immediate relief; this is the channel for
                 * an operator to see a pattern and act out of band. */
                if (rate_limited(fd, RL_REPORT, (char*)"REPORT ...")) {
                        /* answered */
                } else if (!args || !(ptr = strchr(args, ' '))) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        char* reported = args;
                        *ptr = '\0';
                        char* reason = ptr + 1;
                        if (!*reported || !*reason) {
                                send_line_log(fd, wn_missing_arguments, msg_orig);
                        } else {
                                FILE* rf = fopen(report_file_path(), "a");
                                if (rf) {
                                        time_t now = time(NULL);
                                        struct tm* tm_info = gmtime(&now);
                                        char tbuf[32];
                                        strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S UTC", tm_info);
                                        char safe_reporter[64];
                                        char safe_reported[64];
                                        char safe_reason[256];
                                        /* The reporter's own nick is chosen via NICK, so it is
                                         * no more trustworthy than the reported one. */
                                        sanitize_report_field(nick[fd] ? nick[fd] : "?",
                                                              safe_reporter, sizeof(safe_reporter));
                                        sanitize_report_field(reported, safe_reported, sizeof(safe_reported));
                                        sanitize_report_field(reason, safe_reason, sizeof(safe_reason));
                                        fprintf(rf, "%s  reporter=%-12s reporter_ip=%-15s reported=%-12s reason=%.200s\n",
                                                tbuf,
                                                safe_reporter,
                                                IP[fd] ? IP[fd] : "unknown",
                                                safe_reported, safe_reason);
                                        fclose(rf);
                                        l2(OUTPUT_TYPE_INFO, "player report: '%s' reported '%s'",
                                           nick[fd] ? nick[fd] : "?", safe_reported);
                                        /* OK means "we recorded it", not "we
                                         * acted on it" -- the client's wording
                                         * says so too. */
                                        send_ok(fd, msg_orig);
                                } else {
                                        /* Telling the player their report was
                                         * filed when it went nowhere is worse
                                         * than having no report feature at
                                         * all, so this failure is loud on both
                                         * ends rather than swallowed. */
                                        l2(OUTPUT_TYPE_ERROR,
                                           "could not write report file %s: %s",
                                           report_file_path(), strerror(errno));
                                        send_line_log(fd, wn_report_failed, msg_orig);
                                }
                        }
                }
        } else if (streq(current_command, "LIST")) {
                send_line_log(fd, list_games_str, msg_orig);
        } else if (streq(current_command, "WEEKLY")) {
                weekly_command(fd, msg_orig);
        } else if (streq(current_command, "PLAYERSTATS")) {
                playerstats_command(fd, args, msg_orig);
        } else if (streq(current_command, "SPGAME")) {
                if (!rate_limited(fd, RL_HISCORE, msg_orig))
                        spgame_command(fd, args, msg_orig);
        } else if (streq(current_command, "HISCORE")) {
                if (!rate_limited(fd, RL_HISCORE, msg_orig))
                        hiscore_command(fd, args, msg_orig);
        } else if (streq(current_command, "HISCORES")) {
                hiscores_command(fd, args, msg_orig);
        } else if (streq(current_command, "DELETEACCOUNT")) {
                deleteaccount_command(fd, msg_orig);
        } else if (streq(current_command, "SETPIN")) {
                /* Logged without its arguments: debug output never shows a PIN. */
                if (!rate_limited(fd, RL_PIN, (char*)"SETPIN ..."))
                        setpin_command(fd, args, (char*)"SETPIN ...");
        } else if (streq(current_command, "LINKPIN")) {
                if (!rate_limited(fd, RL_PIN, (char*)"LINKPIN ..."))
                        linkpin_command(fd, args, (char*)"LINKPIN ...");
        } else if (streq(current_command, "STATUS")) {  // 1.0 command
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        status(fd, msg_orig);
                }
        } else if (streq(current_command, "STATUSGEO")) {
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        status_geo(fd, msg_orig);
                }
        } else if (streq(current_command, "PROTOCOL_LEVEL")) {
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        protocol_level(fd, msg_orig);
                }
        } else if (streq(current_command, "TALK")) {
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else {
                        talk(fd, args);
                }
        } else if (streq(current_command, "START")) {
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        start_game(fd);
                }
        } else if (streq(current_command, "CLOSE")) {
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        close_game(fd);
                }
        } else if (streq(current_command, "SETOPTIONS")) {
                if (!args) {
                        send_line_log(fd, wn_missing_arguments, msg_orig);
                } else if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        setoptions(fd, args);
                }
        } else if (streq(current_command, "LEADER_CHECK_GAME_START")) {
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        leader_check_game_start(fd);
                }
        } else if (streq(current_command, "OK_GAME_START")) {
                if (!already_in_game(fd)) {
                        send_line_log(fd, wn_not_in_game, msg_orig);
                } else {
                        ok_start_game(fd);
                }
        } else if (streq(current_command, "ADMIN_REREAD")) {
                if (!admin_authorized[fd]) {
                        send_line_log(fd, wn_denied, msg_orig);
                } else {
                        reread();
                        send_ok(fd, "ADMIN_REREAD");
                }
        } else {
                send_line_log(fd, wn_unknown_command, msg);
        }

        free(msg_orig);
        current_command = NULL;

        return 0;
}


ssize_t get_reset_amount_transmitted(void)
{
        ssize_t ret = amount_transmitted;
        amount_transmitted = 0;
        return ret;
}

static void conn_to_terminate_helper(gpointer data, gpointer user_data)
{
        (void)user_data;
        conn_terminated(GPOINTER_TO_INT(data), "system error on send (probably peer shutdown or try again)");
}

/* Seat holding this exact nick, or -1. Unlike find_game_by_nick_aux (which
 * only ever checks slot 0, the room's creator), this scans every seat --
 * report_round_result() below needs to resolve an arbitrary winner claim to
 * a seat, not just ask whether the creator holds a name. */
static int find_player_slot_by_nick(const struct game* g, const char* nick)
{
        int i;
        for (i = 0; i < g->players_number; i++)
                if (streq(g->players_nick[i], nick))
                        return i;
        return -1;
}

/* "Server: <text>" pushed to every connection sitting in the lobby right
 * now (open_players) -- the same scope talk()'s own server-wide branch uses
 * when its sender isn't seated in a game. Reuses ok_talk purely so this
 * renders identically to a real chat line on every client; "Server" is not
 * a nick anyone can hold (is_nick_ok forbids the ':' TALK's own parser
 * would need to see here, but nothing stops a player literally naming
 * themselves "Server" -- same ambiguity join/leave system messages already
 * carry under a real nick, not a new one this introduces). */
static void broadcast_serverwide(const char* text)
{
        char buf[1000];
        snprintf(buf, sizeof(buf), ok_talk, "Server", text);
        g_list_foreach(open_players, talk_serverwide_aux, buf);
}

/* Up to 5 players with at least one win this match, most wins first, as
 * "nick (n), nick (n)". Ties break by room-slot order (join order) rather
 * than needing a stable sort -- deterministic without extra bookkeeping.
 * Win-count, not bubbles popped or any other per-round tally, is this
 * server's only notion of "score": it already tracks it (players_wins[]
 * below) from the 'F' opcode it was sniffing anyway, where popped-bubble
 * counts exist only in the client-to-client 'S' stats opcode this server
 * has never parsed and still doesn't. */
static void top_scorers_line(const struct game* g, char* out, size_t outsz)
{
        int order[MAX_PLAYERS_PER_GAME];
        int i, j, n = g->players_number;
        int shown = 0;
        for (i = 0; i < n; i++) order[i] = i;
        for (i = 0; i < n - 1; i++)
                for (j = i + 1; j < n; j++)
                        if (g->players_wins[order[j]] > g->players_wins[order[i]]) {
                                int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
                        }
        out[0] = '\0';
        for (i = 0; i < n && shown < 5; i++) {
                char entry[80];
                if (g->players_wins[order[i]] <= 0)
                        break;  /* sorted descending -- the rest are 0 too */
                snprintf(entry, sizeof(entry), "%s%s (%d)", shown > 0 ? ", " : "",
                         g->players_nick[order[i]], g->players_wins[order[i]]);
                strconcat(out, entry, outsz);
                shown++;
        }
}

/* Announces one round's outcome to the lobby: who won (or that it was a
 * draw), their new win-count, the team and its roster on a team win, and
 * the match's top scorers so far. Called once per round from the same 'F'
 * sniff that already fires the Discord alert (process_msg_prio_ below),
 * under the same g->result_posted guard -- this never doubles up with it,
 * it just also happens to fire from the same trigger. winner_nick carries
 * the same trust posture discordalert.h documents for that field: it is
 * exactly what the reporting client's payload said, checked here only
 * against the room's actual roster (find_player_slot_by_nick), never
 * against is_nick_ok. A claim that matches no seated player still gets
 * announced -- just without a win-count or team, since there is nothing
 * real to attach one to.
 *
 * Returns the reporting winner's new win count (post-increment), or 0 for
 * a draw or an unrecognized claim -- process_msg_prio_ below uses this to
 * decide whether the round it just posted also ends the whole match,
 * without re-deriving the same wslot lookup a second time. */
static int report_round_result(struct game* g, const char* winner_nick)
{
        char headline[256];
        char scorers[256];
        int wslot = winner_nick ? find_player_slot_by_nick(g, winner_nick) : -1;

        if (wslot >= 0)
                g->players_wins[wslot]++;

        if (!winner_nick) {
                snprintf(headline, sizeof(headline), "Round over: a draw.");
        } else {
                int wteam = (wslot >= 0) ? g->players_team[wslot] : 0;
                if (g->team_count > 0 && wteam > 0) {
                        /* Name every player who shares the winner's team, not just
                         * the reporting client -- "the team" means all of them.
                         * Only slots 0-4 ever carry a team number (parse_teams()),
                         * so a >5-player room's remaining seats are left out of the
                         * roster the same way they are left out of team assignment
                         * itself. */
                        char teammates[256] = "";
                        int i, first = 1;
                        for (i = 0; i < g->players_number && i < 5; i++) {
                                if (g->players_team[i] != wteam) continue;
                                if (!first) strconcat(teammates, ", ", sizeof(teammates));
                                strconcat(teammates, g->players_nick[i], sizeof(teammates));
                                first = 0;
                        }
                        snprintf(headline, sizeof(headline),
                                 "Round over: Team %d wins (%s)!", wteam, teammates);
                } else if (wslot >= 0) {
                        snprintf(headline, sizeof(headline),
                                 "Round over: %s wins! (win #%d this match)",
                                 winner_nick, g->players_wins[wslot]);
                } else {
                        snprintf(headline, sizeof(headline), "Round over: %s wins!", winner_nick);
                }
        }

        broadcast_serverwide(headline);

        top_scorers_line(g, scorers, sizeof(scorers));
        if (scorers[0]) {
                char line[300];
                snprintf(line, sizeof(line), "Top scorers: %s", scorers);
                broadcast_serverwide(line);
        }

        return (wslot >= 0) ? g->players_wins[wslot] : 0;
}

/* Fires the deferred Discord RESULT (and, if applicable, MATCH) event for
 * `g`'s currently-pending round, once either every currently-seated player
 * has reported an 'S' for it or PENDING_STATS_TIMEOUT_SECS has elapsed
 * since the round's 'F' -- whichever comes first. A no-op when nothing is
 * pending. Called from two places: the 'S' sniff in process_msg_prio_, the
 * instant the last expected report arrives (the common case -- usually well
 * under a second after 'F'), and game_tick() every server loop iteration,
 * to catch a report that never arrives (a player who disconnects
 * mid-report, or an older client that never sends 'S' at all).
 *
 * Reads live g-> state (players_number, players_nick[], ...) rather than a
 * snapshot taken at 'F' time. That is safe because nothing is allowed to
 * change the roster or start the next round under a pending post: a player
 * leaving (player_part_game_) and the next round's first 'n' both flush it
 * first, with now = INT64_MAX. Before that, leaving inside the wait dodged
 * the weekly loss, the last player leaving freed the room with its post
 * never sent, and a quick 'n' let round two's shots be wiped by round one's
 * late reset. */
/* Adds this round to the weekly rankings (weeklystats.c). Runs at the same
 * deferred moment as the Discord RESULT post, so every seat's popped count
 * that is going to arrive has arrived. Bots are skipped entirely; humans
 * count whether or not bots were in the round.
 *
 * Only seats whose connection signed in to an account (AUTH) are recorded,
 * under that account; weeklystats.c drops the rest.
 *
 * Wins and losses only when the winner claim names a seated player: that
 * player -- or, in a team game, everyone on their team -- gets a win and
 * every other seated human a loss. A draw, or a claim naming nobody here,
 * records neither, since there is no one real to credit. Popped is the
 * clamped 'S' figure, for every human seat that reported one. */
static void record_weekly_round(struct game* g)
{
        int i;
        int wslot = g->pending_winner[0] ? find_player_slot_by_nick(g, g->pending_winner) : -1;
        int wteam = (wslot >= 0 && g->team_count > 0) ? g->players_team[wslot] : 0;

        for (i = 0; i < g->players_number; i++) {
                const char* n = g->players_nick[i];
                const char* id = account_id(g->players_conn[i]);
                if (is_bot[g->players_conn[i]])
                        continue;
                if (wslot >= 0) {
                        int won = (i == wslot) || (wteam > 0 && g->players_team[i] == wteam);
                        if (won)
                                weekly_record_win(id, n);
                        else
                                weekly_record_loss(id, n);
                }
                if (g->players_popped_reported[i])
                        weekly_record_popped(id, n, g->players_popped[i]);
        }
        weekly_save();
}

static void maybe_fire_pending_result(struct game* g, int64_t now)
{
        int all_reported, i;
        char roster[512], win_counts[256], platforms[128], inputs[128];
        char countries[256], popped_csv[256], winner_name[sizeof(g->pending_winner) + 8];

        if (!g->stats_pending) return;

        all_reported = 1;
        for (i = 0; i < g->players_number; i++) {
                if (!g->players_popped_reported[i]) { all_reported = 0; break; }
        }
        if (!all_reported && now < g->stats_deadline) return;

        record_weekly_round(g);

        build_roster_csv(g, roster, sizeof(roster));
        /* The winner claim gets the same tag when it names a seated player;
         * a claim naming nobody here is posted exactly as it came. */
        {
                int wslot = g->pending_winner[0] ? find_player_slot_by_nick(g, g->pending_winner) : -1;
                if (wslot >= 0)
                        discord_name(g->players_conn[wslot], g->pending_winner,
                                     winner_name, sizeof(winner_name));
                else
                        snprintf(winner_name, sizeof(winner_name), "%s", g->pending_winner);
        }
        build_wins_csv(g, win_counts, sizeof(win_counts));
        build_tags_csv(g, platform_tag, platforms, sizeof(platforms));
        build_tags_csv(g, input_tag, inputs, sizeof(inputs));
        build_country_csv(g, countries, sizeof(countries));
        build_popped_csv(g, popped_csv, sizeof(popped_csv));

        discordalert_fire_result_event(g->game_id, g->round_number, roster, win_counts,
                                        g->victories_limit,
                                        winner_name[0] ? winner_name : NULL,
                                        g->game_mode, platforms, inputs, countries, popped_csv,
                                        g->pending_duration_secs);
        if (g->pending_match_fire)
                discordalert_fire_match_event(g->game_id, winner_name,
                                               g->pending_match_wins, g->game_mode);

        g->stats_pending = 0;
        g->stats_deadline = 0;
        g->pending_match_fire = 0;
        g->pending_winner[0] = '\0';
        g->pending_duration_secs = 0;
        for (i = 0; i < MAX_PLAYERS_PER_GAME; i++) {
                g->players_fire_count[i] = 0;
                g->players_popped[i] = 0;
                g->players_popped_reported[i] = 0;
                g->players_popped_flagged[i] = 0;
        }
}

/* Called once per server loop iteration (connections_manager(), net.c),
 * unconditionally, the same way tournament_tick() already is -- see
 * games_have_pending_stats() below for how the loop is also made to wake
 * up often enough (every ~200ms rather than up to 30s) while any of this
 * has work to do. */
void game_tick(int64_t now)
{
        GList* item;
        weekly_tick(time(NULL));
        for (item = games; item; item = item->next) {
                struct game* g = item->data;
                if (g->stats_pending)
                        maybe_fire_pending_result(g, now);
        }
}

/* Cheap scan mirroring tournament_has_running()'s own role: lets
 * connections_manager() (net.c) drop its select() timeout to 200ms while
 * any room has a Discord post waiting on stragglers, the same way it
 * already does for a running tournament -- otherwise an idle server's
 * default 30s timeout would make PENDING_STATS_TIMEOUT_SECS meaningless. */
int games_have_pending_stats(void)
{
        GList* item;
        for (item = games; item; item = item->next) {
                if (((struct game*)item->data)->stats_pending)
                        return 1;
        }
        return 0;
}

void process_msg_prio_(int fd, char* msg, ssize_t len, struct game* g)
{
        GList * conn_to_terminate = NULL;
        if (!g)
                g = find_game_by_fd(fd);
        if (g) {
                if (g->tournament_id && len >= 2 && msg[1] == 'n') return;
                int i;
                /* Hoisted out of the stamping block below so the 'f'/'S' sniffs
                   further down can also use it -- a negative slot (the departure
                   relay's synthesized message, see the comment below) simply
                   leaves those sniffs as no-ops, the same way it already leaves
                   the stamp itself alone. */
                int sender_slot = find_player_slot(g, fd);

                /* Stamp the sender byte with the seat this server assigned, so a
                   client cannot claim to be another player. Peers read msg[0] as
                   the originating seat and act on it, and everything below this
                   point relays msg verbatim.

                   A negative slot means the sender no longer holds one: the
                   departure relay announces a player the caller has already
                   removed from the game, and supplies the correct id itself.
                   Leave that message alone. */
                if (sender_slot >= 0 && len > 0)
                        msg[0] = g->players_id[sender_slot];

                /* Sniff round-end ('F') and ready-for-next-round ('n') for the
                 * Discord match-result alert. Read-only with respect to
                 * everything below -- it never changes what gets relayed, only
                 * whether a datagram also goes to discord-relay.
                 *
                 * 'F' means round over: bare "F" is a draw, "F<nick>" is a win
                 * claim (src/bubblegame_state.cpp). Multiple clients can send
                 * their own 'F' for the same round -- the client's own
                 * CommitRoundWin ignores every one after the first, and
                 * result_posted is this function's equivalent, cleared on the
                 * next round's 'n' rather than reset by any explicit
                 * round-boundary signal, since there isn't one on the wire.
                 *
                 * The winner name is exactly what the reporting client's
                 * payload said and is NOT checked against is_nick_ok -- a
                 * modified client could claim a win it did not earn, or embed
                 * something adversarial. Stripping '|' below only protects
                 * this datagram's own field boundaries; discord-relay applies
                 * its usual markdown/mention escaping on top of that, same
                 * distrust as the join alert's nick and servername fields.
                 *
                 * round_number counts every posted result for this room,
                 * 1-based, purely for labelling the Discord alert -- it has
                 * no gameplay meaning and is never reset mid-match, unlike
                 * result_posted. victories_limit (from the room's last
                 * SETOPTIONS, see parse_victories_limit() above) lets this
                 * also detect the match's own end -- report_round_result()'s
                 * return value is the reporting winner's new win count, and
                 * reaching the limit fires a second, separate alert for the
                 * champion, into the same per-room Discord thread as every
                 * round before it. A draw or an unrecognized winner claim
                 * returns 0 and can never trip this, same as an unlimited
                 * (0) victories_limit never can either.
                 *
                 * report_round_result() runs first now (it didn't always --
                 * see its git history) so that the roster/wins pair handed
                 * to discordalert_fire_result_event() reflects *this*
                 * round's win, not the previous one's: the relay's win-count
                 * chart would otherwise always be one round stale.
                 *
                 * The Discord datagram itself is no longer fired right here --
                 * see maybe_fire_pending_result() above. Everything else in
                 * this block (round_number, report_round_result()'s own
                 * instant lobby broadcast, result_posted) stays exactly as
                 * synchronous as before; only arming the pending state and
                 * possibly firing it (if every seat's 'S' already happened to
                 * be in by now) happens here instead of an immediate post. */
                if (!g->tournament_id && len >= 3 && msg[1] == 'F' && !g->result_posted) {
                        char winner[32] = "";
                        size_t wlen = (size_t)len - 3;  /* id + 'F' + '\n' */
                        if (wlen > 0 && wlen < sizeof(winner)) {
                                size_t j, w = 0;
                                for (j = 0; j < wlen; j++)
                                        winner[w++] = (msg[2 + j] == '|') ? ' ' : msg[2 + j];
                                winner[w] = '\0';
                        }
                        g->round_number++;
                        {
                                int wins = report_round_result(g, winner[0] ? winner : NULL);
                                int64_t now = g_get_monotonic_time();
                                snprintf(g->pending_winner, sizeof(g->pending_winner), "%s", winner);
                                g->pending_match_fire = (winner[0] && g->victories_limit > 0 &&
                                                          wins >= g->victories_limit) ? 1 : 0;
                                g->pending_match_wins = wins;
                                g->pending_duration_secs = g->round_started_us > 0
                                        ? (int)((g_get_monotonic_time() - g->round_started_us) / G_USEC_PER_SEC)
                                        : 0;
                                g->stats_pending = 1;
                                g->stats_deadline = now + pending_stats_timeout_us();
                                maybe_fire_pending_result(g, now);
                        }
                        g->result_posted = 1;
                } else if (!g->tournament_id && len >= 2 && msg[1] == 'n') {
                        /* Only the first 'n' after an 'F' starts the next
                         * round's clock -- the rest are the other seats'
                         * auto-replies to it. */
                        if (g->result_posted) {
                                /* Round one's post goes out before round two's
                                 * first shot is tallied, or its reset would
                                 * wipe that shot. */
                                if (g->stats_pending)
                                        maybe_fire_pending_result(g, INT64_MAX);
                                g->round_started_us = g_get_monotonic_time();
                        }
                        g->result_posted = 0;
                } else if (len >= 4 && msg[1] == 'i' && is_input_tag_ok(msg[2])) {
                        /* Which device this player is currently shooting with,
                         * announced by their own client on the round's first
                         * shot and again whenever they switch mid-round (see
                         * BubbleGame::ReportRoundInput, src/bubblegame_shooter.cpp).
                         *
                         * Sniffed here for the same reason 'F' is, and with the
                         * same read-only relationship to the relay loop below:
                         * every peer still receives this message verbatim and
                         * renders the badge from it directly, so the server's
                         * copy exists purely so the round-result datagram can
                         * carry a column the clients already have. Ungated on
                         * tournament_id -- no Discord alert fires for those, but
                         * the in-game badge should still work in one, and that
                         * comes from the relay rather than from here.
                         *
                         * Per-fd rather than per-seat (the way players_wins[] is)
                         * because it describes the person, not the seat: it
                         * outlives a room and needs no shifting when someone
                         * leaves mid-match. */
                        input_tag[fd] = msg[2];
                } else if (!g->tournament_id && len >= 2 && msg[1] == 'f' && sender_slot >= 0) {
                        /* Not a new opcode -- 'f' is the existing, high-frequency
                         * per-shot fire message (f{angle}:{color},
                         * src/bubblegame_net.cpp), sent once per real shot. This
                         * just tallies it per seat for the round, independent of
                         * anything the client later claims in its own 'S' --
                         * build_popped_csv()'s comment explains why that needs to
                         * be something the server observed itself. Reset when the
                         * round's deferred Discord post fires
                         * (maybe_fire_pending_result()), not on 'n' -- see the
                         * comment on players_fire_count[] in struct game. */
                        g->players_fire_count[sender_slot]++;
                } else if (!g->tournament_id && len >= 4 && msg[1] == 'S' && sender_slot >= 0) {
                        /* Round stats from this seat: S{fired}:{popped}:{sent}:
                         * {recv}:{kills}:{blocked} (src/bubblegame_net.cpp). Only
                         * 'popped' (the 2nd field) is used here -- see
                         * build_popped_csv()'s comment for the trust posture and
                         * the clamp below. Bounds-copied into a small stack buffer
                         * first rather than sscanf'd straight out of msg, mirroring
                         * the 'F' arm's own manual wlen-bounded walk above, since
                         * msg is a raw socket buffer with no guarantee of being
                         * null-terminated at exactly this payload's end. */
                        char payload[64];
                        size_t plen = (size_t)len - 3;  /* id + 'S' + '\n' */
                        int popped = 0, cap;
                        if (plen >= sizeof(payload)) plen = sizeof(payload) - 1;
                        memcpy(payload, msg + 2, plen);
                        payload[plen] = '\0';
                        sscanf(payload, "%*d:%d", &popped);
                        if (popped < 0) popped = 0;
                        cap = g->players_fire_count[sender_slot] * MAX_POPS_PER_SHOT + POP_CEILING_GRACE;
                        g->players_popped_flagged[sender_slot] = (popped > cap) ? 1 : 0;
                        g->players_popped[sender_slot] = (popped > cap) ? cap : popped;
                        g->players_popped_reported[sender_slot] = 1;
                        maybe_fire_pending_result(g, g_get_monotonic_time());
                }

                for (i = 0; i < g->players_number; i++) {
                        // Pings are for the server only. Don't broadcast them to save bandwidth.
                        if (len == 3 && msg[1] == 'p') {
                                // nada

                        // Emitter wants to receive synchro message as well
                        } else if (g->players_conn[i] == fd && len > 2 && msg[1] == '!') {
                                char synchro4self[] = "?!\n";
                                ssize_t retval;
                                int dest = g->players_conn[i];
                                synchro4self[0] = g->players_id[i];
                                l1(OUTPUT_TYPE_DEBUG, "[%d] sending self synchro", dest);
                                // net_queue_send() (BUG-007) on both branches now -- ws_send()
                                // already routes through it internally. A short/blocked send is
                                // no longer possible here: it's either queued (reported as if
                                // fully sent, same contract send() itself gave this caller) or a
                                // hard -1. The dead-code "short send" branch below is left in
                                // place rather than removed, in case that contract ever changes.
                                if (ws_is_websocket(dest))
                                        retval = (ws_send(dest, synchro4self, sizeof(synchro4self) - 1) < 0) ? -1 : (ssize_t)(sizeof(synchro4self) - 1);
                                else
                                        retval = net_queue_send(dest, synchro4self, sizeof(synchro4self) - 1);
                                if (retval != (ssize_t)(sizeof(synchro4self) - 1)) {
                                        if (retval != -1) {
                                                l4(OUTPUT_TYPE_INFO, "[%d] short send of %zd instead of %zd bytes from %d - destination is not reading data "
                                                                     "(illegal FB client) or our upload bandwidth is saturated - sorry, cannot continue serving "
                                                                     "this client in this situation, closing connection",
                                                                     dest, retval, sizeof(synchro4self) - 1, fd);
                                        }
                                        conn_to_terminate = g_list_append(conn_to_terminate, GINT_TO_POINTER(dest));
                                }

                        } else if (g->players_conn[i] != fd) {
                                ssize_t retval;
                                int dest = g->players_conn[i];
                                l3(OUTPUT_TYPE_DEBUG, "[%d] sending %zd bytes to %d", fd, len, dest);
                                if (ws_is_websocket(dest))
                                        retval = (ws_send(dest, msg, (int)len) < 0) ? -1 : len;
                                else
                                        retval = net_queue_send(dest, msg, (size_t)len);
                                if (retval != len) {
                                        if (retval != -1) {
                                                l4(OUTPUT_TYPE_INFO, "[%d] short send of %zd instead of %zd bytes from %d - destination is not reading data "
                                                                     "(illegal FB client) or our upload bandwidth is saturated - sorry, cannot continue serving "
                                                                     "this client in this situation, closing connection",
                                                                     dest, retval, len, fd);
                                        }
                                        conn_to_terminate = g_list_append(conn_to_terminate, GINT_TO_POINTER(dest));
                                }
                        }
                }
                if (conn_to_terminate) {
                        g_list_foreach(conn_to_terminate, conn_to_terminate_helper, NULL);
                        g_list_free(conn_to_terminate);
                }
        } else {
                /* A connection can sit in priority mode with no game behind it:
                   being kicked from a playing room, or the room closing after
                   the round started, both leave the fd live while its game is
                   gone. Its next binary line used to land here and take the
                   whole server -- every other room included -- down with it.
                   Close just this connection instead. */
                l1(OUTPUT_TYPE_ERROR, "[%d] priority message with no game behind it; closing this connection", fd);
                conn_terminated(fd, "in-game message from a connection that is no longer in a game");
        }
}

void process_msg_prio(int fd, char* msg, ssize_t len)
{
        process_msg_prio_(fd, msg, len, NULL);
}

void game_flush_pending_for(int fd)
{
        struct game* g = find_game_by_fd(fd);
        if (g && g->stats_pending)
                maybe_fire_pending_result(g, INT64_MAX);
}

void player_part_game(int fd)
{
        player_part_game_(fd, NULL);
}

void player_part_game_(int fd, char* reason)
{
        /* A detected disconnect has already cleared nick[fd]; never turn its
         * reserved-room teardown into the ordinary departure-win path. */
        if (tournament_active(fd)) {
                if (!nick[fd]) tournament_disconnect(fd);
                else tournament_withdraw(fd);
        }
        struct game * g = find_game_by_fd(fd);
        if (g) {
                char * save_nick;
                int j;
                int i;
                /* A round result still waiting on stragglers goes out now,
                 * with the leaver still seated: they take their weekly loss
                 * and appear in the post, and the last player out cannot free
                 * the room with it unsent. */
                if (g->stats_pending)
                        maybe_fire_pending_result(g, INT64_MAX);
                i = find_player_number(g, fd);
                int was_playing = (g->status == GAME_STATUS_PLAYING);
                int leaving_player_index = i;
                int save_id = g->players_id[i];

                // remove parting player from game
                save_nick = g->players_nick[i];
                for (j = i; j < g->players_number - 1; j++) {
                        g->players_conn[j] = g->players_conn[j + 1];
                        g->players_nick[j] = g->players_nick[j + 1];
                        g->players_started[j] = g->players_started[j + 1];
                        g->players_id[j] = g->players_id[j + 1];
                        g->players_wins[j] = g->players_wins[j + 1];
                        g->players_team[j] = g->players_team[j + 1];
                        g->players_fire_count[j] = g->players_fire_count[j + 1];
                        g->players_popped[j] = g->players_popped[j + 1];
                        g->players_popped_reported[j] = g->players_popped_reported[j + 1];
                        g->players_popped_flagged[j] = g->players_popped_flagged[j + 1];
                }
                g->players_number--;

                // completely remove game if empty
                if (g->players_number == 0) {
                        // Record win for the last remaining player (if game was in progress)
                        if (was_playing && g->players_number == 0 && leaving_player_index >= 0) {
                                // This was the last player - they win by default (others already left)
                                stats_record_win(save_nick);
                                l1(OUTPUT_TYPE_INFO, "Game ended: %s wins (last player remaining)", save_nick);
                        }

                        games = g_list_remove(games, g);
                        free(g);
                        calculate_list_games();
                        if (was_playing)
                                l2(OUTPUT_TYPE_INFO, "running games decrements to: %d (%d players)", games_running, players_in_game);

                } else {
                        if (was_playing) {
                                // inform other players, playing state
                                char leave_player_prio_msg[] = "?l\n";
                                leave_player_prio_msg[0] = save_id;
                                process_msg_prio_(fd, leave_player_prio_msg, strlen(leave_player_prio_msg), g);

                                // Record loss for the leaving player (they left during gameplay)
                                stats_record_loss(save_nick);
                                l1(OUTPUT_TYPE_INFO, "Player %s left during game - recorded as loss", save_nick);

                                // The relay above can fail to send (ordinary EPIPE when several
                                // clients drop at once), which appends the destination to
                                // conn_to_terminate and runs conn_terminated -> player_part_game_
                                // re-entrantly on this same game. That nested call can take the
                                // players_number == 0 branch and free g, so g may be dangling
                                // here. Re-validate against the games list before reading it; if
                                // it is gone, the nested call already recorded the last player's
                                // win and there is nothing left for this frame to do.
                                if (game_is_live(g) && g->players_number == 1) {
                                        char* winner_nick = g->players_nick[0];
                                        stats_record_win(winner_nick);
                                        l1(OUTPUT_TYPE_INFO, "Game ended: %s wins (last player remaining)", winner_nick);
                                }
                        } else if (leaving_player_index == 0) {
                                // Creator/leader left before the round started. The creator is
                                // the only client wired up to be authoritative for level
                                // generation (SyncNetworkLevel's b|/N/T sync); silently
                                // promoting players_nick[1] to slot 0 would make some other
                                // client (often a bot with no leader logic at all) the new
                                // "creator" with no way to actually host. Close the whole room
                                // instead, so the remaining players return to the lobby rather
                                // than being stuck in a room with a leader who can't lead.
                                char room_closed_msg[1000];
                                snprintf(room_closed_msg, sizeof(room_closed_msg), "ROOM_CLOSED: %s", save_nick);
                                for (j = 0; j < g->players_number; j++) {
                                        send_line_log_push(g->players_conn[j], room_closed_msg);
                                        open_players = g_list_append(open_players, GINT_TO_POINTER(g->players_conn[j]));
                                        /* Each seat owns its own strdup'd nick (create_game and
                                         * the join path both hand one over). Freeing the game
                                         * without these leaked one allocation per surviving
                                         * player on every creator-led room closure (audit
                                         * finding BUG-008). The departing player's nick is
                                         * save_nick, freed below — do not free it twice. */
                                        free(g->players_nick[j]);
                                        g->players_nick[j] = NULL;
                                }
                                games = g_list_remove(games, g);
                                free(g);
                                g = NULL;
                        } else {
                                char parted_msg[1000];
                                // inform other players, non-playing state
                                snprintf(parted_msg, sizeof(parted_msg), reason ? reason : ok_player_parted, save_nick);
                                for (j = 0; j < g->players_number; j++)
                                        send_line_log_push(g->players_conn[j], parted_msg);
                        }
                        calculate_list_games();
                }
                free(save_nick);

                open_players = g_list_append(open_players, GINT_TO_POINTER(fd));
                calculate_list_games();  // recalculate now that player is back in open_players
        }
}


int game_has_room(int fd) { return already_in_game(fd); }

int game_tournament_start(int tid, int mid, int round, int a, int fd_a, int b, int fd_b, const char *options) {
        if (already_in_game(fd_a) || already_in_game(fd_b) || !nick[fd_a] || !nick[fd_b]) return 0;
        create_game(fd_a, strdup(nick[fd_a]), 2);
        struct game *g = find_game_by_fd(fd_a);
        g->tournament_id = tid; g->tournament_match = mid; g->tournament_round = round;
        /* Seat directly: JOINED assumes the client's room already exists. */
        g->players_conn[1] = fd_b; g->players_id[1] = 'B';
        g->players_nick[1] = strdup(nick[fd_b]); g->players_number = 2;
        g->next_player_id = 'C';
        open_players = g_list_remove(open_players, GINT_TO_POINTER(fd_b));
        g->status = GAME_STATUS_CLOSED;
        char line[256];
        snprintf(line, sizeof(line), "TOUR_ASSIGN: %d %d %d %d %s %d %s", tid, mid, round, a, nick[fd_a], b, nick[fd_b]);
        send_line_log_push_binary(fd_a, line, line);
        send_line_log_push_binary(fd_b, line, line);
        /* Apply the organizer's ruleset (TOUR CREATE's options blob, stored
         * verbatim on the tournament) to this match's freshly created room,
         * exactly as setoptions() above does for a live room's own
         * SETOPTIONS -- same game_mode/team bookkeeping, same OPTIONS push
         * to both seats, sent before real_start_game() so each side's own
         * pendingOptions/GetAndClearPendingOptions() has already applied it
         * (see src/mainmenu_netpanel.cpp) by the time gameplay begins. Every
         * match in the bracket gets the identical ruleset this way, so
         * nothing can drift partway through. A bare "TOUR CREATE" (no
         * options) leaves this string empty and the room simply keeps the
         * server's zero-initialized game defaults, same as before this
         * feature existed. */
        if (options && *options) {
                g->game_mode = parse_game_mode(options);
                parse_teams(g, options);
                char *msg = asprintf_("OPTIONS: %s,PROTOCOLLEVEL:%d", options, min_protocol_level(g));
                send_line_log_push(fd_a, msg);
                send_line_log_push(fd_b, msg);
                free(msg);
        }
        real_start_game(g);
        calculate_list_games();
        return 1;
}

void game_tournament_retire(int tid, int mid, int round) {
        struct game *g = NULL;
        for (GList *item = games; item; item = item->next) {
                struct game *candidate = item->data;
                if (candidate->tournament_id == tid && candidate->tournament_match == mid && candidate->tournament_round == round) { g = candidate; break; }
        }
        if (!g) return;
        games = g_list_remove(games, g);
        char line[128];
        snprintf(line, sizeof(line), "TOUR_RETURN: %d %d %d", tid, mid, round);
        for (int i = 0; i < g->players_number; ++i) {
                int fd = g->players_conn[i];
                if (fd >= 0 && fd < FB_MAX_FDS && nick[fd]) {
                        send_line_log_push_binary(fd, line, line);
                        remove_prio(fd);
                        if (!g_list_find(open_players, GINT_TO_POINTER(fd))) open_players = g_list_append(open_players, GINT_TO_POINTER(fd));
                }
                free(g->players_nick[i]);
        }
        free(g);
        calculate_list_games();
}
