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

#ifndef BUBBLEGAME_H
#define BUBBLEGAME_H

#include "audiomixer.h"
#include "gameplay_rng.h"
#include "platform.h"
#include "player_controls.h"
#include "playerbadge.h"
#define PI 3.1415926535897932384626433832795028841972
#include "netbot.h"

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include "sdl3_compat.h"
#include "ttftext.h"
#include "modernui.h"
#include "networkclient.h"
#include "attackmode.h"
#include "gamemode.h"
#include "netteams.h"   // kNoTeam, AreTeammates, CountFactions

#include <map>
#include <memory>
#include <vector>
#include <array>
#include <algorithm>

#pragma region "BubbleGame Defines"
// Original Perl (bin/frozen-bubble ~line 3300-3302, TARGET_ANIM_SPEED=20ms -> 50fps) default
// hurry timer: warn=250 frames/5.0s, force-fire=375 frames/7.5s, used for every mode except
// the classic numbered single-player campaign. Scaled to this port's 60fps baseline:
// 250*60/50=300, 375*60/50=450.
#define TIME_HURRY_WARN_MP 300
#define TIME_HURRY_MAX_MP 450

// Original Perl (~line 3330-3332) overrides to warn=400 frames/8.0s, force-fire=525 frames/10.5s
// ONLY for the classic numbered single-player campaign (random 1P levels and mp_train keep the
// shorter default above, same as multiplayer). Scaled to 60fps: 400*60/50=480, 525*60/50=630.
#define TIME_HURRY_WARN 480
#define TIME_HURRY_MAX 630

#define HURRY_WARN_FC 154
#define HURRY_WARN_MP_FC 125 

// frame count for animations
#define PENGUIN_HANDLEFC 71
#define PENGUIN_WAITFC 97
#define PENGUIN_WINFC 68
#define PENGUIN_LOSEFC 158

#define PENGUIN_FRAMEWAIT 1
#define TIMEOUT_PENGUIN_SLEEP 200 * 2

#define BUBBLE_STYLES 8
// A colour that came off the wire. Every colour indexes the BUBBLE_STYLES
// texture arrays, and a peer is not trusted to send one in range.
inline bool IsValidBubbleColor(int c) { return c >= 0 && c < BUBBLE_STYLES; }
#define BUBBLE_STICKFC 7
// Original Perl source values (bin/frozen-bubble line 94-97):
//   $BUBBLE_SPEED      = 10   → ported as 10/2=5 px/frame at 60fps = 300 px/sec
//   $MALUS_BUBBLE_SPEED = 30  → ported as 30/2=15 px/frame (unused; see MALUS_SPEED in bubblegame.cpp)
//   $LAUNCHER_SPEED    = 0.015 rad/frame
// Current values are the original port defaults; actual runtime speed is multiplied
// by FrozenBubble::deltaScale (3.0x desktop/browser default, 1.25x Android default).
#define BUBBLE_SPEED 10 / 2
#define MALUS_BUBBLE_SPEED 30 / 2
#define LAUNCHER_SPEED 0.015 * 0.6

#define LAUNCHER_DIAMETER 50
#define LAUNCHER_DIAMETER_MINI 25
#define CANON_ROTATIONS 100

#define COMPRESSOR_OFFSET 28
#define FREEFALL_CONSTANT 0.5
#define FROZEN_FRAMEWAIT 2
#define EXPLODE_FRAMEWAIT 2

#define PRELIGHT_SLOW 60
#define PRELIGHT_FAST 20
#define PRELIGHT_FRAMEWAIT 3

#define SCREEN_CENTER_X 640/2
#define SCREEN_CENTER_Y 480/2
#pragma endregion

//hardcoded framecount, theres like a ton of frames here
struct Penguin {
    SDL_Texture* handle[PENGUIN_HANDLEFC] = {};
    SDL_Texture* wait[PENGUIN_WAITFC] = {};
    SDL_Texture* win[PENGUIN_WINFC] = {};
    SDL_Texture* lose[PENGUIN_LOSEFC] = {};
    // curAnimation up to 13 values
    int curAnimation = 0, curFrame = 1, waitFrame = 0;
    int sleeping = 0;
    bool invertAnimation = false;
    SDL_Renderer *rend = nullptr;
    SDL_Rect rect = {};

    bool ownsTextures = true;
    std::string loadedWhich;
    SDL_Renderer *loadedRend = nullptr;

    Penguin() = default;
    Penguin(const Penguin&) = delete;
    Penguin& operator=(const Penguin&) = delete;
    void ClearTextures() {
        if (ownsTextures) {
            for (int i = 0; i < PENGUIN_HANDLEFC; i++) if (handle[i]) SDL_DestroyTexture(handle[i]);
            for (int i = 0; i < PENGUIN_WAITFC; i++) if (wait[i]) SDL_DestroyTexture(wait[i]);
            for (int i = 0; i < PENGUIN_WINFC; i++) if (win[i]) SDL_DestroyTexture(win[i]);
            for (int i = 0; i < PENGUIN_LOSEFC; i++) if (lose[i]) SDL_DestroyTexture(lose[i]);
        }
        for (int i = 0; i < PENGUIN_HANDLEFC; i++) handle[i] = nullptr;
        for (int i = 0; i < PENGUIN_WAITFC; i++) wait[i] = nullptr;
        for (int i = 0; i < PENGUIN_WINFC; i++) win[i] = nullptr;
        for (int i = 0; i < PENGUIN_LOSEFC; i++) lose[i] = nullptr;
        ownsTextures = true;
        loadedWhich.clear();
        loadedRend = nullptr;
    }
    ~Penguin() {
        ClearTextures();
    }

    void BorrowFrom(const Penguin& owner, SDL_Rect rct) {
        if (&owner == this) {
            rect = rct;
            return;
        }
        ClearTextures();
        rend = owner.rend;
        rect = rct;
        ownsTextures = false;
        loadedWhich = owner.loadedWhich;
        loadedRend = owner.loadedRend;
        for (int i = 0; i < PENGUIN_HANDLEFC; i++) handle[i] = owner.handle[i];
        for (int i = 0; i < PENGUIN_WAITFC; i++) wait[i] = owner.wait[i];
        for (int i = 0; i < PENGUIN_WINFC; i++) win[i] = owner.win[i];
        for (int i = 0; i < PENGUIN_LOSEFC; i++) lose[i] = owner.lose[i];
    }

    void LoadPenguin(SDL_Renderer* renderer, const char *whichOne, SDL_Rect rct) {
        if (ownsTextures && loadedRend == renderer && loadedWhich == whichOne && handle[0] != nullptr) {
            rend = renderer;
            rect = rct;
            return;
        }
        ClearTextures();
        rend = renderer;
        rect = rct;
        ownsTextures = true;
        loadedRend = renderer;
        loadedWhich = whichOne ? whichOne : "";

        char rel[256];
        for (int i = 0; i < PENGUIN_HANDLEFC; i++) {
            snprintf(rel, sizeof(rel), "/gfx/pinguins/anime-shooter_%s_%04d.png", whichOne, i + 1);
            handle[i] = IMG_LoadTexture(renderer, ASSET(rel).c_str());
        }
        for (int i = 0; i < PENGUIN_WAITFC; i++) {
            snprintf(rel, sizeof(rel), "/gfx/pinguins/wait_%s_%04d.png", whichOne, i + 1);
            wait[i] = IMG_LoadTexture(renderer, ASSET(rel).c_str());
        }
        for (int i = 0; i < PENGUIN_WINFC; i++) {
            snprintf(rel, sizeof(rel), "/gfx/pinguins/win_%s_%04d.png", whichOne, i + 1);
            win[i] = IMG_LoadTexture(renderer, ASSET(rel).c_str());
        }
        for (int i = 0; i < PENGUIN_LOSEFC; i++) {
            snprintf(rel, sizeof(rel), "/gfx/pinguins/loose_%s_%04d.png", whichOne, i + 1);
            lose[i] = IMG_LoadTexture(renderer, ASSET(rel).c_str());
        }
    }

    int PlayAnimation(int animId) {
        if (animId > 12) return 0;
        curAnimation = animId;
        curFrame = 0;

        //check if animation needs invertion or not
        if (curAnimation == 2 || curAnimation == 7) invertAnimation = true;
        else invertAnimation = false;

        if (curAnimation == 1) curFrame = 21;
        else if (curAnimation == 2) curFrame = 19;
        else if (curAnimation == 7) curFrame =71;

        switch(curAnimation) {
            case 0: curFrame = 20; break;
            case 1: curFrame = curFrame < 21 || curFrame > 50 ? (invertAnimation == true ? (curFrame < 21 ? PlayAnimation(0) : 50) : (curFrame > 50 ? PlayAnimation(0) : 21)) : curFrame; break;
            case 2: curFrame = curFrame < 2 || curFrame > 19 ? (invertAnimation == true ? (curFrame < 2 ? PlayAnimation(3) : 19) : (curFrame > 19 ? PlayAnimation(3) : 2)) : curFrame; break;
            case 3: curFrame = 1; break;
            case 4: curFrame = curFrame < 2 || curFrame > 19 ? (invertAnimation == true ? (curFrame < 2 ? PlayAnimation(0) : 19) : (curFrame > 19 ? PlayAnimation(0) : 2)) : curFrame; break;
            case 5: curFrame = curFrame < 51 || curFrame > 70 ? (invertAnimation == true ? (curFrame < 51 ? PlayAnimation(6) : 70) : (curFrame > 70 ? PlayAnimation(6) : 51)) : curFrame; break;
            case 6: curFrame = 71; break;
            case 7: curFrame = curFrame < 51 || curFrame > 71 ? (invertAnimation == true ? (curFrame < 51 ? PlayAnimation(0) : 71) : (curFrame > 71 ? PlayAnimation(0) : 51)) : curFrame; break;
            case 8: curFrame = curFrame < 1 || curFrame > 74 ? (invertAnimation == true ? (curFrame < 1 ? PlayAnimation(9) : 74) : (curFrame > 74 ? PlayAnimation(9) : 1)) : curFrame; break;
            case 9: curFrame = curFrame < 75 || curFrame > 97 ? (invertAnimation == true ? 97 : 75) : curFrame; break;
            case 10: curFrame = curFrame < 1 || curFrame > 68 ? (invertAnimation == true ? 68 : 1) : curFrame; break;
            case 11: curFrame = curFrame < 1 || curFrame > 64 ? (invertAnimation == true ? (curFrame < 1 ? PlayAnimation(12) : 64) : (curFrame > 64 ? PlayAnimation(12) : 1)) : curFrame; break;
            case 12: curFrame = curFrame < 65 || curFrame > 158 ? (invertAnimation == true ? 158 : 65) : curFrame; break;
        }

        return curFrame;
    }

