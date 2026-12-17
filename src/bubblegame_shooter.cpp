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
#include "bubbleai.h"

bool BubbleGame::FireNextAllowed() const {
    // Local multiplayer: every player has a swap key (PlayerKeys::fireNext)
    // and a pad's West button. Network play is fine -- every board's 's'
    // carries the colour that stuck, and its 'f' the colour launched
    // (SendNetworkBubbleShot).
    return currentSettings.localMultiplayer || currentSettings.networkGame ||
           currentSettings.playerCount == 1;
}

bool BubbleGame::ShowsPocket(const BubbleArray &b) const {
    // A peer's pocket is not on the wire, and a bot never swaps: only the
    // boards played on this machine, by a person.
    return FireNextAllowed() && !b.isBot &&
           (&b == &bubbleArrays[0] || currentSettings.localMultiplayer);
}

void BubbleGame::LaunchBubble(BubbleArray &bArray) {
    PlaySFX("launch");
    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
            "Launching bubble at angle: %.4f radians (%.2f degrees from center), lowGfx=%d, cos=%.4f",
            bArray.shooterSprite.angle,
            (bArray.shooterSprite.angle - PI/2.0f) * 180.0f / PI,
            lowGfx,
            cosf(bArray.shooterSprite.angle));
    // Use curLaunchRct for launch position (set per-player in NewGame/ReloadGame)
    float startX = (float)bArray.curLaunchRct.x;
    float startY = (float)bArray.curLaunchRct.y;
    bool isMiniLaunch = (currentSettings.playerCount >= 3 && bArray.playerAssigned >= 1);
    const bool miniFixed = isMiniLaunch && MiniLaunchFixed();
    if (miniFixed) startX += kMiniLaunchInset;
    singleBubbles.push_back({bArray.playerAssigned, bArray.curLaunch, startX, startY, startX, startY, {(int)startX, (int)startY}, {}, bArray.shooterSprite.angle, false, true, bArray.leftLimit, bArray.rightLimit, bArray.topLimit, lowGfx, isMiniLaunch ? 16 : 32});
    if (miniFixed) singleBubbles.back().speedScale = 0.5f;
    PickNextBubble(bArray);
    FrozenBubble::Instance()->totalBubbles++;
    // Stats: count shots for locally-owned arrays only (remote arrays sync via 'S').
    if (OwnsArray(bArray)) bArray.rFired++;
    if (&bArray == &bubbleArrays[0]) runShots++;
    bArray.hurryTimer = 0;
    bArray.chainLevel = 0; // Reset chain level for new shot

    // Announce the shot for every board we simulate. A remote player's fire
    // is only being replayed here from their own message, so re-sending it
    // would echo their move back at them.
    if (currentSettings.networkGame && OwnsArray(bArray)) {
        SendNetworkBubbleShot(bArray);
    }
}

// Drive a bot's shooter for one frame.
//
// The bot steers with the same three flags a keyboard sets and fires with the
// same one, so it inherits the launcher's turn rate, the fire-release
// interlock and the hurry timer instead of teleporting bubbles onto the
// board. It picks a shot once per turn, when the board is settled and its
// next bubble is known, then spends a few frames swinging onto that angle --
// which is also what makes it look like someone is playing.
void BubbleGame::DriveBot(BubbleArray &bArray, float deltaScale) {
    bArray.shooterLeft = bArray.shooterRight = bArray.shooterCenter = false;
    bArray.shooterAction = false;

    if (bArray.playerState != BubbleArray::PlayerState::ALIVE || gameFinish) {
        bArray.botTargetAngle = -1.0f;
        return;
    }
    // Only aim between shots: mid-flight the board is about to change.
    if (!bArray.newShoot) {
        bArray.botTargetAngle = -1.0f;
        return;
    }
    if (bArray.suppressFireUntilRelease) {
        // Stand off the trigger for a frame, exactly as a player's hand does.
        bArray.suppressFireUntilRelease = false;
        return;
    }

    if (bArray.botTargetAngle < 0.0f) {
        const bool isMini = (currentSettings.playerCount >= 3 && bArray.playerAssigned >= 1);
        const BubbleAI::Skill skill =
            bArray.botSkill <= 0 ? BubbleAI::Skill::Easy :
            bArray.botSkill == 1 ? BubbleAI::Skill::Normal : BubbleAI::Skill::Hard;
        // What the round rewards changes what a good shot is.
        BubbleAI::Goal goal = BubbleAI::Goal::Survive;
        switch (currentSettings.gameMode) {
            case GameMode::Clear: goal = BubbleAI::Goal::Clear; break;
            case GameMode::Race: goal = BubbleAI::Goal::Pop; break;
            case GameMode::Timed:
                goal = TimedSecondsRemaining() <= 10 ? BubbleAI::Goal::PopNow : BubbleAI::Goal::Pop;
                break;
            default: break;
        }
        BubbleAI::Shot shot =
            BubbleAI::ChooseShot(bArray, bArray.curLaunch, isMini, skill, &bArray.botRng, goal);
        bArray.botSwap = false;
        // Swap, as a player would use it, from Normal up: fire the pocketed
        // bubble when it does clearly better than the loaded one, or, with
        // the pocket empty, pocket a loaded bubble that has nowhere useful to
        // go when the next one does. A clear margin (two popped bubbles) so
        // the bot does not dither between two near-equal shots.
        const int swapMargin = (skill == BubbleAI::Skill::Hard) ? 24 : 48;
        if (skill != BubbleAI::Skill::Easy && FireNextAllowed()) {
            if (bArray.pocketColor >= 0 && bArray.pocketColor != bArray.curLaunch) {
                const BubbleAI::Shot pocketShot =
                    BubbleAI::ChooseShot(bArray, bArray.pocketColor, isMini, skill, &bArray.botRng, goal);
                if (pocketShot.valid && (!shot.valid || pocketShot.score > shot.score + swapMargin)) {
                    shot = pocketShot;
                    bArray.botSwap = true;
                }
            } else if (bArray.pocketColor < 0 && bArray.nextBubble != bArray.curLaunch) {
                const BubbleAI::Shot nextShot =
                    BubbleAI::ChooseShot(bArray, bArray.nextBubble, isMini, skill, &bArray.botRng, goal);
                if (nextShot.valid && (!shot.valid || nextShot.score > shot.score + swapMargin)) {
                    // Pocketing fires nothing, so there is nothing to aim:
                    // press now and choose again with the new bubble.
                    bArray.botSwap = true;
                    bArray.shooterAction = true;
                    bArray.botTargetAngle = -1.0f;
                    return;
                }
            }
        }
        // No angle lands anywhere -- fire straight up rather than freezing.
        float targetAngle = shot.valid ? shot.angle : (float)PI / 2.0f;
        // Slight human aim imprecision on Easy and Normal so tight bank shots
        // can occasionally slip. Hard stays crisp.
        if (shot.valid && skill != BubbleAI::Skill::Hard) {
            bArray.botRng = bArray.botRng * 1103515245u + 12345u;
            const float u = static_cast<float>((bArray.botRng >> 16) & 0x7fff) / 16383.5f - 1.0f;
            const float jitter = (skill == BubbleAI::Skill::Easy) ? 0.05f : 0.025f;
            targetAngle = std::clamp(targetAngle + u * jitter, 0.1f, static_cast<float>(PI) - 0.1f);
        }
        bArray.botTargetAngle = targetAngle;

        // Human-paced think pause scaled by skill (in 60fps frames):
        // Easy ~1.6-2.8s, Normal ~0.93-1.87s, Hard ~0.60-1.27s.
        bArray.botRng = bArray.botRng * 1103515245u + 12345u;
        const int thinkBase   = bArray.botSkill <= 0 ? 96 : bArray.botSkill == 1 ? 56 : 36;
        const int thinkSpread = bArray.botSkill <= 0 ? 72 : bArray.botSkill == 1 ? 56 : 40;
        bArray.botThinkFrames = thinkBase + (int)((bArray.botRng >> 16) % thinkSpread);
    }

    if (bArray.botThinkFrames > 0) {
        bArray.botThinkFrames -= stepRealFrames;
        return;
    }

    const float step = (float)LAUNCHER_SPEED * deltaScale;
    const float delta = bArray.botTargetAngle - bArray.shooterSprite.angle;
    if (delta > step) {
        bArray.shooterLeft = true;        // larger angle is further left
    } else if (delta < -step) {
        bArray.shooterRight = true;
    } else {
        // Close enough that another step would overshoot: take the shot.
        bArray.shooterSprite.angle = bArray.botTargetAngle;
        bArray.shooterAction = true;
        bArray.botTargetAngle = -1.0f;
    }
}

