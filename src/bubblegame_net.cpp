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

#include "frozenbubble.h"
#include "bubblegame.h"
#include "audiomixer.h"
#include "highscoremanager.h"
#include "transitionmanager.h"
#include "gamesettings.h"
#include "platform.h"

#include <fstream>
#include <sstream>
#include <set>
#include <queue>
#include <map>

#include <cmath>
#include <algorithm>
#include "bubblegame_internal.h"


bool BubbleGame::SendReadyForNextRound() {
    // The round handshake counts one 'n' per connected player, so every seat
    // this client holds has to answer for itself. A bot that stayed silent
    // would stall the next round for the whole room -- the same deadlock a
    // phantom player caused before 37e0237c, with the same cause: a seat the
    // count expects to hear from and never will.
    if (!currentSettings.networkGame) return false;
    bool sentAny = false;
    for (int idx = 0; idx < currentSettings.playerCount; ++idx) {
        if (!OwnsArray(bubbleArrays[idx])) continue;
        if (SendGameDataFor(bubbleArrays[idx], "n")) sentAny = true;
    }
    // Reported so callers can keep the old behaviour of not entering the
    // waiting state when nothing could be sent -- a dropped connection must
    // not leave the round waiting on answers that can never arrive.
    return sentAny;
}

bool BubbleGame::SendGameDataFor(const BubbleArray &bArray, const char *payload) {
    // Playback suppresses every gameplay network send while keeping the
    // in-memory state the recorded result displays from. See the SessionMode
    // boundary in bubblegame.h / docs/REPLAY_PLAN.md.
    if (!EffectsEnabled() || !currentSettings.networkGame || payload == nullptr) return false;

    if (bArray.isBot) {
        // A bot's move has to leave over the bot's own socket: the server
        // stamps every in-game message with the connection it arrived on, so
        // sending it down the host's link would attribute it to the host.
        auto it = botConnections.find(bArray.playerAssigned);
        if (it == botConnections.end() || !it->second) return false;
        return it->second->SendGamePayload(payload);
    }

    // Only the local player's own board is ours to speak for; a remote
    // player's messages are theirs to send.
    if (bArray.playerAssigned != 0) return false;
    NetworkClient *netClient = NetworkClient::Instance();
    if (!netClient || !netClient->IsConnected() || netClient->GetState() != IN_GAME)
        return false;
    return netClient->SendGameData(payload);
}

void BubbleGame::SendNetworkBubbleShot(BubbleArray &bArray) {
    // Playback must never touch NetworkClient at all. LaunchBubble() calls
    // this for a locally owned seat during a replayed shot, and the only
    // other guards on this path (NetworkClient::Instance()->IsConnected())
    // would construct/touch a client; stop before that. SendGameDataFor()
    // already refuses in Playback, but by then NetworkClient has been read.
    if (!EffectsEnabled() || !currentSettings.networkGame) return;

    NetworkClient* netClient = NetworkClient::Instance();
    if (!netClient->IsConnected() || netClient->GetState() != IN_GAME) {
        SDL_Log("SendNetworkBubbleShot: Not connected or not in game (connected=%d, state=%d)",
                netClient->IsConnected(), netClient->GetState());
        return;
    }

    // Send shot in original protocol format: f{angle}:{nextcolor}
    // The color sent is the player's NEW next bubble (what will come after current)
    // This matches original frozen-bubble line 2163: gsend(sprintf("f%.3f:$pdata{$::p}{nextcolor}", $angle{$::p}))
    //
    // Then ";{launched}", the colour actually fired, which the swap pocket makes
    // something other than the bubble a peer thinks is loaded. Behind a ';'
    // so every older reader still gets the next colour: this game's own
    // sscanf("%f:%d") stops at it, and the original Perl client's greedy
    // /(.+):(.+)/ (bin/frozen-bubble:1404) numifies "3;5" to 3.
    for (const SingleBubble &sBubble : singleBubbles) {
        if (sBubble.launching && sBubble.assignedArray == bArray.playerAssigned) {
            char shotData[128];
            snprintf(shotData, sizeof(shotData), "f%.3f:%d;%d",
                sBubble.direction,
                bArray.nextBubble,  // Send the NEW next bubble color, not the launched bubble's color
                sBubble.bubbleId);
            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                         "Sending shot: angle=%.3f, nextBubble=%d (launched=%d)",
                    sBubble.direction, bArray.nextBubble, sBubble.bubbleId);
            SendGameDataFor(bArray, shotData);
            break;
        }
    }
}

void BubbleGame::AdoptBots(std::vector<std::unique_ptr<NetBotConnection>> bots) {
    // The lobby holds the bots while the room fills; which board each one
    // ends up on is not known until the room's players are seated, so they
    // wait here and SeatBots claims their boards. Each bot already knows its
    // own skill (set by the lobby when it was added), so nothing here needs
    // to track one for the whole batch.
    for (auto &bot : bots) {
        if (bot) pendingBots.push_back(std::move(bot));
    }
}