    void UpdateFrame() {
        //check if animation needs invertion or not
        if (curAnimation == 2 || curAnimation == 7) invertAnimation = true;
        else invertAnimation = false;

        if(waitFrame >= PENGUIN_FRAMEWAIT) {
            waitFrame = 0;
            if (invertAnimation == false) curFrame++;
            else curFrame--;
        }
        else waitFrame++;

        switch(curAnimation) {
            case 0: curFrame = 20; break;
            case 1: curFrame = curFrame < 21 || curFrame > 50 ? (invertAnimation == true ? (curFrame < 21 ? PlayAnimation(0) : 50) : (curFrame > 50 ? PlayAnimation(0) : 21)) : curFrame; break;
            case 2: curFrame = curFrame < 2 || curFrame > 19 ? (invertAnimation == true ? (curFrame < 2 ? PlayAnimation(3) : 19) : (curFrame > 19 ? PlayAnimation(3) : 2)) : curFrame; break;
            case 3: curFrame = 1; break;
            case 4: curFrame = curFrame < 2 || curFrame > 19 ? (invertAnimation == true ? (curFrame < 2 ? PlayAnimation(0) : 19) : (curFrame > 19 ? PlayAnimation(0) : 2)) : curFrame; break;
            case 5: curFrame = curFrame < 51 || curFrame > 70 ? (invertAnimation == true ? (curFrame < 51 ? PlayAnimation(6) : 70) : (curFrame > 70 ? PlayAnimation(6) : 51)) : curFrame; break;
            case 6: curFrame = 71; break;
            case 7: curFrame = curFrame < 51 || curFrame > 71 ? (invertAnimation == true ? (curFrame < 51 ? PlayAnimation(0) : 71) : (curFrame > 71 ? PlayAnimation(0) : 51)) : curFrame; break;
            case 8: curFrame = curFrame < 1 || curFrame > 74 ? (invertAnimation == true ? (curFrame < 1 ? PlayAnimation(9) : 74) : (curFrame > 74 ? PlayAnimation(9) : 1)) : curFrame; break;
            case 9: curFrame = curFrame < 75 || curFrame > 97 ? (invertAnimation == true ? 97 : 75) : curFrame; break;
            case 10: curFrame = curFrame < 1 || curFrame > 68 ? (invertAnimation == true ? 68 : 1) : curFrame; break;
            case 11: curFrame = curFrame < 1 || curFrame > 64 ? (invertAnimation == true ? (curFrame < 1 ? PlayAnimation(12) : 64) : (curFrame > 64 ? PlayAnimation(12) : 1)) : curFrame; break;
            case 12: curFrame = curFrame < 65 || curFrame > 158 ? (invertAnimation == true ? 158 : 65) : curFrame; break;
        }
    }

    SDL_Texture *CurrentFrame() {
        UpdateFrame();
        
        if (curAnimation <= 7) return handle[curFrame - 1];
        else if (curAnimation == 8 || curAnimation == 9) return wait[curFrame - 1];
        else if (curAnimation == 10) return win[curFrame - 1];
        else return lose[curFrame - 1];
    }

    void Render() {
        SDL_FRect fr = ToFRect(rect); SDL_RenderTexture(rend, CurrentFrame(), nullptr, &fr);
    }
};

struct Bubble {
    int bubbleId = -1; // id to use bubble image
    SDL_Point pos = {}; // current position, top left aligned
    bool playerBubble = false; // if bubble was launched by player
    bool shining = false; // doing that shiny animation
    bool frozen = false; // frozen (game over)
    SDL_Rect coords = {}, frozenCoords = {};

    void MeasureRects(SDL_Texture *bubbleT, SDL_Texture *frozenT){
        SDL_Point size;
        float fw, fh; SDL_GetTextureSize(bubbleT, &fw, &fh); size.x = (int)fw; size.y = (int)fh;
        coords = {pos.x, pos.y, size.x, size.y};
        SDL_GetTextureSize(frozenT, &fw, &fh); size.x = (int)fw; size.y = (int)fh;
        frozenCoords = {pos.x - 2, pos.y - 2, size.x, size.y};
    }

    void RenderFrozen(SDL_Renderer *rend, SDL_Texture *frozen) {
        if (bubbleId == -1) return;
        { SDL_FRect fr = ToFRect(frozenCoords); SDL_RenderTexture(rend, frozen, nullptr, &fr); }
    }

    void Render(SDL_Renderer *rend, SDL_Texture *bubbles[], SDL_Texture *shinyTexture, SDL_Texture *frozenTexture) {
        if (bubbleId == -1) return;
        MeasureRects(bubbles[bubbleId], frozenTexture);
        { SDL_FRect fr = ToFRect(coords); SDL_RenderTexture(rend, bubbles[bubbleId], nullptr, &fr); }
        if (frozen) RenderFrozen(rend, frozenTexture);
        if(shining) { SDL_FRect fr = ToFRect(coords); SDL_RenderTexture(rend, shinyTexture, nullptr, &fr); }
    };
};

struct Shooter {
    SDL_Texture *texture = nullptr;
    SDL_Renderer *renderer = nullptr;
    float angle = PI/2.0f;
    SDL_Rect rect = {};
    SDL_Rect lowRct = {};

    void Render(bool /*lowGfx*/){
        // Always render the cannon with rotation regardless of gfx quality
        double degrees = -(((angle*CANON_ROTATIONS)/(PI/2.0f) + 0.5) - CANON_ROTATIONS);
        { SDL_FRect fr = ToFRect(rect); SDL_RenderTextureRotated(renderer, texture, nullptr, &fr, degrees, NULL, SDL_FLIP_NONE); }
    }
};

// >5-player network battle royale: player 0 keeps the case-5 center board and is always
// visible; remote players are parked round-robin at the 4 case-5 mini-board slot
// geometries and paged in/out of view via BubbleGame::netViewPage. Old cap this replaces
// was a bare literal 5 everywhere below.
inline constexpr int MAX_NET_PLAYERS = 20;

struct SetupSettings {
    bool chainReaction = false;
    int playerCount = 1;
    bool networkGame = false;
    bool randomLevels = false;
    bool singlePlayerTargetting = false;
    int startLevel = 1;
    bool mpTraining = false;  // 1P multiplayer training mode (timed, score-based)
    bool localMultiplayer = false;  // True for local controller-based multiplayer
    int playerColors[MAX_NET_PLAYERS] = {8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8};  // Per-player color count (5-8)
    bool disableCompression[MAX_NET_PLAYERS] = {};  // Per-player: skip row compression
    // Per-player shots between new rows (multiplayer); 0 = kNewRowShotsDefault.
    int newRowShots[MAX_NET_PLAYERS] = {};
    bool aimGuide[MAX_NET_PLAYERS] = {};  // Per-player: show aim trajectory guide
    int victoriesLimit = 0;  // 0 = unlimited; >0 = first to reach this wins the match
    bool mouseEnabled = false;  // Mouse/touchscreen aim+fire for player 1
    // What ends a round: last player standing, clearing your board, racing to a
    // pop count, or a countdown. See gamemode.h for the per-mode rules.
    GameMode gameMode = GameMode::Classic;
    int raceTarget = kRaceTargetDefault;      // Race: pops needed to win the round
    int timedSeconds = kTimedSecondsDefault;  // Timed: how long the round runs
    AttackMode attackMode = AttackMode::On;  // Attack bubbles: ON / OFF / with canceling
    // Per-player team number: kNoTeam (0) for a free agent, or 1..kMaxTeams.
    // Widened to MAX_NET_PLAYERS to match playerColors/disableCompression/
    // aimGuide; fully resolved at game start (menu fills it), so the static
    // initializer is just a placeholder.
    //
    // There is no longer a teamMode flag beside this. Teams are a per-player
    // setting in every game mode, and the rules that used to be gated on that
    // flag are asked of the team numbers directly (AreTeammates / CountFactions
    // in netteams.h) -- which, with every player on kNoTeam, reduce to exactly
    // the free-for-all the flag used to select.
    int playerTeams[MAX_NET_PLAYERS] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    bool continueWhenPlayersLeave = true;
    // Per-player: this slot is played by the AI rather than a person. Sized
    // like the other per-player arrays so network rooms can use it too.
    bool playerIsBot[MAX_NET_PLAYERS] = {};
    // How hard the bots try: 0 easy, 1 normal, 2 hard. One setting for all of
    // them -- a per-bot dial is more knobs than the room screen can justify.
    int botSkill = 1;
};

// Shared between the lobby/game-room team UI and in-gameplay team indicators
// (bubblegame_render.cpp) so a team reads the same color everywhere. Indexed
// by playerTeams[i] - 1.
inline constexpr SDL_Color kTeamColors[5] = {
    {255, 112, 112, 255}, {92, 184, 255, 255}, {255, 211, 66, 255},
    {132, 220, 130, 255}, {205, 139, 255, 255}
};
// NetworkClient clamps peer-supplied team numbers to [1, kMaxTeams] before they
// reach these indexing sites; keep the two in step or that clamp stops covering
// the whole array.
static_assert(std::size(kTeamColors) == static_cast<size_t>(kMaxTeams),
              "kTeamColors must have one entry per team that OPTIONS can assign");