// Resolve this frame's keyboard/gamepad/mouse/touch/bot intent into an
// explicit PlayerControls value -- collapses every input source to one small
// record so ApplyPlayerControls() can be driven by a recorded value during a
// future replay instead of live devices/AI. See docs/REPLAY_PLAN.md /
// docs/REPLAY_PROGRESS.md.
PlayerControls BubbleGame::ResolvePlayerControls(BubbleArray &bArray, float deltaScale) {
    // In network games, only process keyboard input for local player (array 0)
    // Remote player's actions (array 1) come from network messages (mpFirePending flag)
    // But we still need to process the fire logic for all players (original: iter_players at line 2105)
    // Original checks mp_fire for ALL players, not just local (line 2141)
    // In local multiplayer, ALL players are local (each uses their own controller)
    bool isLocalPlayer = OwnsArray(bArray);

    // Default to not-visible every call; only the hurry-timer block below (for a local,
    // ALIVE, not-awaiting-verdict player) sets this true. Read by DrawHurryWarning() in
    // bubblegame_render.cpp. See docs/REPLAY_PROGRESS.md's R1d entry.
    bArray.hurryWarnVisible = false;

    bool fireNext = false;
    // Process keyboard input only for local players (original: is_local_player($::p))
    if (isLocalPlayer) {
        // Use configured keys from settings
        // Don't accept input if player has lost or game is finished (except local player 0 in finished state)
        // Original: checks if $pdata{state} eq 'game'
        bool acceptInput = (bArray.playerState == BubbleArray::PlayerState::ALIVE)
            && !((chattingMode || gameMenuOpen) && currentSettings.networkGame && bArray.playerAssigned == 0)
            // Timed mode, buzzer gone but the winner not announced yet: the
            // count we just reported is final, so a shot landing in that
            // window would pop bubbles nobody is counting any more. Freezing
            // here rather than at the fire check also stops the launcher
            // turning, which is what makes the freeze read as the end of the
            // round instead of a stutter.
            && !ModeAwaitingVerdict();
        if (!acceptInput && bArray.playerAssigned == 0 && gameFinish) {
            // Allow local player to continue for a bit during finish sequence
            acceptInput = false;
        }

        GameSettings* gs = GameSettings::Instance();
        PlayerKeys* allPlayerKeys[5] = {
            &gs->player1Keys, &gs->player2Keys, &gs->player3Keys,
            &gs->player4Keys, &gs->player5Keys
        };
        int pIdx = (bArray.playerAssigned >= 0 && bArray.playerAssigned < 5) ? bArray.playerAssigned : 0;
        PlayerKeys& keys = *allPlayerKeys[pIdx];

        if (acceptInput && bArray.isBot) {
            DriveBot(bArray, deltaScale);
            if (bArray.shooterAction) {
                fireNext = bArray.botSwap && FireNextAllowed();
                bArray.botSwap = false;
            }
        } else if (acceptInput) {
            if (currentSettings.localMultiplayer && bArray.playerAssigned >= 0 && bArray.playerAssigned < 5) {
                // Local multiplayer: keyboard first (always works, matches 1P path),
                // then OR with controller DPAD for real gamepads.
                // Note: on Android TV, opening SDL_Gamepad can suppress d-pad
                // keyboard events, so keyboard must be read unconditionally first.
                int idx = bArray.playerAssigned;
                SDL_Gamepad* pad = (idx < numControllersOpen) ? controllers[idx] : nullptr;
                // Swap: this player's own key, or the pad's West button. A
                // second trigger under the same release interlock as fire.
                const bool fireHeld = IsKeyPressed(keys.fire) || controllerInputs[idx].fire ||
                    (pad && (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH) ||
                             SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)));
                const bool nextHeld = FireNextAllowed() &&
                    (IsKeyPressed(keys.fireNext) || (pad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST)));
                // IsKeyPressed() handles real keyboard and virtual controller scancodes.
                // Also OR with controllerInputs[] which frozenbubble.cpp writes directly
                // (SDL_GetKeyboardState ignores synthetic SDL_PushEvent KEYDOWN events).
                bArray.shooterLeft   = IsKeyPressed(keys.left)   || controllerInputs[idx].left;
                bArray.shooterRight  = IsKeyPressed(keys.right)  || controllerInputs[idx].right;
                bArray.shooterCenter = IsKeyPressed(keys.center) || controllerInputs[idx].center;
                bArray.shooterAction = IsKeyPressed(keys.fire)   || controllerInputs[idx].fire || nextHeld;
                fireNext = nextHeld && !fireHeld;
                if (bArray.suppressFireUntilRelease) {
                    if (!IsKeyPressed(keys.fire) && !controllerInputs[idx].fire && !nextHeld) bArray.suppressFireUntilRelease = false;
                    else bArray.shooterAction = false;
                }
                if (pad) {
                    SDL_Gamepad* ctrl = controllers[idx];
                    bArray.shooterLeft   = bArray.shooterLeft   || SDL_GetGamepadButton(ctrl, SDL_GAMEPAD_BUTTON_DPAD_LEFT)  != 0;
                    bArray.shooterRight  = bArray.shooterRight  || SDL_GetGamepadButton(ctrl, SDL_GAMEPAD_BUTTON_DPAD_RIGHT) != 0;
                    bArray.shooterCenter = bArray.shooterCenter || SDL_GetGamepadButton(ctrl, SDL_GAMEPAD_BUTTON_DPAD_UP)    != 0;
                    bArray.shooterAction = bArray.shooterAction || SDL_GetGamepadButton(ctrl, SDL_GAMEPAD_BUTTON_SOUTH)      != 0
                                        || SDL_GetGamepadButton(ctrl, SDL_GAMEPAD_BUTTON_DPAD_UP)                            != 0;
                }
            } else if (bArray.playerAssigned == 0) {
                // The fire-next key is a second trigger: it fires too, and
                // shares the release interlock, so holding either one never
                // shoots twice.
                const bool nextHeld = FireNextAllowed() && IsKeyPressed(keys.fireNext);
                bArray.shooterAction = IsKeyPressed(keys.fire) || nextHeld;
                fireNext = nextHeld && !IsKeyPressed(keys.fire);
                if (bArray.suppressFireUntilRelease) {
                    if (!IsKeyPressed(keys.fire) && !nextHeld) bArray.suppressFireUntilRelease = false;
                    else bArray.shooterAction = false;
                }
                bArray.shooterLeft   = IsKeyPressed(keys.left);
                bArray.shooterRight  = IsKeyPressed(keys.right);
                bArray.shooterCenter = IsKeyPressed(keys.center);
            }
            else if (bArray.playerAssigned == 1) {
                bArray.shooterAction = IsKeyPressed(keys.fire);
                if (bArray.suppressFireUntilRelease) {
                    if (!IsKeyPressed(keys.fire)) bArray.suppressFireUntilRelease = false;
                    else bArray.shooterAction = false;
                }
                bArray.shooterLeft   = IsKeyPressed(keys.left);
                bArray.shooterRight  = IsKeyPressed(keys.right);
                bArray.shooterCenter = IsKeyPressed(keys.center);
            }
        } else {
            // Player is dead or game finished - clear all shooter flags
            bArray.shooterAction = false;
            bArray.shooterLeft = false;
            bArray.shooterRight = false;
            bArray.shooterCenter = false;
        }
    }

    // Hurry timer and warnings only for local, still-alive players (remote players have their
    // own timers; a dead player's board is frozen and must not accumulate hurry time or force-fire
    // — original gates the whole per-player update on state == 'ingame', bin/frozen-bubble ~2106).
    // ModeAwaitingVerdict for the same reason acceptInput carries it above:
    // this block force-fires on its own once the hurry timer maxes out, so
    // without it a board frozen at the Timed buzzer would still let one last
    // shot off -- past the count it already reported as final.
    if (isLocalPlayer && bArray.playerState == BubbleArray::PlayerState::ALIVE &&
        !ModeAwaitingVerdict()) {
        // Only the classic numbered single-player campaign gets the longer hurry timer
        // (original ~line 3330-3332); random 1P levels and mp_train use the shorter default,
        // same as multiplayer (original ~line 3300-3302).
        bool isClassicCampaign = currentSettings.playerCount < 2 && !currentSettings.randomLevels
            && !currentSettings.mpTraining;
        // hurryWarnVisible is read by BubbleGame::DrawHurryWarning() (bubblegame_render.cpp),
        // a pure draw call the Render() loop makes right after UpdatePenguin() -- moved there
        // in R1d so this function stays a pure mutator (see docs/REPLAY_PLAN.md's
        // AdvanceSimulation boundary). PlaySFX("hurry") deliberately stays here rather than
        // moving with the texture draw: it is a one-shot event fired exactly once per
        // warnTimer cycle on a real simulation step, not an idempotent per-frame redraw --
        // an extra/repeated render call must not replay the sound. See docs/REPLAY_PROGRESS.md's
        // R1d entry.
        if (isClassicCampaign) {
            if (bArray.hurryTimer >= TIME_HURRY_WARN) {
                bArray.hurryWarnVisible = (bArray.warnTimer <= HURRY_WARN_FC / 2);
                if (bArray.hurryWarnVisible && bArray.warnTimer == 0) PlaySFX("hurry");
                bArray.warnTimer += stepRealFrames;
                if (bArray.warnTimer > HURRY_WARN_FC) {
                    bArray.warnTimer = 0;
                }
                if (bArray.hurryTimer >= TIME_HURRY_MAX) {
                    bArray.shooterAction = true;
                }
            }
        }
        else {
            if (bArray.hurryTimer >= TIME_HURRY_WARN_MP) {
                bArray.hurryWarnVisible = (bArray.warnTimer <= HURRY_WARN_MP_FC / 2);
                if (bArray.hurryWarnVisible && bArray.warnTimer == 0) PlaySFX("hurry");
                bArray.warnTimer += stepRealFrames;
                if (bArray.warnTimer > HURRY_WARN_MP_FC) {
                    bArray.warnTimer = 0;
                }
                if (bArray.hurryTimer >= TIME_HURRY_MAX_MP) {
                    bArray.shooterAction = true;
                }
            }
        }
        bArray.hurryTimer += stepRealFrames;
    }

    // Mouse/touch fire: inject as shooterAction before the fire check.
    // Captured before mouseFirePending is cleared, so ApplyPlayerControls()
    // can tell a mouse/touch shot from a keyboard/gamepad one for the
    // dual-track local highscore lock (see BubbleGame::ScoringInputMethod).
    // The angle itself is NOT snapped here -- that used to happen right in
    // this spot, but a replay only ever calls ApplyPlayerControls() (never
    // this function again), so the snap has to be driven by the captured
    // mouseAngle there instead, or a replayed mouse-aimed shot would turn
    // via keyboard-style stepping and land somewhere the live shot never
    // did. See docs/REPLAY_PROGRESS.md's R1c entry.
    bool firedByMouse = bArray.mouseFirePending;
    if (bArray.mouseFirePending) {
        bArray.shooterAction = true;
        bArray.mouseFirePending = false;
        fireNext = bArray.mouseFireNext;   // a right click or a low touch
        bArray.mouseFireNext = false;
    }

    PlayerControls controls{bArray.shooterLeft, bArray.shooterRight, bArray.shooterCenter,
                           bArray.shooterAction, firedByMouse, bArray.mouseTargetAngle,
                           bArray.shooterAction && fireNext};
    // Bots aim by writing shooterSprite.angle directly (DriveBot's final snap
    // onto botTargetAngle), which left/right/fire cannot reproduce: a replay
    // that turned via left/right would fire one turn-step short of the live
    // shot, because ApplyPlayerControls() only advances the angle while a
    // turn flag is set. Carry the resolved angle in mouseAngle -- the field
    // ApplyPlayerControls() already snaps to -- so a bot's exact aim survives
    // capture. Bots never use the mouse, so this cannot be read as one (and
    // firedByMouse stays false). See docs/REPLAY_PROGRESS.md (R5a).
    if (bArray.isBot) {
        controls.mouseAngle = bArray.shooterSprite.angle;
    }
    return controls;
}

