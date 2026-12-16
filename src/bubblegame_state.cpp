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
#include "worldscores.h"
#include "menulist.h"
#include "localmultiplayer_settings.h"

#include <fstream>
#include <sstream>
#include <set>
#include <queue>
#include <map>

#include <cmath>
#include <algorithm>
#include "bubblegame_internal.h"

std::vector<int> BubbleGame::LivingOpponentsOf(const BubbleArray &attacker) const {
    // Who this board's attacks can land on: everyone still alive except the
    // attacker itself and, in team mode, its own side. Written against the
    // attacker rather than array 0 because a bot attacks from its own board
    // and its own team, not the player's.
    std::vector<int> opponents;
    const int attackerIdx = attacker.playerAssigned;
    const int attackerTeam = currentSettings.playerTeams[attackerIdx];
    for (int i = 0; i < currentSettings.playerCount; i++) {
        if (i == attackerIdx) continue;
        if (bubbleArrays[i].playerState != BubbleArray::PlayerState::ALIVE) continue;
        // Teammates are spared; everyone else is fair game. Two players who
        // are both on no team are not teammates (AreTeammates), so free
        // agents still attack each other.
        if (AreTeammates(currentSettings.playerTeams[i], attackerTeam)) continue;
        opponents.push_back(i);
    }
    return opponents;
}

void BubbleGame::SendMalusToOpponent(int malusCount, const BubbleArray &attacker) {
    if (!currentSettings.networkGame) return;
    // Who is attacking. Was implicitly array 0 throughout: a bot this client
    // hosts attacks on its own behalf, from its own board, over its own
    // connection, and its stats belong to it rather than to the player.
    const int attackerIdx = attacker.playerAssigned;
    if (!OwnsArray(attacker)) return;

    // >5-player royale mini-board blink: 2 full cycles of the render's 20-frame
    // blink period (bubblegame_render.cpp) at 60fps.
    const int kAttackFlashDurationFrames = 40;

    NetworkClient* netClient = NetworkClient::Instance();
    // Live play needs a real connection to send over. Playback performs the
    // exact same bookkeeping (rSent, lastAttackerIdx, the attack-flash timer)
    // without one: the sends themselves are suppressed by
    // SendGameDataFor()'s EffectsEnabled() gate, and the target nicknames come
    // from the recorded boards (any lobby-id fallback is only a last resort for
    // a nickname that was never captured). Requiring IsConnected() here would
    // silently drop the local side of every attack during a replay, desyncing
    // rSent/lastAttackerIdx from the live run. See docs/REPLAY_PROGRESS.md (R6a).
    if (EffectsEnabled() &&
        (!netClient || !netClient->IsConnected() || netClient->GetState() != IN_GAME)) {
        return;
    }

    // Original logic at frozen-bubble line 1204-1227
    // Two modes:
    // 1. Split malus to ALL living opponents (default)
    // 2. Send ALL malus to ONE specific target (single player targetting mode)

    // Count living opponents (exclude local player at array 0, and teammates in team mode)
    std::vector<int> livingOpponents = LivingOpponentsOf(attacker);

    if (livingOpponents.empty()) {
        SDL_Log("No living opponents to send malus to");
        return;
    }

    // Battle royale (>5 players alive): malus always goes to ONE opponent (Tetris-99
    // model). Splitting is disabled -- ceil(count/N) to every living opponent would
    // inject up to 19x the malus. Manual target if selected, else random. This is
    // independent of the singlePlayerTargetting toggle (a host setting that only
    // controls the <=5-alive split-vs-single UI/behavior below) since a >5-alive round
    // must never reach the N-way split loop regardless of that flag. Re-evaluated live
    // every call (not a static room-size check) so the game correctly falls back to
    // split/manual-target rules once the field thins to <=5 survivors.
    {
        int livingPlayers = 0;
        for (int i = 0; i < currentSettings.playerCount; i++) {
            if (bubbleArrays[i].playerState == BubbleArray::PlayerState::ALIVE) livingPlayers++;
        }
        if (currentSettings.networkGame && livingPlayers > 5) {
            // sendMalusToOne is the target the player picked on their own
            // screen; a bot has no such intent and picks at random.
            bool randomPick = (attackerIdx != 0 || sendMalusToOne == -1);
            if (!randomPick &&
                !(sendMalusToOne >= 1 && sendMalusToOne < currentSettings.playerCount &&
                  bubbleArrays[sendMalusToOne].playerState == BubbleArray::PlayerState::ALIVE)) {
                // Manual target is stale (died or otherwise invalid) -- re-roll like the random case.
                randomPick = true;
            }
            int target = randomPick ? livingOpponents[rng.Range(0, (int)livingOpponents.size() - 1)]
                                     : sendMalusToOne;

            std::string targetNick = bubbleArrays[target].playerNickname;
            int resolvedTarget = target;

            // Fallback to lobbyPlayerId if nickname is empty
            if (targetNick.empty()) {
                int lobbyId = bubbleArrays[target].lobbyPlayerId;
                if (lobbyId >= 0 && netClient) {
                    targetNick = netClient->GetPlayerNickname(lobbyId);
                    SDL_Log("Using fallback nickname '%s' from lobbyPlayerId %d for target array %d",
                           targetNick.c_str(), lobbyId, target);
                }
            }

            // Final fallback: generate a nickname
            if (targetNick.empty()) {
                int lobbyId = bubbleArrays[target].lobbyPlayerId;
                char fallbackNick[32];
                if (lobbyId >= 0) {
                    snprintf(fallbackNick, sizeof(fallbackNick), "player%d", lobbyId);
                } else {
                    snprintf(fallbackNick, sizeof(fallbackNick), "player%d", target);
                }
                targetNick = fallbackNick;
            }

            // If even the chosen target somehow resolved to an empty nick (shouldn't
            // happen given the fallback cascade above), try the other living opponents.
            if (targetNick.empty()) {
                for (int opp : livingOpponents) {
                    if (opp == target) continue;
                    std::string nick = bubbleArrays[opp].playerNickname;
                    if (nick.empty() && bubbleArrays[opp].lobbyPlayerId >= 0) {
                        nick = netClient->GetPlayerNickname(bubbleArrays[opp].lobbyPlayerId);
                    }
                    if (!nick.empty()) { targetNick = nick; resolvedTarget = opp; break; }
                }
            }

            if (!targetNick.empty()) {
                char malusMsg[128];
                snprintf(malusMsg, sizeof(malusMsg), "g%s:%d", targetNick.c_str(), malusCount);
                SendGameDataFor(attacker, malusMsg);
                bubbleArrays[attackerIdx].rSent += malusCount;  // Stats: malus sent (focus-fire)
                bubbleArrays[resolvedTarget].rRecv += malusCount;  // Stats: locally credit target's Rcv
                bubbleArrays[resolvedTarget].attackFlashFramesLeft = kAttackFlashDurationFrames;
                // Kill attribution: the sender never sees its own 'g' echoed back, so
                // credit this locally too, same as the Rcv stat above.
                bubbleArrays[resolvedTarget].lastAttackerIdx = attackerIdx;
            }
            if (randomPick) sendMalusToOne = -1;  // re-roll on the next attack
            return;
        }
    }

    // Single player targeting mode: send all malus to ONE opponent only when the player has
    // actively selected a target (original lines 1217-1227). With no target selected
    // (sendMalusToOne == -1), fall through to splitting among all living opponents — matching
    // the original (line 1204: "if (!sendmalustoone) { split }").
    //
    // An attacker who is on a team always splits, as team mode always did:
    // their malus is the team's, not theirs to aim. An attacker on no team is
    // playing for themselves and may aim it, which is what this used to mean
    // by "not in team mode" back when that was a property of the whole game
    // rather than of each player.
    if (currentSettings.singlePlayerTargetting &&
        currentSettings.playerTeams[attackerIdx] == kNoTeam &&
        attackerIdx == 0 && sendMalusToOne != -1) {
        if (sendMalusToOne < currentSettings.playerCount &&
            bubbleArrays[sendMalusToOne].playerState == BubbleArray::PlayerState::ALIVE) {
            std::string targetNick = bubbleArrays[sendMalusToOne].playerNickname;

            // Fallback to lobbyPlayerId if nickname is empty
            if (targetNick.empty()) {
                int lobbyId = bubbleArrays[sendMalusToOne].lobbyPlayerId;
                if (lobbyId >= 0 && netClient) {
                    targetNick = netClient->GetPlayerNickname(lobbyId);
                    SDL_Log("Using fallback nickname '%s' from lobbyPlayerId %d for target array %d",
                           targetNick.c_str(), lobbyId, sendMalusToOne);
                }
            }

            // Final fallback: generate a nickname
            if (targetNick.empty()) {
                int lobbyId = bubbleArrays[sendMalusToOne].lobbyPlayerId;
                char fallbackNick[32];
                if (lobbyId >= 0) {
                    snprintf(fallbackNick, sizeof(fallbackNick), "player%d", lobbyId);
                } else {
                    snprintf(fallbackNick, sizeof(fallbackNick), "player%d", sendMalusToOne);
                }
                targetNick = fallbackNick;
            }

            if (!targetNick.empty()) {
                char malusMsg[128];
                snprintf(malusMsg, sizeof(malusMsg), "g%s:%d", targetNick.c_str(), malusCount);
                SDL_Log("Targeting: Sending all %d malus to %s (array %d)",
                        malusCount, targetNick.c_str(), sendMalusToOne);
                SendGameDataFor(attacker, malusMsg);
                bubbleArrays[attackerIdx].rSent += malusCount;  // Stats: malus sent (focus-fire)
                bubbleArrays[sendMalusToOne].attackFlashFramesLeft = kAttackFlashDurationFrames;
                bubbleArrays[sendMalusToOne].lastAttackerIdx = attackerIdx;
                return;
            }
        }
        // Target died/invalid - fall through to split mode
        sendMalusToOne = -1;
    }

    // Divide malus equally among living opponents (original line 1207)
    // Use ceiling division: int($numb/(@living-1) + 0.99)
    int malusPerOpponent = (malusCount + livingOpponents.size() - 1) / livingOpponents.size();

    SDL_Log("Sending malus: %d total split to %zu opponents = %d per opponent",
            malusCount, livingOpponents.size(), malusPerOpponent);

    // Send 'g' message to each living opponent (original line 1208-1215)
    // Format: g{opponentNick}:{count}
    // Use lobbyPlayerId for more reliable targeting when nicknames might be empty/duplicate
    for (int opponentIdx : livingOpponents) {
        std::string targetNick = bubbleArrays[opponentIdx].playerNickname;

        // Fallback to lobbyPlayerId if nickname is empty
        if (targetNick.empty()) {
            int lobbyId = bubbleArrays[opponentIdx].lobbyPlayerId;
            if (lobbyId >= 0 && netClient) {
                targetNick = netClient->GetPlayerNickname(lobbyId);
                SDL_Log("Using fallback nickname '%s' from lobbyPlayerId %d for array %d",
                       targetNick.c_str(), lobbyId, opponentIdx);
            }
        }

        // Final fallback: use "player{lobbyId}" format
        if (targetNick.empty()) {
            int lobbyId = bubbleArrays[opponentIdx].lobbyPlayerId;
            if (lobbyId >= 0) {
                char fallbackNick[32];
                snprintf(fallbackNick, sizeof(fallbackNick), "player%d", lobbyId);
                targetNick = fallbackNick;
            } else {
                char fallbackNick[32];
                snprintf(fallbackNick, sizeof(fallbackNick), "player%d", opponentIdx);
                targetNick = fallbackNick;
            }
            SDL_Log("Using generated nickname '%s' for array %d (no lobbyPlayerId)",
                   targetNick.c_str(), opponentIdx);
        }

        char malusMsg[128];
        snprintf(malusMsg, sizeof(malusMsg), "g%s:%d", targetNick.c_str(), malusPerOpponent);
        SDL_Log("  -> Sending %d malus to %s (array %d, lobbyId=%d)",
                malusPerOpponent, targetNick.c_str(), opponentIdx,
                bubbleArrays[opponentIdx].lobbyPlayerId);
        SendGameDataFor(attacker, malusMsg);
        bubbleArrays[attackerIdx].rSent += malusPerOpponent;  // Stats: malus sent (split among opponents)
        // Split hits every living opponent at once, so all of their boards blink together.
        bubbleArrays[opponentIdx].attackFlashFramesLeft = kAttackFlashDurationFrames;
        bubbleArrays[opponentIdx].lastAttackerIdx = attackerIdx;
    }
}

