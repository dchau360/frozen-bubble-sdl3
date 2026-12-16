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

#ifndef MAINMENU_H
#define MAINMENU_H
#include "tournamentstate.h"

#include <SDL3/SDL.h>
#include <vector>
#include <thread>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <memory>
#include <utility>
#ifdef FROZEN_BUBBLE_TEST_ACCESS
#include <functional>
#endif

#include "menubutton.h"
#include "menutextinput.h"
#include "networkclient.h"
#include "shaderstuff.h"
#include "bubblegame.h"
#include "netbot.h"
#include "ttftext.h"
#include "replay_library.h"
#include "replay_player.h"

#pragma region "banner_defines"
#define BANNER_START 1000
#define BANNER_SPACING 80
#define BANNER_MINX 304
#define BANNER_MAXX 596
#define BANNER_Y 243
#define BANNER_SLOWDOWN 1
#pragma endregion

#define BLINK_FRAMES 5
#define BLINK_SLOWDOWN 30

// The 5 original navigation rows plus 1 settings toggle (World highscores)
// and the Account code screen, both here since world-board runs are signed
// with the account (an online-only player reaches the same screen from the
// server list) -- see
// SPPanelRender/press() in mainmenu.cpp. (An Arcade Mode toggle used to sit
// here too; a death in a classic solo game now always asks whether to
// continue -- BubbleGame's continue prompt -- so there is nothing to set.)
#define SP_OPT 9
// The toggle row (World highscores, worldscores.h). Named rather than left as
// a bare 5 so SPPanelRender and press()/up()/down() (mainmenu.cpp) can't
// drift apart.
#define kSPRowWorldScores 5
// Opens the How to play page (mainmenu_howto.cpp). It took the slot of
// Local multiplayer, which the title screen's 2P button already opens (user
// decision).
#define kSPRowHowTo 4
// The 1-player aim guide toggle (GameSettings::spAimGuideEnabled()). A run
// played with it on never reaches any highscore table -- local or online --
// and START asks to turn it off first (mainmenu_spaim.cpp).
#define kSPRowAimGuide 6
// The bubbles toggle, CANDY / CLASSIC (GameSettings::modernBubbles()). An
// In-game theme row (MODERN / ORIGINAL) sat above it until the modern HUD
// became the only one (user decision).
#define kSPRowBubbles 7
// Opens the Account code screen (mainmenu_account.cpp), the same one the
// LAN/NET server lists open.
#define kSPRowAccount 8

class MainMenu final
{
public:
    MainMenu(const SDL_Renderer *renderer);
    MainMenu(const MainMenu&) = delete;
    ~MainMenu();
    void Render(void);
    void RefreshCandy();
    void HandleInput(SDL_Event *e);
    void SelectAndPressButton(int idx);
    // Handles a tap/click at logical canvas coords while a panel is open.
    // Returns true when consumed. First tap on a row highlights it, a second tap
    // on the same row activates it.
    //
    // verticalDrift is how far the finger moved vertically before release
    // (0 for a mouse click, which has no such ambiguity). A touch that
    // travels a real distance but falls short of ClassifyMenuSwipe's own
    // Up/Down threshold is an undershot swipe attempt, not a stationary
    // tap -- and since most rows are shorter than that travel, it easily
    // lands right back on the row it started from. Activating an
    // already-selected row on release is still consumed here (the tap
    // landed on a real row) but does nothing further when the drift is
    // past tap-jitter range, instead of mutating that row's value.
    bool HandlePanelTap(float lx, float ly, float verticalDrift = 0.f);
    bool HandlePanelTapRows(float lx, float ly, float verticalDrift);
    // The modal screen over the rest, if any (TopOverlay()); while one is up
    // it alone gets input.
    enum class MenuOverlay {
        None, Tournament, Weekly, Account, HowTo, SPAimPrompt, SPNamePrompt,
        Help, Teams, Players, ReplayPlayback, Replays,
    };
    MenuOverlay TopOverlay() const;
    void OverlayInput(MenuOverlay top, SDL_Event* e);
    // True when (lx, ly) sits on a row registered with splitAdjust -- a row
    // stepped by which half a second tap lands on (Game speed, Victories
    // limit, bot count, ...). A pure query, never mutating the selection: it
    // lets a caller ask "does HandlePanelTap need first look here?" before
    // applying a swipe gesture that would otherwise compete with it. See the
    // call site in FrozenBubble::HandleInput for why that competition is real.
    bool IsSteppedRowAt(float lx, float ly) const;
    bool IsAwaitingKeyBind() const { return showingKeysPanel && awaitKp; }
    // The online screens -- the server lists, the lobby, a room, Set Teams --
    // whose long lists scroll by moving the selection: there a wheel notch is
    // an UP/DOWN, and a long swipe moves several rows (FrozenBubble::HandleInput).
    bool NetListsShowing() const { return showingNetPanel || showingTeamsPanel || showingPlayersPanel; }
    bool IsTextEditActive() const { return networkFieldEditing; }
    // Every screen past the title menu shows a Back button at the top left
    // (menulist::kBackBtn); tapping it is ESC.
    bool BackButtonShowing() const {
        return !playingReplay && (HasAnyPanelOpen() || showingReplaysPanel);
    }
    bool HasAnyPanelOpen() const {
        return showingKeysPanel || showingSPPanel || showingOptPanel
            || showingNetPanel || showingLevelPanel || showingLocalMPPanel
            || showingNetSetupPanel || showingHelpPanel || showingTeamsPanel
            || showingPlayersPanel
            || showingAccount;
    }
    // The High Scores screen's "Account code" button: the account screen on
    // its own, full-screen, going back to High Scores when it closes.
    void OpenAccountFromHighscores();
    void SetupNewGame(int mode);
    void ShowPanel(int which);
    void OpenTournament(int id = 0);
    void ReturnToMenu();
    void ReturnToNetLobby();  // Return to network lobby after quitting a network game
    // Drives one frame of network I/O. Called unconditionally from
    // FrozenBubble::RunOneFrame() between the event pump and the render
    // dispatch, so socket reads and hosted-bot servicing keep happening no
    // matter which screen is up or whether the game is paused. This used to
    // live inside NetPanelRender(), gated on showingNetPanel && IsConnected() --
    // which meant nothing advanced while a connection was still being
    // established, the very situation that needs advancing.
    void PumpNetworkFrame();

    // Abandon a connection attempt that is still in flight, and clear the UI
    // state that was tracking it. Safe to call when nothing is connecting.
    //
    // This exists because connecting stopped being instantaneous (async
    // networking handoff, stage 2a-2c). While Connect() ran to completion
    // inside one call there was no such thing as "backing out of a connect in
    // progress" -- by the time any key could be pressed it had already
    // succeeded or failed. Now it can be in flight for seconds, so every way
    // out of the connecting screen has to say so, or the attempt quietly
    // outlives the screen that started it and completes into a lobby the
    // player already walked away from.
    void CancelPendingConnect();
private:
#ifdef FROZEN_BUBBLE_TEST_ACCESS
    friend struct MainMenuTestAccess;
    struct HeadlessTestTag {};
    MainMenu(const SDL_Renderer *renderer, HeadlessTestTag);
    bool headlessTestMode = false;
    std::function<void(const SetupSettings&)> testLocalGameStart;
    std::function<void(const SetupSettings&)> testNetworkGameStart;
#endif