// Act on a resolved PlayerControls: aim (including the mouse/touch snap),
// fire, and turn. Reads nothing input-shaped beyond `controls` and
// deltaScale, so live play and a future replay share this exact code path --
// see ResolvePlayerControls() above and docs/REPLAY_PROGRESS.md's R1c entry.
void BubbleGame::ApplyPlayerControls(BubbleArray &bArray, const PlayerControls &controls, float deltaScale) {
    bArray.shooterLeft = controls.left;
    bArray.shooterRight = controls.right;
    bArray.shooterCenter = controls.center;
    bArray.shooterAction = controls.fire;
    bArray.mouseTargetAngle = controls.mouseAngle;
    bool firedByMouse = controls.firedByMouse;

    float &angle = bArray.shooterSprite.angle;
    Penguin &penguin = bArray.penguinSprite;

    // Mouse/touch aim: snap angle directly, before the fire check so the correct angle is used
    if (bArray.mouseTargetAngle >= 0.f) {
        angle = bArray.mouseTargetAngle;
        if (angle < 0.1f) angle = 0.1f;
        if (angle > (float)PI - 0.1f) angle = (float)PI - 0.1f;
    }

    // Check if we should fire: either local player action or remote player mp_fire flag (original line 2141)
    // Block local player from firing while malus bubbles are falling (original line 2146: !@{$malus_bubble{$::p}})
    bool localMalusInFlight = false;
    if (currentSettings.networkGame && OwnsArray(bArray)) {
        for (const auto& mb : malusBubbles)
            if (mb.assignedArray == bArray.playerAssigned && !mb.shouldClear) {
                localMalusInFlight = true;
                break;
            }
    }

    // For remote players (mp_fire), fire immediately regardless of newShoot state
    // For local players, only fire if newShoot is true (no bubble currently in flight)
    if(bArray.mpFirePending || (!localMalusInFlight && bArray.shooterAction == true && bArray.newShoot == true)) {
        // The swap button with the pocket empty: the loaded bubble goes into
        // the pocket and the next one comes up, and nothing is fired. Not
        // through PickNextBubble, which also rotates nextColors -- that queue
        // moves once per shot, and its 's' copy keeps peers' root rows right.
        if (controls.fireNext && !controls.skipShotLegacy && !bArray.mpFirePending &&
            FireNextAllowed() && bArray.pocketColor < 0) {
            if (ShowsPocket(bArray)) {
                const int board = (int)(&bArray - bubbleArrays);
                StartPocketSlide(board, bArray.curLaunch, bArray.curLaunchRct, PocketRect(bArray), PocketSlide::kPocket);
                StartPocketSlide(board, bArray.nextBubble, bArray.nextBubbleRct, bArray.curLaunchRct, PocketSlide::kLauncher);
            }
            bArray.pocketColor = bArray.curLaunch;
            bArray.curLaunch = bArray.nextBubble;
            const std::vector<int> remaining = bArray.remainingBubbles();
            if (!remaining.empty())
                bArray.nextBubble = remaining[rng.Range(1, remaining.size()) - 1];
            if (EffectsEnabled()) skipShotHintPending = false;   // the hint has done its job
            PlaySFX("menu_change");
            bArray.shooterAction = false;
            bArray.suppressFireUntilRelease = true;
            return;
        }
        penguin.sleeping = 0;
        if(penguin.curAnimation != 1) penguin.PlayAnimation(1);

        // For remote players with mp_fire, use the angle from the network message
        if (bArray.mpFirePending) {
            angle = bArray.pendingAngle;
            // The colour the shooter really fired, when its 'f' said so.
            if (bArray.pendingLaunchColor >= 0) bArray.curLaunch = bArray.pendingLaunchColor;
            bArray.pendingLaunchColor = -1;
            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                         "Launching remote player %d bubble with angle %.3f from network",
                         bArray.playerAssigned, angle);
        }

        // Badge this player with whatever they just shot with. Same condition
        // the highscore lock below uses for excluding mp_fire -- a remote
        // player's shot arrives already decided and carries none of this
        // client's input state -- but unlike that one this applies to every
        // game type, since the badge is for the person watching the board, not
        // for a scoring table.
        if (!bArray.mpFirePending)
            ReportRoundInput(bArray, ClassifyShotInput(bArray, firedByMouse));

        // Decide which local highscore table this classic solo
        // run counts toward -- only meaningful there, so skip it entirely for
        // network play and local multiplayer. mp_fire shots are always a
        // remote player's, never player 0's own input, so they don't count.
        if (!currentSettings.networkGame && currentSettings.playerCount == 1 && !bArray.mpFirePending) {
            // Any mouse/touch shot makes the level a mouse/touch one; a
            // level counts as keyboard/gamepad only if every shot was.
            // Mixing used to drop the level from every table, which lost
            // whole stretches of real runs (a hurry-forced shot counts as
            // keyboard, so one long pause on a mouse level was enough).
            if (firedByMouse)
                scoringInputMethod = ScoringInputMethod::Mouse;
            else if (scoringInputMethod == ScoringInputMethod::Unset)
                scoringInputMethod = ScoringInputMethod::Keyboard;
        }

        // The swap button with a bubble pocketed: fire the pocketed one and
        // pocket the loaded one; LaunchBubble's PickNextBubble then brings
        // the next bubble up as usual. A v2.4.140 replay's skip shot fires
        // the next bubble instead and keeps the loaded one.
        if (controls.fireNext && !bArray.mpFirePending && FireNextAllowed()) {
            if (controls.skipShotLegacy)
                std::swap(bArray.curLaunch, bArray.nextBubble);
            else {
                // On screen the pocketed bubble darts up into the shot and
                // the loaded one drops into the pocket.
                if (ShowsPocket(bArray)) {
                    const int board = (int)(&bArray - bubbleArrays);
                    StartPocketSlide(board, bArray.pocketColor, PocketRect(bArray), bArray.curLaunchRct,
                                     PocketSlide::kNone, true);
                    StartPocketSlide(board, bArray.curLaunch, bArray.curLaunchRct, PocketRect(bArray), PocketSlide::kPocket);
                }
                std::swap(bArray.curLaunch, bArray.pocketColor);
            }
        }
        const bool swapShot = controls.fireNext && !controls.skipShotLegacy && !bArray.mpFirePending &&
                              ShowsPocket(bArray);
        LaunchBubble(bArray);
        if (swapShot && !singleBubbles.empty()) {
            singleBubbles.back().swapShot = true;
            const int board = (int)(&bArray - bubbleArrays);
            if (EffectsEnabled()) { swapTagStartMs[board] = SDL_GetTicks(); swapTagFrom[board] = bArray.curLaunchRct; }
        }
        bArray.shooterAction = false;
        bArray.mpFirePending = false;  // Clear mp_fire flag (original line 2165)
        bArray.newShoot = false;
        // Require the fire key/button to be released before the next shot can fire.
        // newShoot flips back to true as soon as the launched bubble sticks, which can
        // happen almost instantly for short shots (e.g. sticking near the bottom rows).
        // Without this, a player still physically holding the fire key down would see
        // shooterAction == true && newShoot == true again next frame and fire an
        // unintended second shot with no new keypress at all.
        bArray.suppressFireUntilRelease = true;
        return;
    }

    if (angle < 0.1) angle = 0.1;
    if (angle > PI-0.1) angle = PI-0.1;

    if (bArray.shooterLeft || bArray.shooterRight || bArray.shooterCenter) {
        // Keyboard/controller aim takes over from mouse: clear the latched mouse angle so
        // it stops overriding `angle` every frame. Mouse aim re-activates on the next
        // mouse-move event (HandleMouseAim). Without this, once the mouse set mouseTargetAngle
        // the keyboard could never move the aim again until the game was reloaded.
        bArray.mouseTargetAngle = -1.f;
        float launchStep = (float)LAUNCHER_SPEED * deltaScale;
        if (bArray.shooterLeft) {
            angle += launchStep;  // Move LEFT = increase angle (toward π)
            if(penguin.curAnimation != 1 && (penguin.curAnimation > 7 || penguin.curAnimation < 2)) penguin.PlayAnimation(2);
        }
        else if (bArray.shooterRight) {
            angle -= launchStep;  // Move RIGHT = decrease angle (toward 0)
            if(penguin.curAnimation != 1 && (penguin.curAnimation > 7 || penguin.curAnimation < 2)) penguin.PlayAnimation(5);
        }
        else if (bArray.shooterCenter) {
            if (angle >= PI/2.0f - launchStep && angle <= PI/2.0f + launchStep) angle = PI/2.0f;
            else angle += (angle < PI/2.0f) ? launchStep : -launchStep;
        }

        penguin.sleeping = 0;
    }
    else if(!bArray.shooterLeft && !bArray.shooterRight && !bArray.shooterCenter) {
        penguin.sleeping++;
        if (penguin.sleeping > TIMEOUT_PENGUIN_SLEEP && (penguin.curAnimation > 9 || penguin.curAnimation < 8)) {
            penguin.PlayAnimation(8);
            if (bArray.playerAssigned == 0 && !currentSettings.networkGame) {
                PlaySFX("snore");
            }
        }
    }

    if (!bArray.shooterLeft && penguin.curAnimation == 3) penguin.PlayAnimation(4);
    if (!bArray.shooterRight && penguin.curAnimation == 6) penguin.PlayAnimation(7);
}