// Set single player malus targeting (original: sub set_sendmalustoone at line 1330)
// opponentIdx: 1-4 = target that opponent's bubbleArrays slot, -1 = clear (split to all)
void BubbleGame::SetSendMalusToOne(int opponentIdx) {
    sendMalusToOne = opponentIdx;
    playerTargeting[0] = opponentIdx;

    NetworkClient* netClient = NetworkClient::Instance();
    if (!netClient || !netClient->IsConnected() || !EffectsEnabled()) return;

    if (opponentIdx == -1) {
        // Clear targeting - broadcast to all so they remove the "attacking me" indicator
        netClient->SendGameData("A");
        SDL_Log("Cleared malus target (sending to all)");
    } else if (opponentIdx < currentSettings.playerCount &&
               bubbleArrays[opponentIdx].playerState == BubbleArray::PlayerState::ALIVE) {
        const std::string& nick = bubbleArrays[opponentIdx].playerNickname;
        if (!nick.empty()) {
            char aMsg[128];
            snprintf(aMsg, sizeof(aMsg), "A%s", nick.c_str());
            netClient->SendGameData(aMsg);
            SDL_Log("Set malus target to %s (array %d)", nick.c_str(), opponentIdx);
        }
    }
    ReRankNetView();  // the target is rank 1, so auto mode pulls it on screen
}

