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

#ifndef MAINMENU_INTERNAL_H
#define MAINMENU_INTERNAL_H

// Internal shared declarations for the mainmenu_*.cpp translation units.
// Not part of the public MainMenu interface (see mainmenu.h).

#include "mainmenu.h"

#include <cstdlib>

inline int ranrange(int a, int b) { return a + rand() % ((b - a ) + 1); }

// Room-size choices for the lobby's "Create Game Room" selector (netRoomSizeChoice
// indexes this). `static` gives each including translation unit its own copy,
// avoiding an ODR violation across mainmenu_netpanel.cpp/mainmenu_input.cpp.
static const int kRoomSizes[3] = {5, 10, 20};

// Row indices for the key-config panel (keyConfigIndex). The rows are drawn in
// mainmenu_panels.cpp and acted on in mainmenu_input.cpp; naming them keeps the
// two files from drifting, and keeps the wrap-around arithmetic from being three
// separately-maintained literals.
enum KeyConfigRow {
    kKeyRowLeft      = 0,
    kKeyRowRight     = 1,
    kKeyRowFire      = 2,
    kKeyRowCenter    = 3,
    // Swap (PlayerKeys::fireNext), every player's. Every row below was
    // renumbered by one when it went in.
    kKeyRowFireNext  = 4,
    kKeyRowResetCtrl = 5,
    kKeyRowSpeed     = 6,
    // Sound effects and Music, each a volume (LEFT/RIGHT, OFF below 10%) and
    // an on/off switch (ENTER); one "Sound" row used to switch both.
    kKeyRowSound     = 7,
    kKeyRowMusic     = 8,
    kKeyRowMouse     = 9,
    // The colour-blind bubble set, which only the C key in a game reached.
    kKeyRowColorBlind = 10,
    // A highscore-upload toggle used to be row 8 here; its successor, World
    // highscores, lives in the 1-player submenu instead (see SPPanelRender/press() in mainmenu.cpp),
    // since it is about solo campaign runs, not general app settings. Rows below were renumbered down by one
    // to fill the gap.
    //
    // R4d put the Replays page here (kKeyRowReplays) for the same reason:
    // the title screen's 8 button slots are physically full, so its entry
    // point is a row on this panel. Inserted directly above kKeyRowResetAll
    // so the destructive "reset all" stays the panel's last row; every row
    // from there down was renumbered by one.
    //
    // kKeyRowHowTo opens the How to play page (mainmenu_howto.cpp), the same
    // one the 1-player menu's row opens; inserted above Replays, which with
    // Reset all moved down by one.
#ifndef __WASM_PORT__
    // The browser build has no fullscreen row: an SDL fullscreen flag blacks out
    // the canvas there, so the CSS shell does the scaling instead.
    kKeyRowFullscreen = 11,
# ifdef __ANDROID__
    // Ads and in-app purchases are Android-only, so these three rows exist
    // nowhere else. They replaced an [R]-to-buy hint that was unreachable in
    // practice: nothing maps a controller or a touch to R, so no phone,
    // tablet, or TV box could ever trigger it.
    kKeyRowRemoveAdsMonth   = 12,
    kKeyRowRemoveAdsYear    = 13,
    kKeyRowRemoveAdsForever = 14,
    // Opens the ad SDK's privacy options form (consent choices, and the
    // opt-out of sale/sharing US state laws require an app to offer at any
    // time). Android-only like the purchases, and skipped with them once ads
    // are removed, since no ad SDK runs then.
    kKeyRowAdPrivacy  = 15,
    kKeyRowHowTo      = 16,
    kKeyRowReplays    = 17,
    kKeyRowResetAll   = 18,
# else
    kKeyRowHowTo      = 12,
    kKeyRowReplays    = 13,
    kKeyRowResetAll   = 14,
# endif
#else
    kKeyRowHowTo      = 11,
    kKeyRowReplays    = 12,
    kKeyRowResetAll   = 13,
#endif
    kKeyRowLast = kKeyRowResetAll
};

// Fake row indices for the sidebar's P1..P4 player-switch rows (see
// KeysPanelRender). Kept well clear of KeyConfigRow's real range so a tap
// landing on one never gets mistaken for a real settings row -- the
// select-then-activate dance still applies (see HandlePanelTap), it just
// activates via SDLK_1..4 (mainmenu_input.cpp) instead of Left/Right/Return.
static const int kKeyPlayerTapBase = 900;

// "Ctrl1:A" for a pad button bound through the virtual scancodes, SDL's own
// key name otherwise. Shared by both styles of the settings panel.
std::string ControllerScancodeName(SDL_Scancode sc);

// The settings label for the Swap key (kKeyRowFireNext), shared
// by both styles of the panel. Its feature name lives only here.
inline constexpr const char* kFireNextLabel = "Swap";