void BubbleGame::UpdatePenguin(BubbleArray &bArray, float deltaScale) {
    if (gameFinish) return;
    if (sessionMode == SessionMode::Playback) {
        // Playback never polls devices or AI. The replay driver has already
        // placed this step's resolved input in bArray.lastControls (captured
        // live by ResolvePlayerControls, PlayerControls R1c), so apply it
        // directly through the exact same code path live play uses. See
        // docs/REPLAY_PLAN.md / docs/REPLAY_PROGRESS.md (R3).
        ApplyPlayerControls(bArray, bArray.lastControls, deltaScale);
        return;
    }
    PlayerControls controls = ResolvePlayerControls(bArray, deltaScale);
    bArray.lastControls = controls;
    ApplyPlayerControls(bArray, controls, deltaScale);
}

// only called for a new game.
void BubbleGame::ChooseFirstBubble(BubbleArray *bArray) {
    // Original lines 3431-3456: next_num and tobe_num picked once from player 0's colors,
    // then ALL players get the same values.
    std::vector<int> p0Bubbles = bArray[0].remainingBubbles();
    // Defensive: a freshly loaded level should never have an empty board, but
    // an empty p0Bubbles would otherwise index it at [-1] (rng.Range(1, 0) - 1)
    // -- the same guard bubblegame_board.cpp's re-validation already uses.
    int firstColor = p0Bubbles.empty() ? 0 : p0Bubbles[rng.Range(1, p0Bubbles.size()) - 1];
    int nextColor  = p0Bubbles.empty() ? 0 : p0Bubbles[rng.Range(1, p0Bubbles.size()) - 1];
    for (int i = 0; i < currentSettings.playerCount; i++) {
        bArray[i].curLaunch  = firstColor;
        bArray[i].nextBubble = nextColor;
    }
}