void BubbleGame::ProcessMalusQueue(BubbleArray &bArray, int currentFrame) {
    if (!currentSettings.networkGame && !currentSettings.mpTraining && currentSettings.playerCount < 2) return;
    if (bArray.malusQueue.empty()) return;

    const int MALUS_FREEZE_FRAMES = 20;  // Wait 20 frames after receiving malus (original line 2219)
    const int MAX_MALUS_BUBBLES = 7;     // Max 7 malus bubbles falling at once

    // Count currently falling malus bubbles for this player
    int fallingMalusCount = 0;
    for (const auto &mb : malusBubbles) {
        if (mb.assignedArray == bArray.playerAssigned && !mb.shouldClear) {
            fallingMalusCount++;
        }
    }

    // Check if we can process malus from queue (original line 2227)
    if (bArray.malusQueue.empty() ||
        currentFrame <= bArray.malusQueue[0] + MALUS_FREEZE_FRAMES ||
        fallingMalusCount >= MAX_MALUS_BUBBLES) {
        return;
    }

    // Calculate top_of_cx: lowest bubble in each column (original line 2221-2226),
    // or -1 for a column that holds nothing -- see TopOccupiedRowInColumn.
    int top_of_cx[8];
    for (int col = 0; col < 8; col++) top_of_cx[col] = TopOccupiedRowInColumn(bArray, col);

    // Generate ALL malus bubbles at once (original while loop at line 2227)
    std::vector<MalusBubble> newMalusBubbles;
    while (!bArray.malusQueue.empty() &&
           currentFrame > bArray.malusQueue[0] + MALUS_FREEZE_FRAMES &&
           fallingMalusCount < MAX_MALUS_BUBBLES) {

        // Remove one malus from queue
        bArray.malusQueue.erase(bArray.malusQueue.begin());

        // Generate random bubble color (original: int(rand(@bubbles_images)) = 0..7)
        int bubbleId = rng.Range(0, bArray.numColors - 1);

        // Choose column (original line 2231-2240): int(rand(7)) = 0..6
        int cx = rng.Range(0, 6);

        // If column is full (stickY would exceed row 12), try adjacent columns
        // (original's noinstantdeath logic avoids placing on full columns)
        int attempts = 0;
        while (top_of_cx[cx] >= 12 && attempts < 7) {
            cx = (cx + 1) % 7;
            attempts++;
        }
        if (top_of_cx[cx] >= 12) {
            // All columns full - skip this malus
            fallingMalusCount--;
            continue;
        }

        // Calculate where bubble will stick (original line 2241-2243)
        int cy = 12;  // Always starts at row 12
        // One row below the column's lowest bubble; row 0 when it is empty.
        int stickY = top_of_cx[cx] + 1;

        // Update top_of_cx for next bubble in this column
        top_of_cx[cx] = stickY;

        // Calculate screen position (original calc_real_pos at line 2244)
        // Mini players use half bubble size
        bool isMini = (currentSettings.playerCount >= 3 && bArray.playerAssigned >= 1);
        int bubbleSize = isMini ? 16 : 32;
        int rowSize = bubbleSize * 7 / 8;  // 14 for mini, 28 for full
        int smallerSep = (cy % 2 == 0) ? 0 : bubbleSize / 2;
        float startX = (smallerSep + bubbleSize * cx) + bArray.bubbleOffset.x;
        float startY = (rowSize * cy) + bArray.bubbleOffset.y;

        MalusBubble malus = {
            bArray.playerAssigned,
            bubbleId,
            cx, cy,
            stickY,
            startX, startY,
            {(int)startX, (int)startY},
            false,
            false
        };

        newMalusBubbles.push_back(malus);
        fallingMalusCount++;
    }

    if (newMalusBubbles.empty()) return;

    // Sort by cx (original line 2252)
    std::sort(newMalusBubbles.begin(), newMalusBubbles.end(),
              [](const MalusBubble &a, const MalusBubble &b) { return a.cx < b.cx; });

    // Shift Y positions with spacing (original line 2253-2254)
    int shifting = 0;
    for (auto &malus : newMalusBubbles) {
        shifting += 7;
        int randomShift = rng.Range(0, 20);
        malus.posY += shifting + randomShift;
        malus.pos.y = (int)malus.posY;
    }

    // Add all to global list
    for (const auto &malus : newMalusBubbles) {
        malusBubbles.push_back(malus);
    }

    // Send ALL 'm' messages (original line 2255-2256)
    // Only boards owned by this client (local player or hosted bots) send messages,
    // and only in a live session.
    if (currentSettings.networkGame && OwnsArray(bArray) && EffectsEnabled()) {
        NetworkClient* netClient = NetworkClient::Instance();
        if (netClient && netClient->IsConnected()) {
            for (const auto &malus : newMalusBubbles) {
                char mMsg[64];
                snprintf(mMsg, sizeof(mMsg), "m%d:%d:%d:%d",
                         malus.bubbleId, malus.cx, malus.cy, malus.stickY);
                SDL_Log("Sending malus bubble: color=%d cx=%d cy=%d stickY=%d",
                        malus.bubbleId, malus.cx, malus.cy, malus.stickY);
                SendGameDataFor(bArray, mMsg);
            }
        }
    }

    PlaySFX("malus");
}

// Puzzle Bobble's round-clear bonus at a tenth of its size: 5000 for a level
// cleared in 5 seconds or less, 84 less for each whole second after that, and
// nothing from 65 seconds on (the arcade's is 50,000, -840/s, 440 at 64s).
// A tenth so a fast level still lands far under fb-server's points-per-level
// plausibility cap (HISCORE_MAX_POINTS_PER_LEVEL, 20,000).
int BubbleGame::TimeBonusFor(Uint32 levelMs) {
    const int secs = (int)(levelMs / 1000);
    if (secs <= 5) return 5000;
    if (secs >= 65) return 0;
    return 5000 - 84 * (secs - 5);
}

void BubbleGame::SubmitScore(BubbleArray &bArray) {
    // Playback keeps the in-memory score but never writes the highscore table
    // or campaign progress. See the SessionMode boundary in bubblegame.h.
    if (!EffectsEnabled()) return;
    SDL_Log("Level %d completed with score: %d", curLevel, bArray.score);
    if (currentSettings.networkGame || currentSettings.playerCount > 1) return;  // Only track 1P levelset scores
    if (!RunCountsForScores()) return;  // aim guide on: no highscores

    SDL_Log("SubmitScore: getting elapsed time");
    float elapsedSeconds = (SDL_GetTicks() - FrozenBubble::Instance()->startTime) / 1000.0f;
    SDL_Log("SubmitScore: elapsedSeconds=%.1f, getting hm instance", elapsedSeconds);
    HighscoreManager* hm = HighscoreManager::Instance();
    SDL_Log("SubmitScore: calling AppendToLevels, savedLevelGrid rows: %zu", savedLevelGrid.size());
    for (size_t i = 0; i < savedLevelGrid.size(); i++)
        SDL_Log("  row %zu: %zu cells", i, savedLevelGrid[i].size());

    // Store current level grid for highscore display
    hm->AppendToLevels(savedLevelGrid, curLevel);
    SDL_Log("SubmitScore: AppendToLevels done");

    // Check if this qualifies as a top-10 score and save it, in whichever
    // table this run locked to. Unset (no shot fired at all -- e.g. clearing
    // a level with bubbles already in flight from the previous one) falls
    // back to the keyboard/gamepad table rather than silently dropping the
    // result.
    HighscoreManager::InputMethod method =
        (scoringInputMethod == ScoringInputMethod::Mouse) ? HighscoreManager::InputMethod::Mouse
                                                            : HighscoreManager::InputMethod::Keyboard;
    // The world board (worldscores.h) takes only runs from level 1 of the
    // standard set -- a custom start level would put "level 60" on the board
    // for a run that began at 50. Every level cleared updates the run's
    // pending best; worldscores sends it once the player is out of the game.
    if (runEligibleForWorld)
        worldscores::RecordRun((int)method, curLevel, (int)(elapsedSeconds * 1000.0f), runShots);
    RecordWorldLife(bArray);

    if (hm->CheckAndAddScore(curLevel, elapsedSeconds, method, runShots)) {
        pendingHighscore = true;
        SDL_Log("New high score! Level %d in %.1fs", curLevel, elapsedSeconds);
    }
    SDL_Log("SubmitScore: done");
}