struct BubbleArray {
    std::array<std::vector<Bubble>, 13> bubbleMap;
    SDL_Point bubbleOffset;
    Penguin penguinSprite;
    Shooter shooterSprite;
    int playerAssigned = 0, nextBubble = 0, curLaunch = 0, leftLimit = 0, rightLimit = 0, topLimit = 0, numSeparators = 0, turnsToCompress = 9, dangerZone = 12, explodeWait = EXPLODE_FRAMEWAIT,
        frozenWait = FROZEN_FRAMEWAIT, waitPrelight = PRELIGHT_SLOW, prelightTime = waitPrelight, framePrelight = PRELIGHT_FRAMEWAIT, alertColumn = 0;
    // Counted in real 60 fps frames (BubbleGame::stepRealFrames), not steps.
    float hurryTimer = 0, warnTimer = 0;
    int score = 0, chainLevel = 0;  // Score tracking and chain reaction multiplier
    bool shooterLeft = false, shooterRight = false, shooterCenter = false, shooterAction = false, newShoot = true, mpWinner = false, mpDone = false;
    // Snapshot of shooterLeft/Right/Center/Action (+ mouse aim) taken each
    // frame by ResolvePlayerControls(), before ApplyPlayerControls() acts on
    // them. Unused by live play; the anchor a future replay recorder hooks
    // into. See docs/REPLAY_PLAN.md / docs/REPLAY_PROGRESS.md.
    PlayerControls lastControls;
    float mouseTargetAngle = -1.f;  // -1 = inactive; set from mouse/touch position
    bool mouseFirePending = false;   // set on mouse click / touch-up
    bool mouseFireWasTouch = false;  // that pending fire came from a finger, not a mouse
    bool mouseFireNext = false;      // that pending fire is a skip shot (right click, low touch)
    // Which device this player has actually been shooting with this round:
    // 'K' keyboard, 'M' mouse, 'T' touch, 'G' gamepad, or 0 before their first
    // shot. Latched per shot rather than decided once, so a player who picks up
    // a pad mid-round is shown holding a pad from their next bubble onward --
    // the badge answers "what are they playing with right now", which is the
    // only reading that stays true for a round somebody switches during.
    //
    // For an array this client owns, changes are broadcast with the 'i' opcode
    // (ReportRoundInput); for everyone else's, this is set from the 'i' messages
    // arriving from them. Reset for every array at the start of each round, so a
    // player who sits out a round shows no badge for it rather than last round's.
    char roundInput = 0;

    // Player state for multiplayer (original: $pdata{$player}{state} and {left})
    enum class PlayerState { ALIVE, LOST, LEFT };
    PlayerState playerState = PlayerState::ALIVE;
    int lobbyPlayerId = -1;  // The lobby/network player ID (for mapping network messages to player arrays)
    std::string playerNickname = "";  // Player nickname for display
    int winCount = 0;  // Number of rounds won by this player
    // Round/match statistics (bubbles fired, bubbles popped, malus sent, malus
    // received, malus blocked by canceling -- see AttackMode::Canceling).
    // r* = current round (reset every round); m* = whole match (reset at NewGame).
    // In network games each client owns array 0's stats; remote arrays are filled from 'S' sync messages.
    int rFired = 0, rPopped = 0, rSent = 0, rRecv = 0, rKills = 0, rBlk = 0;
    int mFired = 0, mPopped = 0, mSent = 0, mRecv = 0, mKills = 0, mBlk = 0;
    // Array index of whoever last sent this player malus (-1 = never attacked this
    // round). Set at every real malus send site (network and local multiplayer);
    // ApplyPlayerLoss credits this player's attacker with a kill on death. Not
    // reset by who's currently ALIVE -- an attacker who has since died still gets
    // credit, matching "last attacker gets the kill" with no time limit.
    int lastAttackerIdx = -1;
    // Transient on-screen alerts: "who just sent you malus and how many" (fades out over time).
    // `blocked` marks the toast a cancel raises ("Blocked  -3") rather than an
    // incoming hit ("nick  +3"). Without it the mechanic is invisible: the
    // queue silently shrinks and nothing on screen says why.
    struct MalusAlert { std::string fromNick; int count; int framesLeft; bool blocked = false; };
    std::vector<MalusAlert> malusAlerts;
    int numColors = 8;  // Number of bubble colors for this player (5-8)
    bool compressionDisabled = false;  // If true, rows never drop down for this player
    int newRowShots = kNewRowShotsDefault;  // Multiplayer: shots between new rows
    bool aimGuideEnabled = false;      // If true, draw aim trajectory guide for this player

    bool suppressFireUntilRelease = false;  // Block fire key for one frame after round transition

    // Bot control. A bot drives the same shooterLeft/Right/Action flags a
    // person's keyboard does rather than placing bubbles directly, so it is
    // subject to every rule a player is -- aim speed, the fire-release
    // interlock, the hurry timer -- and its penguin animates normally.
    bool isBot = false;
    int botSkill = 1;                 // index into BubbleAI::Skill
    unsigned botRng = 0;              // own stream, independent of the game's rand()
    float botTargetAngle = -1.0f;     // < 0 when it has not chosen a shot yet
    float botThinkFrames = 0;           // deliberate pause before it commits
    // The bot's next press is the Swap button: with the pocket empty it
    // pockets the loaded bubble, with one pocketed it fires that one.
    bool botSwap = false;

    // Network game action flags (original: $actions{$player}{mp_fire} and {mp_stick})
    bool mpFirePending = false;  // Set to true when we receive 'f' message, cleared after firing
    float pendingAngle = 0.0f;   // The angle from the 'f' message
    // The colour the shooter actually launched, from the 'f' message's
    // optional ";{color}" tail (-1 from an older peer, which never sends it).
    // Launched instead of this board's own curLaunch: a skip shot fires the
    // next bubble, and a peer has no other way to know.
    int pendingLaunchColor = -1;
    // The swap pocket (PlayerControls::fireNext): -1 empty, else the colour
    // held there. The first press pockets the loaded bubble; every press
    // after that fires the pocketed one and pockets the loaded one instead.
    // Emptied at every level/round start (ResetRoundInputState). Only the
    // local player's board ever fills it: a peer's pocket is not on the wire.
    int pocketColor = -1;
    bool mpStickPending = false; // Set to true when we receive 's' message, cleared after sticking
    int stickCx = 0, stickCy = 0, stickCol = 0;  // Stick position and color from 's' message

    // Stick effect animation (original: $sticking_bubble / $pdata{sticking_step})
    bool stickAnimActive = false;
    int stickAnimFrame = 0;
    int stickAnimSlowdown = 0;
    SDL_Point stickAnimPos = {0, 0};

    SDL_Rect compressorRct = {}, lGfxShooterRct = {}, curLaunchRct = {}, nextBubbleRct = {}, onTopRct = {}, frozenBottomRct = {}, hurryRct = {};
    SDL_Texture *hurryTexture = nullptr;
    bool hurryWarnVisible = false;  // Set by ResolvePlayerControls(); read by DrawHurryWarning() (pure draw, R1d).
    SDL_Point scorePos = {10, 10};  // Score display position (original: $POS{scores})

    // Malus/attack system for multiplayer
    std::vector<int> malusQueue;  // Queue of malus bubbles to generate (frame numbers when awarded)

    // Perl-compatible next-colors queue (original: $pdata{$player}{nextcolors})
    // 8 upcoming bubble IDs, synced via 's' messages so all clients agree on new root row colors
    std::vector<int> nextColors;

    // >5-player network battle royale: player 0 keeps the case-5 center board and is
    // always visible; remote players are parked round-robin at the 4 case-5 mini-board
    // slot geometries and paged in/out of view via BubbleGame::netViewPage.
    bool boardVisible = true;  // Whether this array's board should be rendered this frame
    int parkedSlot = -1;       // -1 for player 0 / <=5-player games; 0-3 mini-slot index otherwise
    int displaySlot = -1;      // -1 or 0-3 corner slot where this board is *drawn* (spillover in auto mode)
    bool wasInDanger = false;  // last observed danger state; edge-detects auto view re-ranks
    // >5-player royale: frames left to blink this board's border after actually being
    // attacked (SendMalusToOpponent's send sites set it) -- distinct from sendMalusToOne,
    // which is the local player's persistent manual-target selection, not an attack event.
    // A single attack can hit several boards at once (the <=5-alive-players split
    // fallback), so each board tracks its own timer independently.
    int attackFlashFramesLeft = 0;

    std::vector<int> remainingBubbles() {
        std::vector<int> a;
        for (int i = 0; i < 13; i++) {
            for (const Bubble &bubble : bubbleMap[i]) {
                if (bubble.bubbleId != -1 && std::count(a.begin(), a.end(), bubble.bubbleId) == 0) a.push_back(bubble.bubbleId); 
            }
        }

        return a;
    }

    bool allClear() {
        for (int i = 0; i < 13; i++) {
            for (const Bubble &bubble : bubbleMap[i]) {
                if (bubble.bubbleId != -1) return false; 
            }
        }

        return true;
    }
    
    bool bubbleOnDanger() {
        for (int i = 0; i < 13; i++) {
            for (const Bubble &bubble : bubbleMap[i]) {
                if (i >= dangerZone && bubble.bubbleId != -1) return true; 
            }
        }

        return false;
    }

    // True when any bubble is within `margin` rows of the danger zone (used by
    // the >5-player royale auto-ranker so it surfaces boards *approaching*
    // danger instead of boards that are already dead).
    bool bubbleNearDanger(int margin = 2) const {
        const int threshold = dangerZone - margin;
        for (int i = threshold < 0 ? 0 : threshold; i < 13; i++) {
            for (const Bubble &bubble : bubbleMap[i]) {
                if (bubble.bubbleId != -1) return true;
            }
        }
        return false;
    }

    void ExpandOffset(int ex, int ey) {
        bubbleOffset.x += ex;
        bubbleOffset.y += ey;
        topLimit += ey;
        leftLimit += ex;
        rightLimit += ex;

        for (int i = 0; i < 13; i++) {
            for (Bubble &bubble : bubbleMap[i]) {
                bubble.pos.x += ex;
                bubble.pos.y += ey;
            }
        }
    }

    // row/col reach here from a peer's `s`, `m`/`M` and malus payloads, none of
    // which are range-checked upstream, so this is the choke point that keeps an
    // arbitrary cell reference off the board. Drop an out-of-range placement:
    // a sender following the protocol never produces one, and a malformed one
    // must not index outside bubbleMap or the row's vector.
    void PlacePlayerBubble(int bubbleId, int row, int col) {
        if (row < 0 || row >= static_cast<int>(bubbleMap.size()))
            return;
        std::vector<Bubble> &cells = bubbleMap[row];
        if (col < 0 || col >= static_cast<int>(cells.size()))
            return;
        if (!IsValidBubbleColor(bubbleId))
            return;
        Bubble &bubble = cells[col];
        bubble.bubbleId = bubbleId;
        bubble.playerBubble = true;
    }
};