void BubbleGame::SeatBots() {
    // Every bot goes back through the pending list first, including ones
    // already playing: a second round re-seats the whole room, and a board
    // index from the previous round is not necessarily still the right key.
    for (auto &entry : botConnections) {
        if (entry.second) pendingBots.push_back(std::move(entry.second));
    }
    botConnections.clear();

    for (auto &bot : pendingBots) {
        if (!bot || !bot->IsConnected()) continue;
        const int botId = bot->PlayerId();
        bool seated = false;
        for (int i = 1; i < currentSettings.playerCount; i++) {
            if (bubbleArrays[i].lobbyPlayerId != botId) continue;
            bubbleArrays[i].isBot = true;
            bubbleArrays[i].botSkill = bot->Skill();
            bubbleArrays[i].botTargetAngle = -1.0f;
            bubbleArrays[i].botThinkFrames = 0;
            SDL_Log("Seated bot '%s' (id %d) on board %d",
                    bot->Nick().c_str(), botId, i);
            botConnections[i] = std::move(bot);
            seated = true;
            break;
        }
        if (!seated) {
            // The room has more players than the game has boards, or the
            // bot never got an id. Nothing simulates it, so it must not stay
            // in the room taking up a seat that is never played.
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "No board for bot '%s' (id %d) -- dropping it",
                        bot->Nick().c_str(), botId);
            bot->Leave();
        }
    }
    pendingBots.clear();
}

void BubbleGame::ReleaseBots() {
    for (auto &entry : botConnections) {
        if (entry.second) entry.second->Leave();
    }
    botConnections.clear();
    for (auto &bot : pendingBots) {
        if (bot) bot->Leave();
    }
    pendingBots.clear();
}

bool BubbleGame::OwnsSenderId(int senderId) const {
    NetworkClient *netClient = NetworkClient::Instance();
    if (netClient && senderId == static_cast<int>(netClient->GetMyPlayerId())) return true;
    // Bots are matched against their own connections rather than against
    // bubbleArrays[].lobbyPlayerId, so suppression holds even in the window
    // before the seats are mapped -- otherwise the first echo would be taken
    // for an unknown player and handed a free remote slot.
    for (const auto &entry : botConnections) {
        if (entry.second && entry.second->PlayerId() == senderId) return true;
    }
    return false;
}

void BubbleGame::PumpBotConnections() {
    // The server relays an in-game message to every seat but the sender, so
    // a bot's socket receives the whole room's traffic -- almost all of
    // which this client already has on its own connection (netClient), via
    // the room's broadcast to every connection except whoever sent it. The
    // socket still has to be drained regardless: an unread one backs up, and
    // the server drops any connection whose send falls short (game.c
    // "destination is not reading data"), taking the bot out of the game.
    //
    // The one message this client's own connection never receives a copy of
    // is one it sent itself -- the server excludes the sender's own
    // connection from the relay, and for a message the local player sends,
    // that connection is netClient. So a human-hosted malus attack aimed at
    // a bot arrives nowhere else: it has to be read here, off that bot's own
    // socket, or it is lost even though SendMalusToOpponent successfully
    // sent it. Every other 'g' (bot attacks human, bot attacks bot, remote
    // player attacks bot) is also delivered to netClient by the same
    // broadcast and is handled once there instead -- reapplying it here too
    // would double the malus.
    NetworkClient* netClient = NetworkClient::Instance();
    const int myId = netClient ? (int)netClient->GetMyPlayerId() : -1;
    for (auto &entry : botConnections) {
        if (!entry.second) continue;
        entry.second->Update();
        const int botIdx = entry.first;
        int senderId = 0;
        std::string payload;
        while (entry.second->TakeGameMessage(&senderId, &payload)) {
            if (senderId != myId || payload.empty() || payload[0] != 'g') continue;
            if (botIdx < 0 || botIdx >= currentSettings.playerCount) continue;
            // Route through the exact same capture-and-apply path
            // ProcessNetworkMessages()'s main loop uses for every other
            // inbound message (stepInboundEvents.push_back() then
            // ApplyInboundGameMessage()) instead of crediting malusQueue
            // here directly. This 'g' arrives nowhere else -- the server
            // never echoes a sender's own message back to their own
            // connection, so it only surfaces here, off the bot's private
            // socket. Applying it inline (as this used to) left it out of
            // stepInboundEvents, and replay only ever replays
            // stepInboundEvents: a hosted bot's malusQueue (part of the
            // hashed board state) would silently diverge from the live
            // recording the instant the local player attacked their own
            // bot, then cascade into a shared-RNG desync once
            // ProcessMalusQueue() later drained the queue live but found it
            // empty on replay. ApplyInboundGameMessage()'s own 'g' handler
            // already resolves the destination array by nickname across
            // every owned board, so it doesn't need botIdx at all.
            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                         "PumpBotConnections: 'g' from local player on bot socket %d: %s",
                    botIdx, payload.c_str());
            stepInboundEvents.push_back({senderId, payload});
            ApplyInboundGameMessage(senderId, payload);
        }
    }
}