    const SDL_Renderer *renderer;
    std::vector<MenuButton> buttons;
    SDL_Texture *background;

    //candy
    SDL_Rect fb_logo_rect, candy_fb_rect;
    SDL_Texture *fbLogo;
    TextureEx candyOrig, candyModif, logoMask;
    int candyIndex = 0;
    int candyMethod = -1;
    bool candyInit = false;
    void InitCandy();
    
    //banner
    SDL_Rect banner_rect;
    SDL_Texture *bannerArtwork, *bannerCPU, *bannerLevel, *bannerSound;
    SDL_Texture *blinkGreenL, *blinkGreenR, *blinkPurpleL, *blinkPurpleR;
    int bannerFU = BANNER_SLOWDOWN;
    int bannerFormulas[4];
    int bannerMax = 0, bannerCurpos = 0;

    //blink
    SDL_Rect blink_green_left, blink_green_right, blink_purple_left, blink_purple_right;
    int blinkGreen = 0, blinkPurple = 0, waitGreen = 0, waitPurple = 0;

    //rest
    uint8_t active_button_index;

    void press();
    void up();
    void down();

    // ---- Panel row tap targets -------------------------------------------
    // Whichever panel renders publishes the on-screen band of each selectable
    // row here, together with the selection variable those rows drive. Touch
    // input then hit-tests the bands instead of re-deriving each panel's
    // layout, which would have to be kept in step by hand for five different
    // panels -- and which is not even expressible for the lobby's room list or
    // the game room's player grid, whose row counts vary at runtime.
    struct PanelTapRow {
        SDL_Rect rect;
        int index;      // value to assign to the primary selection
        int subIndex;   // value for the secondary selection, or -1 for none
        // Rows whose value is stepped with LEFT/RIGHT rather than activated
        // with Return. A second tap on one of these sends LEFT or RIGHT
        // depending on which half was touched; sending Return would do
        // literally nothing, which is how the game-speed row ended up with no
        // way to change it on a phone at all.
        bool splitAdjust;
        // Overrides what a second tap sends, for a sub-target that sits inside
        // a row and does something different from the row itself -- the follow
        // star on a server entry, which must toggle following rather than
        // connect. 0 means "use the default", i.e. splitAdjust or Return.
        // A row registered with one of these must be added *before* the wider
        // row it sits inside, since the first band that contains the touch
        // wins.
        SDL_Keycode activateKey;
    };
    std::vector<PanelTapRow> panelTapRows;
    int* panelTapSelection = nullptr;
    // Second axis, for the game room's grid: a cell picks both a settings row
    // and a player column. Null for the panels that are a plain list.
    int* panelTapSubSelection = nullptr;

    // Called by a panel's render before it registers rows. Clearing here means
    // the last panel to render owns the rows, which is what the caller wants:
    // only one panel is interactive at a time.
    void BeginPanelTapRows(int* selection, int* subSelection = nullptr);
    void AddPanelTapRow(int index, const SDL_Rect& rect, int subIndex = -1,
                        bool splitAdjust = false, SDL_Keycode activateKey = 0);

    // HandleInput decomposition (mainmenu_input.cpp)
    void MenuTextInputEvent(SDL_Event *e);
    // The net panel's text fields (menutextinput.h) and the one being typed
    // into, if any. kNetFieldArea is where their editor is drawn.
    menutext::Field NetChatField();
    menutext::Field NetNickField();
    menutext::Field NetHostField();
    bool ActiveNetTextField(menutext::Field& out);
    void AfterNetTextEdit(const menutext::Field& field);
    menutext::StrField LevelField();  // the pick-a-level panel's digits
    bool TextFieldTyping();
    static constexpr SDL_Rect kNetFieldArea = {160, 152, 320, 20};
    bool MenuEditingKey(SDL_Event *e);
    bool KeysPanelKey(SDL_Event *e);
    bool HelpPanelKey(SDL_Event *e);
    bool LobbyChatTypingKey(SDL_Event *e);
    bool LocalMPPanelKey(SDL_Event *e);
    void PlayMenuSFX(const char *name);
    void MenuUpKey();
    void MenuDownKey();
    void MenuLeftRightKey(SDL_Event *e);
    void SubmitLobbyChatInput(NetworkClient *netClient);
    void GameRoomHostReturn(NetworkClient *netClient, GameRoom *currentGame);
    void MenuReturnKey();
    void MenuEscapeKey();

    void BlinkRender();
    void BannerRender();
    void CandyRender();

    TTFText panelText;

    // The game room's per-player settings grid (NetPanelLobbyActionsRender's
    // "ALL / P1..PN" header plus 4 data rows) renders up to 34 short text
    // cells every frame through one shared TTFText the same way the
    // gameplay stats table used to: each cell's UpdateText() call sees text
    // different from the previous cell's, so the shared object invalidates
    // and recreates a texture every cell, every frame, even when nothing in
    // the room changed. Same fix as BubbleGame::StatsPanelCell -- one
    // growable pool, addressed by call order, backed by one immutable font
    // so a cell whose text is unchanged from last frame keeps its cached
    // texture. The grid never changes size/style/alignment per cell (see
    // NetPanelLobbyActionsRender's comment where it resets panelText to 16px
    // Normal before the grid section), so one immutable font at that size is
    // sound to share -- see TTFText's own caveat about mutating a font two
    // borrowers share.
    struct FontCloser {
        void operator()(TTF_Font *font) const { if (font) TTF_CloseFont(font); }
    };
    std::unique_ptr<TTF_Font, FontCloser> netGridFont16;
    std::vector<TTFText> netGridCellPool;
    // Reference valid only until the next call that grows netGridCellPool
    // (vector::resize can reallocate) -- same caveat as StatsPanelCell,
    // same reason every call site fetches/updates/renders within one
    // statement.
    TTFText &NetGridCell(size_t idx);

    // The full-screen team picker renders one player name and six choices
    // per visible row. Stable call-order cells retain those textures across
    // idle frames. Each size/style combination has its own immutable shared
    // font; mutating one borrowed font would invalidate the assumptions of
    // every TTFText that points to it.
    std::map<std::pair<int, int>, std::unique_ptr<TTF_Font, FontCloser>> teamPanelFonts;
    std::vector<TTFText> teamPanelCellPool;
    TTFText &TeamPanelCell(size_t idx, int size, int style);