bool BubbleGame::ArcadeContinueApplies() const {
    // The classic solo campaign only (default levelset or a custom start
    // level; not random levels, training or network): those other modes don't
    // treat curLevel as campaign progress, so "start over" would not mean the
    // same thing there.
    return EffectsEnabled() && !currentSettings.networkGame && currentSettings.playerCount == 1 &&
           !currentSettings.localMultiplayer && !currentSettings.randomLevels &&
           !currentSettings.mpTraining;
}

bool BubbleGame::ContinueHasHighscores() const {
    return worldscores::WebUrl()[0] != '\0';
}

void BubbleGame::OpenOnlineHighscores() {
    // The furthest-level board, both inputs: the one a campaign run that has
    // just ended is ranked on. The prompt stays up for when the player is back.
    PlaySFX("menu_selected");
    const std::string url = std::string(worldscores::WebUrl()) + "#level";
    if (!openUrl(url.c_str()))
        SDL_Log("Continue prompt: SDL_OpenURL failed: %s", SDL_GetError());
}

void BubbleGame::ShowContinueAd() {
#ifdef __ANDROID__
    SDL_SendAndroidMessage(0x8001, 0);   // AdsManager.showLobbyAd: honours "ads removed"
#endif
}

bool BubbleGame::LevelBreakAdApplies(int clearedLevel) const {
    // Live solo games only (campaign, a picked start level, random levels),
    // as for the shot count: not training, local or network play. Counted by
    // the level number, so a run started at level 25 gets its first at 30.
    // AdsManager still keeps ads at least three minutes apart.
    return EffectsEnabled() && ShowsShotCount() && clearedLevel > 0 &&
           clearedLevel % kLevelAdEvery == 0;
}

void BubbleGame::ResolveContinuePrompt(bool startOver) {
    // The in-game menu's RESTART LEVEL comes through here too, with no prompt
    // up: only a CONTINUE chosen on the death card is an ad break.
    const bool afterDeath = continuePrompt;
    continuePrompt = false;
    bubbleArrays[0].score = 0;
    PlaySFX("menu_selected");
    if (startOver) {
        // A new run from level 1: its own clock, and eligible for the world
        // board even if the game was first started from a later level.
        curLevel = 1;
        FrozenBubble::Instance()->startTime = SDL_GetTicks();
        runEligibleForWorld = true;
        runUsedContinue = false;
        runShots = 0;
        skipShotHintPending = true;   // a new run opens with the hint again
        skipShotHintStartMs = 0;
    } else {
        // Continue leaves startTime and runShots alone: the run keeps
        // counting, but no longer for the highscore tables
        // (RunCountsForScores).
        runUsedContinue = true;
        if (afterDeath) continueAd();
    }
    ReloadGame(curLevel);
}

void BubbleGame::RecordWorldLife(const BubbleArray &bArray) {
    // Same gates as SubmitScore()'s world-board run: live play, a classic run
    // from level 1.
    if (!EffectsEnabled() || !runEligibleForWorld || !RunCountsForScores()) return;
    const int track = scoringInputMethod == ScoringInputMethod::Mouse
                          ? (int)HighscoreManager::InputMethod::Mouse
                          : (int)HighscoreManager::InputMethod::Keyboard;
    const Uint64 elapsedMs = SDL_GetTicks() - FrozenBubble::Instance()->startTime;
    worldscores::RecordLife(track, bArray.score, curLevel, (int)elapsedMs, runShots);
}

// Count living players (original: sub living_players() at line 600)
// Original checks: !$pdata{$::p_}{left} && $pdata{$::p_}{state} eq 'ingame'
int BubbleGame::CountLivingPlayers() {
    int livingCount = 0;
    SDL_Log("CountLivingPlayers: Checking %d players", currentSettings.playerCount);
    for (int i = 0; i < currentSettings.playerCount; i++) {
        bool isAlive = (bubbleArrays[i].playerState == BubbleArray::PlayerState::ALIVE);
        SDL_Log("  Player %d: state=%d (0=ALIVE,1=LOST,2=LEFT), isAlive=%d, lobbyId=%d",
                i, (int)bubbleArrays[i].playerState, isAlive, bubbleArrays[i].lobbyPlayerId);
        if (isAlive) {
            livingCount++;
        }
    }
    SDL_Log("  Total living: %d", livingCount);
    return livingCount;
}

int BubbleGame::CountLivingTeams() {
    // Sides still standing, not distinct team numbers: two survivors who are
    // both on no team are two sides, not one. Inserting their shared kNoTeam
    // into a set would have collapsed them into a single "team" and ended the
    // round with both declared winners -- see CountFactions (netteams.h).
    int aliveTeams[MAX_NET_PLAYERS];
    int n = 0;
    for (int i = 0; i < currentSettings.playerCount; i++) {
        if (bubbleArrays[i].playerState == BubbleArray::PlayerState::ALIVE)
            aliveTeams[n++] = currentSettings.playerTeams[i];
    }
    return CountFactions(aliveTeams, n);
}

bool BubbleGame::HasDepartedPlayers() const {
    for (int i = 0; i < currentSettings.playerCount; ++i) {
        if (bubbleArrays[i].playerState == BubbleArray::PlayerState::LEFT)
            return true;
    }
    return false;
}

int BubbleGame::CountConnectedPlayers() const {
    int connected = 0;
    for (int i = 0; i < currentSettings.playerCount; ++i) {
        if (bubbleArrays[i].playerState != BubbleArray::PlayerState::LEFT)
            ++connected;
    }
    return connected;
}

int BubbleGame::CountConnectedTeams() const {
    // Same faction rule as CountLivingTeams, over who is still connected.
    int connectedTeams[MAX_NET_PLAYERS];
    int n = 0;
    for (int i = 0; i < currentSettings.playerCount; ++i) {
        if (bubbleArrays[i].playerState != BubbleArray::PlayerState::LEFT)
            connectedTeams[n++] = currentSettings.playerTeams[i];
    }
    return CountFactions(connectedTeams, n);
}

void BubbleGame::UpdateDepartureMatchTermination() {
    const bool abandonedRound =
        !currentSettings.continueWhenPlayersLeave && HasDepartedPlayers();
    // One rule for both cases now: a match needs two sides. With nobody on a
    // team every player is their own side, so this is the old
    // CountConnectedPlayers() < 2 exactly -- see CountFactions.
    const bool insufficientOpponents = CountConnectedTeams() < 2;
    if (abandonedRound || insufficientOpponents) {
        gameMatchOver = true;
        waitingForOpponentNewGame = false;
        opponentReadyForNewGame = false;
    }
}