void BubbleGame::ApplyInboundGameMessage(int senderId, const std::string &gameData) {
    NetworkClient* netClient = NetworkClient::Instance();
    // The first character is the message type; the rest is the payload.
    // This body was moved verbatim out of ProcessNetworkMessages(); see
    // that function for the ownership filter and the b/N/T sync-forwarding
    // cases that deliberately stay there (R6b owns round-start sync).
    char msgType = gameData[0];

    switch (msgType) {
        case 'f': {
            // Fire: f{angle}:{nextcolor}
            // The color in message is opponent's NEW next bubble (after their current shot)
            // Create their shot with their CURRENT bubble, then update their next
            // This matches original frozen-bubble line 1404: ($angle{$player}, $pdata{$player}{nextcolor}) = $params
            float angle;
            int opponentNewNextColor;
            int launchedColor = -1;
            if (sscanf(gameData.c_str() + 1, "%f:%d;%d", &angle, &opponentNewNextColor, &launchedColor) >= 2) {
                // Find which player array this sender is using (original: $actions{$player}{mp_fire} = 1)
                int opponentIdx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) {
                        opponentIdx = i;
                        break;
                    }
                }

                // If not found, assign to next available remote slot
                if (opponentIdx == -1) {
                    NetworkClient* netClient = NetworkClient::Instance();
                    for (int i = 1; i < currentSettings.playerCount; i++) {
                        if (bubbleArrays[i].isBot) continue;  // a bot's board is never a free seat
                        if (bubbleArrays[i].lobbyPlayerId == -1) {
                            bubbleArrays[i].lobbyPlayerId = senderId;
                            bubbleArrays[i].playerNickname = netClient->GetPlayerNickname(senderId);
                            opponentIdx = i;
                            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                    "'f' message: assigned lobbyId %d (nick='%s') to player array %d",
                                    senderId, bubbleArrays[i].playerNickname.c_str(), i);
                            break;
                        }
                    }
                }

                if (opponentIdx < 0) {
                    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not find/assign player for 'f' message from senderId %d", senderId);
                    break;
                }

                BubbleArray &opponentArray = bubbleArrays[opponentIdx];

                // Set flag to fire in the game loop (original line 1403: $actions{$player}{mp_fire} = 1)
                // Store angle and update nextcolor (original line 1404)
                // Same range mouse aim is clamped to. Only the cannon and
                // the aim guide read it (the shot itself lands where 's'
                // says), but NaN would reach a float-to-int cast there.
                // Clamped rather than dropped: without the 'f' there is no
                // bubble in flight for their 's' to land.
                if (!std::isfinite(angle)) angle = (float)PI / 2.0f;
                angle = std::clamp(angle, 0.1f, (float)PI - 0.1f);

                opponentArray.mpFirePending = true;
                opponentArray.pendingAngle = angle;
                opponentArray.shooterSprite.angle = angle;  // Update shooter angle for visual display
                // A colour out of range would index past the bubble textures;
                // keep the shot (the angle is what moves the board) and the
                // next bubble we already had.
                if (IsValidBubbleColor(opponentNewNextColor))
                    opponentArray.nextBubble = opponentNewNextColor;  // Update their next bubble color
                else
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Ignoring out-of-range next colour %d from senderId %d",
                                opponentNewNextColor, senderId);
                // -1 from an older peer. It indexes the bubble textures, so
                // anything a modified client sends outside them is dropped.
                opponentArray.pendingLaunchColor =
                    IsValidBubbleColor(launchedColor) ? launchedColor : -1;

                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                        "Received fire command from player %d (array %d): angle=%.3f, nextColor=%d",
                        senderId, opponentIdx, angle, opponentNewNextColor);
            } else {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Failed to parse fire message: %s", gameData.c_str());
            }
            break;
        }
        case 'p': {
            // Ping - ignore (keepalive only)
            break;
        }
        case 'P': {
            // Live popped-bubble count from a remote player:
            // P{popped}:{final}
            //
            // Sent whenever that player's total moves -- at most
            // once per shot -- so the popped HUD can show a live
            // number in every multiplayer mode instead of waiting
            // for the end-of-round 'S'. {final} is 1 only on the
            // count a player froze at when their own Timed clock
            // ran out; the leader uses it to know it has heard
            // from everyone and can rank the round (see
            // UpdateTimedRound). Older peers never send this at
            // all, which just leaves their HUD count at 0 until
            // their 'S' arrives.
            int rp = 0, isFinal = 0;
            if (sscanf(gameData.c_str() + 1, "%d:%d", &rp, &isFinal) >= 1) {
                int idx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) { idx = i; break; }
                }
                // Only remote seats: our own boards are counted as
                // they pop and must never be overwritten by an echo.
                if (idx >= 1 && !OwnsArrayIndex(idx)) {
                    if (rp < 0) rp = 0;
                    bubbleArrays[idx].rPopped = rp;
                    if (isFinal) finalPoppedReported[idx] = true;
                } else {
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                 "Ignoring 'P' count from senderId %d", senderId);
                }
            }
            break;
        }
        case 'n': {
            // Newgame - an opponent is ready for next round
            opponentsReadyCount++;
            SDL_Log("Opponent ready for new game (received 'n'), count=%d/%d",
                    opponentsReadyCount, connectedPlayerCount - 1);
            if (opponentsReadyCount >= connectedPlayerCount - 1) {
                opponentReadyForNewGame = true;
            }

            // Auto-respond for ALL player counts (original: receiving 'n' triggers mp_newgame->()
            // which immediately sends our own 'n' without requiring local keypress).
            // This means only ONE player needs to press a key; everyone else auto-responds.
            if (!waitingForOpponentNewGame && gameFinish && !gameMatchOver) {
                SDL_Log("Opponent pressed key first - auto-sending 'n' (%dP game)", currentSettings.playerCount);
                if (SendReadyForNextRound()) waitingForOpponentNewGame = true;
            }
            break;
        }
        case 's': {
            // Stick: s{cx}:{cy}:{bubbleColor}:{nc0} {nc1} ... {nc7}
            // Perl format: "s$cx:$cy:$col:@{$pdata{$::p}{nextcolors}}" (space-sep 8 colors)
            // Opponent's bubble has stuck - place it at exact transmitted position
            // Format matches original: frozen-bubble line 1418-1425
            int cx, cy, bubbleColor;
            if (sscanf(gameData.c_str() + 1, "%d:%d:%d", &cx, &cy, &bubbleColor) == 3) {
                // Parse nextColors: find the 3rd colon, then read space-separated ints
                std::vector<int> recvNextColors;
                const char* p = gameData.c_str() + 1;
                int colons = 0;
                while (*p && colons < 3) { if (*p == ':') colons++; p++; }
                while (*p) {
                    int c; int consumed = 0;
                    if (sscanf(p, "%d%n", &c, &consumed) == 1) {
                        recvNextColors.push_back(c);
                        p += consumed;
                        while (*p == ' ') p++;
                    } else break;
                }
                // Out-of-range colours would index past the bubble textures.
                // The position still lands (dropping the whole 's' would let
                // our copy of their shot stick wherever our own collision
                // check puts it); -1 makes the stick use the in-flight
                // bubble's own colour, which is what an honest peer sends.
                // One bad entry discards the whole queue rather than
                // shifting the rest, so the next root row keeps its colours.
                if (!IsValidBubbleColor(bubbleColor)) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Ignoring out-of-range stick colour %d from senderId %d",
                                bubbleColor, senderId);
                    bubbleColor = -1;
                }
                for (int c : recvNextColors) {
                    if (!IsValidBubbleColor(c)) {
                        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                    "Ignoring next colours with out-of-range %d from senderId %d",
                                    c, senderId);
                        recvNextColors.clear();
                        break;
                    }
                }
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                        "Received stick: col=%d row=%d color=%d nextColors[%zu] from lobbyId=%d",
                        cx, cy, bubbleColor, recvNextColors.size(), senderId);

                // Find or assign this remote player's array
                int opponentIdx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) {
                        opponentIdx = i;
                        break;
                    }
                }

                // If not found, assign to next available remote slot
                if (opponentIdx == -1) {
                    NetworkClient* netClient = NetworkClient::Instance();
                    for (int i = 1; i < currentSettings.playerCount; i++) {
                        if (bubbleArrays[i].isBot) continue;  // a bot's board is never a free seat
                        if (bubbleArrays[i].lobbyPlayerId == -1) {
                            bubbleArrays[i].lobbyPlayerId = senderId;
                            bubbleArrays[i].playerNickname = netClient->GetPlayerNickname(senderId);
                            opponentIdx = i;
                            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                    "'s' message: assigned lobbyId %d (nick='%s') to player array %d",
                                    senderId, bubbleArrays[i].playerNickname.c_str(), i);
                            break;
                        }
                    }
                }

                if (opponentIdx < 0) {
                    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not find/assign player for senderId %d", senderId);
                    break;
                }

                BubbleArray &opponentArray = bubbleArrays[opponentIdx];

                // Set flag for stick to be processed in game loop (original line 1422: $actions{$player}{mp_stick} = 1)
                // Store stick data (original line 1423)
                opponentArray.mpStickPending = true;
                opponentArray.stickCx = cx;
                opponentArray.stickCy = cy;
                opponentArray.stickCol = bubbleColor;
                // Sync full nextColors queue (Perl-compatible: used by ExpandNewLane for new root row)
                // and their next bubble (its front)
                if (!recvNextColors.empty()) {
                    opponentArray.nextBubble = recvNextColors[0];
                    opponentArray.nextColors = recvNextColors;
                }

                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                        "Set mp_stick for player %d (array %d): cx=%d cy=%d col=%d nextBubble=%d nextColors[%zu]",
                        senderId, opponentIdx, cx, cy, bubbleColor, opponentArray.nextBubble, recvNextColors.size());
                ReRankNetView();
            } else {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Failed to parse stick message: %s", gameData.c_str());
            }
            break;
        }
        case 'g': {
            // Receive malus attack from opponent
            // Format: g{destPlayerNick}:{count}
            // Original at line 1425-1432
            char destNick[64];
            int malusCount;
            if (sscanf(gameData.c_str() + 1, "%63[^:]:%d", destNick, &malusCount) == 2) {
                if (malusCount <= 0 || malusCount > 200) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Ignoring 'g' message with out-of-range count %d from senderId %d",
                                malusCount, senderId);
                    break;
                }
                NetworkClient* netClient = NetworkClient::Instance();
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                        "'g' message: dest='%s' count=%d senderId=%d myId=%d",
                        destNick, malusCount, senderId,
                        netClient ? netClient->GetMyPlayerId() : -1);

                // Kill attribution: every client sees every 'g' message broadcast
                // (not just the addressee), so each independently tracks who last
                // attacked whom from the same messages -- resolve the sender's
                // array index once here for both branches below.
                int senderIdx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) { senderIdx = i; break; }
                }

                // The destination can be the local player OR a bot this
                // client hosts -- a hosted bot's malus queue lives here
                // too, and nothing else ever credits it. Match against
                // every board we simulate, not just array 0.
                int targetIdx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (!OwnsArrayIndex(i)) continue;
                    if (bubbleArrays[i].playerNickname == destNick) { targetIdx = i; break; }
                }

                if (targetIdx >= 0) {
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                            "Malus is for array %d ('%s'); adding to its queue",
                            targetIdx, destNick);
                    for (int i = 0; i < malusCount; i++) {
                        bubbleArrays[targetIdx].malusQueue.push_back(frameCount);
                    }
                    bubbleArrays[targetIdx].rRecv += malusCount;  // Stats: malus received
                    if (senderIdx >= 0) bubbleArrays[targetIdx].lastAttackerIdx = senderIdx;
                    if (netClient) {
                        AddMalusAlert(bubbleArrays[targetIdx],
                                       netClient->GetPlayerNickname(senderId), malusCount);
                    }
                } else {
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                 "No owned board matches malus destination '%s'", destNick);
                }
            } else {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Failed to parse malus message: %s", gameData.c_str());
            }
            break;
        }
        case 'm': {
            // Receive malus bubble from opponent (they generated it, we display it)
            // Format: m{bubbleId}:{cx}:{cy}:{stick_y}
            // Original at line 1435-1451
            // Skip our own 'm' messages echoed back by server (original: only process from others)
            {
                NetworkClient* netClientM = NetworkClient::Instance();
                if (netClientM && (int)netClientM->GetMyPlayerId() == senderId) {
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                 "Ignoring own 'm' echo from server");
                    break;
                }
            }
            int bubbleId, cx, cy, stickY;
            if (sscanf(gameData.c_str() + 1, "%d:%d:%d:%d", &bubbleId, &cx, &cy, &stickY) == 4) {
                // An out-of-range colour would index past the bubble textures
                // while it falls. Without the bubble its 'M' finds nothing
                // to stick, so the malus is simply lost on our copy.
                if (!IsValidBubbleColor(bubbleId)) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Ignoring malus with out-of-range colour %d from senderId %d",
                                bubbleId, senderId);
                    break;
                }
                if (cx < 0 || cx >= 8 || cy < 0 || cy >= 13 || stickY < 0 || stickY >= 13) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Ignoring malus with out-of-range coords cx=%d cy=%d stickY=%d from senderId %d",
                                cx, cy, stickY, senderId);
                    break;
                }
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                        "Received opponent malus from senderId=%d: color=%d cx=%d cy=%d stickY=%d",
                        senderId, bubbleId, cx, cy, stickY);

                // Find which array this opponent belongs to
                int opponentIdx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) {
                        opponentIdx = i;
                        break;
                    }
                }

                if (opponentIdx < 0) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                               "Received 'm' message from unknown senderId %d, ignoring", senderId);
                    break;
                }

                // Ignore malus for a player whose board is already frozen (dead), instead
                // of wrongly overlaying bubbles onto it (original ~line 1435).
                if (bubbleArrays[opponentIdx].playerState != BubbleArray::PlayerState::ALIVE) break;

                BubbleArray &opponentArray = bubbleArrays[opponentIdx];
                // Mini players use half bubble size
                bool isMini = (currentSettings.playerCount >= 3 && opponentIdx >= 1);
                int bubbleSize = isMini ? 16 : 32;
                int rowSize = bubbleSize * 7 / 8;  // 14 for mini, 28 for full
                int smallerSep = (cy % 2 == 0) ? 0 : bubbleSize / 2;
                float startX = (smallerSep + bubbleSize * cx) + opponentArray.bubbleOffset.x;
                float startY = (rowSize * cy) + opponentArray.bubbleOffset.y;

                MalusBubble malus = {
                    opponentIdx,  // opponent's array index
                    bubbleId,
                    cx, cy,
                    stickY,
                    startX, startY,
                    {(int)startX, (int)startY},
                    false,
                    false
                };

                malusBubbles.push_back(malus);
            } else {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Failed to parse malus bubble message: %s", gameData.c_str());
            }
            break;
        }
        case 'M': {
            // Opponent's malus bubble stuck
            // Format: M{cx}:{stick_y}
            // Original at line 1453-1466
            int cx, stickY;
            if (sscanf(gameData.c_str() + 1, "%d:%d", &cx, &stickY) == 2) {
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                        "Opponent malus stuck from senderId=%d: cx=%d stickY=%d",
                        senderId, cx, stickY);

                // Find which array this opponent belongs to
                int opponentIdx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) {
                        opponentIdx = i;
                        break;
                    }
                }

                if (opponentIdx < 0) {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                               "Received 'M' message from unknown senderId %d, ignoring", senderId);
                    break;
                }

                // Ignore malus for a player whose board is already frozen (dead), instead
                // of wrongly overlaying bubbles onto it (original ~line 1453).
                if (bubbleArrays[opponentIdx].playerState != BubbleArray::PlayerState::ALIVE) break;

                // Find and stick the corresponding malus bubble on opponent's board
                for (auto &malus : malusBubbles) {
                    if (malus.assignedArray == opponentIdx && malus.cx == cx && malus.stickY == stickY && !malus.shouldClear) {
                        SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                     "Sticking opponent malus on array %d", opponentIdx);
                        BubbleArray &opponentArray = bubbleArrays[opponentIdx];
                        opponentArray.PlacePlayerBubble(malus.bubbleId, stickY, cx);
                        if (stickY >= 0 && stickY < static_cast<int>(opponentArray.bubbleMap.size()) &&
                            cx >= 0 && cx < static_cast<int>(opponentArray.bubbleMap[stickY].size())) {
                            opponentArray.bubbleMap[stickY][cx].playerBubble = false;
                        }
                        opponentArray.newShoot = true;
                        malus.shouldClear = true;
                        CheckPossibleDestroy(opponentArray);
                        ReRankNetView();
                        // Don't check game state for opponent - they will send 'F' message if they win/lose
                        break;
                    }
                }
            } else {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "Failed to parse malus stick message: %s", gameData.c_str());
            }
            break;
        }
        case 'F': {
            // Finish/Win notification from remote player
            // Perl format: "F{winnerNick}" (no separator) - original line 1467-1470
            // Also handle legacy C++ format "F:{idx}" for backward compat
            std::string winnerNick = gameData.c_str() + 1;  // Everything after 'F'
            SDL_Log("Received win notification: F'%s'", winnerNick.c_str());

            // A bare 'F' names nobody, which is how the leader
            // announces a Timed round that ended level: the top
            // pop count was tied, so the round is a draw and
            // credits nobody a win (see UpdateTimedRound). Every
            // other 'F' carries a nickname.
            if (winnerNick.empty()) {
                if (!gameFinish) FinishRoundAsDraw();
                break;
            }

            int winnerPlayer = -1;

            // Try legacy format first: "F:{digit}"
            if (winnerNick.size() >= 2 && winnerNick[0] == ':' && isdigit((unsigned char)winnerNick[1])) {
                winnerPlayer = winnerNick[1] - '0';
            } else {
                // Perl format: match nick to player arrays
                NetworkClient* netClient = NetworkClient::Instance();
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].playerNickname == winnerNick) {
                        winnerPlayer = i;
                        break;
                    }
                }
                // If nick matches our own nick, winner is local player (array 0)
                if (winnerPlayer == -1 && netClient && netClient->GetPlayerNick() == winnerNick) {
                    winnerPlayer = 0;
                }
            }

            if (winnerPlayer >= 0 && winnerPlayer < currentSettings.playerCount) {
                // Guard: only process the first 'F' per round (multiple clients may send it)
                if (!gameFinish) {
                    RoundWinCause cause =
                        currentSettings.gameMode == GameMode::Clear && bubbleArrays[winnerPlayer].allClear()
                            ? RoundWinCause::Clear
                            : RoundWinCause::Remote;
                    // Nothing here distinguishes a Race or Timed
                    // win from any other remote one, and nothing
                    // needs to: Remote already means "somebody
                    // else's board ended this", and the mode is
                    // what the banner reads to say how.
                    ResolveRoundOutcome(winnerPlayer, cause, false);
                }
            } else {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Could not identify winner from F message: '%s'", winnerNick.c_str());
            }
            break;
        }
        case 'S': {
            // Round stats sync from a remote player:
            // S{fired}:{popped}:{sent}:{recv}:{kills}:{blocked}
            // Sent once per round by each client when its round ends. The
            // trailing :{kills} and :{blocked} fields were each added after
            // the first four; sscanf fills the earlier fields from the same
            // call even if it stops short (kills/blocked stay at their 0
            // defaults), so this stays compatible with any peer still on an
            // older 4- or 5-field format.
            int rf, rp, rs, rr, rk = 0, rb = 0;
            if (sscanf(gameData.c_str() + 1, "%d:%d:%d:%d:%d:%d", &rf, &rp, &rs, &rr, &rk, &rb) >= 4) {
                int idx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) { idx = i; break; }
                }
                if (idx >= 1) {
                    BubbleArray &pa = bubbleArrays[idx];
                    pa.rFired = rf; pa.rPopped = rp; pa.rSent = rs; pa.rRecv = rr; pa.rKills = rk; pa.rBlk = rb;
                    pa.mFired += rf; pa.mPopped += rp; pa.mSent += rs; pa.mRecv += rr; pa.mKills += rk; pa.mBlk += rb;
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                            "Round stats from player %d (array %d): F%d P%d Sent%d Rcv%d K%d Blk%d",
                            senderId, idx, rf, rp, rs, rr, rk, rb);
                } else {
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                 "Ignoring 'S' stats from unknown senderId %d", senderId);
                }
            }
            break;
        }
        case 'i': {
            // Which device a remote player is shooting with, sent
            // by their own client on their round's first shot and
            // again whenever they switch (BubbleGame::ReportRoundInput).
            // One char: 'K' keyboard, 'M' mouse, 'T' touch, 'G' pad.
            //
            // Anything else is from a client newer than this build
            // and is dropped rather than stored, so the badge shows
            // nothing instead of a stray glyph. Purely cosmetic
            // either way -- nothing downstream of this affects play.
            const char tag = gameData[1];
            if (tag == 'K' || tag == 'M' || tag == 'T' || tag == 'G') {
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].lobbyPlayerId == senderId) {
                        bubbleArrays[i].roundInput = tag;
                        break;
                    }
                }
            }
            break;
        }
        case 't': {
            // In-game chat from remote player
            InGameChatMsg chatMsg;
            chatMsg.nick = netClient->GetPlayerNickname(senderId);
            if (chatMsg.nick.empty()) chatMsg.nick = "Player";
            // Dropped here rather than filtered at render time, so a
            // blocked player's message never shows *and* never plays
            // the chat sound -- an audible ping for a message you
            // cannot see would be worse than not blocking at all.
            if (GameSettings::Instance()->IsPlayerBlocked(chatMsg.nick)) break;
            chatMsg.text = gameData.c_str() + 1;
            chatMsg.framesLeft = 300;  // 5 seconds at 60 fps
            inGameChatMessages.push_back(chatMsg);
            if (inGameChatMessages.size() > 10)
                inGameChatMessages.erase(inGameChatMessages.begin());
            PlaySFX("chatted");
            break;
        }
        case 'l': {
            // Player-left notification: a remote player disconnected mid-game
            SDL_Log("Received player-left ('l') from lobby player ID %d", senderId);

            // Find which player array this senderId corresponds to
            int playerIdx = -1;
            for (int i = 0; i < currentSettings.playerCount; i++) {
                if (bubbleArrays[i].lobbyPlayerId == senderId) {
                    playerIdx = i;
                    break;
                }
            }

            if (playerIdx >= 0) {
                HandlePlayerDeparture(playerIdx);
            } else {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                           "Received player-left from unknown player ID %d", senderId);
            }

            // If already waiting for new-game sync, check if the reduced threshold is now met
            // (the disconnected player will never send 'n', so count them as ready)
            if (waitingForOpponentNewGame && opponentsReadyCount >= connectedPlayerCount - 1) {
                SDL_Log("All remaining connected opponents ready after disconnect - starting new game");
                opponentReadyForNewGame = true;
            }
            break;
        }
        case 'A': {
            // Opponent changed their targeting (original: command 'A' at line 1477)
            // Format: A{targetNick} = opponent is targeting that player
            //         A (empty)     = opponent cleared targeting
            // Find which array the sender belongs to
            int senderIdx = -1;
            for (int i = 0; i < currentSettings.playerCount; i++) {
                if (bubbleArrays[i].lobbyPlayerId == senderId) {
                    senderIdx = i;
                    break;
                }
            }
            if (senderIdx < 0) break;

            NetworkClient* netClient = NetworkClient::Instance();
            std::string myNick = netClient ? netClient->GetPlayerNick() : "";
            const char* targetNick = gameData.c_str() + 1;  // Skip 'A' prefix

            if (strlen(targetNick) == 0 || myNick != targetNick) {
                // Opponent cleared target or is targeting someone else - remove from attackingMe
                attackingMe.erase(std::remove(attackingMe.begin(), attackingMe.end(), senderIdx),
                                  attackingMe.end());
            } else {
                // Opponent is targeting us (targetNick == myNick)
                if (std::find(attackingMe.begin(), attackingMe.end(), senderIdx) == attackingMe.end()) {
                    attackingMe.push_back(senderIdx);
                }
            }
            // Track all players' targets (not just who's targeting me)
            if (strlen(targetNick) == 0) {
                playerTargeting[senderIdx] = -1;  // cleared
            } else {
                // Find which array has targetNick
                int targetIdx = -1;
                for (int i = 0; i < currentSettings.playerCount; i++) {
                    if (bubbleArrays[i].playerNickname == targetNick) { targetIdx = i; break; }
                }
                playerTargeting[senderIdx] = targetIdx;
            }
            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                    "'A' message: sender=%d targetNick='%s' myNick='%s' attackingMe.size=%zu",
                    senderIdx, targetNick, myNick.c_str(), attackingMe.size());
            ReRankNetView();  // attacker set/cleared: auto view re-ranks
            break;
        }
        default:
            SDL_Log("Unknown game message type: %c", msgType);
            break;
        }
}