    // HelpPanelRender renders up to ~24 lines per page, each one a fresh
    // UpdateText() call. Every other panel that shares panelText resizes it
    // only once or twice per render (a header title, a footer hint), but
    // cycling one TTF_Font through three sizes/styles (15 Bold / 14 Normal /
    // 13 Italic) tens of times per render, called repeatedly across a help
    // page's scroll range, is what tripped LeakSanitizer on
    // localmultiplayer-settings-test (CI run for v2.4.63: 66728 bytes leaked,
    // stack entirely inside SDL_ttf/FreeType with no frames of our own code
    // -- resizing a shared TTF_Font that many times doesn't fully release
    // its previous glyph cache in the SDL_ttf/FreeType build CI uses). Three
    // dedicated, fixed-size fonts loaded once sidestep the resize churn
    // entirely, matching how every other TTFText member in this class is
    // used (LoadFont once at construction, never resized afterward).
    TTFText helpHeadingText, helpBodyText, helpNoteText;

    // LocalMPPanelRender draws each row through panelText separately (one
    // per-row colour), so panelText.Text() only ever holds whatever the last
    // row drawn was by the time the function returns -- unlike every other
    // panel here, which still renders as one block. This is where the whole
    // row list ends up instead, purely so MainMenuTestAccess can inspect a
    // specific row without a real renderer walking pixels.
    std::string lastLocalMPPanelText;

    //singleplayer panel
    SDL_Texture *singlePanelBG;
    SDL_Texture *singleButtonAct, *singleButtonIdle;
    int activeSPIdx = 0;
    bool showingSPPanel = false;
    // Keyboard focus for a two-button confirm popup (the Replays page's).
    // false = the left/primary button is focused, true = the right/secondary
    // one (Cancel).
    // LEFT/RIGHT/TAB flips it, ENTER activates whichever is focused; ESC
    // still cancels/skips outright regardless, as a keyboard shortcut. A
    // tap always wins over stale focus -- see HandlePanelTap, which forces
    // this to false right before firing the synthetic RETURN for a tap on
    // the primary button. Reset to false whenever a popup opens or closes,
    // so the primary action is always the default the next time.
    bool confirmDialogFocusNo = false;

    // Runtime-rendered replacements for this panel's old baked labels
    // (txt_<option>_{text,outlined_text}.png): a heavily stylized carved-wood
    // font that read poorly at the row's own 37px height, wood grain bleeding
    // straight through the letterforms -- and txt_local_multiplayer_*.png
    // turned out to be a byte-for-byte copy of txt_multiplayer_training_*.png,
    // so two of the five rows read "MULTIPLAYER TRAINING". Neither is a MENU
    // STYLE row -- this panel's background art doesn't change with the
    // player's chosen theme -- so these render once with RenderRingedText
    // (ttftext.h) using a fixed, deliberately plain font instead of going
    // through menutheme.h.
    SDL_Texture *spLabelIdle[SP_OPT] = {};
    SDL_Texture *spLabelActive[SP_OPT] = {};
    SDL_Point spLabelSize[SP_OPT] = {};
    bool spLabelsReady = false;
    void EnsureSPLabels();

    SDL_Rect voidPanelRct = {(640/2) - (341/2), (480/2) - (280/2), 341, 280};
    void SPPanelRender();
    // The same panel in the Modern menu style (mainmenu_spmodern.cpp): a
    // card with a line under each mode saying what it does, and switches for
    // the settings rows. Same rows, indices and tap handling as the wood one.
    struct SPModernText;
    SPModernText *spModern = nullptr;
    void SPPanelRenderModern();
    void FreeSPModern();

    //Options panel render
    bool showingOptPanel = false, awaitKp = false, runDelay = false;
    int delayTime;
    SDL_Keycode lastOptInput = SDLK_UNKNOWN;
    // Which of the chain-reaction prompt's Yes/No buttons has keyboard focus:
    // LEFT/RIGHT/TAB move it, ENTER/SPACE (a pad's A) answer with it.
    bool optFocusYes = true;
    SDL_Texture *voidPanelBG;
    void OptPanelRender();
    // On-screen Yes/No buttons for this "Enable chain reaction?" prompt (and
    // NetSetupPanelRender's identical one -- the two are mutually exclusive,
    // so one pair of rects covers both). Previously keyboard/gamepad only:
    // any key but ESC answered, with no touch equivalent at all -- see the
    // awaitKp check in MainMenu::HandleInput this mirrors. Recomputed each
    // frame while still awaiting an answer; zeroed once answered so the
    // "Enjoy the game!"/"Connecting..." delay screen underneath isn't still
    // tappable as Yes/No.
    SDL_Rect optYesRect{}, optNoRect{};
    // Shared visual for both: a plain filled/outlined box with a centered
    // label, same treatment as KeysPanelRender's stats-upload confirm
    // buttons. Factored out since OptPanelRender and NetSetupPanelRender are
    // otherwise byte-for-byte duplicates of this one popup.
    void DrawYesNoButtons(SDL_Renderer* rend, const SDL_Rect& yes, const SDL_Rect& no, bool focusYes = true);

    // Pick start level panel
    bool showingLevelPanel = false;
    std::string levelInput;
    int pickedStartLevel = 1;
    void LevelPanelRender();
    bool LevelPanelKey(SDL_Keycode key);
    void ConfirmLevelPick();
    void PromptLevelPick();
    static constexpr int kPickLevelMax = 100;
    static constexpr SDL_Rect kLevelBoxRect = {260, 236, 120, 40};  // the number, tappable
    int levelPanelTapSel = 0;  // one tap index for every button: a tap acts at once

    //Keys panel render
    bool showingKeysPanel = false;
    int keyConfigPlayer = 1; // 1 or 2
    int keyConfigIndex = 0; // row in the panel; see KeyConfigRow in mainmenu_internal.h
    // "Reset all settings" needs a second confirming press. It throws away every
    // key binding the player has set, and it sits one row below a plain toggle,
    // so a single stray Enter must not be able to wipe the lot. Cleared whenever
    // the selection moves or the panel closes.
    bool resetAllArmed = false;
    void KeysPanelRender();

    // LAN server discovery
    bool isLANGame = false;
    std::vector<ServerInfo> discoveredServers;
    int selectedServerIndex = 0;
    int lanMenuIndex = 0; // 0 = "Host a server", 1+ = discovered servers

    // Net game public server list (mode 10)
    std::vector<ServerInfo> publicServers;
    int netMenuIndex = 0; // 0 = "Manual entry", 1+ = public servers
    std::atomic<bool> serverFetchInProgress{false}; // true while background fetch is running
    std::thread serverFetchThread;
    std::mutex serverFetchMutex;
    std::vector<ServerInfo> serverFetchResult; // written by bg thread, swapped in on completion
    void StartPublicServerFetch(); // kicks off serverFetchThread if one isn't already running