class BubbleGame final
{
public:
    BubbleGame(const SDL_Renderer *renderer);
    BubbleGame(const BubbleGame&) = delete;
    ~BubbleGame();

    // Whether this instance is running a live game or a local replay.
    // Playback suppresses every external effect -- highscore/campaign
    // persistence, tournament reporting, stats/network sends, the lobby
    // summary, opt-in telemetry, chat and gameplay network traffic, and the
    // mid-round settings write -- while keeping the in-memory scores/stats
    // needed to display the recorded result. Live is the default and behaves
    // exactly as before. See docs/REPLAY_PLAN.md's SessionMode boundary.
    enum class SessionMode { Live, Playback };
    SessionMode GetSessionMode() const { return sessionMode; }
    // A replay's simulation rules version (replay_format.h), set by the
    // player after RestoreRoundStart().
    void SetPlaybackRulesVersion(int version) { playbackRulesVersion = version; }
    void SetSessionMode(SessionMode mode) { sessionMode = mode; }
    bool EffectsEnabled() const { return sessionMode == SessionMode::Live; }

    // One inbound gameplay payload already parsed out of the wire envelope
    // ("GAMEMSG:{senderId}:{data}"), carrying the sending lobby player id and
    // the raw data bytes (whose first char is the opcode). R6a records the
    // ordered list of these that ProcessNetworkMessages() actually applied in
    // one step and replays it through the same handler; see
    // docs/REPLAY_PROGRESS.md (R6a).
    struct InboundGameEvent {
        int senderId = 0;
        std::string gameData;
    };

    // One frame of simulation: input, physics, timers, animations, RNG,
    // networking and transient text aging. Returns false only when the frame
    // must not be drawn (the tournament-return and round-sync-wait early
    // returns that used to live inside Render()). Call once per step.
    bool AdvanceSimulation();
    // One simulation step driven by a recorded deltaScale and game clock
    // instead of the live wall-clock singleton. Identical to
    // AdvanceSimulation() in every other respect: it is the same shared inner
    // step body. A replay driver sets bubbleArrays[seat].lastControls for this
    // step, then calls this. See docs/REPLAY_PLAN.md / docs/REPLAY_PROGRESS.md
    // (R3, R5b).
    bool AdvancePlaybackStep(float recordedDeltaScale, Uint32 recordedGameClockMs);
    // Pure presentation: draws the current state. Safe to call any number of
    // times for the same simulation step -- it advances no gameplay state,
    // consumes no gameplay RNG and sends no traffic.
    void Draw();

    void Render(void);
    void RenderPaused(void);
    void NewGame(SetupSettings setup);
    void HandleInput(SDL_Event *e);
    void HandleMouseAim(float mx, float my);  // logical canvas coords (0-640, 0-480)
    // fromTouch distinguishes a finger from a mouse for the input badge only;
    // the two are the same shot everywhere else. Defaulted so the existing
    // mouse call sites (and tests) read unchanged.
    // skipShot: fire the next bubble instead (PlayerControls::fireNext) --
    // a right click, or a touch released on the strip around the launcher
    // (SkipShotTouchY). Ignored where FireNextAllowed() is false.
    void HandleMouseFire(bool fromTouch = false, bool skipShot = false);
    // Touches released this far above the local launcher's centre, or
    // lower, are skip shots; higher up, ordinary shots. That is the strip
    // around the launcher, just under the deepest bubble a live board can
    // hold in every layout: the launcher's centre is at y 406-407 in all of
    // them, and a board's lowest bubble ends at 391 (1 player: row 11 is
    // 51 + 11 * 28 + 32; compression moves the danger row up as it moves the
    // board down, so that never changes), 371 (2) or 384 (3 and more). So
    // every bubble can still be touched for an ordinary shot. It was half
    // the screen (y 240) at first, which made a touch on a low bubble a skip
    // shot.
    static constexpr float kSkipShotAboveLauncher = 15.f;
    float SkipShotTouchY() const {
        const SDL_Rect& r = bubbleArrays[0].shooterSprite.rect;
        return r.y + r.h * 0.5f - kSkipShotAboveLauncher;
    }
    bool TouchIsSkipShot(float y) const { return FireNextAllowed() && y >= SkipShotTouchY(); }
    // A right click in a game is a skip shot where one is possible with the
    // mouse, and leaves the game (ESC) everywhere else, as it always did.
    bool RightClickIsSkipShot() const { return FireNextAllowed() && currentSettings.mouseEnabled; }

    // True when a finger press/release pair is an unambiguous "go back" swipe
    // rather than an aim-and-fire. Touch is the only input with no way out of a
    // round otherwise: the keyboard has Escape, gamepads have B, and Android
    // has its own back button, but iOS has none of the three.
    //
    // The gesture has to start at or below the shooter barrel. HandleMouseAim
    // already ignores everything from there down, so that band is the one part
    // of the playfield where a long drag cannot also be someone aiming -- and
    // an accidental match here would quit a game in progress, not merely
    // misfire a bubble. All coordinates are logical canvas coords.
    bool IsTouchBackSwipe(float startX, float startY, float endX, float endY) const;
    void UpdatePenguin(BubbleArray &bArray, float deltaScale);
    PlayerControls ResolvePlayerControls(BubbleArray &bArray, float deltaScale);
    void ApplyPlayerControls(BubbleArray &bArray, const PlayerControls &controls, float deltaScale);
    void DriveBot(BubbleArray &bArray, float deltaScale);

    // True when this client simulates the array's physics and is the
    // authority for what happens on it: every array in a local game, the
    // local player in a network game, and any bot this client is hosting.
    // Remote players' boards are replayed from their messages instead, so
    // simulating them here would fight the sync rather than agree with it.
    bool OwnsArray(const BubbleArray &bArray) const {
        return !currentSettings.networkGame || bArray.playerAssigned == 0 || bArray.isBot;
    }
    bool OwnsArrayIndex(int idx) const {
        return idx >= 0 && idx < MAX_NET_PLAYERS && OwnsArray(bubbleArrays[idx]);
    }
    // Route one in-game payload to whichever connection speaks for this
    // array: the player's own, or the bot's separate socket. The server tags
    // messages by the connection they arrive on, so a bot's move cannot be
    // sent down the host's link.
    bool SendGameDataFor(const BubbleArray &bArray, const char *payload);
    // Answer the end-of-round handshake for every seat this client holds.
    bool SendReadyForNextRound();
    // True when an incoming message's sender is a seat we speak for -- our
    // own connection, or one of our bots'. The server relays every in-game
    // message to the room except back to the sender, so a bot's moves arrive
    // here on the host's own connection, describing a board the host has
    // already simulated.
    bool OwnsSenderId(int senderId) const;
    // Read (and discard) whatever the bots' sockets have received.
    void PumpBotConnections();
    // Take over the bots the lobby connected while the room was filling.
    // Each bot carries its own skill (set by the lobby when it was added,
    // NetBotConnection::SetSkill) rather than one value applied to all of
    // them, so a room can mix difficulties.
    void AdoptBots(std::vector<std::unique_ptr<NetBotConnection>> bots);
    // PART and close every bot, whether seated or still pending.
    void ReleaseBots();

    void LoadLevelset(const char *path);
    void LoadLevel(int id);

    // Controller management for local multiplayer
    void InitControllers();
    void CloseControllers();

    // Network game methods
    void SendNetworkBubbleShot(BubbleArray &bArray);
    void ProcessNetworkMessages();

    bool playedPause = false;
    // SDL_GetTicks() when the current attempt started -- set in NewGame() and
    // ReloadGame(). Used only to compute play_time for the opt-in
    // highscore-stats upload (see CheckGameState()'s loss branch); nothing
    // else reads it.
    Uint32 gameStartTime = 0;

    // Which local highscore table a classic solo run counts toward: keyboard
    // (including gamepad -- both read through the same PlayerKeys/shooterAction
    // path) and mouse/touch are tracked separately (see HighscoreManager),
    // because a mouse-aimed run is not comparable to a keyboard/gamepad one.
    //
    // Set where a shot actually launches (bubblegame_shooter.cpp) and reset
    // for every level in NewGame()/ReloadGame(): Mouse as soon as any
    // mouse/touch shot fires, Keyboard if every shot was keyboard/gamepad
    // (a hurry-forced shot counts as keyboard). Mixing never disqualifies a
    // level (user decision): it goes to the mouse/touch table.
    enum class ScoringInputMethod { Unset, Keyboard, Mouse };
    ScoringInputMethod scoringInputMethod = ScoringInputMethod::Unset;
    // Whether this session's cleared levels go to the world board
    // (worldscores.h): classic solo, standard levelset, started at level 1.
    // Set once in NewGame(); a retry (ReloadGame) keeps the same run going.
    bool runEligibleForWorld = false;
    // Shots the local player has fired this run, across levels: shown under
    // the 1-player score and kept with the run's highscores (local and
    // world). Like the run's clock, it carries on through CONTINUE and only
    // NewGame() or START OVER zero it.
    int runShots = 0;
    bool ShowsShotCount() const;
    // "+N" floating up from where a shot landed, for the points that shot
    // earned (its popped group plus whatever fell, chain multiplier
    // included). One-player games only (ShowsScorePopups). Display only:
    // spawned in CheckPossibleDestroy, aged once per simulation step like
    // comboDisplayTimer, drawn by Draw(); never part of replay state.
    // `dropped` > 0 marks an "N DROPPED!" entry (the bubbles a shot cut
    // loose) instead of a "+N": pushed in every 1-player game, drawn only
    // where the modern HUD is (UsesModernHud).
    struct ScorePopup { int x, y; int points; int age; int dropped = 0; };
    static constexpr int kScorePopupFrames = 60;
    std::vector<ScorePopup> scorePopups;
    bool ShowsScorePopups() const;