void BubbleGame::PickNextBubble(BubbleArray &bArray) {
    bArray.curLaunch = bArray.nextBubble;
    std::vector<int> currentBubbles = bArray.remainingBubbles();
    // The board can be empty for an instant between the last pop and the
    // round-end check noticing it (e.g. a bot's queued shot firing on the
    // same frame the board clears) -- rng.Range(1, 0) would divide by zero.
    // Same guard as bubblegame_board.cpp's nextBubble re-validation; leaving
    // nextBubble unchanged here is harmless since the round is about to end.
    if (!currentBubbles.empty()) {
        bArray.nextBubble = currentBubbles[rng.Range(1, currentBubbles.size()) - 1];
    }
    // Rotate nextColors queue: remove first (just used), append new random
    // Matches Perl: nextcolors is updated after each shot so all clients can compute future root rows
    if (!bArray.nextColors.empty()) bArray.nextColors.erase(bArray.nextColors.begin());
    bArray.nextColors.push_back(rng.Range(0, bArray.numColors - 1));
}

// Build the space-separated nextcolors string for 's' messages (Perl: "@{$pdata{$::p}{nextcolors}}")
static std::string BuildNextColorsStr(const BubbleArray &bArray) {
    std::string s;
    for (int c : bArray.nextColors) {
        if (!s.empty()) s += ' ';
        s += std::to_string(c);
    }
    return s;
}


static bool IsGridAdjacent(int r1, int c1, int r2, int c2, int oddswap = 0) {
    for (auto [dr, dc] : GridNeighborOffsets(r1, oddswap))
        if (r1 + dr == r2 && c1 + dc == c2) return true;
    return false;
}