    // LAN discovery + latency probing, threaded the same way as the public
    // list above (async networking handoff, stage 1d) -- DiscoverLANServers'
    // fixed 1s wait plus up to 2s of MeasureLatency per server used to run
    // inline on every "LAN game" open, R-refresh, and "Host a server" rescan.
    std::atomic<bool> lanFetchInProgress{false};
    std::thread lanFetchThread;
    std::mutex lanFetchMutex;
    std::vector<ServerInfo> lanFetchResult;
    void StartLanFetch(); // kicks off lanFetchThread if one isn't already running

    // Player geolocation (for the lobby map dot + GEOLOC command), fetched on
    // a background thread -- DetectGeoLocation() can block up to ~16s (two
    // sequential curl/HTTP calls). Decoupled from nickname/lobby-entry
    // entirely: GEOLOC has no server-side ordering requirement relative to
    // NICK (server/game.c stores it per-fd unconditionally), so lobby entry
    // no longer waits on this -- SendGeoLoc() fires whenever the fetch
    // finishes, and myGeoLat/myGeoLon update at that point too.
    std::atomic<bool> geoLocFetchInProgress{false};
    std::thread geoLocFetchThread;
    std::mutex geoLocFetchMutex;
    std::string geoLocFetchResult;   // set by bg thread; empty until ready
    bool geoLocFetchDone = false;    // guarded by geoLocFetchMutex alongside the result
    bool geoLocRequested = false;    // true once a fetch has been kicked off this session
    // Fetched but not yet sent (e.g. fetch finished before Connect() did).
    // Kept outside the mutex-guarded pair above so a not-yet-connected frame
    // doesn't have to choose between consuming and losing the result.
    std::string geoLocToSend;
    // The country half of the same lookup, queued and sent the same way but
    // kept separate all the way through: it goes out as its own COUNTRY
    // command and reaches only the operator's Discord channel, while the
    // lat/lon above stays between this client, the server and the lobby map.
    std::string countryFetchResult;  // guarded by geoLocFetchMutex, same as geoLocFetchResult
    std::string countryToSend;
    void StartGeoLocFetch();         // kicks off geoLocFetchThread if not already requested
    void PollGeoLocFetch();          // drains a finished fetch, sends GEOLOC/COUNTRY once connected

    //Network panel render
    bool showingNetPanel = false;
    bool showingNetSetupPanel = false; // For chain reaction prompt before network lobby
    bool networkInLobby = false;
    bool networkGameStarting = false; // Track if game start has been initiated
    bool netStartRequested = false; // We've sent START and are waiting on GAME_CAN_START (see mainmenu_input.cpp)
    Uint32 netStartRequestedMs = 0; // Timestamp of that request, for the timeout in NetPanelRender()
    // Joiner (both platforms, async networking handoff stage 3b): timestamp
    // when we started waiting for level-sync messages to finish queuing,
    // before handing off to SyncNetworkLevel/WaitForBubble. See the long
    // comment at the call site in mainmenu_netpanel.cpp.
    Uint32 syncWaitStart = 0;
    Uint32 wasmBotWaitStart = 0;  // WASM leader: timestamp when we started waiting for our bots to enter the game
    bool serverHosting = false;
    int serverPid = -1;
    char networkHost[256] = "127.0.0.1";
    int networkPort = 1511;
    char networkPortText[8] = "";  // the port's digits while its field is open
    // What the net panel is showing or typing into. Plain ints on the wire of
    // the code (tests set them), named here; the numbers are only ever
    // compared with these names.
    enum NetMode : int {
        kNetLobby = 0,           // the lobby or a room, no field open
        kNetHostJoinChoice = 2,  // just opened, before a server list
        kNetJoinByCreator = 3,   // typing the name of a room's creator to join
        kNetChat = 4,            // the expanded chat field
        kNetRename = 5,          // the lobby's change-name field
        kNetCreateConfirm = 6,   // "create a room?" confirmation
        kNetLanList = 7,         // LAN server list
        kNetManualHost = 8,      // manual entry form, host row
        kNetManualPort = 9,      // manual entry form, port row
        kNetPublicList = 10,     // NET GAME public server list
        kNetNameEdit = 11,       // the server lists' Set name field
    };
    int networkInputMode = kNetLobby;
    bool networkFieldEditing = false; // True when keyboard is open for host/port field
    int networkManualFieldIndex = 0;  // 0=host, 1=port, 2=connect (for manual-entry form navigation)
    std::string connectErrorMsg;
    // Hit rect for the "tap here to cancel" line on the connecting indicator,
    // written by ServerListPanelRender each frame and zeroed when it is not
    // showing. A dedicated rect rather than a panel tap row because it is not
    // part of the server list's row list -- it is an overlay on the sidebar,
    // the same way HandlePanelTap already special-cases the confirm/prompt
    // popups. See CancelPendingConnect().
    SDL_Rect cancelConnectTapRect{0, 0, 0, 0};
    char networkJoinCreator[32] = "";
    char networkChatInput[256] = "";
    char networkUsername[32] = "";
    char networkPreNick[32] = "";   // Nickname set before connecting (on server selection screen)
    int networkPreNickReturnMode = kNetLanList; // Mode to return to after editing pre-lobby nickname
    // The name editor was opened because the player picked a server without
    // ever having chosen a name; confirming it carries on with that connect.
    bool networkNameThenConnect = false;
    bool pendingLobbyConnect = false; // WASM: true while waiting for async WebSocket to open so we can send NICK+GEOLOC
    int selectedGameIndex = -1; // For game list selection
    int selectedActionIndex = 0; // Currently selected action in lobby (0=chat, 1=create, 2+=games)
    Uint32 lastListRequest = 0; // Timestamp of last LIST request
    TTFText networkText;