void BubbleGame::HandlePlayerDeparture(int playerIdx) {
    if (playerIdx < 0 || playerIdx >= currentSettings.playerCount) return;

    BubbleArray& player = bubbleArrays[playerIdx];
    if (player.playerState == BubbleArray::PlayerState::LEFT) return;

    SDL_Log("Marking player array %d (lobbyId=%d) as LEFT (disconnected)",
            playerIdx, player.lobbyPlayerId);
    player.playerState = BubbleArray::PlayerState::LEFT;
    player.penguinSprite.PlayAnimation(11);

    if (sendMalusToOne == playerIdx) SetSendMalusToOne(-1);
    attackingMe.erase(std::remove(attackingMe.begin(), attackingMe.end(), playerIdx),
                      attackingMe.end());
    playerTargeting[playerIdx] = -1;

    if (connectedPlayerCount > 0) --connectedPlayerCount;
    SDL_Log("connectedPlayerCount now %d", connectedPlayerCount);
    MigrateLeadAfterDeparture(player.playerNickname);
    ReRankNetView();
    ResolveRoundOutcome(-1, RoundWinCause::Departure, false);
}

// The room's creator generates every round's level (SyncNetworkLevel); when
// they leave mid-match the others used to wait out the next round's sync and
// land on the title screen. Instead the lead passes to the remaining human
// with the lowest player id -- the original's own is_leader() rule
// (bin/frozen-bubble), which every client applies to the same roster, so
// they all agree without a message. Bots are skipped: they are the old
// creator's, and leave with it.
void BubbleGame::MigrateLeadAfterDeparture(const std::string& departedNick) {
    if (!currentSettings.networkGame || !EffectsEnabled()) return;
    NetworkClient* nc = NetworkClient::Instance();
    if (!nc || departedNick.empty() || nc->RoomCreator() != departedNick) return;
    std::string next;
    int nextId = -1;
    for (int i = 0; i < currentSettings.playerCount; ++i) {
        const BubbleArray& p = bubbleArrays[i];
        if (p.playerState == BubbleArray::PlayerState::LEFT) continue;
        if (p.playerNickname.empty() || p.playerNickname == departedNick || p.lobbyPlayerId < 0) continue;
        if (IsLobbyBotNick(p.playerNickname)) continue;
        if (nextId < 0 || p.lobbyPlayerId < nextId) { nextId = p.lobbyPlayerId; next = p.playerNickname; }
    }
    if (!next.empty()) nc->SetRoomCreator(next);
}

void BubbleGame::ApplyPlayerLoss(BubbleArray& player) {
    if (player.playerState != BubbleArray::PlayerState::ALIVE) return;

    SDL_Log("ApplyPlayerLoss: player %d lost", player.playerAssigned);
    player.playerState = BubbleArray::PlayerState::LOST;
    player.penguinSprite.PlayAnimation(11);
    PlaySFX("lose");

    if (player.lastAttackerIdx >= 0 &&
        player.lastAttackerIdx < currentSettings.playerCount) {
        bubbleArrays[player.lastAttackerIdx].rKills++;
    }

    if (currentSettings.networkGame && currentSettings.playerCount > 5) {
        if (player.playerAssigned == 0 || sendMalusToOne == player.playerAssigned) {
            SetSendMalusToOne(-1);
        }
    }
    ReRankNetView();
}

void BubbleGame::ResolveDangerZoneLosses() {
    bool changed = false;
    for (int i = 0; i < currentSettings.playerCount; ++i) {
        BubbleArray& player = bubbleArrays[i];
        if (!player.bubbleOnDanger() ||
            player.playerState != BubbleArray::PlayerState::ALIVE) {
            continue;
        }

        SDL_Log("Player %d hit danger zone", i);
        if (!currentSettings.networkGame || i == 0) {
            panelRct = {SCREEN_CENTER_X - 173, 480 - 248, 345, 124};
            player.curLaunchRct = {
                player.curLaunchRct.x - 1, player.curLaunchRct.y - 1, 34, 48};
        }
        ApplyPlayerLoss(player);
        changed = true;
    }

    if (changed) {
        ResolveRoundOutcome(
            -1, RoundWinCause::Elimination, currentSettings.networkGame);
    }
}

void BubbleGame::ResolveRoundOutcome(int assertedWinnerIdx,
                                     RoundWinCause cause,
                                     bool sendNetworkFinish) {
    if (gameFinish) {
        // A later clear observation may enrich the presentation metadata, but
        // no later observation may replace or re-credit a committed outcome.
        if (assertedWinnerIdx >= 0)
            CommitRoundWin(assertedWinnerIdx, cause, false);
        UpdateDepartureMatchTermination();
        return;
    }

    if (assertedWinnerIdx >= 0) {
        CommitRoundWin(assertedWinnerIdx, cause, sendNetworkFinish);
        return;
    }

    const int living = CountLivingPlayers();
    if (living == 0) {
        FinishRoundAsDraw();
        return;
    }

    const bool onePlayer = living == 1;
    // Unconditional: one surviving side ends the round. Where nobody is on a
    // team this can only be true when one player is left, so it says the same
    // thing the teamMode gate used to.
    const bool oneTeam = CountLivingTeams() == 1;
    if (!onePlayer && !oneTeam) return;

    for (int i = 0; i < currentSettings.playerCount; ++i) {
        if (bubbleArrays[i].playerState == BubbleArray::PlayerState::ALIVE) {
            CommitRoundWin(i, cause, sendNetworkFinish);
            return;
        }
    }
}

