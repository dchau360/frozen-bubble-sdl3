/*
 * Frozen-Bubble SDL2 C++ Port
 * Copyright (c) 2000-2012 The Frozen-Bubble Team
 * Copyright (c) 2026 dchau360
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#include "netbot.h"

// SDL lives here, not just in the native half: the shared Update() and
// HandleLine() below are compiled on WASM too, and they read SDL_GetTicks()
// for the keepalive and log through SDL_Log/SDL_LogWarn.
#include <SDL3/SDL.h>

// Parsing is wire-format handling, not socket handling, so it is built on
// every platform including WASM -- and tested there too.
GameCanStartRoster ParseGameCanStart(const std::string& payload,
                                     const std::string& myNick) {
    GameCanStartRoster out;
    size_t i = 0;
    while (i < payload.size()) {
        const int playerId = static_cast<unsigned char>(payload[i++]);
        std::string entry;
        while (i < payload.size() && payload[i] != ',') entry.push_back(payload[i++]);
        if (i < payload.size() && payload[i] == ',') ++i;
        if (entry.empty()) continue;
        out.players[playerId] = entry;
        if (entry == myNick) out.myPlayerId = playerId;
    }
    return out;
}

std::map<int, int> AssignRemoteSeats(const std::vector<int>& roomPlayerIds,
                                     int myPlayerId,
                                     int playerCount) {
    std::map<int, int> seats;
    int slot = 1;
    for (int id : roomPlayerIds) {
        if (id == myPlayerId) continue;
        if (slot >= playerCount) break;
        seats[slot++] = id;
    }
    return seats;
}

int MaxRoomBots(int roomPlayers, int maxPlayers, int currentBots) {
    if (currentBots < 0) currentBots = 0;
    const int free = maxPlayers - roomPlayers;
    int ceiling = currentBots + (free > 0 ? free : 0);
    if (ceiling > kMaxRoomBots) ceiling = kMaxRoomBots;
    if (ceiling < 0) ceiling = 0;
    return ceiling;
}

bool IsConnectionLevelOpcode(char opcode) {
    return opcode == 'n' || opcode == 'l';
}

bool IsKickedMePush(const std::string& line) {
    static const char kKicked[] = "PUSH: KICKED";
    const size_t at = line.find(kKicked);
    if (at == std::string::npos) return false;
    // Anything but trailing whitespace after it means this is the
    // "KICKED: <nick>" notice about somebody else.
    return line.find_first_not_of(" \r\t", at + sizeof(kKicked) - 1) == std::string::npos;
}

bool IsBotLimitReachedReply(const std::string& line) {
    return line.find("BOT_LIMIT_REACHED") != std::string::npos;
}

bool IsJoinRejectedReply(const std::string& line, std::string* reason) {
    // The reply is on the same line as any other command reply -- "FB/1.3
    // JOIN: <reason>" -- so anchoring on "JOIN: " keeps this from firing on
    // an unrelated command that happens to mention one of these words (a
    // chat message, say). server/game.c's JOIN handler is the only source
    // of these five strings.
    static const char kJoinReply[] = "JOIN: ";
    const size_t at = line.find(kJoinReply);
    if (at == std::string::npos) return false;
    static const char* const kReasons[] = {
        "NO_SUCH_GAME", "GAME_FULL", "NICK_IN_USE", "ALREADY_IN_GAME", "INVALID_NICK"
    };
    for (const char* r : kReasons) {
        if (line.find(r, at) != std::string::npos) {
            if (reason) *reason = r;
            return true;
        }
    }
    return false;
}

namespace {

// The push that announces a game and carries the id-to-nickname roster.
// Hoisted out of the native block because the platform-shared HandleLine()
// below matches on it on every build.
constexpr char kStartPush[] = "PUSH: GAME_CAN_START: ";

}  // namespace

// The destructor is shared too: on every platform the only teardown the
// connection needs is whatever Leave() decides is right for the transport.
NetBotConnection::~NetBotConnection() { Leave(); }

void NetBotConnection::HandleLine(const std::string& line) {
    // Before the game starts everything is a lobby line. The one that matters
    // carries the id-to-nickname map, including this bot's own id, which every
    // in-game message it sends has to be prefixed with.
    const size_t at = line.find(kStartPush);
    if (at != std::string::npos) {
        const GameCanStartRoster parsed =
            ParseGameCanStart(line.substr(at + sizeof(kStartPush) - 1), nick);
        roster = parsed.players;
        myPlayerId = parsed.myPlayerId;
        SDL_Log("netbot %s: game starting, id=%d, %zu players",
                nick.c_str(), myPlayerId, roster.size());
        // Acknowledging is what puts this connection into the server's prio
        // mode (game.c ok_start_game -> add_prio). Without it the server
        // keeps reading this socket as lobby text: the bot's shots would
        // never be relayed, and the leader's own start would stall waiting
        // for an acknowledgement that never came.
        SendLine("OK_GAME_START");
        return;
    }

    // The server's kick only puts a player back in the lobby -- the socket
    // stays open. For a person that is the right thing; a bot nobody is
    // hosting any more has nothing to sit in the lobby for, and would show up
    // in the server's player list forever.
    if (IsKickedMePush(line)) {
        SDL_Log("netbot %s: kicked from the room, disconnecting", nick.c_str());
        Leave();
        return;
    }

    if (IsBotLimitReachedReply(line)) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "netbot %s: server bot limit reached, disconnecting", nick.c_str());
        rejectedByServer = true;
        Leave();
        return;
    }

    std::string joinReason;
    if (IsJoinRejectedReply(line, &joinReason)) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "netbot %s: JOIN rejected (%s), disconnecting", nick.c_str(),
                    joinReason.c_str());
        joinRejected = true;
        joinRejectReason = joinReason;
        Leave();
        return;
    }

    // Once OK_GAME_START is acknowledged (above) the server switches this
    // connection into binary prio mode (game.c ok_start_game -> add_prio),
    // and every line from here on is a raw {id byte}{payload} game frame --
    // exactly the same signal NetworkClient::ProcessIncomingData gates on
    // (state == IN_GAME) rather than sniffing the byte. There is no byte
    // value that reliably marks a game frame on its own: real player ids
    // are 'A'-'z' (game.c next_seat_id), ordinary printable ASCII, not some
    // low control range -- a prior version of this check assumed otherwise
    // and so never actually matched a real game message, silently leaving
    // gameMessages empty for the whole match.
    if (myPlayerId != 0) {
        gameMessages.emplace_back(static_cast<unsigned char>(line[0]), line.substr(1));
    }
}

void NetBotConnection::Update() {
    if (!transport) return;
    transport->Poll();
    if (!transport->Inbound().empty()) {
        incoming += transport->Inbound();
        transport->Inbound().clear();
    }
    for (;;) {
        const size_t nl = incoming.find('\n');
        if (nl == std::string::npos) break;
        const std::string line = incoming.substr(0, nl);
        incoming.erase(0, nl + 1);
        if (!line.empty()) HandleLine(line);
        if (!transport) return;  // HandleLine left the room
    }

    if (transport->IsClosed()) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "netbot %s: %s", nick.c_str(),
                    transport->Error().c_str());
        Leave();
        return;
    }
    // A bot always connects to the server the player's own client is already
    // talking to, so this is normally near-instant; the bound is for a network
    // that degrades, or a port that stops answering, in between.
    if (!transport->IsOpen() && SDL_GetTicks() > connectDeadline) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "netbot %s: connect timed out", nick.c_str());
        Leave();
        return;
    }

    // Keepalive. A bot goes quiet the moment its board is out of the round --
    // it has no shots left to send -- and five seconds later the server drops
    // it for inactivity, which reads to everyone else as the bot rage-quitting
    // mid-match. The human client sends the same 'p' once a second for the
    // same reason; the server consumes it and does not relay it.
    if (myPlayerId != 0) {
        const unsigned now = SDL_GetTicks();
        if (now - lastSendTicks >= 1000) SendGamePayload("p");
    }
}

bool NetBotConnection::TakeGameMessage(int* senderId, std::string* payload) {
    if (gameMessages.empty()) return false;
    if (senderId) *senderId = gameMessages.front().first;
    if (payload) *payload = gameMessages.front().second;
    gameMessages.pop_front();
    return true;
}

namespace {

constexpr int kProtoMajor = 1;
constexpr int kProtoMinor = 3;
constexpr unsigned kBotConnectTimeoutMs = 5000;

}  // namespace

bool NetBotConnection::SendLine(const std::string& command) {
    if (!IsConnected()) return false;
    lastSendTicks = SDL_GetTicks();
    transport->SendText("FB/" + std::to_string(kProtoMajor) + "." + std::to_string(kProtoMinor) +
                        " " + command + "\n");
    return !transport->IsClosed();
}

bool NetBotConnection::JoinRoom(const std::string& host, int port,
                                const std::string& roomCreator,
                                const std::string& botNick) {
    Leave();
    nick = botNick;
    myPlayerId = 0;
    rejectedByServer = false;
    roster.clear();
    gameMessages.clear();
    incoming.clear();

    transport = LineTransport::Open(host, port);
    connectDeadline = SDL_GetTicks() + kBotConnectTimeoutMs;

    // Queued now, written the moment the connection opens -- on a WebSocket
    // nothing can go out before onopen, and on native the connect itself is
    // no longer waited for here.
    //
    // The server truncates nicknames the same way it does for a person, and
    // the roster is matched by nickname, so send what it will echo back.
    //
    // BOT is sent before JOIN and its answer is not waited for: a server that
    // enforces a bot cap answers asynchronously (HandleLine watches for
    // BOT_LIMIT_REACHED and sets rejectedByServer, which disconnects); an
    // older server that has never heard of BOT just answers UNKNOWN_COMMAND
    // and otherwise ignores it, so this is safe to send unconditionally.
    // Sending it first, ahead of JOIN, means a capped bot never actually
    // takes a room seat before it is turned away.
    if (!SendLine("NICK " + nick) || !SendLine("BOT") ||
        !SendLine("JOIN " + roomCreator + " " + nick)) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "netbot %s: could not connect: %s",
                    nick.c_str(), transport ? transport->Error().c_str() : "");
        Leave();
        return false;
    }
    return true;
}

bool NetBotConnection::SendGamePayload(const std::string& payload) {
    if (!IsConnected() || myPlayerId == 0) return false;
    std::string framed;
    framed.reserve(payload.size() + 2);
    framed.push_back(static_cast<char>(myPlayerId));
    framed.append(payload);
    framed.push_back('\n');
    lastSendTicks = SDL_GetTicks();
    // A binary frame on the web build: that is what routes it to the
    // server's process_msg_prio instead of process_msg, which would expect
    // the "FB/1.3 " prefix game messages deliberately do not carry.
    transport->SendBinary(framed);
    return !transport->IsClosed();
}

void NetBotConnection::Leave() {
    if (transport) {
        // Tell the server we are going while the connection is still up -- a
        // bot that vanishes without PART is left sitting in the lobby. An open
        // connection writes it at once.
        if (transport->IsOpen()) SendLine("PART");
        transport.reset();
    }
    myPlayerId = 0;
    roster.clear();
    gameMessages.clear();
    incoming.clear();
}