    // The modern HUD: the score panel, the cleared/lost/paused cards, the
    // level drop-in and "N DROPPED!". Every 1-player game but multiplayer
    // training (ShowsShotCount); it used to be a setting, GFX:ModernTheme,
    // with an ORIGINAL look, removed (user decision). All of it is drawing;
    // none of it is simulation or replay state.
    bool UsesModernHud() const;
    // The pause button in the top-right corner of a 1-player game, the
    // tap/click way to pause; the PAUSE key and a pad's Start
    // still work. FrozenBubble's event pump hit-tests it before a click
    // would fire, and any tap resumes a paused game.
    static constexpr SDL_Rect kPauseBtnRect = {600, 8, 32, 32};
    bool ShowsPauseButton() const;
    bool PauseButtonHit(float x, float y) const;
    // The in-game menu: a button in the top-left corner of every live game
    // (kMenuBtnRect), the tap/click way out, opening a card of rows
    // (GameMenuItems): RESUME; RESTART LEVEL and START OVER in the classic
    // campaign; SOUND and MUSIC switches; CONTROLS, a page rebinding the
    // player's own keys; and QUIT (LEAVE online). A local game pauses under
    // it (FrozenBubble's own pause); an online one keeps running and only the
    // local player's controls stop. RESTART LEVEL, START OVER and LEAVE ask
    // first, Cancel focused. ESC still quits straight away, as it always has.
    static constexpr SDL_Rect kMenuBtnRect = {8, 8, 32, 32};
    enum class GameMenuItem { Resume, RestartLevel, StartOver, Sound, Music, ColorBlind, Controls, Quit };
    enum class GameMenuPage { Main, Confirm, Controls };
    std::vector<GameMenuItem> GameMenuItems() const;
    bool ShowsMenuButton() const;
    bool MenuButtonHit(float x, float y) const;
    bool GameMenuOpen() const { return gameMenuOpen; }
    // The controls page is waiting for a key or pad button to bind;
    // FrozenBubble then hands it a pad press as its virtual scancode.
    bool GameMenuAwaitingBind() const { return gameMenuOpen && gameMenuAwaitBind; }
    void GameMenuBind(SDL_Scancode sc);
    void OpenGameMenu();
    void CloseGameMenu(bool quit);
    void GameMenuKey(SDL_Keycode key, SDL_Scancode sc = SDL_SCANCODE_UNKNOWN);
    void GameMenuTap(float x, float y);
    void DrawGameMenu(SDL_Renderer* rend);
    void ActivateGameMenuRow(int row);
    int GameMenuRowCount() const;
    // The controls page's rows: [PLAYER n in local multiplayer], the five
    // keys, DONE. Which PlayerKeys they edit.
    int ControlsFirstKeyRow() const { return currentSettings.localMultiplayer ? 1 : 0; }
    PlayerKeys& ControlsKeys() const;
    bool gameMenuOpen = false;
    GameMenuPage gameMenuPage = GameMenuPage::Main;
    GameMenuItem gameMenuConfirm = GameMenuItem::Quit;   // what the Confirm page asks about
    int gameMenuFocus = 0;              // focused row on the current page
    int gameMenuControlsPlayer = 1;     // 1-5, the controls page's player
    bool gameMenuAwaitBind = false;
    SDL_Rect gameMenuBtn[modernui::kListRows] = {};
    Uint64 gameMenuStartMs = 0;
    modernui::Fonts modernFonts;
    int hudShownScore = 0;           // the HUD's score, counting up to the real one
    Uint64 hudFrozenMs = 0;          // the clock as it stood when the round finished
    Uint64 modernCardStartMs = 0;    // when the cleared/lost card started coming in
    Uint64 modernPauseStartMs = 0;
    Uint64 levelIntroStartMs = 0;    // 0 = the drop-in starts on the next frame after the transition
    void DrawModernHud(SDL_Renderer *rend, BubbleArray &bArray);
    // The run's clock as the highscore tables time it (from NewGame, through
    // CONTINUE, less any pause), held still once the level is finished.
    // 0 outside a live game.
    Uint64 RunClockMs();
    // The first step after a pause: resumes the music and moves every
    // clock on by the time spent paused (stepGameClockMs - timePaused).
    void ResumeFromPause();
    void DrawModernResultCard(SDL_Renderer *rend, BubbleArray &bArray);

    // The CONTINUE? prompt: after a death in a classic solo game, the first ENTER / tap
    // on the game-over panel opens it instead of retrying straight away.
    // Drawn by DrawModernResultCard. Continue retries the level died on -- the score is already back to 0
    // (a new life) and the run clock keeps going; Start over goes back to
    // level 1 as a new run, clock and all. Under them, when this build has a
    // web board (worldscores::WebUrl), ONLINE HIGH SCORES opens it in the
    // browser and leaves the prompt up. LEFT/RIGHT move between the top two,
    // DOWN/UP to and from the one under them, TAB cycles all of them, ENTER
    // / A / fire activates the focused one, a tap on any button picks it
    // (HandleFinishedTap), ESC still leaves the game.
    bool continuePrompt = false;
    enum { kContinueFocusContinue, kContinueFocusStartOver, kContinueFocusHighscores };
    int continueFocus = kContinueFocusContinue;
    SDL_Rect continueBtnRect{}, startOverBtnRect{}, highscoresBtnRect{};
    bool ContinueHasHighscores() const;
    void OpenOnlineHighscores();
    // SDL_OpenURL, swapped out by tests so they never start a browser.
    bool (*openUrl)(const char*) = SDL_OpenURL;
    // Asks the platform for an interstitial ad at the moment a player picks
    // CONTINUE after a death (an ad break the player chose to take, user
    // request). Android hands it to AdsManager; every other build does
    // nothing. Swapped out by tests, which count the calls.
    // Also asked for every kLevelAdEvery levels cleared in a solo game, as
    // the player leaves the cleared card (LevelBreakAdApplies; user request).
    static void ShowContinueAd();
    void (*continueAd)() = ShowContinueAd;
    static constexpr int kLevelAdEvery = 10;
    bool LevelBreakAdApplies(int clearedLevel) const;
    // False for a run played with the aim guide on, or one that has used a
    // continue (CONTINUE after a death, or the in-game menu's RESTART LEVEL;
    // user decision): it reaches no highscore table, local or online
    // (SubmitScore, RecordWorldLife, MP training). What it recorded before
    // the continue stands, the life that just ended included. START OVER
    // begins a new run that counts again. Skip shot does not affect this
    // (user decision): it counts like any other shot.
    bool RunCountsForScores() const { return !bubbleArrays[0].aimGuideEnabled && !runUsedContinue; }
    bool runUsedContinue = false;
    // Swap (PlayerKeys::fireNext, a pad's West button, a right click, a low
    // touch): one-player, network and local multiplayer games. See the definition.
    bool FireNextAllowed() const;
    // This board has a pocket to show: one played on this machine by a
    // person (player 1's, or every human board in local multiplayer).
    bool ShowsPocket(const BubbleArray &b) const;
    bool ArcadeContinueApplies() const;
    void ResolveContinuePrompt(bool startOver);

    bool IsGameFinished() const { return gameFinish; }
    // The inbound gameplay payloads applied during the most recent step, in
    // application order (empty for a local step). R4a's replay recorder reads
    // this to recognise a peer's end-of-round 'S' stats sync while a network
    // result tail is open. See stepInboundEvents below.
    const std::vector<InboundGameEvent> &AppliedInboundEvents() const { return stepInboundEvents; }
    bool IsNetworkGame() const { return currentSettings.networkGame; }
    bool IsTournamentRound() const;
    bool IsChatting() const { return chattingMode; }
    // Tap/click on the round-end screen in logical (640x480) coords.
    // Returns true when consumed by the CHAT button (so the caller must
    // not treat the tap as "next round").
    bool HandleFinishedTap(float lx, float ly);
    // >5-player royale: tap a visible opponent mini-board corner to pin it
    // while spectating (re-tap to unpin to auto), or target it while alive.
    bool HandleRoyaleCornerTap(float lx, float ly);
private:
    // Apply one already-parsed in-game payload to the simulation. This is the
    // whole opcode switch that used to live inside ProcessNetworkMessages():
    // live transport and offline replay feed the exact same handler so a
    // recording reproduces the mutations, not the socket reads. Does not touch
    // the socket or the live message queue itself. See docs/REPLAY_PROGRESS.md
    // (R6a). Private because it is an internal handler; the replay module
    // reaches it through the SessionMode/stepInboundEvents path below.
    void ApplyInboundGameMessage(int senderId, const std::string &gameData);

    // Replay capture/restore (R3, src/bubblegame_replay.cpp) needs access to
    // private simulation state (bubbleArrays, rng, simStep, stepDeltaScale,
    // result flags). Defined in bubblegame_replay.cpp so this header keeps no
    // dependency on the replay headers.
    friend struct BubbleGameReplayAccess;
#ifdef FROZEN_BUBBLE_TEST_ACCESS
    friend struct BubbleGameTestAccess;

    // Keep the post-round decision path real in production-object tests while
    // stopping immediately before the expensive screen transition/board load.
    bool testCapturePostRoundTransition = false;
    bool testQuitToTitleRequested = false;
    int testReloadLevel = -1;
#endif

    const SDL_Renderer *renderer = nullptr;
    SDL_Texture *background = nullptr, *pauseBackground = nullptr, *prePauseBackground = nullptr;

    SDL_Texture *imgColorblindBubbles[BUBBLE_STYLES];
    SDL_Texture *imgBubbles[BUBBLE_STYLES];

    SDL_Texture *imgMiniColorblindBubbles[BUBBLE_STYLES];
    SDL_Texture *imgMiniBubbles[BUBBLE_STYLES];

    // The modern theme's Candy gloss set (share/gfx/balls/modern/), same four
    // kinds; GetBubbleTextures() picks between the two sets.
    SDL_Texture *imgModernBubbles[BUBBLE_STYLES] = {};
    SDL_Texture *imgModernColorblindBubbles[BUBBLE_STYLES] = {};
    SDL_Texture *imgModernMiniBubbles[BUBBLE_STYLES] = {};
    SDL_Texture *imgModernMiniColorblindBubbles[BUBBLE_STYLES] = {};

    SDL_Texture *imgBubbleStick[BUBBLE_STICKFC + 1];
    SDL_Texture *imgMiniBubbleStick[BUBBLE_STICKFC + 1];

    SDL_Texture *imgBubbleFrozen, *imgMiniBubbleFrozen;
    SDL_Texture *imgBubblePrelight, *imgMiniBubblePrelight;