void BubbleGame::ProcessNetworkMessages() {
    NetworkClient* netClient = NetworkClient::Instance();
    if (!netClient->IsConnected()) {
        static int notConnectedCount = 0;
        if (notConnectedCount++ % 60 == 0) {  // Log once per second at 60fps
            SDL_Log("ProcessNetworkMessages: Not connected (state=%d)", netClient->GetState());
        }
        return;
    }

    // Update network client
    netClient->Update();
    PumpBotConnections();

    // Process all pending messages
    while (netClient->HasMessage()) {
        std::string msg = netClient->GetNextMessage();

        // Parse network game messages in format GAMEMSG:{senderId}:{data}
        if (msg.find("GAMEMSG:") == 0) {
            int senderId;
            char gameData[512];
            if (sscanf(msg.c_str(), "GAMEMSG:%d:%511[^\n]", &senderId, gameData) == 2) {
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                             "Processing game message from player %d: %s", senderId, gameData);

                // Parse game data - original protocol (first character is message type)
                char msgType = gameData[0];

                // A seat we speak for has already had this move simulated
                // locally -- the message is the announcement of it, not news.
                // Replaying it would run the shot twice.
                //
                // That reasoning only covers messages that describe the
                // contents of the SENDER's own board -- see
                // IsConnectionLevelOpcode for the ones it does not, and why
                // they must go through. 'g' is neither: it is a malus attack
                // aimed at a *different* board, so a hosted bot's own 'g'
                // (arriving here on our main connection, since the bot's
                // separate socket is the only one the server excludes from
                // the relay) must reach the handler below or every attack a
                // bot lands is silently dropped.
                if (msgType != 'g' && !IsConnectionLevelOpcode(msgType) && OwnsSenderId(senderId)) {
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                 "Ignoring a message from a seat we own (ID=%d)", senderId);
                    continue;
                }

                // Bubble-sync messages from the leader (SyncNetworkLevel) are
                // not gameplay mutations: they are routed to syncQueue for the
                // level-sync wait and are R6b's concern, so they stay here and are
                // neither captured nor replayed. See docs/REPLAY_PROGRESS.md (R6a).
                if (msgType == 'b' || msgType == 'N' || msgType == 'T') {
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                 "Routing bubble-sync message '%c' to syncQueue", msgType);
                    netClient->PushSyncMessage(msg);
                    continue;
                }

                // Everything that reaches ApplyInboundGameMessage() was actually
                // applied this step; recording it here means replay never has to
                // reproduce the ownership filter or the socket read.
                stepInboundEvents.push_back({senderId, std::string(gameData)});
                ApplyInboundGameMessage(senderId, std::string(gameData));
            }
        } else if (msg.find("GAME_START") == 0) {
            SDL_Log("Network game starting!");
        } else if (msg.find("PLAYER_PART") == 0) {
            SDL_Log("Opponent left the game");
        }
    }
}