    // Game settings (when hosting)
    bool chainReactionEnabled = true;
    bool singlePlayerTargetting = true;
    int victoriesLimitIndex = 5; // 0=none, 1=1, 2=2, 3=3, 4=4, 5=5, etc.
    int playerColorCounts[5] = {8, 8, 8, 8, 8};  // Per-player color count (5-8)
    bool playerNoCompress[5] = {false, false, false, false, false};  // Per-player: disable row compression
    // Per-player shots between new rows while on (NEWROW_Pn); the Rows cell
    // steps off, then each of kNewRowShotsChoices (12, 15, 20).
    int playerNewRowShots[5] = {kNewRowShotsDefault, kNewRowShotsDefault, kNewRowShotsDefault,
                                kNewRowShotsDefault, kNewRowShotsDefault};
    bool playerAimGuide[5] = {false, false, false, false, false};  // Per-player: show aim guide
    int currentPlayerCol = 0;  // Focused player column when navigating per-player grid settings
    bool netRoomMouseEnabled = false;  // Per-session mouse/touch for network games (defaults OFF)
    GameMode netGameMode = GameMode::Classic;  // Round rules for the network room
    // Indices into kRaceTargets / kTimedSeconds (gamemode.h). Only the one
    // belonging to the current mode is ever on screen.
    int netRaceTargetIndex = kRaceTargetDefaultIndex;
    int netTimedSecondsIndex = kTimedSecondsDefaultIndex;
    AttackMode netAttackMode = AttackMode::On;  // Attack bubbles for network game (ON/OFF/Cancel)
    // Bots the host has added to the current game room. They are real room
    // members with their own connections; only this client simulates them.
    int netRoomBotCount = 0;
    int netRoomBotSkill = 1;           // index into BubbleAI::Skill
    // A room this player creates starts with one bot (user decision), so a
    // newcomer on a quiet server has someone to play at once; Bots: < 0 >
    // takes it out. Armed by Create Game Room and served by
    // PumpNetworkFrame() once the server has put us in the room, since a bot
    // can only JOIN a room that exists.
    bool defaultBotPending = false;
    Uint32 defaultBotPendingMs = 0;
    void ArmDefaultBot();
    // Pushes the host's current room-rule settings (the block above --
    // chainReactionEnabled through netRoomSizeChoice) to the server, so
    // every joiner sees them, and persists them via GameSettings, so the
    // next room this device creates starts from what was last configured
    // here instead of resetting to hardcoded defaults. Wraps every call to
    // NetworkClient::SendOptions().
    void SyncRoomOptions();
    // Persists only, for the two settings above that never go through
    // SendOptions (bot skill and room size are local-only, decided before
    // or independently of the room's broadcast rules). SyncRoomOptions()
    // calls this too, so a room-rule change saves everything at once.
    void SaveHostDefaults();
    // Each bot carries the skill it was added at (NetBotConnection::SetSkill)
    // rather than all sharing netRoomBotSkill live, so a skill change only
    // affects bots added after it -- a room can mix "bot1-high", "bot2-low".
    std::vector<std::unique_ptr<NetBotConnection>> lobbyBots;
    // Bring the number of connected bots in line with netRoomBotCount.
    void SyncLobbyBots();
    // Read the bots' sockets so they answer the server while in the lobby.
    void PumpLobbyBots();
    // PART every bot and forget them (leaving a room, or losing the server).
    void DropLobbyBots();

    int netRoomSizeChoice = 2;         // Index into kRoomSizes for "Create Game Room" (0=5,1=10,2=20); default 20 (royale headline mode)
    int netPlayerTeams[MAX_NET_PLAYERS] = {}; // Per-player team (<=5-cap grid path); 0 = no team
    size_t lastProcessedChatCount = 0; // Host: how many chat msgs we've scanned for !team: commands (<=5 path)
    // >5-cap team state:
    int netTeamCount = 5;              // compatibility value sent in OPTIONS; picker always offers 1..5
    std::map<std::string,int> netTeamOverrides;   // nick -> chosen team; absent = no team
    size_t teamOverrideChatCount = 0;  // all clients: chat msgs scanned for !team: -> override map (>5 path)
    // Snapshot of playerNoCompress/netAttackMode taken the moment Clear Mode is
    // switched on, restored when switching away from it (Clear Mode forces both
    // on; without this, leaving Clear Mode left them stuck on forever). Race
    // and Timed force neither, so stepping the Mode row through them leaves
    // this snapshot untouched -- see GameModeForcesNoCompression.
    bool netPreClearNoCompress[5] = {false, false, false, false, false};
    AttackMode netPreClearAttackMode = AttackMode::On;

    // Geolocation state
    float myGeoLat = 0.0f, myGeoLon = 0.0f;
    bool myGeoLocSet = false;
    int netSpotSelfFrame = 0, netSpotSelfFrameTimer = 0;

    // World map lobby graphics
    SDL_Texture *netGameBackground = nullptr;
    SDL_Texture *netSpotFree = nullptr;
    SDL_Texture *netSpotInGame = nullptr;
    SDL_Texture *netSpotPlaying = nullptr;
    SDL_Texture *netSpotSelf[13]; // Animated self spot
    SDL_Texture *highlightServer = nullptr;

    void NetPanelRender();
    // NetPanelRender decomposition (mainmenu_netpanel.cpp)
    void NetPanelWorldMapRender();       // World map background + geolocation player spots
    void NetPanelLobbyActionsRender();   // Action list + per-player settings grid
    // Persistent chat dock: input row plus the most recent messages. `expanded`
    // grows it over the whole panel while a message is being composed, so the
    // conversation being replied to stays readable instead of being replaced by
    // a bare input box -- which matters most on a phone, where composing raises
    // a keyboard over the bottom half of the screen.
    void NetPanelChatDockRender(bool expanded = false);
    void NetPanelConnectionScreensRender(); // Pre-login screens: LAN list, manual entry, public list
    // LAN discovery (mode 7) and the public Net list (mode 10) are the same
    // screen shape -- a scrolling server list plus a details sidebar -- with
    // only the first row's action and the discovery-in-progress state
    // differing. One function serves both rather than keeping two ~110-line
    // near-duplicates in sync by hand.
    void ServerListPanelRender(bool isLAN);
    // Index of the "Join our Discord" row on the NET GAME list, or -1 when
    // that row is not built this frame (LAN screen, or no invite compiled in).
    // The renderer, the Up/Down bounds and ENTER's activation all resolve
    // through this one function: as a hand-copied `2 + publicServers.size()`
    // in three places it would only take one of them missing a change to the
    // rows above for a tap on Discord to fire "Set name" instead.
    int ServerListDiscordIndex() const;
    // The Account section's two rows, same single-source reasoning. Rows run
    // top to bottom in the order they are drawn: 0 = Host/Manual entry,
    // 1..n = servers, then Join Discord (NET only, when compiled in), then
    // Set name, then Account code -- so Up/Down moves the way the screen
    // reads.
    int ServerListSetNameIndex(bool isLAN) const;
    int ServerListAccountIndex(bool isLAN) const { return ServerListSetNameIndex(isLAN) + 1; }
    // Same idea for the online lobby's own action list: 0 = Chat, 1 = Create
    // Game Room, then (2026-09-11) "Create Tournament" sits at a fixed slot 2
    // right under Create Game Room -- the organizer-facing feature belongs
    // next to the other room-management action, not buried in the right
    // sidebar. (2026-09-11, later same day) Renamed from "Tournaments" and
    // joined by zero or more listed-tournament rows right after it -- a
    // tournament already in registration/running is exactly as joinable as a
    // game room and belongs in the same list, not one more screen away behind
    // a browse view. LobbyTournamentListCount() is how many of those rows
    // exist this frame; the room list starts after all of them
    // (LobbyRoomListStart()), and LobbyDiscordIndex takes the room count
    // rather than reading it back off NetworkClient so every caller resolves
    // it against the same list it is already drawing or navigating this
    // frame.
    int LobbyRoomListStart() const;
    int LobbyDiscordIndex(size_t roomCount) const;
    int LobbyTournamentIndex() const;
    int LobbyTournamentListCount() const;
    // The filtered, ordered list LobbyTournamentListCount() is counting --
    // shared by the renderer and the input dispatcher so a row drawn at
    // index LobbyTournamentIndex()+1+i and a tap/ENTER on that same index
    // always resolve to the same tournament id (the exact drift this file's
    // Lobby*Index() helpers all exist to prevent -- see the top of this
    // section).
    std::vector<TournamentListing> LobbyJoinableTournaments() const;
    void TournamentPanelRender();
    bool TournamentPanelKey(SDL_Event* e);
    // "Weekly rankings" (mainmenu_weekly.cpp): a row in the lobby's Online
    // sidebar, pinned just above "Join Discord server", opening a full-screen
    // view like the tournament one. LobbyWeeklyIndex sits right after the
    // room list and LobbyDiscordIndex right after it.
    int LobbyWeeklyIndex(size_t roomCount) const;
    void OpenWeekly();
    void WeeklyPanelRender();
    bool WeeklyPanelKey(SDL_Event* e);
    bool showingWeekly = false;
    bool weeklyShowingPlayer = false;
    int weeklySelection = 0;
    std::vector<std::string> weeklyPlayerNames;
    // "Account code" (mainmenu_account.cpp): full-screen view of this
    // device's anonymous account (playeraccount.h), opened from the Account
    // section of the LAN/NET server lists -- before connecting, since the
    // code is what a player needs to move their ranking, not a server's.
    // "Name for the world board" prompt (mainmenu_spname.cpp): opened by
    // START in the 1-player menu when world highscores are on and no name is
    // set, so a run doesn't go on the public board as "unnamed". Asked once
    // per session; Skip starts the game without a name.
    bool SPNamePromptApplies() const;
    void OpenSPNamePrompt();
    void SPNamePromptRender();
    bool SPNamePromptKey(SDL_Event* e);
    void FinishSPNamePrompt(bool save);
    menutext::Field SPNameField();
    // "Aim guide is on" prompt (mainmenu_spaim.cpp): START in the 1-player
    // menu (and the pick-a-level start) asks, while the aim guide is on,
    // whether to turn it off, since a run played with it never counts on any
    // highscore table. spAimPendingMode is the SetupNewGame() mode to go on
    // with afterwards. 0 = turn it off and play, 1 = play without scores.
    void BeginSoloStart(int mode);
    void ContinueSoloStart(int mode);
    void SPAimPromptRender();
    bool SPAimPromptKey(SDL_Event* e);
    void FinishSPAimPrompt(bool turnOff);
    void ApplySoloAim(SetupSettings& settings) const;
    bool spAimPrompt = false;
    int spAimFocus = 0;
    int spAimPendingMode = 1;
    bool spNamePrompt = false;
    bool spNamePromptAsked = false;  // this session; never asked twice
    int spNameFocus = 0;             // 0 Save and play, 1 Skip
    char spNameInput[16] = "";