    SDL_Texture *pausePenguin[35];
    SDL_Texture *dotTexture[2];

    SDL_Texture *soloStatePanels[2];
    SDL_Texture *multiStatePanels[2];

    SDL_Texture *shooterTexture, *miniShooterTexture, *lowShooterTexture, *compressorTexture, *sepCompressorTexture, *onTopTexture, *miniOnTopTexture;

    // "Left" overlay textures for dead remote players (original: $imgbin{left_rp1}, etc.)
    SDL_Texture *leftRp1, *leftRp1Mini, *leftRp2Mini, *leftRp3Mini, *leftRp4Mini;

    // Single player targeting attack sprites (original: $imgbin{attack}{rp1..4}, $imgbin{attackme}{rp1..4})
    SDL_Texture *imgAttack[4] = {};    // attack_rp1..4.png - shown on targeted opponent
    SDL_Texture *imgAttackMe[4] = {};  // attackme_rp1..4.png - shown on local player when targeted

    SDL_Rect panelRct;

    // Shared inner body of AdvanceSimulation()/AdvancePlaybackStep(): both
    // read their deltaScale and game clock from a different source, then run
    // this exact code.
    bool AdvanceSimulationAtScale(float deltaScale, Uint32 gameClockMs);

    bool lowGfx = false, gameWon = false, gameLost = false, gameFinish = false, firstRenderDone = false, gameMpDone = false;
    SessionMode sessionMode = SessionMode::Live;
    bool gameMatchOver = false; // Victories limit reached - match is over, return to lobby
    enum class RoundWinCause { Elimination, Clear, Departure, Remote, Target, Timeout };

    // True only when this round's win came from clearing the board (CheckGameState's
    // allClear() branch, or its network-derived equivalent) rather than from
    // an elimination path. Drives the clear-win banner/sound.
    bool wonByClearing = false;
    int roundWinnerIdx = -1;
    bool roundStatsFinalized = false; // Per-round stats rolled into match totals (and 'S' broadcast) once per round
    // Captured when NewGame starts. TOUR_RETURN remains available so the
    // bracket can be reopened after a round; consulting that retained
    // assignment during a later ordinary room would misclassify the game.
    bool tournamentRound = false;
    bool tournamentResultReported = false;
    int roundsPlayed = 0;       // Completed rounds this match (gates the lobby summary)
    // Ordered inbound gameplay payloads applied this step (network support).
    // Live: ProcessNetworkMessages() fills it as it dispatches. Playback:
    // bubblegame_replay.cpp's SetPlaybackInboundEvents() fills it from the
    // recording and the network branch of AdvanceSimulationAtScale() drains it
    // through ApplyInboundGameMessage() in capture order before simulating.
    // Cleared at the start of every step so it never carries across steps.
    std::vector<InboundGameEvent> stepInboundEvents;

    bool waitingForOpponentNewGame = false; // Waiting for opponents to press key for new game
    bool opponentReadyForNewGame = false; // Opponent sent 'n' ready signal
    int opponentsReadyCount = 0; // Number of opponents who sent 'n' (for 3+ player)
    int connectedPlayerCount = 0; // Players still connected (decremented when 'l' received)
    // Joiner (both platforms, async networking handoff stage 3b): timestamp
    // when we started waiting for round 2+'s level-sync messages to finish
    // queuing, before handing off to ReloadGame -> SyncNetworkLevel ->
    // WaitForBubble. See the long comment at the call site in
    // bubblegame_render.cpp.
    Uint32 roundSyncWaitStart = 0;

    int curLevel = 1, pauseFrame = 0, nextPauseUpd = 2;
    int winsP1 = 0, winsP2 = 0; // 2p mode stuff
    Uint32 timePaused = 0;
    int comboDisplayTimer = 0; // Timer for showing combo text
    int frameCount = 0;  // Global frame counter for malus timing
    int networkFrameCounter = 0; // Frame counter for network ping timing

    // Isolated gameplay RNG (levels, next colors, malus, free-fall), kept
    // off the global rand() stream that cosmetic code (menus, highscore
    // pictures, transitions) also draws from. One stream per match, seeded
    // in NewGame() and left alone across ReloadGame() so it carries forward
    // round to round. See docs/REPLAY_PLAN.md / docs/REPLAY_PROGRESS.md.
    GameplayRng rng;
    // NewGame() calls level generation -- which consumes rng -- before
    // returning, so a caller that wants a deterministic level (tests) must
    // seed rng *before* NewGame() runs, not after. This flag lets NewGame()
    // tell "a caller already seeded rng for this instance" apart from "seed
    // it fresh from the wall clock", without a sentinel seed value.
    bool rngExplicitlySeeded = false;

    // Monotonic step index, separate from frameCount above. frameCount is
    // round-relative (reset every ReloadGame()) and only advances in
    // network/local-multiplayer/mp_train modes, because that's all its one
    // consumer (malus fall timing) needs -- touching that is a multiplayer
    // sync risk, not a refactor, so it stays exactly as it is. simStep exists
    // for the future replay recorder, which needs a uniform per-frame index
    // in every mode including solo: incremented once per Render() call,
    // unconditionally, reset only in NewGame() (not ReloadGame()) so it stays
    // monotonic across a whole match, mirroring how rng is left alone across
    // ReloadGame() above. See docs/REPLAY_PLAN.md / docs/REPLAY_PROGRESS.md.
    int simStep = 0;

    // deltaScale for the current step, captured once by AdvanceSimulation()
    // from the live wall-clock singleton and read by Draw() (the aim guide's
    // preview re-simulates movement at this scale). Playback will later set
    // this from the recorded step instead of the live singleton.
    float stepDeltaScale = 1.0f;

    // Round-relative game clock for the current step, captured once by
    // AdvanceSimulation() from the same SDL_GetTicks() call that supplies the
    // step, and by AdvancePlaybackStep from StepRecord::gameClockMs. Training
    // (mpTrainStartTime) and Timed mode (modeTimerStart/Deadline) read this
    // instead of calling SDL_GetTicks() directly, so a replay reproduces the
    // recorded clock and its end condition exactly. Wall time still governs
    // UI scheduling, network transport and file timestamps. See
    // docs/REPLAY_PLAN.md / docs/REPLAY_PROGRESS.md (R5b).
    Uint32 stepGameClockMs = 0;

    // The real time the current step covers, in 60 fps frames, from the
    // difference between this step's game clock and the last (clamped to
    // 0..3, so a pause or a stalled tab cannot fire a whole timer at once).
    // Timers that used to count steps -- the hurry timer, its warning flash,
    // a bot's pause before it aims, exploding bubbles -- count this instead,
    // so a 144 Hz browser and a 30 fps phone play like 60 Hz. Derived from
    // the recorded clock, so a replay reproduces it.
    float stepRealFrames = 1.0f;
    Uint32 lastStepClockMs = 0;
    // 0 in live play; a replay's simRulesVersion during playback. Below 2 the
    // simulation keeps the old once-per-step motion (MotionRealFrames()).
    int playbackRulesVersion = 0;
    // Rules version 2 also fixed the mini boards' launch: from the cannon's
    // centre (it started 8px left of it) at half speed. Older replays keep
    // the launch they were recorded with.
    bool MiniLaunchFixed() const { return playbackRulesVersion == 0 || playbackRulesVersion >= 2; }
    float MotionRealFrames() const {
        return (playbackRulesVersion != 0 && playbackRulesVersion < 2) ? -1.0f : stepRealFrames;
    }

    // Race/Timed state. All of it is per-round and reset by NewGame/ReloadGame.
    //
    // The Timed round is resolved by the leader, not by each client for
    // itself: unlike Race -- where the player who reaches the target knows it
    // first and can announce their own win the way a Clear win already does --
    // nobody wins a Timed round locally, so somebody has to compare everyone's
    // totals. Each client freezes its own board the moment its own clock runs
    // out and sends its final count; the leader waits for every live seat (or
    // for modeTimerDeadline, so one wedged client cannot hang the round) and
    // then announces the winner with the ordinary 'F'. Without the wait the
    // leader would rank players on counts that lag what those players just
    // watched their own HUD show.
    Uint32 modeTimerStart = 0;      // stepGameClockMs when the Timed round's clock started
    bool modeTimerExpired = false;  // our own clock ran out; board frozen, awaiting the verdict
    Uint32 modeTimerDeadline = 0;   // leader only: stop waiting for stragglers at this step clock
    // Recorded "was this client the network leader when the round started".
    // CaptureRoundStart() writes the live NetworkClient::Instance()->IsLeader()
    // result into the round-start rules blob and RestoreRoundStart() writes it
    // back here; UpdateTimedRound() reads it during Playback instead of
    // querying the live singleton, which has no room configured on the
    // playback side. Live play ignores this field and queries the singleton
    // exactly as before. See docs/REPLAY_PROGRESS.md (R6b).
    bool wasNetworkLeader = false;
    // Last popped total broadcast for each seat we own, so the live 'P' sync
    // sends only on change -- at most once per shot, and nothing at all during
    // the frames between shots.
    int lastSentPopped[MAX_NET_PLAYERS] = {};
    // Timed, leader only: this seat has reported the final count it ended on.
    bool finalPoppedReported[MAX_NET_PLAYERS] = {};

    // Multiplayer training state
    Uint32 mpTrainStartTime = 0;  // stepGameClockMs when mp_train round started
    // 1-player time bonus, Puzzle Bobble's at a tenth of its size (TimeBonusFor).
    // levelStartMs is the stepGameClockMs of the level's first step -- taken
    // lazily from the step clock, like mpTrainStartTime, so a replay times
    // the level exactly as it was played -- and is moved on by a pause.
    // levelClearMs/levelTimeBonus describe the level just cleared, for the
    // win panel. All three reset by NewGame/ReloadGame.
    Uint32 levelStartMs = 0;
    Uint32 levelClearMs = 0;
    int levelTimeBonus = 0;
    // The score when the level started (taken with levelStartMs) and the
    // points the level earned, bonus included: the win panel shows the
    // level's points, not the run's total, which the HUD already shows.
    int levelStartScore = 0;
    int levelPoints = 0;
public:
    static int TimeBonusFor(Uint32 levelMs);
private:
    int mpTrainScore = 0;         // Accumulated score (malus destroyed)
    bool mpTrainDone = false;     // 2-minute timer expired

