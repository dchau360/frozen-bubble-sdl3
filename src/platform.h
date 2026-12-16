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

#ifndef PLATFORM_H
#define PLATFORM_H

// Supplied by CMake from project(... VERSION ...) — see CMakeLists.txt. The
// literal fallback only applies to builds that bypass CMake; keeping it in step
// is not relied on, which is why it is deliberately marked as unknown rather
// than carrying a number that will silently rot (audit finding REL-004).
#ifndef APP_VERSION
#define APP_VERSION "v0.0.0-nocmake"
#endif

#include <SDL3/SDL.h>
#include <cstdint>
#include <string>
#include <vector>

// Runtime data directory - set at startup via InitDataDir()
// On desktop: set from DATA_DIR compile-time define
// On Android: set to SDL_GetPrefPath() after asset extraction
extern std::string g_dataDir;

// Returns full path to an asset file.
// Usage: ASSET("/gfx/foo.png").c_str()  or  ASSET("/gfx/foo.png")
inline std::string ASSET(const char* relpath) {
#ifdef __ANDROID__
    // Assets are extracted to g_dataDir by AssetExtractor; use full path.
    return g_dataDir + relpath;
#elif defined(__WASM_PORT__)
    // WebAssembly: assets are preloaded at /share via --preload-file share@/share
    // g_dataDir is "/share", so ASSET("/gfx/foo.png") → "/share/gfx/foo.png"
    return g_dataDir + relpath;
#else
    return g_dataDir + relpath;
#endif
}

// Initialize g_dataDir for the current platform.
// On Android: extracts APK assets to writable storage on first run.
// On other platforms: uses DATA_DIR compile-time define.
void InitDataDir();
// Logs the resolved g_dataDir; call after InitDataDir() so asset-load failures
// say which directory was actually chosen.
void LogDataDir();

// Requests that persistent browser storage capture the current virtual
// filesystem state. Native platforms write directly to disk, so this is a no-op.
void RequestPersistentStorageFlush();

// Moves tempPath onto finalPath, replacing it if it exists. Callers write the
// complete new contents to tempPath first, so an interrupted save leaves the
// previous file intact instead of a truncated one. Returns false and removes
// tempPath if the move fails, leaving finalPath untouched.
bool ReplaceFileAtomically(const std::string& tempPath,
                           const std::string& finalPath);

// One char naming the OS this build runs on, for the server's PLATFORM command
// and the badge the lobby, the in-game boards and the operator's Discord
// channel draw from it: 'W' Windows, 'M' macOS, 'L' Linux, 'A' Android,
// 'I' iOS, 'B' browser (WASM). Compile-time, so it is known before the socket
// is even open -- which is why PLATFORM can be sent ahead of NICK and land in
// time for the join alert, unlike the geolocation lookup.
//
// The server validates this against the same closed set (is_platform_tag_ok,
// server/game.c) and rejects anything else outright, so a port to a platform
// with no letter here must add one on both sides rather than inventing one.
char PlatformTag();

// Compact OS version token safe for CSV and whitespace-delimited protocol
// messages (1..23 chars of [A-Za-z0-9._+-], e.g. "macOS-27.0.1", "iOS-18.2",
// "Win-10.0.26100", "Android-14", "Linux-6.8.0", "Web").
const std::string& OsVersion();
// Human-readable form of an OS version token (replaces '-' with ' ').
std::string FormatOsVersion(const std::string& os);

// True when SDL has registered at least one touch device. This is how the game
// tells an Android phone or tablet from an Android TV box: one APK serves both,
// and several defaults are opposite between them (aim mode, screen
// orientation). SDL registers Android touch devices during video init, so the
// answer is available any time after SDL_Init(SDL_INIT_VIDEO) -- and is empty
// before it, so callers must not run earlier than that.
bool DeviceHasTouchscreen();

// Tells the platform where the text field being edited is, so iOS and Android
// can lift the view clear of the on-screen keyboard instead of letting it cover
// the field. The rect is in 640x480 logical canvas coordinates and is converted
// here: SDL wants window coordinates, and on a letterboxed phone screen the two
// are nowhere near each other -- a logical rect passed straight through lands
// far from the field and the platform shifts by the wrong amount, or not at all.
void SetTextInputAreaLogical(SDL_Renderer *renderer, const SDL_Rect &logical);