// anchorRow/anchorCol: grid position of the hit bubble (-1 if none, e.g. ceiling hit).
// When provided, the result is guaranteed to be a free cell adjacent to the anchor.
void GetClosestFreeCell(SingleBubble &sBubble, BubbleArray &bArray, int *row, int *col,
                        int anchorRow, int anchorCol, bool isMini) {
    // Original: get_array_closest_pos() at frozen-bubble lines 636-641
    // Uses MIDPOINT between old and new position (line 2208-2209)

    // Mini players use half bubble size for spacing (matches RandomLevel,
    // GetClosestFreeCell, and AssignChainReactions' isMini handling).
    // Original: local $BUBBLE_SIZE = $BUBBLE_SIZE / 2; local $ROW_SIZE = $ROW_SIZE / 2;
    const int BUBBLE_SIZE = isMini ? 16 : 32;  // Original: line 91
    const int ROW_SIZE = BUBBLE_SIZE * 7 / 8;  // Original: BUBBLE_SIZE * 7/8

    // oddswap: 0 if row 0 has 8 cells (standard), 1 if row 0 has 7 cells (flipped)
    // Matches Perl's $pdata{$player}{oddswap} set by RandomLevel's r value
    int oddswap = (bArray.bubbleMap[0].size() == 8) ? 0 : 1;

    float midX = (sBubble.oldPosX + sBubble.posX) / 2.0f;
    float midY = (sBubble.oldPosY + sBubble.posY) / 2.0f;

    // Formula: int(($y-top_limit+ROW_SIZE/2) / ROW_SIZE)
    // Use bubbleOffset (not leftLimit/topLimit) as the base — bubbleOffset is what the grid
    // cells are actually positioned from. leftLimit/topLimit can differ by a few pixels.
    int cy = (int)((midY - bArray.bubbleOffset.y + ROW_SIZE/2.0f) / ROW_SIZE);

    // Clamp row first so we can read the actual row size
    if (cy < 0) cy = 0;
    if (cy > 12) cy = 12;

    // Row offset: 16px if row has 7 bubbles (odd-shifted), 0 if 8 bubbles.
    // Derived from actual row size so it works for both r=0 and r=1 RandomLevel starts.
    int oddRowOffset = (bArray.bubbleMap[cy].size() == 7) ? BUBBLE_SIZE / 2 : 0;
    int cx = (int)((midX - bArray.bubbleOffset.x + BUBBLE_SIZE/2.0f - oddRowOffset) / BUBBLE_SIZE);

    // Clamp column using actual row size (not assumed parity) to avoid out-of-bounds
    if (cx < 0) cx = 0;
    int maxCol = (int)bArray.bubbleMap[cy].size() - 1;
    if (cx > maxCol) cx = maxCol;

    // If we have an anchor (hit bubble's grid pos), ensure the result is adjacent to it.
    // This prevents placement at a disconnected cell that CheckAirBubbles would immediately remove.
    if (anchorRow >= 0 && anchorCol >= 0) {
        bool calcFree = (bArray.bubbleMap[cy][cx].bubbleId == -1);
        bool calcAdj  = IsGridAdjacent(anchorRow, anchorCol, cy, cx, oddswap);

        if (!calcFree || !calcAdj) {
            // Find the free neighbor of the anchor whose pixel center is closest to midpoint
            float bestDist = 1e30f;
            int bestRow = cy, bestCol = cx;
            bool foundAdj = false;

            for (auto [dr, dc] : GridNeighborOffsets(anchorRow, oddswap)) {
                int nr = anchorRow + dr;
                int nc = anchorCol + dc;
                if (nr < 0 || nr >= (int)bArray.bubbleMap.size()) continue;
                if (nc < 0 || nc >= (int)bArray.bubbleMap[nr].size()) continue;
                if (bArray.bubbleMap[nr][nc].bubbleId != -1) continue; // occupied

                int cellRowOffset = (bArray.bubbleMap[nr].size() == 7) ? BUBBLE_SIZE / 2 : 0;
                float cellX = (float)(bArray.bubbleOffset.x + nc * BUBBLE_SIZE + cellRowOffset);
                float cellY = (float)(bArray.bubbleOffset.y + nr * ROW_SIZE);
                float dist  = (cellX - midX)*(cellX - midX) + (cellY - midY)*(cellY - midY);
                if (dist < bestDist) {
                    bestDist = dist;
                    bestRow  = nr;
                    bestCol  = nc;
                    foundAdj = true;
                }
            }

            if (foundAdj) {
                if (!calcAdj)
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                            "GetClosestFreeCell: midpoint gave [%d][%d] not adj to anchor [%d][%d]; using [%d][%d]",
                            cy, cx, anchorRow, anchorCol, bestRow, bestCol);
                cy = bestRow;
                cx = bestCol;
            } else {
                // All anchor neighbors occupied — fall back to original BFS from anchor
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                            "All anchor [%d][%d] neighbors occupied, using BFS fallback",
                            anchorRow, anchorCol);
                std::queue<std::pair<int,int>> q;
                std::set<std::pair<int,int>> vis;
                q.push({anchorRow, anchorCol});
                vis.insert({anchorRow, anchorCol});
                bool found = false;
                while (!q.empty() && !found) {
                    auto [r, c] = q.front(); q.pop();
                    for (auto [dr, dc] : GridNeighborOffsets(r, oddswap)) {
                        int nr = r + dr, nc = c + dc;
                        if (nr < 0 || nr >= (int)bArray.bubbleMap.size()) continue;
                        if (nc < 0 || nc >= (int)bArray.bubbleMap[nr].size()) continue;
                        if (vis.count({nr, nc})) continue;
                        vis.insert({nr, nc});
                        if (bArray.bubbleMap[nr][nc].bubbleId == -1) {
                            cy = nr; cx = nc; found = true; break;
                        }
                        q.push({nr, nc});
                    }
                }
            }
        }
    } else if (bArray.bubbleMap[cy][cx].bubbleId != -1) {
        // Ceiling hit (no anchor) — BFS from calculated position
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Calculated position [%d][%d] is occupied, using BFS fallback", cy, cx);
        std::queue<std::pair<int,int>> q;
        std::set<std::pair<int,int>> vis;
        q.push({cy, cx}); vis.insert({cy, cx});
        bool found = false;
        while (!q.empty() && !found) {
            auto [r, c] = q.front(); q.pop();
            for (auto [dr, dc] : GridNeighborOffsets(r, oddswap)) {
                int nr = r + dr, nc = c + dc;
                if (nr < 0 || nr >= (int)bArray.bubbleMap.size()) continue;
                if (nc < 0 || nc >= (int)bArray.bubbleMap[nr].size()) continue;
                if (vis.count({nr, nc})) continue;
                vis.insert({nr, nc});
                if (bArray.bubbleMap[nr][nc].bubbleId == -1) {
                    cy = nr; cx = nc; found = true; break;
                }
                q.push({nr, nc});
            }
        }
    }

    *row = cy;
    *col = cx;
}