// Row indices for the game room's action list (selectedActionIndex). The list
// is built positionally in mainmenu_netpanel.cpp and acted on by index in
// mainmenu_input.cpp, so every row that is added or removed renumbers the ones
// below it -- previously in about forty separate literals across the two files,
// where a missed one silently toggles the neighbouring setting instead.
//
// Only meaningful while a game room is open. The plain lobby uses the same
// variable for a different list (0 = chat, 1 = create, 2+ = one per room).
enum GameRoomRow {
    kRoomChat       = 0,
    kRoomMode       = 1,
    // The mode's own number -- Race's pop target, Timed's round length. Unlike
    // every other row here this one is not always shown: Classic and Clear have
    // no such number, and the row is skipped in both the drawing and the
    // Up/Down walk (MainMenu::RoomRowHidden). It still owns a permanent slot in
    // this enum rather than being appended at the end, because the row belongs
    // directly under Mode on screen and this enum is the list's order.
    kRoomModeValue  = 2,
    kRoomMalus      = 3,
    kRoomChain      = 4,
    kRoomTarget     = 5,
    kRoomVictories  = 6,
    kRoomMouse      = 7,
    // Per-player grid: label on the left, one cell per player across.
    kRoomMaxColors  = 8,
    kRoomRows       = 9,
    kRoomAim        = 10,
    kRoomTeam       = 11,
    // Bots are the host's to add, and "Start game!" is host-only too, so a
    // joiner's list simply ends at kRoomTeam and never reaches either.
    kRoomBots       = 12,   // host only
    kRoomBotSkill   = 13,   // host only (shown even at zero bots, so the
                            // rows below it never renumber)
    kRoomStart      = 14,   // host only, and only with more than one player

    kRoomGridFirst  = kRoomMaxColors,
    kRoomGridLast   = kRoomAim,   // Team is edited through the roster, not here
};

// Row indices for the settings-guide page (helpMenuIndex, mainmenu_help.cpp).
// Its own tiny space: the page has no settings list, just a header action and
// the two tap bands that page its body.
enum HelpRow {
    kHelpRowClose      = 0,
    kHelpRowScrollUp   = 1,
    kHelpRowScrollDown = 2,
};

// Which page the settings guide is showing. The two screens share the frame,
// the scrolling and the key handling, but not a word of the content: the
// online room's rows and the local panel's rows barely overlap, and the rules
// that differ (splitting vs the >5-alive royale target, undivided local
// attacks) are exactly the parts a player opens the guide to check.
enum class HelpTopic { OnlineRoom, LocalMultiplayer };

// Fake row index for the local multiplayer panel's HELP box. Same reasoning as
// kRoomHelpTapIndex below: it is a button on a row, not a row, and the panel's
// real indices are computed from the player count (LocalMPStartRow and
// friends), so a real slot for it would shift every per-player row.
static const int kLocalMPHelpTapIndex = 951;

// Fake row index for the game room's HELP box, in the same spirit as
// kKeyPlayerTapBase above: it is a tap target on a screen whose real rows are
// numbered by GameRoomRow, so it has to sit well clear of that range rather
// than take a slot in the action list -- taking one would renumber every row
// after it, and the list is built differently for a host and a joiner.
static const int kRoomHelpTapIndex = 950;

// Fake row index for the game room roster's "Set Teams" button, which sits on
// the "Players n/m" header line and opens the team picker
// (mainmenu_teampanel.cpp). Same reasoning as kRoomHelpTapIndex, which it sits
// beside in every respect: a button drawn on a header, not a row in the action
// list. It exists because the picker was otherwise something a player had to
// already know about -- reachable by the [A] hotkey or by tapping a roster row,
// neither of which is visible on screen. A labelled box is.
static const int kRoomSetTeamsTapIndex = 952;

// Fake row indices for the >5-cap compact roster's per-player rows (game
// room, NetPanelLobbyActionsRender in mainmenu_netpanel.cpp). Entering
// per-player team-assignment mode used to be reachable only through the [A]
// hotkey (see the comment on that check in MainMenu::HandleInput) -- a
// touch-only player had no way to reach it at all. One slot per possible
// seat, sized to the largest room (kRoomSizes' cap of 20), and kept well
// clear of kRoomHelpTapIndex/kLocalMPHelpTapIndex for the same reason those
// sit outside the GameRoomRow range: taking a real slot would renumber every
// row after it.
static const int kRoomRosterTapBase = 960;   // 960..979
static const int kRoomRosterTapSlots = 20;

// Texture dimensions helper (mainmenu.cpp).
SDL_Point GetSize(SDL_Texture *texture);

// Returns true if something is already listening on localhost:port
// (mainmenu_server.cpp).
bool portInUse(int port);

#endif // MAINMENU_INTERNAL_H