#ifdef __WASM_PORT__
// True when the browser reports touch capability (phones/tablets).
// SDL3's Emscripten backend has no screen-keyboard support, so touch devices
// need native browser prompts for text entry (see WasmPromptText).
bool WasmHasTouch();

// Show a blocking browser prompt() pre-filled with `current`.
// Returns true and copies the entry into `out` when the user confirms;
// returns false (out untouched) when the user cancels.
bool WasmPromptText(const char* title, const char* current, char* out, int outLen);

// Copy text to the clipboard from inside a page embedded in another site's
// iframe (itch.io). SDL_SetClipboardText goes through navigator.clipboard,
// which such an iframe is not allowed to use unless the host page grants
// "clipboard-write", so it fails there and SDL can't tell. This tries the
// older execCommand("copy"), which only needs the player's recent key press
// or tap, and returns whether it reported success. When it returns false the
// caller should show the text for the player to copy by hand.
bool WasmCopyText(const char* text);
#endif

#ifdef __IOS_PORT__
// Blocking HTTP GET, returning the response body ("" on any failure).
// Defined in platform_ios.mm. iOS blocks fork/exec inside the app sandbox and
// ships no curl binary, so the desktop popen("curl ...") path returns nothing
// there; this is the iOS counterpart of Android's JNI fetchUrl().
std::string IosFetchUrl(const char* url, int timeoutSeconds);
#endif

// ── Community Discord ─────────────────────────────────────────────────────────
//
// One community Discord for the whole game, not a per-server thing: the invite
// is a build-time constant rather than something a server or the public server
// list advertises. That matters for trust -- an invite that arrived over the
// wire would let any server operator (or anyone who got a line into the server
// list) redirect players to a Discord of their choosing from inside the game's
// own UI, which is a phishing primitive, not a feature. Changing where players
// are sent therefore takes a release, deliberately.
extern const char* const kDiscordInviteUrl;

// The world highscore board's server and web page (see platform.cpp and
// worldscores.h). Empty strings turn the feature off in a fork.
extern const char* const kWorldScoresHost;
extern const char* const kWorldScoresUrl;

// True when kDiscordInviteUrl is actually set to something. The rows that
// offer it are not built at all when it is empty, so a fork that has no
// Discord of its own simply doesn't show them rather than shipping a dead
// button.
bool HasDiscordInvite();

#ifdef FROZEN_BUBBLE_TEST_ACCESS
// kDiscordInviteUrl is a compile-time constant, so the "no Discord invite"
// branch of every row/index that depends on HasDiscordInvite() (the lobby
// sidebar, the NET GAME server list) is otherwise unreachable from a test
// binary built with this game's own real invite baked in. Forces
// HasDiscordInvite() false without needing a second build. Test-only.
extern bool testForceDiscordInviteOff;
#endif

// Hands the invite to the platform's browser (SDL_OpenURL: Safari/Chrome on
// desktop, an Intent on Android, Safari on iOS, window.open in the browser
// build). Returns false when there is no invite configured or the platform
// refused to open it -- callers surface that rather than silently doing
// nothing, since on a phone the browser taking focus is the only feedback a
// player gets that the tap registered at all.
bool OpenDiscordInvite();

// ── In-app purchases (Android only) ───────────────────────────────────────────
//
// Ads and the purchases that remove them exist only on Android, so these are
// the one place the rest of the UI has to ask about them. Elsewhere
// AdsRemoved() is constant false and the purchase rows are not built at all.
#if defined(__ANDROID__) || defined(__ANDROID_PORT__)
// Is ad removal currently in force? True for a permanent purchase and for an
// in-force yearly subscription; goes false again when a subscription lapses,
// since Play stops reporting it and BillingManager re-derives the flag on
// every launch.
bool AdsRemoved();

// Localized price for a purchase row, or "" when Play has not answered yet
// (the row says so rather than showing a made-up number). Index 0 is the
// monthly subscription, 1 is the yearly subscription, 2 is the permanent
// purchase. Never hardcode a price: Play sets them per country, and showing
// one figure while charging another is its own problem in several
// jurisdictions.
std::string AdsPrice(int productIndex);
#endif