void BubbleGame::UpdateSingleBubblesAtScale(float deltaScale) {
    // Original: iter_players processes ALL players in one loop (line 2105)
    // We process ALL bubbles from ALL players together, like the original

    // Track positions already reserved by chain reactions to prevent conflicts
    std::set<std::pair<int, int>> occupiedPositions;
    for (const auto &sb : singleBubbles) {
        if (sb.chainExists && sb.chainRow != -1 && sb.chainCol != -1) {
            occupiedPositions.insert({sb.chainRow, sb.chainCol});
        }
    }

    for (size_t i = 0; i < singleBubbles.size(); i++) {
        SingleBubble &sBubble = singleBubbles[i];

        if (sBubble.shouldClear) continue;
        // Process ALL players' bubbles (original processes all in iter_players loop)
        // Don't skip based on assignedArray - process all of them!

        BubbleArray *bArray = &bubbleArrays[sBubble.assignedArray];
        bool isMini = (currentSettings.playerCount >= 3 && bArray->playerAssigned >= 1);

        const bool locallySimulatedLaunch =
            sBubble.launching &&
            OwnsArrayIndex(sBubble.assignedArray);

        // Local launches are advanced below in collision-safe substeps. Everything
        // else retains one full-scale position update per frame, including remote
        // launch animation and falling, chained, and exploding bubbles.
        if (sBubble.chainExists && !sBubble.chainReachedDest) {
            sBubble.UpdatePosition(deltaScale, MotionRealFrames());
        } else if (!sBubble.chainExists && !locallySimulatedLaunch) {
            sBubble.UpdatePosition(deltaScale, MotionRealFrames());
        }

        // NOW check if chain reaction completed (after UpdatePosition set the flag)
        if (sBubble.chainReachedDest && sBubble.chainRow != -1 && sBubble.chainCol != -1) {
            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                    "Chain reaction completed; placing bubble %d at grid[%d][%d]",
                    sBubble.bubbleId, sBubble.chainRow, sBubble.chainCol);
            bArray->PlacePlayerBubble(sBubble.bubbleId, sBubble.chainRow, sBubble.chainCol);
            bArray->newShoot = true;
            PlaySFX("stick");
            bArray->stickAnimActive = true; bArray->stickAnimFrame = 0; bArray->stickAnimSlowdown = 0;
            bArray->stickAnimPos = {(int)sBubble.pos.x, (int)sBubble.pos.y};
            sBubble.shouldClear = true; // Now clear it
            CheckPossibleDestroy(*bArray);
            // Chain reaction bubble landed — check if more chains are still in flight
            // before releasing malus (original line 2218: no chain reactions in flight)
            {
                int arr = bArray->playerAssigned;
                bool chainInFlight = false;
                for (const auto& sb : singleBubbles)
                    if (!sb.shouldClear && sb.assignedArray == arr && sb.chainExists && !sb.chainReachedDest) { chainInFlight = true; break; }
                if (!chainInFlight && (currentSettings.networkGame ? OwnsArrayIndex(arr) : (currentSettings.playerCount >= 2 || currentSettings.mpTraining)))
                    ProcessMalusQueue(bubbleArrays[arr], frameCount);
            }
            // Chain-reaction landings don't count toward the compressor/new-root counter
            // (only real fired shots do) — see CheckGameState's countForRoot parameter.
            CheckGameState(*bArray, false);
            continue;
        }

        // Handle launching bubble collisions
        if (sBubble.launching) {
            // Check if remote player has mpStickPending flag (original line 2190)
            BubbleArray* launchArray = &bubbleArrays[sBubble.assignedArray];
            if (launchArray->mpStickPending) {
                // Stick bubble at exact position from 's' message (original line 2192)
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                        "Processing mp_stick for player %d: cx=%d cy=%d col=%d",
                        sBubble.assignedArray, launchArray->stickCx, launchArray->stickCy, launchArray->stickCol);

                // -1: the 's' carried an out-of-range colour (see
                // ApplyInboundGameMessage), so use the bubble actually in flight.
                int stickCol = IsValidBubbleColor(launchArray->stickCol)
                    ? launchArray->stickCol : sBubble.bubbleId;
                launchArray->PlacePlayerBubble(stickCol, launchArray->stickCy, launchArray->stickCx);
                launchArray->newShoot = true;
                launchArray->mpStickPending = false;  // Clear flag (original line 2191)

                sBubble.shouldClear = true;
                PlaySFX("stick");
                launchArray->stickAnimActive = true; launchArray->stickAnimFrame = 0; launchArray->stickAnimSlowdown = 0;
                launchArray->stickAnimPos = {(int)sBubble.pos.x, (int)sBubble.pos.y};
                CheckPossibleDestroy(*launchArray);
                CheckGameState(*launchArray);
                continue;  // Skip normal collision detection
            }

            // In network games, skip collision detection for remote players' bubbles
            // They will be placed via 's' message to ensure sync (handled above)
            if (currentSettings.networkGame && !OwnsArrayIndex(sBubble.assignedArray)) {
                // This is a remote player's bubble - wait for their 's' message
                continue;
            }

            const int substeps = LaunchSubstepCount(sBubble.bubbleSize, deltaScale);
            const float subscale = deltaScale / static_cast<float>(substeps);
            for (int substep = 0; substep < substeps; ++substep) {
                sBubble.UpdatePosition(subscale);

                // Original line 2195: ceiling check FIRST, independent of existing bubbles
                if (sBubble.pos.y <= bArray->topLimit) {
                    int row, col;
                    GetClosestFreeCell(sBubble, *bArray, &row, &col, -1, -1, isMini);
                    SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                 "Ceiling hit: placing at row=%d col=%d pos=(%.1f,%.1f)",
                                 row, col, (float)sBubble.pos.x, (float)sBubble.pos.y);
                    if (currentSettings.networkGame && OwnsArray(*bArray)) {
                        char stickData[128];
                        snprintf(stickData, sizeof(stickData), "s%d:%d:%d:%s", col, row, sBubble.bubbleId,
                                 BuildNextColorsStr(*bArray).c_str());
                        SendGameDataFor(*bArray, stickData);
                    }
                    bArray->PlacePlayerBubble(sBubble.bubbleId, row, col);
                    bArray->newShoot = true;
                    PlaySFX("stick");
                    bArray->stickAnimActive = true; bArray->stickAnimFrame = 0; bArray->stickAnimSlowdown = 0;
                    bArray->stickAnimPos = {(int)sBubble.pos.x, (int)sBubble.pos.y};
                    sBubble.shouldClear = true;
                    CheckPossibleDestroy(*bArray);
                    // Original: the ceiling-stick branch (~2195-2204) has no malus generation at all —
                    // only the collision-stick and chain-landing branches release queued malus.
                    CheckGameState(*bArray);
                    goto STOP_ITER;
                }

                for (int hitRow = 0; hitRow < (int)bArray->bubbleMap.size(); hitRow++) {
                    for (int hitCol = 0; hitCol < (int)bArray->bubbleMap[hitRow].size(); hitCol++) {
                        Bubble &bubble = bArray->bubbleMap[hitRow][hitCol];
                        if (sBubble.IsCollision(&bubble)) {
                            int row, col;
                            GetClosestFreeCell(sBubble, *bArray, &row, &col, hitRow, hitCol, isMini);
                            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                    "Bubble stuck at row=%d, col=%d, position=(%.1f, %.1f)",
                                    row, col, (float)sBubble.pos.x, (float)sBubble.pos.y);

                            // In network game, send stick position to opponent
                            if (currentSettings.networkGame && OwnsArray(*bArray)) {
                                // Send: s{cx}:{cy}:{bubbleColor}:{nextcolors...}
                                // Perl format (frozen-bubble line 2199): "s$cx:$cy:$col:@{nextcolors}"
                                char stickData[256];
                                snprintf(stickData, sizeof(stickData), "s%d:%d:%d:%s",
                                    col, row, sBubble.bubbleId, BuildNextColorsStr(*bArray).c_str());
                                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                                        "Sending stick: col=%d row=%d color=%d nextColors=%s",
                                        col, row, sBubble.bubbleId, BuildNextColorsStr(*bArray).c_str());
                                SendGameDataFor(*bArray, stickData);
                            }

                            bArray->PlacePlayerBubble(sBubble.bubbleId, row, col);
                            bArray->newShoot = true;
                            PlaySFX("stick");
                            bArray->stickAnimActive = true; bArray->stickAnimFrame = 0; bArray->stickAnimSlowdown = 0;
                            bArray->stickAnimPos = {(int)sBubble.pos.x, (int)sBubble.pos.y};
                            sBubble.shouldClear = true;
                            CheckPossibleDestroy(*bArray);
                            // Release queued malus at stick time (original line 2218-2250)
                            // Use bArray->playerAssigned (not sBubble.assignedArray) — see note above.
                            {
                                int arr = bArray->playerAssigned;
                                bool chainInFlight = false;
                                for (const auto& sb : singleBubbles)
                                    if (sb.assignedArray == arr && sb.chainExists && !sb.chainReachedDest) { chainInFlight = true; break; }
                                if (!chainInFlight && (currentSettings.networkGame ? OwnsArrayIndex(arr) : (currentSettings.playerCount >= 2 || currentSettings.mpTraining)))
                                    ProcessMalusQueue(bubbleArrays[arr], frameCount);
                            }
                            CheckGameState(*bArray);
                            goto STOP_ITER;
                        }
                    };
                }
            }
        }
        // Handle falling bubbles without chain reactions
        // Chain reaction targets are now assigned ONCE in AssignChainReactions() (called from CheckPossibleDestroy)
        // This matches original frozen-bubble line 814-865 which processes @falling bubbles once after creating them
        // Falling bubbles just fall normally here - no per-frame chain reaction checks
        else if (sBubble.falling && !sBubble.chainExists && !sBubble.exploding) {
            // Just let the bubble continue falling
            // Chain reactions are handled by AssignChainReactions() when bubbles are first created
        }

        STOP_ITER:
        continue;
    }
    singleBubbles.erase(std::remove_if(singleBubbles.begin(), singleBubbles.end(), [](const SingleBubble &s){ return s.shouldClear; }), singleBubbles.end());

    // Update malus bubbles (they rise upward to stick position)
    // Original port used 2.0 px/frame; increased 25% to 2.5 for better feel.
    // Multiplied by deltaScale so speed is frame-rate-independent.
    const float MALUS_SPEED = 2.5f * deltaScale;
    for (auto &malus : malusBubbles) {
        if (malus.shouldClear) continue;

        // Get the BubbleArray for this malus bubble
        BubbleArray* malusArray = &bubbleArrays[malus.assignedArray];

        // Move upward toward stick position
        // Mini players use half bubble size
        bool isMini = (currentSettings.playerCount >= 3 && malusArray->playerAssigned >= 1);
        int bubbleSize = isMini ? 16 : 32;
        int rowSize = bubbleSize * 7 / 8;  // 14 for mini, 28 for full
        float targetY = (rowSize * malus.stickY) + malusArray->bubbleOffset.y;

        if (malus.posY > targetY) {
            malus.posY -= MALUS_SPEED;
            malus.pos.y = (int)malus.posY;
        } else {
            // Reached stick position - place bubble in grid
            malus.shouldStick = true;
        }

        // Stick the malus bubble to the grid
        if (malus.shouldStick) {
            // malus.stickY was computed once, back in ProcessMalusQueue, from the
            // column heights at generation time. Many frames pass while the bubble
            // rises into place, and the board can change in that column in the
            // meantime (a chain reaction, a new shot landing, a compression/new-root
            // shift). Sticking at a stale row would silently overwrite whatever
            // bubble is actually there now, or land in a gap with nothing next to
            // it. Recompute the landing row fresh from the board's current state,
            // mirroring the same top-of-column scan ProcessMalusQueue does, before
            // placing the bubble.
            const int topOfCol = TopOccupiedRowInColumn(*malusArray, malus.cx);
            malus.stickY = std::min(topOfCol + 1, 12);

            SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                         "Malus bubble sticking at cx=%d stickY=%d", malus.cx, malus.stickY);
            malusArray->PlacePlayerBubble(malus.bubbleId, malus.stickY, malus.cx);
            // Malus landing must NOT be a match activator.
            // Original uses real_stick_bubble() (no match check) for malus sticking.
            // Reset playerBubble so CheckPossibleDestroy below doesn't treat it as an
            // activator — otherwise malus landing next to same-colored bubbles would
            // generate and send malus back to opponents.
            if (malus.stickY >= 0 && malus.stickY < static_cast<int>(malusArray->bubbleMap.size()) &&
                malus.cx >= 0 && malus.cx < static_cast<int>(malusArray->bubbleMap[malus.stickY].size())) {
                malusArray->bubbleMap[malus.stickY][malus.cx].playerBubble = false;
            }
            malusArray->newShoot = true;

            // Send 'M' message to sync sticking (original line 1456-1466)
            if (currentSettings.networkGame && OwnsArray(*malusArray)) {
                char MMsg[64];
                snprintf(MMsg, sizeof(MMsg), "M%d:%d", malus.cx, malus.stickY);
                SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                             "Sending malus stick: cx=%d stickY=%d", malus.cx, malus.stickY);
                SendGameDataFor(*malusArray, MMsg);
            }

            malus.shouldClear = true;
            CheckPossibleDestroy(*malusArray);
            // Original uses real_stick_bubble() for malus sticking (line 2505/2514),
            // which does NOT increment the newroot counter. Do NOT call CheckGameState here.
        }
    }

    // Clean up malus bubbles
    malusBubbles.erase(std::remove_if(malusBubbles.begin(), malusBubbles.end(),
                                      [](const MalusBubble &m){ return m.shouldClear; }),
                       malusBubbles.end());
}