    // Single player targeting state (original: $pdata{sendmalustoone})
    int sendMalusToOne = -1;           // -1 = split to all, 1-4 = opponent bubbleArrays index
    std::vector<int> attackingMe;       // opponent array indices currently targeting local player (p1)
    // Who each player is targeting (-1 = all/none); no default-member-init since it's now
    // sized MAX_NET_PLAYERS -- reset by the NewGame/ReloadGame loops before first read.
    int playerTargeting[MAX_NET_PLAYERS];

    // >5-player battle royale: which page of 4 parked remote-player mini-boards is
    // currently visible (page 0 = slots/players 1-4, page 1 = 5-8, ...). Player 0's
    // center board is always visible regardless of page. See ApplyNetViewPage().
    int netViewPage = 0;
    // >5-player royale: true = auto slot selection (RankNetViewBoards picks the
    // 4 visible remote boards on events); false = manual Tab paging via netViewPage.
    bool netViewAuto = true;
    // >5-player royale, dead local player only: board index pinned into view by
    // keys 1-4 while spectating (-1 = none). ApplyNetViewAuto() overrides the
    // pinned board's slot-class pick and lazily clears the pin when the pinned
    // player dies or leaves.
    int netViewPinnedIdx = -1;
    bool pendingHighscore = false;      // A new highscore was earned, show screen after level completion
    std::array<std::vector<int>, 10> savedLevelGrid;  // Level grid saved at load time for highscore display

    SetupSettings currentSettings;
    AudioMixer *audMixer = nullptr;

    void PlaySFX(const char* id, float pitchRatio = 1.0f, float pan = 0.0f) {
        if (audMixer != nullptr) audMixer->PlaySFX(id, pitchRatio, pan);
    }

    struct FontCloser {
        void operator()(TTF_Font *font) const { if (font) TTF_CloseFont(font); }
    };
    // These owners precede every borrowing TTFText so member destruction keeps
    // the immutable fonts alive until all label and cell textures are gone.
    std::unique_ptr<TTF_Font, FontCloser> targetingFont12;
    // Popped-count HUD. Shared by every board, so it is opened once here
    // rather than per player -- the counts differ but the face does not.
    std::unique_ptr<TTF_Font, FontCloser> poppedFont14;
    std::unique_ptr<TTF_Font, FontCloser> remoteNameFont16;
    std::unique_ptr<TTF_Font, FontCloser> statsPanelFont14;
    std::unique_ptr<TTF_Font, FontCloser> statsPanelFont16;

    TTFText scorePopupText;
    // The Skip shot hint: one line over the bottom of the board for the
    // first seconds of every 1-player run (level 1 and Start over), naming
    // this player's own controls; firing a skip shot puts it away early.
    // Display only, like the score popups.
    TTFText skipShotHintText;
    TTFText pocketLabelText;   // the "SWAP" tag on the pocket (DrawPocket)
    // A bubble sliding between the launcher, the next slot and the pocket
    // when the swap button is pressed, kPocketSlideMs long. Display only, like
    // the score popups: the swap itself has already happened in the
    // simulation, and while a slide is headed for the launcher or the pocket
    // the bubble resting there is not drawn. Every board that ShowsPocket().
    struct PocketSlide {
        enum { kNone, kPocket, kLauncher };
        int board;
        int color;
        SDL_Rect from, to;
        Uint64 startMs;
        int into;
        bool fade;   // the pocketed bubble heading into the shot it becomes
    };
    std::vector<PocketSlide> pocketSlides;
    void StartPocketSlide(int board, int color, SDL_Rect from, SDL_Rect to, int into, bool fade = false);
    bool PocketSlideInto(int board, int into) const;
    void DrawPocketSlides(SDL_Renderer *rend, SDL_Texture **bubbles, int board);
    // The swap shot indicator: a "SWAP!" tag that rises off the launcher for
    // kSwapTagMs of real time when the swap button fires (DrawSwapShotTag),
    // and an ice ring round that bubble until it sticks (DrawSwapShotRing,
    // via SingleBubble::swapShot). Per board, every board that ShowsPocket();
    // display only.
    TTFText swapTagText;
    Uint64 swapTagStartMs[MAX_NET_PLAYERS] = {};
    SDL_Rect swapTagFrom[MAX_NET_PLAYERS] = {};
    void DrawSwapShotTag(SDL_Renderer *rend, int board);
    void DrawSwapShotRing(SDL_Renderer *rend, SDL_FRect bubbleRect);
    bool skipShotHintPending = false;
    Uint64 skipShotHintStartMs = 0;
    void DrawSkipShotHint(SDL_Renderer *rend);
    // The swap pocket (BubbleArray::pocketColor), drawn beside the next
    // bubble on every board that ShowsPocket(); a mini board's has no tag.
    void DrawPocket(SDL_Renderer *rend, const BubbleArray &b, SDL_Texture **bubbles, bool tagged = true);
public:
    static SDL_Rect PocketRect(const BubbleArray &b);
private:
public:
    static constexpr Uint64 kSkipShotHintMs = 7000;
    static constexpr Uint64 kPocketSlideMs = 150;
    static constexpr Uint64 kSwapTagMs = 700;
    std::string SkipShotHintLine() const;
private:
    TTFText inGameText, winsP1Text, winsP2Text, comboText, finalScoreText, mpTrainText;
    // Round-end winner banner, shown for every mode ("Board Cleared! <Name>
    // Wins!" / "First to Pop! <Name> Wins!" / "Time's Up! <Name> Wins!" /
    // plain "<Name> Wins!" for an ordinary elimination win).
    TTFText clearWinText;
    // One slot per player rather than one shared object: a shared TTFText's cache
    // only remembers its last string, so reusing it across a per-player loop where
    // each player's text differs would invalidate and re-render every single call
    // even when nothing about that player's own line changed frame to frame.
    TTFText scoreText[2];     // "Score: N" / "Nickname[: N]", indexed by player slot (single-player and 2P only)
    TTFText playerNameWinText[MAX_NET_PLAYERS];  // "PlayerName: WinCount" for each player (3-5 player mode)
    // Live popped-bubble count per player, drawn to the right of that
    // player's own "next bubble" preview slot. Shown in every multiplayer
    // mode; in Race it also carries the target ("Pop 12/50"). One slot each
    // for the same reason playerNameWinText has one: a shared TTFText only
    // caches its last string, so a per-player loop through one object
    // re-renders every call.
    TTFText poppedText[MAX_NET_PLAYERS];
    // Timed mode countdown. One shared object -- the value is identical for
    // every board -- redrawn at each player's own popped-count anchor in
    // UpdatePoppedText rather than once at a fixed screen position.
    TTFText modeTimerText;
    TTFText targetingText[MAX_NET_PLAYERS];      // Targeting indicator, indexed by player
    // Stats cells mutate only per-label color/text/position, so these fonts stay
    // immutable and can be borrowed by every texture cache at the same size.
    // Post-round stats table and royale HUD render a variable number of text
    // cells per frame (up to MAX_NET_PLAYERS rows x 8 columns for stats). Each
    // panel gets its own growable pool, addressed by call order via
    // StatsPanelCell(), so a cell whose text is unchanged from last frame keeps
    // its cached texture instead of fighting every other cell for one shared slot.
    std::vector<TTFText> statsCellPool;
    std::vector<TTFText> royaleHudCellPool;
    std::vector<TTFText> malusAlertPool;
    // Labels for the two live badges beside each player's name on the board.
    // Its own pool rather than statsCellPool's: that one is addressed by call
    // order within a single panel's render, and these are drawn from a
    // different pass in the same frame.
    std::vector<TTFText> badgeCellPool;
    // R1d-iv split caches: recompute passes fill these; the pure draw passes
    // read them, so a redundant draw re-blits cached state without
    // recomputing (or advancing) anything.
    struct LiveBadgeCell { PlayerBadge badge{}; int chipWidth = 0; size_t poolIdx = 0; };
    std::array<LiveBadgeCell, 2> liveBadgeCells;
    int liveBadgeCellCount = 0;
    bool comboTextVisible = false;  // set by AdvanceSimulation() from comboDisplayTimer, read by Draw()
    int royaleHudCellCount = 0;
    struct MalusAlertDrawOp { size_t poolIdx = 0; SDL_Rect rect{}; Uint8 alpha = 255; };
    std::vector<MalusAlertDrawOp> malusAlertDrawOps;
    enum class RoundStatsOpKind { Text, Chip, ChatBtn, BracketBtn, LinkBtn };
    struct RoundStatsOp {
        RoundStatsOpKind kind = RoundStatsOpKind::Text;
        size_t poolIdx = 0;
        SDL_Rect rect{};
        PlayerBadge badge{};
    };
    std::vector<RoundStatsOp> roundStatsOps;
    SDL_Rect statsPanelBox = {};
    TTFText &StatsPanelCell(std::vector<TTFText> &pool, size_t idx, int fontSize = 14);

    // Recompute/measure the platform and input badge labels for `bArray` into
    // liveBadgeCells (one badgeCellPool cell per badge). Network games only;
    // in a local game every board is on this machine and on this keyboard, so
    // the badges would say the same thing about everyone. `poolIdx` is
    // advanced for each allocated cell, exactly as the old fused
    // DrawLiveBadges did. Pure draw companion below reads the measured cells.
    void MeasureLiveBadges(const BubbleArray &bArray, size_t &poolIdx);
    // Pure draw: blits the badge chips/labels measured by the immediately
    // preceding MeasureLiveBadges() call, starting at (x, y), returning the
    // width consumed. No recompute, no pool growth.
    int DrawLiveBadges(int x, int y);