    // How to play (mainmenu_howto.cpp): a full-screen page with a picture
    // of the launcher, the next bubble and the Swap pocket, each labelled
    // with this player's own control, and how a swap goes. Opened from the
    // 1-player menu (kSPRowHowTo) and from CONTROLS & SETTINGS
    // (kKeyRowHowTo); like the account screen it draws in place of the panel
    // that opened it, which stays open behind it.
    void OpenHowTo();
    void CloseHowTo();
    void HowToRender();
    bool HowToKey(SDL_Event* e);
    void FreeHowTo();
    bool showingHowTo = false;
    int howToSelection = 0;       // the one tap row, Done
    struct HowToText;
    HowToText* howTo = nullptr;   // fonts and textures, made on first draw

    void OpenAccountPanel();
    void CloseAccountPanel();
    void AccountPanelRender();
    bool AccountPanelKey(SDL_Event* e);
    bool showingAccount = false;
    bool accountFromHighscores = false;  // close returns to the High Scores screen
    int accountSelection = 0;     // focused button in the current mode
    int accountMode = 0;          // 0 view, 1 typing a code, 2 confirm new account (more in mainmenu_account.cpp)
    char accountCodeInput[24] = "";
    char accountLinkName[16] = "";  // Link with PIN: the name typed before the PIN
    std::string accountMessage;   // result of the last action, under the code
    bool accountMessageBad = false;
    bool showingTournament = false, tournamentConfirm = false;
    // True while the organizer is picking a ruleset on the "Create
    // tournament" pre-creation screen (see TournamentPanelRender's
    // tournamentConfiguring branch) -- distinct from tournamentConfirm
    // (the withdraw-confirmation popup) and from tournamentViewId being 0
    // (the ordinary browse list, which this screen replaces while active).
    bool tournamentConfiguring = false;
    bool tournamentShowingHistory = false;
    int tournamentViewId = 0, tournamentSelection = 0, tournamentSection = 0;
    std::vector<TournamentAction> tournamentButtons;
    // Local mirror of the ruleset being assembled on that screen, reusing
    // the exact same types the live room panel's own settings use
    // (chainReactionEnabled/netAttackMode/netGameMode/etc. below double as
    // both this screen's working state and, unchanged, an ordinary room's --
    // the two screens are never open at once, so sharing them is safe and
    // means a player's last-chosen tournament ruleset is also what a room
    // they create next defaults to, which is desirable, not just convenient).
    // Colors and aim guide are one shared value here rather than per-player:
    // a tournament match is always exactly two entrants, and letting them
    // differ would make the "locked ruleset, no per-room drift" guarantee
    // meaningless for the one setting most likely to matter.
    int tournamentColors = 7;
    bool tournamentAimGuide = false;
    void NetSetupPanelRender(); // Chain reaction prompt for network games
    void SavePreNick();         // Persist networkPreNick (localStorage on WASM, INI elsewhere)
    void StartLocalServer();
    void StopLocalServer();

    //game setup defines
    bool chainReaction = false;
    int selectedMode;
    void BeginGameTransition();
    void StartLocalGame(const SetupSettings& settings);

    // Local multiplayer setup panel
    bool showingLocalMPPanel = false;
    // Row indices are not fixed: Race and Timed insert one extra row under
    // Mode. Name rows through the accessors in localmultiplayer_settings.h
    // rather than by number.
    int localMPMenuIndex = 0;
    int localMPPlayerCount = 2;     // 2-4 players
    int localMPBotCount = 0;        // bots fill the last slots; player 1 stays human
    int localMPBotSkill = 1;        // 0 easy, 1 normal, 2 hard
    bool localMPCR = true;          // Chain reaction enabled
    bool localMPNoCompress = false;  // Disable row compression for all players
    int localMPNewRowShots = kNewRowShotsDefault;  // Shots between new rows while on
    GameMode localMPGameMode = GameMode::Classic;  // Round rules (see gamemode.h)
    int localMPRaceTargetIndex = kRaceTargetDefaultIndex;
    int localMPTimedSecondsIndex = kTimedSecondsDefaultIndex;
    AttackMode localMPAttackMode = AttackMode::On;  // Attack bubbles (ON/OFF/Cancel)
    bool localMPTeamMode = false;    // Team Mode: odd player slots vs even (see LocalMPTeamOf)
    int localMPVictoriesIndex = 5;   // Index into kVictoriesLimits
    // Snapshot taken when Clear Mode is switched on, restored when switching away
    // from it (see the matching netPreClear* fields above for why).
    bool localMPPreClearNoCompress = false;
    AttackMode localMPPreClearAttackMode = AttackMode::On;
    bool localMPAimGuide[5] = {false, false, false, false, false};  // Per-player aim guide
    void LocalMPPanelRender();