void BubbleGame::CommitRoundWin(int winnerIdx,
                                RoundWinCause cause,
                                bool sendNetworkFinish) {
    if (gameFinish) {
        if (roundWinnerIdx == winnerIdx && cause == RoundWinCause::Clear)
            wonByClearing = true;
        return;
    }

    gameFinish = true;
    roundWinnerIdx = winnerIdx;
    wonByClearing = cause == RoundWinCause::Clear;
    panelRct = {SCREEN_CENTER_X - 173, 480 - 289, 329, 159};

    if (cause == RoundWinCause::Clear) {
        PlaySFX("lose");
        PlaySFX("applause");
    }

    // The winner always wins; their surviving teammates win with them. A
    // winner on no team has none, so this is a solo win -- the case the old
    // !teamMode branch handled separately. AreTeammates is what keeps two
    // unaffiliated survivors from being read as a winning pair.
    std::vector<int> winners;
    winners.push_back(winnerIdx);
    const int winningTeam = currentSettings.playerTeams[winnerIdx];
    for (int i = 0; i < currentSettings.playerCount; ++i) {
        if (i == winnerIdx) continue;
        if (bubbleArrays[i].playerState == BubbleArray::PlayerState::ALIVE &&
            AreTeammates(currentSettings.playerTeams[i], winningTeam)) {
            winners.push_back(i);
        }
    }

    const bool abandonedRound =
        !currentSettings.continueWhenPlayersLeave && HasDepartedPlayers();

    for (int idx : winners) {
        BubbleArray& winner = bubbleArrays[idx];
        winner.mpWinner = true;
        winner.penguinSprite.PlayAnimation(10);
        if (!abandonedRound) winner.winCount++;
    }

    if (!abandonedRound) {
        if (winnerIdx == 0) winsP1++;
        else winsP2++;
    }
    Update2PText();
    UpdatePlayerNameWinText();
    ReportTournamentResult(bubbleArrays[winnerIdx].playerNickname);

    UpdateDepartureMatchTermination();
    if (!abandonedRound && currentSettings.victoriesLimit > 0) {
        for (int idx : winners) {
            if (bubbleArrays[idx].winCount >= currentSettings.victoriesLimit) {
                gameMatchOver = true;
                SDL_Log("Match over! Player %d reached %d victories",
                        idx, currentSettings.victoriesLimit);
                break;
            }
        }
    }

    if (sendNetworkFinish &&
        bubbleArrays[winnerIdx].playerState != BubbleArray::PlayerState::LEFT) {
        // Announced by whoever simulates the winning board -- the player for
        // their own, or the host on behalf of a bot it is running.
        {
            std::string finishMessage = "F" + bubbleArrays[winnerIdx].playerNickname;
            SendGameDataFor(bubbleArrays[winnerIdx], finishMessage.c_str());
            SDL_Log("Sent win notification: %s",
                    bubbleArrays[winnerIdx].playerNickname.c_str());
        }
    }
}

// --- Race / Timed (gamemode.h) -------------------------------------------

void BubbleGame::ResetModeState() {
    modeTimerStart = 0;
    modeTimerExpired = false;
    modeTimerDeadline = 0;
    for (int i = 0; i < MAX_NET_PLAYERS; i++) {
        lastSentPopped[i] = 0;
        finalPoppedReported[i] = false;
    }
}

void BubbleGame::BroadcastPoppedCounts() {
    // Runs in every network multiplayer mode, not just the two that rank by
    // pops: the live popped HUD is shown in all of them, and without this a
    // remote player's count would sit at 0 until their end-of-round 'S'.
    //
    // Cheap despite being called every frame -- rPopped only moves when a shot
    // pops something, so this sends at most once per shot and nothing at all
    // in between.
    if (!currentSettings.networkGame) return;
    if (currentSettings.playerCount < 2) return;

    for (int i = 0; i < currentSettings.playerCount; i++) {
        BubbleArray &arr = bubbleArrays[i];
        if (!OwnsArray(arr)) continue;
        if (arr.rPopped == lastSentPopped[i]) continue;
        lastSentPopped[i] = arr.rPopped;
        char msg[24];
        snprintf(msg, sizeof(msg), "P%d:0", arr.rPopped);
        SendGameDataFor(arr, msg);
    }
}

void BubbleGame::CheckRaceTarget() {
    if (currentSettings.gameMode != GameMode::Race) return;
    if (gameFinish || currentSettings.playerCount < 2) return;

    // Only boards this client simulates can announce a Race win, exactly as
    // only the owner announces a Clear win. A remote player who reaches the
    // target tells us so with their own 'F'; deciding it here off their synced
    // count would race their announcement and could credit a different winner
    // on each client. CommitRoundWin ignores every 'F' after the first, so the
    // announcement that arrives first is the one that stands.
    for (int i = 0; i < currentSettings.playerCount; i++) {
        BubbleArray &arr = bubbleArrays[i];
        if (!OwnsArray(arr)) continue;
        if (arr.playerState != BubbleArray::PlayerState::ALIVE) continue;
        if (arr.rPopped < currentSettings.raceTarget) continue;
        SDL_Log("Race target reached: array %d popped %d/%d",
                i, arr.rPopped, currentSettings.raceTarget);
        ResolveRoundOutcome(i, RoundWinCause::Target, currentSettings.networkGame);
        return;
    }
}

int BubbleGame::TimedSecondsRemaining() const {
    if (currentSettings.gameMode != GameMode::Timed) return 0;
    if (modeTimerStart == 0) return currentSettings.timedSeconds;
    const Uint32 limit = (Uint32)currentSettings.timedSeconds * 1000u;
    const Uint32 elapsed = stepGameClockMs - modeTimerStart;
    if (elapsed >= limit) return 0;
    return (int)((limit - elapsed + 999u) / 1000u);
}

int BubbleGame::LeadingPopper() const {
    // Ranks whole sides, not individuals: teammates pool their pops, so the
    // side with the higher total takes the round and CommitRoundWin extends
    // the win to the rest of that team. With nobody on a team every player is
    // their own side and this reduces to "most pops wins", which is what a
    // free-for-all Timed round should do.
    //
    // Players who died are still ranked on the count they froze at -- being
    // eliminated in Timed mode costs you the rest of the clock, not the
    // bubbles you already popped. Only players who disconnected drop out of
    // the reckoning entirely.
    int bestTotal = -1;
    int bestLeader = -1;      // nominal winner: highest individual on the top side
    int bestLeaderPopped = -1;
    bool tied = false;

    for (int i = 0; i < currentSettings.playerCount; i++) {
        const BubbleArray &arr = bubbleArrays[i];
        if (arr.playerState == BubbleArray::PlayerState::LEFT) continue;

        const int team = currentSettings.playerTeams[i];
        int total = 0, leader = i, leaderPopped = -1;
        for (int j = 0; j < currentSettings.playerCount; j++) {
            const BubbleArray &other = bubbleArrays[j];
            if (other.playerState == BubbleArray::PlayerState::LEFT) continue;
            if (j != i && !AreTeammates(currentSettings.playerTeams[j], team)) continue;
            total += other.rPopped;
            if (other.rPopped > leaderPopped) { leaderPopped = other.rPopped; leader = j; }
        }

        if (total > bestTotal) {
            bestTotal = total;
            bestLeader = leader;
            bestLeaderPopped = leaderPopped;
            tied = false;
        } else if (total == bestTotal && bestLeader >= 0 &&
                   !AreTeammates(currentSettings.playerTeams[bestLeader], team)) {
            // Two different sides level on pops. Keep scanning rather than
            // returning here: a third side may still be ahead of both.
            tied = true;
        }
    }

    (void)bestLeaderPopped;
    return tied ? -1 : bestLeader;
}