    // In-game chat (network games only)
    struct InGameChatMsg { std::string nick; std::string text; int framesLeft; };
    std::vector<InGameChatMsg> inGameChatMessages;
    bool chattingMode = false;
    char chatInputBuf[256] = {};
    static constexpr int kMaxChatLines = 3;   // Render()'s maxShow is defined as this, to keep them in lockstep
    TTFText chatLineText[kMaxChatLines];      // Indexed by displayed line slot
    TTFText chatInputText;      // Input line ("Say: {text}_")
    SDL_Rect statsChatBtn = {0, 0, 0, 0}; // Tappable CHAT button on the round-end stats panel
    SDL_Rect statsTournamentBtn = {0, 0, 0, 0};
    // Once an online match is over (gameMatchOver, not a tournament): EXIT
    // back to the lobby (what ENTER does) and DISCORD RESULTS, which opens
    // the community Discord's invite -- it lands on #net-games, where the
    // relay posts the match. D (a pad's Y) is DISCORD RESULTS' key.
    SDL_Rect statsExitBtn = {0, 0, 0, 0};
    SDL_Rect statsDiscordBtn = {0, 0, 0, 0};
    bool ShowsMatchOverButtons() const;
    // OpenDiscordInvite, swapped out by tests so they never start a browser.
    bool (*openDiscord)() = OpenDiscordInvite;

    std::vector<std::array<std::vector<int>, 10>> loadedLevels;
    BubbleArray bubbleArrays[MAX_NET_PLAYERS]; //custom arrays wtih different players

    void ChooseFirstBubble(BubbleArray *bArray);
    void PickNextBubble(BubbleArray &bArray);
    void LaunchBubble(BubbleArray &bArray);
    void UpdateSingleBubblesAtScale(float deltaScale);

    void ExpandNewLane(BubbleArray &bArray);
    void Update2PText();
    void UpdatePlayerNameWinText();  // Update "PlayerName: WinCount" for 3-5 player mode
    void UpdateScoreText(BubbleArray &bArray, int slot);
    void DrawScoreText(int slot);  // Pure draw: blits scoreText[slot] + its live badges
    SDL_Texture** GetBubbleTextures(bool mini = false); // Returns appropriate bubble textures based on colorblind mode and size

    void CheckPossibleDestroy(BubbleArray &bArray);
    void AssignChainReactions(BubbleArray &bArray);  // Assign chain reaction targets to falling bubbles (original line 814-865)
    int CheckAirBubbles(BubbleArray &bArray);  // Returns falling bubble count
    // Living boards this attacker's malus can land on (not itself, not its
    // own team). Split out from SendMalusToOpponent so the targeting rules
    // can be checked without a live connection.
    std::vector<int> LivingOpponentsOf(const BubbleArray &attacker) const;
    void SendMalusToOpponent(int malusCount, const BubbleArray &attacker);  // Send malus attack to opponent

    // Sockets for the bots this client is hosting, keyed by the board they
    // play. Empty in a local game and for anyone who is not the host: a bot
    // belongs to whoever added it, and only that client simulates it.
    std::map<int, std::unique_ptr<NetBotConnection>> botConnections;
    // Bots handed over by the lobby but not yet matched to a board.
    std::vector<std::unique_ptr<NetBotConnection>> pendingBots;
    // Claim a board for each bot, by the id the server gave its connection.
    void SeatBots();
    void SetSendMalusToOne(int opponentIdx);    // Set/clear single-player targeting (original: set_sendmalustoone)
    void ProcessMalusQueue(BubbleArray &bArray, int currentFrame);  // Generate malus bubbles from queue
    void CheckGameState(BubbleArray &bArray, bool countForRoot = true);
    void AddMalusAlert(BubbleArray &target, const std::string &fromNick, int count,
                       bool blocked = false);  // Queue an incoming-malus (or blocked-malus) toast
    void RenderMalusAlerts(SDL_Renderer *rend);  // Combined wrapper: UpdateMalusAlerts() + DrawMalusAlerts() (kept for tests/back-compat)
    void UpdateMalusAlerts();  // Recompute: malus-toast text/positions into malusAlertDrawOps
    void DrawMalusAlerts(SDL_Renderer *rend);  // Pure draw: blits the recomputed toasts
    void AgeMalusAlerts();  // Mutator: ages/prunes p.malusAlerts for every player
    void DrawHurryWarning(SDL_Renderer *rend, BubbleArray &bArray);  // Pure draw: hurry-warning texture; bArray.hurryWarnVisible set by ResolvePlayerControls()
    void AgeChatMessages();  // Mutator: ages/prunes inGameChatMessages
    void DrawAttackFlash(SDL_Renderer *rend, BubbleArray &bArray, bool useMini);  // Pure draw: per-board attack-flash blinking border
    void AgeAttackFlash(BubbleArray &bArray, bool useMini);  // Mutator: decrements bArray.attackFlashFramesLeft
    void FinalizeRoundStats();   // Roll per-round stats into match totals; broadcast 'S' in network games
    // Which device fired the shot currently being launched from bArray. Only
    // meaningful for an array this client simulates -- a remote player's shot
    // arrives as an already-decided mpFirePending and carries no local input.
    char ClassifyShotInput(const BubbleArray &bArray, bool firedByMouse) const;
    // Latches `tag` into bArray.roundInput and, when it actually changed and
    // this is a network game, broadcasts it as the 'i' opcode so the other
    // clients can update their badge for this player mid-round. Sending only on
    // change keeps this to a message or two per round instead of one per shot.
    void ReportRoundInput(BubbleArray &bArray, char tag);
    void RenderRoundStats(SDL_Renderer *rend);  // Combined wrapper: UpdateRoundStats() + DrawRoundStats() (kept for tests/back-compat)
    void UpdateRoundStats();  // Recompute: stats-table text/cells/badges into roundStatsOps
    void DrawRoundStats(SDL_Renderer *rend);  // Pure draw: panel + recorded cells/chips/buttons
    // Computes statsChatBtn/statsTournamentBtn for the round-stats panel from
    // pure settings state, independent of whether RenderRoundStats() actually
    // draws this frame (HandleFinishedTap() later reads the rects). Shares its
    // geometry with RenderRoundStats() through ComputeRoundStatsLayout().
    void UpdateRoundStatsHitRects();
    void RenderMultiplayerResultPanel(SDL_Renderer *rend);
    void UpdateMultiplayerCompletionState();
    void SendLobbyMatchSummary();  // Leader posts the match summary to the lobby chatroom
    void StartInGameChat();
    void FinishInGameChat(bool sendMessage);
    int CountLivingPlayers();  // Count players still alive (original: living_players() at line 600)
    int CountLivingTeams();   // Count distinct teams with at least one alive player
    void ApplyPlayerLoss(BubbleArray& player);
    void MigrateLeadAfterDeparture(const std::string& departedNick);
    void ResolveDangerZoneLosses();
    void ResolveRoundOutcome(
        int assertedWinnerIdx = -1,
        RoundWinCause cause = RoundWinCause::Elimination,
        bool sendNetworkFinish = false);
    void CommitRoundWin(int winnerIdx, RoundWinCause cause, bool sendNetworkFinish);
    void FinishRoundAsDraw();
    void ReportTournamentResult(const std::string& winnerNick);

    // --- Race / Timed (gamemode.h) ---
    // Reset the per-round mode state. Called from both NewGame and ReloadGame
    // so round 2 of a Timed match starts a fresh clock rather than inheriting
    // an already-expired one.
    void ResetModeState();
    // Push each owned seat's popped total out over the wire when it changes.
    // Cheap enough to call every frame: it compares against lastSentPopped and
    // sends nothing when nothing moved.
    void BroadcastPoppedCounts();
    // Race: has any board we simulate reached the target? Announces the win
    // itself, the same way a Clear win is self-announced.
    void CheckRaceTarget();
    // Timed: advance the clock, freeze our own board at expiry, and (as leader)
    // rank the final counts once everyone has reported.
    void UpdateTimedRound();
    // Whoever has the most pops, or -1 if the top is tied -- which is a draw,
    // crediting nobody a win. Ignores players who never joined the round.
    int LeadingPopper() const;
    // True while our own Timed clock has run out but the round has not been
    // decided yet. Input and firing are suppressed for exactly this window so a
    // shot landing after the buzzer cannot change a count already reported.
    bool ModeAwaitingVerdict() const {
        return currentSettings.gameMode == GameMode::Timed && modeTimerExpired && !gameFinish;
    }
    // Seconds still on the clock, for the HUD. 0 once expired.
    int TimedSecondsRemaining() const;
    // Draws one player's live popped count -- and, in Timed mode, the shared
    // countdown stacked right under it, anchored beside that board's own
    // "next bubble" preview. No-op outside multiplayer.
    void UpdatePoppedText(BubbleArray &bArray, int idx);
    void DrawPoppedText(int idx);  // Pure draw: blits poppedText[idx] (+ modeTimerText in Timed)
    void UpdateDepartureMatchTermination();
    void HandlePlayerDeparture(int playerIdx);
    bool HasDepartedPlayers() const;
    int CountConnectedPlayers() const;
    int CountConnectedTeams() const;

    void DoFrozenAnimation(BubbleArray &bArray, int &waitTime);
    void DoWinAnimation(BubbleArray &bArray, int &waitTime);
    void DoPrelightAnimation(BubbleArray &bArray, int &waitTime);

    void RandomLevel(BubbleArray &bArray);
    bool SyncNetworkLevel();  // Synchronize level for network multiplayer; returns false on sync failure
    void ReloadGame(int level);
    void SubmitScore(BubbleArray &bArray);
    // The world board's most-points entry for this life so far (see
    // worldscores::RecordLife); called at every level cleared and at a death.
    void RecordWorldLife(const BubbleArray &bArray);

    // >5-player battle royale view paging: assigns BubbleArray::boardVisible for the
    // current netViewPage. <=5-player games always show every board (page 0, all visible).
    void ApplyNetViewPage();
    void CycleNetViewPage();  // Tab: advance to the next page of remote boards; no-op for <=5 players
    void ApplyNetViewAuto();  // auto mode: rank boards and assign boardVisible per slot class
    void ReRankNetView();     // event hook: re-run auto ranking (no-op when manual/<=5/local)

    void RenderRoyaleHud(SDL_Renderer *rend);  // Combined wrapper: UpdateRoyaleHud() + DrawRoyaleHud() (kept for tests/back-compat)
    void UpdateRoyaleHud();  // Recompute: royale HUD text/cells
    void DrawRoyaleHud(SDL_Renderer *rend);  // Pure draw: blits the recomputed HUD cells

    void QuitToTitle();

    // Controllers for local multiplayer (up to 5 players)
    SDL_Gamepad* controllers[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    int numControllersOpen = 0;
};

#endif // BUBBLEGAME_H