    // --- Game mode stepping (gamemode.h) ---
    // Both screens step the Mode row through the same four values, and both
    // have to carry Clear Mode's forced settings across the change: entering
    // Clear snapshots row collapse and Attack bubbles before forcing them, and
    // leaving it restores them. Race and Timed force neither, so stepping
    // through them must leave that snapshot alone -- which is the whole reason
    // this is one function per screen rather than the old inline toggle.
    void StepLocalMPGameMode(bool forward);
    void StepNetGameMode(bool forward);
    // Steps whichever number the current mode owns: Race's pop target, Timed's
    // round length. No-ops in Classic and Clear, which own neither.
    void StepLocalMPModeValue(bool forward);
    void StepNetModeValue(bool forward);
    // True for a game-room row that exists in the GameRoomRow enum but is not
    // on screen in the current mode -- today only kRoomModeValue. Up/Down
    // steps past it. Out of line because that enum lives in
    // mainmenu_internal.h, which this header does not (and should not) pull in.
    bool RoomRowHidden(int row) const;
    // The label the mode's number row shows ("50 bubbles", "0:30"). Written
    // into `out`; empty when the mode has no number.
    void ModeValueLabel(char* out, size_t outSize, GameMode mode,
                        int raceTargetIndex, int timedSecondsIndex) const;

    // Settings guide (mainmenu_help.cpp), opened by either screen's HELP box.
    // One frame, two pages: which one is showing is helpTopic.
    bool showingHelpPanel = false;
    // 0 == HelpTopic::OnlineRoom; the enum lives in mainmenu_internal.h,
    // which includes this header, so it cannot be named here.
    int helpTopic = 0;
    int helpScroll = 0;        // first visible line
    // kHelpRowClose; the enum lives in mainmenu_internal.h, which includes
    // this header, so it cannot be named here.
    int helpMenuIndex = 0;
    void HelpPanelRender();

    // Full-screen team picker for any network room (mainmenu_teampanel.cpp).
    // The room's own team controls are cramped by design -- the <=5-cap grid
    // gives a player one 18-unit cell, and the >5-cap roster hides the whole
    // thing behind a per-row cycle -- so neither can show which teams exist
    // or let a player pick one directly. This page has room to draw every
    // team as its own button on every player's row, which is also what makes
    // it a single tap rather than the select-then-activate dance the cramped
    // rows need. Works for both room sizes; which store a change is written
    // to is ApplyTeamChoice's business, not this panel's.
    bool showingTeamsPanel = false;
    int teamsCursorPlayer = 0;   // row (player slot) the keyboard cursor is on
    // The host's Auto buttons as a keyboard row above the players: -1 while
    // the cursor is on a player, else 0 = NONE and 1..4 = Auto 2..5. UP from
    // the first player reaches it, LEFT/RIGHT move along it, ENTER applies.
    int teamsAutoFocus = -1;
    // Opens the page with the cursor on `slot`, or -- for slot < 0, which is
    // what the [A] hotkey passes, having no row in mind -- on this player's
    // own row, since that is the one row everybody can always change.
    void OpenTeamsPanel(int slot = -1);
    void TeamsPanelRender();
    // Auto: every occupied seat across `teamCount` teams, or no team for
    // kNoTeam. Host only; the Auto buttons and their keyboard row share it.
    void ApplyAutoTeams(int teamCount);
    bool TeamsPanelKey(SDL_Event *e);  // true when consumed; modal like the guide
    // Modal too: every tap is consumed while this page is up, hit or miss,
    // so none can reach the room list still registered underneath it.
    bool HandleTeamsPanelTap(float lx, float ly);
    // A player's slot in the current room, or -1 when we aren't in one.
    int MyRoomSlot() const;
    // What `slot` is on now, reading whichever of the two stores this room
    // size uses.
    int TeamOfSlot(int slot) const;
    // Move `slot` onto `team`, applying it locally and telling everyone else,
    // by whichever route this room size syncs through. Callers must have
    // already decided the change is allowed (host, or the player's own row).
    // For several slots at once (the host applying every occupied seat, e.g.
    // Auto-balance), use ApplyTeamChoicesBatch instead -- calling this once
    // per slot sends one wire message per slot too, and a big room can hit
    // the server's flood-kick limit off a single action (see its comment).
    void ApplyTeamChoice(int slot, int team);
    // Batched form of ApplyTeamChoice for the host applying several slots at
    // once: one combined wire update instead of one per slot. `changes` is
    // {slot, team} pairs -- already filtered to actual changes, since this
    // does not re-check against the current team itself.
    void ApplyTeamChoicesBatch(const std::vector<std::pair<int, int>>& changes);
    // Per-team buttons published by TeamsPanelRender for the tap path, one
    // entry per drawn swatch. Kept out of panelTapRows for the same reason
    // the stats-upload popup's buttons are: this page is drawn over the room
    // whose rows are still registered underneath it.
    struct TeamSwatchTap { SDL_Rect rect; int slot; int team; };
    std::vector<TeamSwatchTap> teamSwatchTaps;
    struct TeamPlayerNameTap { SDL_Rect rect; int slot; };
    std::vector<TeamPlayerNameTap> teamPlayerNameTaps;
    // teamCount is 2..kMaxTeams for a round-robin Auto button; kNoTeam (0)
    // marks the "NONE" button instead, which resets every seat to a free
    // agent rather than distributing them.
    struct TeamAutoBalanceTap { SDL_Rect rect; int teamCount; };
    std::vector<TeamAutoBalanceTap> teamAutoBalanceTaps;
    SDL_Rect teamsDoneRect{};

    // ---- Report / Block page (mainmenu_playerspanel.cpp) -------------------
    // Reaches /report and /block from a button, a tap on a chat line or the
    // B key, so touch and pad players are not left with typed commands only.
    // Modal like the team picker: its own flag, key handler and tap handler,
    // all checked ahead of the lobby/room underneath.
    bool showingPlayersPanel = false;
    std::vector<std::string> playersList;      // snapshot taken on open
    std::vector<std::string> playersReported;  // reported this session
    int playersCursor = 0;                     // row the cursor is on
    int playersButton = 0;                     // 0 = Report, 1 = Block/Unblock
    std::string playersNotice;                 // last result, drawn on the page
    // Opens the page with the cursor on `nick` when that player is listed.
    void OpenPlayersPanel(const std::string& nick = std::string());
    std::vector<std::string> PlayersPanelCandidates() const;
    void PlayersPanelAct(const std::string& nick, int button);
    void PlayersPanelRender();
    bool PlayersPanelKey(SDL_Event *e);        // true when consumed
    bool HandlePlayersPanelTap(float lx, float ly);
    struct PlayersTap { SDL_Rect rect; int row; int button; };  // button -1 = the name
    std::vector<PlayersTap> playersTaps;
    SDL_Rect playersDoneRect{};
    // Published by NetPanelChatDockRender each frame for the tap path: the
    // dock header's REPORT / BLOCK button and one rect per other player's line.
    SDL_Rect playersOpenBtnRect{};
    struct ChatLineTap { SDL_Rect rect; std::string nick; };
    std::vector<ChatLineTap> chatLineTaps;