void BubbleGame::UpdateTimedRound() {
    if (currentSettings.gameMode != GameMode::Timed) return;
    if (gameFinish || currentSettings.playerCount < 2) return;

    // How long the leader waits for a straggler's final count before ranking
    // on what it has, and how much longer than that everyone else waits for
    // the leader's verdict before ranking for themselves. The second window
    // exists for the case where the leader disconnected mid-round: with no
    // verdict coming, each client falls back to the same computation off the
    // same final counts, which is deterministic as long as they all arrived.
    const Uint32 kReportWaitMs  = 1500;
    const Uint32 kVerdictGraceMs = 2000;

    if (modeTimerStart == 0) modeTimerStart = stepGameClockMs;
    const Uint32 limit = (Uint32)currentSettings.timedSeconds * 1000u;
    const Uint32 now = stepGameClockMs;

    if (!modeTimerExpired) {
        if (now - modeTimerStart < limit) return;
        modeTimerExpired = true;
        SDL_Log("Timed round: %ds elapsed, freezing local boards",
                currentSettings.timedSeconds);

        if (currentSettings.networkGame) {
            // Report the totals our seats actually finished on, flagged final
            // so the leader knows not to wait on them any longer. Sent even
            // when unchanged since the last 'P': the flag is the point, not
            // the number.
            for (int i = 0; i < currentSettings.playerCount; i++) {
                BubbleArray &arr = bubbleArrays[i];
                if (!OwnsArray(arr)) continue;
                lastSentPopped[i] = arr.rPopped;
                finalPoppedReported[i] = true;
                char msg[24];
                snprintf(msg, sizeof(msg), "P%d:1", arr.rPopped);
                SendGameDataFor(arr, msg);
            }
            modeTimerDeadline = now + kReportWaitMs;
        }
    }

    if (!currentSettings.networkGame) {
        // Local multiplayer: every count is already ours, so rank immediately.
        const int winner = LeadingPopper();
        if (winner < 0) FinishRoundAsDraw();
        else ResolveRoundOutcome(winner, RoundWinCause::Timeout, false);
        return;
    }

    NetworkClient *netClient = NetworkClient::Instance();
    // Live: query the singleton exactly as before. Playback: NetworkClient has
    // no room configured, so IsLeader() would always read false and a round
    // captured live as the leader would replay with the longer non-leader wait
    // branch in this function and run out of recorded steps before resolving.
    // Read the leader flag captured at round start instead (R6b).
    const bool leader = EffectsEnabled() ? (netClient && netClient->IsLeader())
                                         : wasNetworkLeader;
    if (!leader && now < modeTimerDeadline + kVerdictGraceMs) return;

    if (now < modeTimerDeadline) {
        for (int i = 0; i < currentSettings.playerCount; i++) {
            if (bubbleArrays[i].playerState == BubbleArray::PlayerState::LEFT) continue;
            if (!finalPoppedReported[i]) return;  // still waiting on someone
        }
    }

    // Announced over our own connection rather than through CommitRoundWin's
    // sendNetworkFinish, which routes by winner: SendGameDataFor refuses to
    // speak for a remote seat, so the leader declaring somebody else's Timed
    // win would silently send nothing. The receiving 'F' handler matches the
    // winner by nickname and never by sender, so it reads a leader-relayed
    // result exactly as it reads a self-announced one.
    const int winner = LeadingPopper();
    if (winner < 0) {
        // Nobody to name, so the ordinary "F{nick}" has nothing to carry: a
        // bare 'F' is the draw. A client too old to know this mode is playing
        // Classic in this room anyway (see gamemode.h) and will log the empty
        // nick as unidentifiable rather than acting on it.
        SDL_Log("Timed round ended level -- draw");
        if (leader) SendGameDataFor(bubbleArrays[0], "F");
        FinishRoundAsDraw();
    } else {
        SDL_Log("Timed round won by array %d with %d pops", winner, bubbleArrays[winner].rPopped);
        if (leader) {
            const std::string &nick = bubbleArrays[winner].playerNickname;
            SendGameDataFor(bubbleArrays[0], ("F" + nick).c_str());
        }
        ResolveRoundOutcome(winner, RoundWinCause::Timeout, false);
    }
}

void BubbleGame::FinishRoundAsDraw() {
    SDL_Log("Draw game - all players are dead!");
    gameFinish = true;
    gameLost = true;
    roundWinnerIdx = -1;
    ReportTournamentResult("");
    UpdateDepartureMatchTermination();
}

bool BubbleGame::IsTournamentRound() const {
    return tournamentRound;
}

void BubbleGame::ReportTournamentResult(const std::string& winnerNick) {
    if (!EffectsEnabled() || tournamentResultReported || !IsTournamentRound()) return;
    NetworkClient* net = NetworkClient::Instance();
    const auto& assignment = net->tournaments.assignment;
    if (assignment.returned) {
        // Benign, not a bug: the coordinator can retire this room (both
        // sides' reports already in, or an admin RESOLVE) before this
        // client's own local outcome detection runs, so TOUR_RETURN can
        // legitimately beat us here. Nothing to send against a room the
        // server no longer has.
        return;
    }
    const std::string command = TournamentReportCommand(assignment, winnerNick);
    if (command.empty()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Tournament result does not match the assigned players: %s",
                     winnerNick.c_str());
        return;
    }
    if (net->TournamentCommand(command)) tournamentResultReported = true;
}

void BubbleGame::CheckGameState(BubbleArray &bArray, bool countForRoot) {

    // Only actual fired shots advance the compressor/new-root counter; chain-reaction
    // landings must not (original: count_for_root=0 for chain landings vs =1 for real
    // shots, bin/frozen-bubble ~line 2566 vs the fire block).
    if (countForRoot && !bArray.compressionDisabled) {
        bArray.turnsToCompress--;
        if (bArray.turnsToCompress == 1) bArray.waitPrelight = PRELIGHT_FAST;
        if (bArray.turnsToCompress == 0) {
            ResetPrelight(bArray);
            bArray.waitPrelight = PRELIGHT_SLOW;
            if (currentSettings.playerCount < 2) {
                bArray.turnsToCompress = 9;
                bArray.dangerZone--;
                bArray.numSeparators++;
                bArray.ExpandOffset(0, 28);
                bArray.compressorRct.y += 28;
                PlaySFX("newroot_solo");
            }
            else {
                ExpandNewLane(bArray);
                bArray.turnsToCompress = bArray.newRowShots;
                PlaySFX("newroot");
            }
        }
    }
    if (bArray.allClear() &&
        (currentSettings.playerCount < 2 || currentSettings.gameMode == GameMode::Clear)) {
        // Award bonus for clearing the level -- once. This runs again after the
        // level is already won: UpdateSingleBubblesAtScale keeps driving bubbles
        // that were still in flight (unlike UpdatePenguin, it has no gameFinish
        // guard, and the render path calls it while the win panel is up). A
        // chain bubble landing on the now-empty board has nothing to attach to,
        // is dropped as unattached, and leaves the board clear again -- so
        // without this the level scored twice, adding another 1000 and writing a
        // duplicate row to both highscores and highlevelshistory.
        //
        // Deliberately narrower than an early return at the top of this
        // function: a network round can be announced finished by a remote win
        // and still need the local clear detected afterwards, which the
        // ResolveRoundOutcome path below handles.
        if (currentSettings.playerCount < 2 && !gameFinish) {
            // A time bonus in place of the old flat 1000 (TimeBonusFor).
            levelClearMs = levelStartMs ? stepGameClockMs - levelStartMs : 0;
            levelTimeBonus = TimeBonusFor(levelClearMs);
            bArray.score += levelTimeBonus;
            levelPoints = bArray.score - levelStartScore;

            // Submit score when level is cleared
            SubmitScore(bArray);
        }

        if (currentSettings.playerCount < 2) {
            gameFinish = true;
            gameWon = true;
            panelRct = {SCREEN_CENTER_X - 173, 480 - 289, 329, 159};
            bArray.penguinSprite.PlayAnimation(10);
        } else {
            ResolveRoundOutcome(
                bArray.playerAssigned,
                RoundWinCause::Clear,
                currentSettings.networkGame && OwnsArray(bArray));
        }
    }
    // Check if ANY player hit the danger zone (original: verify_if_end() at line 1970-1975)
    // The original runs this sweep every frame over ALL players regardless of network vs.
    // local play, so any multiplayer game (network or local) must sweep every player here —
    // otherwise a local player pushed into the danger zone purely by incoming malus (rather
    // than their own shot) wouldn't be flagged lost until they next fired themselves.
    if (currentSettings.playerCount >= 2) {
        // Before the danger-zone sweep, deliberately: the shot that carries a
        // player over the Race target has already been counted, so reaching it
        // wins the round even if the malus that landed alongside it would have
        // pushed that same board into the danger zone this frame.
        CheckRaceTarget();
        ResolveDangerZoneLosses();
    } else {
        // Single player - only check the current (only) player
        if (bArray.bubbleOnDanger() && bArray.playerState == BubbleArray::PlayerState::ALIVE) {
            panelRct = {SCREEN_CENTER_X - 173, 480 - 248, 345, 124};
            bArray.curLaunchRct = {bArray.curLaunchRct.x - 1, bArray.curLaunchRct.y - 1, 34, 48};
            ApplyPlayerLoss(bArray);
            gameFinish = true;
            gameLost = true;
            roundWinnerIdx = -1;
            // The life ends here; its score is zeroed once the player moves
            // on from the game-over panel (bubblegame_input.cpp).
            RecordWorldLife(bArray);
        }
    }
}