// ── Replay file export/import seam (R4d, filled in by R4e) ────────────────────
//
// R4d's Replays page owns the Export/Import rows; R4e owns the platform file
// dialogs behind them. This is the seam between the two, kept deliberately
// narrow so each platform can fill it in (SDL_ShowSaveFileDialog /
// SDL_ShowOpenFileDialog on desktop, a Blob-download / file-input bridge on
// WASM, and a stub on Android/iOS until a document-picker bridge lands) without
// touching the menu code.
//
// The interface is two-phase because a native dialog is asynchronous: Begin()
// starts an operation and Poll() reports its outcome one frame at a time. The
// Replays page keeps showing while a dialog is up, so it cannot block waiting
// on one. These declarations are not #ifdef-gated -- one signature every
// platform implements, with the per-platform bodies selected in platform.cpp.
enum class PlatformFileOpStatus { Idle, Pending, Succeeded, Cancelled, Failed };

// Kicks off an export: hand `bytes` to the user as a file named (or suggested as)
// `suggestedName`. Returns true if the platform accepted the request and a
// dialog/download is now in flight (or, on WASM, already complete by the time this
// returns). False means this platform has no mechanism at all, or an operation is
// already in flight (callers must not re-enter -- check PlatformExportReplayFilePoll()
// first). `renderer` is used on desktop only, to resolve the window a native file
// dialog attaches to (via SDL_GetRenderWindow); pass null where no renderer is
// available and the platform will fall back as best it can.
//
// Callers must call PlatformExportReplayFilePoll() once per frame afterward until it
// returns a terminal status.
bool PlatformExportReplayFileBegin(SDL_Renderer *renderer,
                                   const std::string &suggestedName,
                                   const std::vector<uint8_t> &bytes);

// Call once per frame while an export is in flight. Idle if nothing was begun (or a
// terminal result was already consumed). Pending while unresolved. A terminal status
// (Succeeded/Cancelled/Failed) is returned exactly once, then the seam resets itself
// to Idle so a stale terminal result can never be read twice.
PlatformFileOpStatus PlatformExportReplayFilePoll();

// Same shape for import. Succeeded status also fills outBytes/outSuggestedName with
// the user's chosen file when read back by Poll(). See PlatformExportReplayFileBegin
// for the meaning of `renderer` and the false/true return.
bool PlatformImportReplayFileBegin(SDL_Renderer *renderer);
PlatformFileOpStatus PlatformImportReplayFilePoll(std::vector<uint8_t> &outBytes,
                                                   std::string &outSuggestedName);

#ifdef FROZEN_BUBBLE_TEST_ACCESS
// Test-only access to the byte-level I/O helpers the desktop export/import dialog
// callbacks use, and to a size cap constant, and to hooks that simulate a real
// SDL_ShowSaveFileDialog/SDL_ShowOpenFileDialog callback firing without a real
// dialog (so the Begin()/Poll() state machine is testable headlessly).
inline constexpr size_t kPlatformReplayImportMaxBytes = 16u * 1024u * 1024u; // 16 MiB
bool WriteReplayBytesToPath(const std::string &path, const std::vector<uint8_t> &bytes);
bool ReadReplayBytesFromPath(const std::string &path, std::vector<uint8_t> &outBytes,
                             size_t maxBytes);

// Simulates the SDL dialog callback firing with the given filelist (nullptr = error,
// {nullptr} = cancel, {"path", nullptr} = chosen file), exactly as the real desktop
// callback would process it. Test-only; desktop builds only (WASM/stub builds leave
// these unimplemented -- tests are only built on desktop, see CMakeLists.txt).
void TestSimulateExportDialogResult(const char * const *filelist);
void TestSimulateImportDialogResult(const char * const *filelist);
// Resets both pending-op structs to a fresh Idle/not-in-flight state between test
// cases, without a process restart.
void TestResetPlatformReplayFileState();
// When true, Begin() arms the pending state but skips the real SDL dialog, so
// TestSimulate*DialogResult() can drive the callback path in a headless test. The
// test binary sets this once at startup; production never touches it.
extern bool testReplayFileOpsHeadless;
#endif

#endif // PLATFORM_H