    // ---- Replays page (mainmenu_replays.cpp) ------------------------------
    // A full-screen sub-page opened from the CONTROLS & SETTINGS panel's
    // REPLAYS row (kKeyRowReplays). Same modal shape as the team picker: a
    // bool flag, a render that early-returns, a key handler checked ahead of
    // the parent panel's, and a tap handler checked first in HandlePanelTap.
    // It lists the on-disk rolling library ReplayLibrary::List() reports,
    // plays an entry through ReplayPlayer, and edits Replay:KeepCount.
    //
    // The list is cached once on open (replaysEntries) instead of re-read
    // every frame -- List() walks and decodes every file's metadata. Delete
    // and eviction refresh it so what is drawn matches what is on disk.
    bool showingReplaysPanel = false;
    // Playback is a second state inside the same page: MainMenu::Render()
    // takes a full-bleed branch that calls ReplayPlayer::Draw() and nothing
    // else, mirroring live gameplay's "nothing behind it is drawn" and
    // keeping the viewer out of FrozenBubble's GameState machine entirely.
    bool playingReplay = false;
    // The R4c viewer, owned only while playing so a finished recording does
    // not keep a whole BubbleGame alive behind the menu.
    std::unique_ptr<ReplayPlayer> replayPlayer;
    // Flat selection over the page: 0..entryCount-1 are library entries, then
    // the three library-level rows (export/import/keep count). One value
    // shared by keyboard and tap rows, as every panel here does.
    int replaysSelection = 0;
    // Last entry index replaysSelection pointed at before the cursor moved
    // onto Export/Import/keep-count. Export acts on "the replay you had
    // selected", but reaching its row necessarily moves the one shared
    // cursor off that entry -- see ExportSelectedReplay().
    int replaysLastEntrySelection = -1;
    // Focused action within the selected entry row: 0 = Play, 1 = Delete.
    // Drawn highlighted so the choice is visible, not inferred from the key.
    int replaysActionIndex = 0;
    std::vector<ReplayLibrary::ReplayEntry> replaysEntries;
    // Library-level row indices. Named functions rather than bare +N
    // expressions so the renderer and the key handler cannot disagree.
    int replaysExportRow() const;
    int replaysImportRow() const;
    int replaysKeepCountRow() const;
    // Keep count is edited as a pending value and committed only by the row's
    // Apply action, so arrowing across a lower value and back deletes nothing.
    int replaysKeepCountPending = 5;
    // Transient one-line status ("Export not yet available on this build"),
    // the same non-interactive status-line pattern R4a established for
    // "Saved to Replays": not focusable, so no tap target or footer hint of
    // its own is needed.
    std::string replaysStatus;
    Uint32 replaysStatusUntilMs = 0;
    void SetReplaysStatus(const std::string &text);
    // Two-button confirm dialogs. At most one shows at a time and both share
    // confirmDialogFocusNo, the panel family's documented single focus flag.
    bool showingReplayDeleteConfirm = false;
    std::string replayPendingDeleteFilename;
    std::string replayPendingDeleteLabel;
    bool showingReplayKeepCountConfirm = false;
    int replaysKeepCountConfirmTarget = 0;
    // A platform export/import dialog is asynchronous, so an in-flight
    // operation is tracked across frames and resolved by PollReplayFileOps()
    // (called at the top of ReplaysPanelRender). At most one is ever set: the
    // row activation refuses to start a second while either is in flight.
    bool replayExportPending = false;
    bool replayImportPending = false;
    SDL_Rect replayConfirmYesRect{}, replayConfirmNoRect{};
    SDL_Rect replaysDoneRect{};
    // Per-row Play/Delete buttons, rebuilt each render while the page is open
    // and walked before the generic row hit-testing -- the same
    // struct-of-rects-plus-payload shape the team picker's swatch taps use for
    // "more than one tap target per visual row".
    struct ReplayActionTap { SDL_Rect rect; int entry; int action; };
    std::vector<ReplayActionTap> replayActionTaps;

    void OpenReplaysPanel();
    void RefreshReplaysEntries();
    void ClampReplaysSelection();
    void CloseReplaysPanel();
    void ActivateReplayRow();
    void BeginReplayDeleteConfirm(int entry);
    void ApplyReplaysKeepCount(int target);
    void CommitReplaysKeepCount();
    void ExportSelectedReplay();
    void ImportReplay();
    // Polls the platform's export/import seam once per open frame and turns a
    // terminal result into a status line (and, for import, a library write).
    void PollReplayFileOps();
    void BeginReplayPlayback(int entry);
    void ExitReplayPlayback();
    void ReplaysPanelRender();
    bool ReplaysPanelKey(SDL_Event *e);
    bool HandleReplaysPanelTap(float lx, float ly);
    void ReplayPlaybackRender();
    bool ReplayPlaybackKey(SDL_Event *e);
    bool HandleReplayPlaybackTap(float lx, float ly);
    void ActivateReplayPlaybackFocus();
    void DrawReplayConfirmDialog(SDL_Renderer *rend, const char *title,
                                 const char *body, const char *yesLabel,
                                 bool danger);
    // Playback buttons' on-screen rects, rebuilt every playback frame and
    // read by HandleReplayPlaybackTap.
    SDL_Rect replayPauseRect{}, replaySpeedRect{}, replayRestartRect{},
               replayExitRect{}, replayPrevShotRect{}, replayNextShotRect{};
    // Keyboard/gamepad focus among the control bar's six buttons, in the
    // same left-to-right order they're drawn: 0=PrevShot, 1=Pause, 2=Speed,
    // 3=Restart, 4=Exit, 5=NextShot. LEFT/RIGHT moves it along the row and
    // ENTER activates whichever it's on (matching confirmDialogFocusNo's own
    // LEFT/RIGHT-moves-focus convention elsewhere in this panel family);
    // UP/DOWN instead adjusts the focused control's own value where one
    // exists (Speed only, today). It's drawn gold-highlighted -- every
    // control on this screen already had a direct hotkey (SPACE/R/,/./ESC),
    // but nothing let a player reach them by moving a visible cursor the way
    // every other panel in this app works, which is exactly what tripped up
    // the first real playthrough of this screen. Reset to 1 (Pause) whenever
    // playback begins (BeginReplayPlayback).
    int replayPlaybackFocus = 1;
};

#endif // MAINMENU_H