char BubbleGame::ClassifyShotInput(const BubbleArray &bArray, bool firedByMouse) const {
    if (firedByMouse)
        return bArray.mouseFireWasTouch ? 'T' : 'M';
    // A pad's buttons reach the shooter as virtual scancodes that IsKeyPressed()
    // deliberately cannot distinguish from real keys (see gamesettings.h), so
    // there is nothing in bArray itself to read here -- the event pump's record
    // of what was last pressed is the only surviving evidence.
    return lastPressWasGamepad ? 'G' : 'K';
}

void BubbleGame::ReportRoundInput(BubbleArray &bArray, char tag) {
    if (!tag || bArray.roundInput == tag) return;
    bArray.roundInput = tag;
    if (!currentSettings.networkGame) return;
    // Peers render their badge for this player straight from this message; the
    // server sniffs it in passing for the Discord round-result alert but relays
    // it either way, so an older server still carries the in-game badge fine.
    char msg[4] = { 'i', tag, '\0', '\0' };
    SendGameDataFor(bArray, msg);
}

void BubbleGame::FinalizeRoundStats() {
    // Called once per round when the round ends. Rolls each player's per-round stats
    // into their match totals, and (in network games) broadcasts the local player's
    // round stats so all clients can render an accurate per-player table.
    if (currentSettings.networkGame) {
        // Each client is authoritative for the boards it simulates, which is
        // its own player plus any bot it is hosting. Everyone else's row in
        // the table arrives as their own 'S'.
        for (int idx = 0; idx < currentSettings.playerCount; ++idx) {
            BubbleArray &mine = bubbleArrays[idx];
            if (!OwnsArray(mine)) continue;
            mine.mFired += mine.rFired;
            mine.mPopped += mine.rPopped;
            mine.mSent  += mine.rSent;
            mine.mRecv  += mine.rRecv;
            mine.mKills += mine.rKills;
            mine.mBlk   += mine.rBlk;

            // The trailing :{blk} field is newer than :{kills}; the 'S' handler
            // (bubblegame_net.cpp) accepts 4, 5, or 6 fields for the same reason
            // that one is newer than the first four -- so an older peer parsing
            // this string simply stops after :{kills} and defaults blk to 0.
            char statsMsg[80];
            snprintf(statsMsg, sizeof(statsMsg), "S%d:%d:%d:%d:%d:%d",
                     mine.rFired, mine.rPopped, mine.rSent, mine.rRecv, mine.rKills, mine.rBlk);
            SendGameDataFor(mine, statsMsg);
        }
        // Remote arrays' totals are accumulated as their 'S' messages arrive.
    } else {
        // Local multiplayer: every array is locally tracked.
        for (int i = 0; i < currentSettings.playerCount; i++) {
            bubbleArrays[i].mFired  += bubbleArrays[i].rFired;
            bubbleArrays[i].mPopped += bubbleArrays[i].rPopped;
            bubbleArrays[i].mSent   += bubbleArrays[i].rSent;
            bubbleArrays[i].mRecv   += bubbleArrays[i].rRecv;
            bubbleArrays[i].mKills  += bubbleArrays[i].rKills;
            bubbleArrays[i].mBlk    += bubbleArrays[i].rBlk;
        }
    }
    roundsPlayed++;
}

void BubbleGame::AddMalusAlert(BubbleArray &target, const std::string &fromNick, int count,
                               bool blocked) {
    if (count <= 0) return;
    const int ALERT_FRAMES = 150;  // ~2.5s at 60fps
    std::string nick = fromNick.empty() ? "Someone" : fromNick;
    // Aggregate repeated hits from the same sender into one toast. A blocked
    // toast only ever merges with another blocked one: "nick +3" and
    // "Blocked -3" are opposite events and must not collapse into each other.
    for (auto &a : target.malusAlerts) {
        if (a.fromNick == nick && a.blocked == blocked && a.framesLeft > 0) {
            a.count += count;
            a.framesLeft = ALERT_FRAMES;
            return;
        }
    }
    target.malusAlerts.push_back({nick, count, ALERT_FRAMES, blocked});
    if (target.malusAlerts.size() > 4) target.malusAlerts.erase(target.malusAlerts.begin());
}

void BubbleGame::SendLobbyMatchSummary() {
    // Playback never posts to the lobby. See the SessionMode boundary.
    if (!EffectsEnabled()) return;
    // Leader posts a match summary to the lobby chatroom. Called from QuitToTitle AFTER
    // PartGame() has returned us to IN_LOBBY (so TALK uses the lobby text protocol).
    NetworkClient* netClient = NetworkClient::Instance();
    if (!netClient || !netClient->IsConnected()) return;
    if (!netClient->IsLeader()) return;        // only one client posts
    if (roundsPlayed <= 0) return;             // nothing meaningful to report
    if (currentSettings.playerCount < 2) return;

    char line[256];
    snprintf(line, sizeof(line), "--- Match over (%d round%s) ---",
             roundsPlayed, roundsPlayed == 1 ? "" : "s");
    netClient->SendTalk(line);

    for (int i = 0; i < currentSettings.playerCount; i++) {
        BubbleArray &p = bubbleArrays[i];
        std::string name = StatsPlayerName(p, i, true);
        snprintf(line, sizeof(line),
                 "%s: %d win%s | fired %d, popped %d, sent %d, rcv %d, blk %d",
                 name.c_str(), p.winCount, p.winCount == 1 ? "" : "s",
                 p.mFired, p.mPopped, p.mSent, p.mRecv, p.mBlk);
        netClient->SendTalk(line);
    }
}
