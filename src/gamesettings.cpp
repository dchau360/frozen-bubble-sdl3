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

#include "gamesettings.h"
#include "brand.h"
#include "platform.h"
#include <sys/stat.h>
#include <sys/types.h>
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>

GameSettings *GameSettings::ptrInstance = nullptr;
bool virtualKeyState[CTRL_SC_COUNT] = {};
ControllerInput controllerInputs[5] = {};
bool lastPressWasGamepad = false;

// Two capital letters, the only shape fb-server's COUNTRY accepts.
static bool IsCountryCode(const std::string& c) {
    return c.size() == 2 && c[0] >= 'A' && c[0] <= 'Z' && c[1] >= 'A' && c[1] <= 'Z';
}

void GameSettings::InitPrefPath() {
    if (!prefPath)
        prefPath = SDL_GetPrefPath("", kBrandPrefDir);
}

GameSettings::~GameSettings() {
    iniparser_freedict(optDict);
}

void GameSettings::Dispose() {
    SaveSettings();
    // Same fix as HighscoreManager::Dispose(): the explicit destructor call ran
    // the cleanup but left the allocation behind.
    ptrInstance = nullptr;
    delete this;
}

int WriteToIni(dictionary *ini, const char *key, const char *value){
    int a = iniparser_set(ini, key, value);
    if (a != 0) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not write %s %s to ini file!", key, value == NULL ? " header" : "");
    }
    return a;
}

// Accumulates failure rather than overwriting: each call previously assigned its
// own result to `a`, so only the *last* write's status survived and a failure
// partway through was erased by any later success (audit finding BUG-031).
#define EvalIniResult(a,ini,k,v) \
    do { int evalIniRv_ = WriteToIni(ini, k, v); if (evalIniRv_ < 0) (a) = evalIniRv_; } while (0)

bool EnsureDirectoryExists(const char* path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            return true; // Directory already exists
        } else {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Path exists but is not a directory: %s", path);
            return false;
        }
    }

    // Directory doesn't exist, try to create it
#ifdef _WIN32
    if (mkdir(path) != 0) {
#else
    if (mkdir(path, 0755) != 0) {
#endif
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to create directory %s: %s", path, strerror(errno));
        return false;
    }

    SDL_Log("Created configuration directory: %s", path);
    return true;
}

void GameSettings::CreateDefaultSettings()
{
    InitPrefPath();
    // Ensure configuration directory exists
    if (!EnsureDirectoryExists(prefPath)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot create configuration directory. Settings will not be saved.");
        return;
    }

    FILE *setFile;
    char setPath[256];
    int rval = 0;
    snprintf(setPath, sizeof(setPath), "%ssettings.ini", prefPath);

    if((setFile = fopen(setPath, "w")) == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not create default settings file at %s: %s", setPath, strerror(errno));
        return;
    }
    fclose(setFile);

    dictionary *dict;
    dict = iniparser_load(setPath);

    while (rval == 0)
    {
        EvalIniResult(rval, dict, "GFX", NULL);
        EvalIniResult(rval, dict, "GFX:Quality", "1");
        EvalIniResult(rval, dict, "GFX:LinearScaling", "false");
        EvalIniResult(rval, dict, "GFX:Fullscreen", "false");
        EvalIniResult(rval, dict, "GFX:WindowWidth", "640");
        EvalIniResult(rval, dict, "GFX:WindowHeight", "480");
        EvalIniResult(rval, dict, "GFX:ColorblindBubbles", "false");
        EvalIniResult(rval, dict, "GFX:ModernBubbles", "true");
        EvalIniResult(rval, dict, "GFX:ShowFPS", "false");

        EvalIniResult(rval, dict, "Stats", NULL);
        EvalIniResult(rval, dict, "Stats:WorldHighscores", "true");

        EvalIniResult(rval, dict, "Menu", NULL);
        EvalIniResult(rval, dict, "Menu:Theme", "5"); // MENU_THEME_MODERN
        EvalIniResult(rval, dict, "Menu:ModernSwitched", "true");

        EvalIniResult(rval, dict, "Sound", NULL);
        EvalIniResult(rval, dict, "Sound:EnableMusic", "true");
        EvalIniResult(rval, dict, "Sound:EnableSFX", "true");
        EvalIniResult(rval, dict, "Sound:ClassicAF", "false");

        EvalIniResult(rval, dict, "Replay", NULL);
        EvalIniResult(rval, dict, "Replay:KeepCount", "5");

        EvalIniResult(rval, dict, "Keys", NULL);
        char defaultSpeedBuf[16];
        snprintf(defaultSpeedBuf, sizeof(defaultSpeedBuf), "%.2f", DEFAULT_SPEED_MULTIPLIER);
        EvalIniResult(rval, dict, "Keys:SpeedMultiplier", defaultSpeedBuf);
        // This file is written first and then read straight back, so the value
        // written here -- not the getter's fallback in ReadSettings() -- is what
        // actually takes effect on a first run. Both go through
        // DefaultMouseEnabled() so they cannot disagree.
        EvalIniResult(rval, dict, "Keys:MouseEnabled",
                      DefaultMouseEnabled() ? "true" : "false");
        EvalIniResult(rval, dict, "Keys:Nickname", "");
        EvalIniResult(rval, dict, "Keys:P1Left", "80");      // SDL_SCANCODE_LEFT
        EvalIniResult(rval, dict, "Keys:P1Right", "79");     // SDL_SCANCODE_RIGHT
        EvalIniResult(rval, dict, "Keys:P1Fire", "82");      // SDL_SCANCODE_UP
        EvalIniResult(rval, dict, "Keys:P1Center", "81");    // SDL_SCANCODE_DOWN
        EvalIniResult(rval, dict, "Keys:P1FireNext", "229"); // SDL_SCANCODE_RSHIFT
        EvalIniResult(rval, dict, "Keys:P2Left", "27");      // SDL_SCANCODE_X
        EvalIniResult(rval, dict, "Keys:P2Right", "25");     // SDL_SCANCODE_V
        EvalIniResult(rval, dict, "Keys:P2Fire", "6");       // SDL_SCANCODE_C
        EvalIniResult(rval, dict, "Keys:P2Center", "7");     // SDL_SCANCODE_D

        // Leave the loop. Only promote to the "done" sentinel when nothing
        // failed — EvalIniResult now leaves rval negative if any write did, and
        // that has to survive to the check below, which was previously
        // unreachable because this line ran unconditionally (BUG-031).
        if (rval >= 0) rval = 1;
    }

    if (rval < 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Failed to populate default settings");
        iniparser_freedict(dict);
        return;
    }

    if((setFile = fopen(setPath, "w+")) == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not write default settings file at %s: %s", setPath, strerror(errno));
        iniparser_freedict(dict);
        return;
    }
    iniparser_dump_ini(dict, setFile);
    fclose(setFile);
    iniparser_freedict(dict);

    SDL_Log("Created default settings file at %s", setPath);
}

bool GameSettings::DefaultMouseEnabled()
{
#if defined(__WASM_PORT__) || defined(__IOS_PORT__)
    // iOS is touch-only. The browser build has defaulted this on since it
    // shipped -- it runs on phones as often as on desktops.
    return true;
#elif defined(__ANDROID__)
    // One APK covers Android TV and Android phones/tablets, and the correct
    // default is opposite between them: a TV box has a remote and no
    // touchscreen, a phone has a touchscreen and no keyboard. Ask the device
    // instead of guessing. SDL registers Android touch devices during video
    // init (Android_InitTouch -> the Java initTouch()), which runs before
    // settings are read, so the answer is already available here.
    return DeviceHasTouchscreen();
#else
    // Desktop (Linux/macOS/Windows): every desktop machine has a mouse, and
    // mouse aim+fire is a strictly additive input path -- keyboard and
    // controller aiming keep working exactly the same whether this is on or
    // off. Only the *default* changes here; a stored preference still wins.
    return true;
#endif
}

void GameSettings::ResetToDefaults()
{
    // Rewrite the file, then read it back rather than assigning defaults to the
    // members directly. Going through the file is what guarantees a reset the
    // player can see: a purely in-memory reset would be undone by the next
    // SaveKeys() writing the stale values back out.
    CreateDefaultSettings();
    ReadSettings();

    SDL_Log("Settings reset to defaults");
}

void GameSettings::ReadSettings()
{
    InitPrefPath();
    char setPath[256];
    snprintf(setPath, sizeof(setPath), "%ssettings.ini", prefPath);

    // Reloading has to release what is already loaded: the assignment below
    // overwrites optDict without looking at it, so a second call would simply
    // drop the first dictionary and everything it strdup'd. ResetToDefaults()
    // used to free by hand ahead of its own ReadSettings() call for exactly
    // this reason; owning it here makes the function safe to call twice
    // instead of leaving that a caller's responsibility to remember.
    if (optDict) {
        iniparser_freedict(optDict);
        optDict = nullptr;
    }

    optDict = iniparser_load(setPath);

    // A missing or malformed settings file is repairable: write defaults and
    // reload. An unwritable preferences directory is not, and this used to
    // retry forever -- before any window exists, so the game simply appears to
    // hang instead of reporting a settings problem. Bound the attempts, then
    // carry on with an empty in-memory dictionary: every getter below supplies
    // its own default, so the game starts with default settings rather than not
    // at all.
    constexpr int kMaxSettingsRepairAttempts = 3;
    for (int attempt = 0; optDict == NULL && attempt < kMaxSettingsRepairAttempts; attempt++)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Settings file failed to load (or doesn't exist). Creating default fallback (attempt %d of %d)...",
                    attempt + 1, kMaxSettingsRepairAttempts);
        CreateDefaultSettings();
        optDict = iniparser_load(setPath);
    }
    const bool setFileLoaded = optDict != NULL;
    if (optDict == NULL)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Could not read or create '%s' after %d attempts. Starting with default settings; "
                     "changes will not be saved.", setPath, kMaxSettingsRepairAttempts);
        optDict = dictionary_new(0);
    }

    gfxQuality = iniparser_getint(optDict, "GFX:Quality", 1);
    // 5 == MENU_THEME_MODERN, the default for a fresh install (see
    // CreateDefaultSettings above) and also what a missing or invalid value
    // falls back to -- a file from a future build carrying a theme id past
    // MENU_THEME_COUNT indexes MenuStyleFor() out of bounds otherwise.
    menuThemeId = iniparser_getint(optDict, "Menu:Theme", kMenuThemeDefault);
    if (menuThemeId < 0 || menuThemeId >= kMenuThemeCount) menuThemeId = kMenuThemeDefault;
    // Every player is moved to Modern once, whatever style they had (user
    // decision); Menu:ModernSwitched records that it happened, so a style
    // picked afterwards is kept. Skipped when the file could not be read,
    // since nothing would be saved.
    if (setFileLoaded && !iniparser_getboolean(optDict, "Menu:ModernSwitched", false)) {
        menuThemeId = kMenuThemeDefault;
        iniparser_set(optDict, "Menu", NULL);
        iniparser_set(optDict, "Menu:Theme", std::to_string(kMenuThemeDefault).c_str());
        iniparser_set(optDict, "Menu:ModernSwitched", "true");
        SaveSettings();
    }
    linearScaling = iniparser_getboolean(optDict, "GFX:LinearScaling", false);
    useFullscreen = iniparser_getboolean(optDict, "GFX:Fullscreen", false);
    windowWidth = iniparser_getint(optDict, "GFX:WindowWidth", 640);
    windowHeight = iniparser_getint(optDict, "GFX:WindowHeight", 480);
    colorblindBubbles = iniparser_getboolean(optDict, "GFX:ColorblindBubbles", false);
    modernBubbleSet = iniparser_getboolean(optDict, "GFX:ModernBubbles", true);
    showFps = iniparser_getboolean(optDict, "GFX:ShowFPS", false);
    worldHighscores = iniparser_getboolean(optDict, "Stats:WorldHighscores", true);
    spAimGuide = iniparser_getboolean(optDict, "Game:SPAimGuide", false);
    // Both inputs until the player picks: one list, each entry badged.
    scoreTrackMask = iniparser_getint(optDict, "Stats:ScoreTracks", 3);
    if (scoreTrackMask < 1 || scoreTrackMask > 3) scoreTrackMask = 3;
    lastCountryCode = iniparser_getstring(optDict, "Stats:Country", "");
    if (!IsCountryCode(lastCountryCode)) lastCountryCode.clear();
    if (gfxQuality > 3 || gfxQuality < 1) gfxQuality = 3;
    if (windowWidth < 640 || windowWidth > 9999) windowWidth = 640;
    if (windowHeight < 480 || windowHeight > 9999) windowHeight = 480;

    playMusic = iniparser_getboolean(optDict, "Sound:EnableMusic", true);
    playSfx = iniparser_getboolean(optDict, "Sound:EnableSFX", true);
    musicVol = std::clamp(iniparser_getint(optDict, "Sound:MusicVolume", 10), 1, 10);
    sfxVol = std::clamp(iniparser_getint(optDict, "Sound:SFXVolume", 10), 1, 10);
    classicSound = iniparser_getboolean(optDict, "Sound:ClassicAF", false);

    speedMultiplier = (float)iniparser_getdouble(
        optDict, "Keys:SpeedMultiplier", DEFAULT_SPEED_MULTIPLIER);
    // NaN compares false against both bounds, so an ini value of "nan" passed
    // straight through these ordered clamps and propagated into deltaScale and
    // from there into every per-frame movement, where all comparisons against
    // it also fail (audit finding BUG-030). Test for NaN explicitly — the
    // self-comparison is the standard form and does not rely on <cmath>.
    if (!(speedMultiplier == speedMultiplier)) speedMultiplier = DEFAULT_SPEED_MULTIPLIER;
    if (speedMultiplier < 1.0f) speedMultiplier = 1.0f;
    if (speedMultiplier > 5.0f) speedMultiplier = 5.0f;

#ifndef __WASM_PORT__
    const char* nick = iniparser_getstring(optDict, "Keys:Nickname", "");
    if (nick) snprintf(savedNickname, sizeof(savedNickname), "%s", nick);
#endif

    mouseEnabled = iniparser_getboolean(optDict, "Keys:MouseEnabled",
                                        DefaultMouseEnabled());

    // Replay library keep count. Parsed by hand rather than through
    // iniparser_getint: that helper's strtol returns 0 for a non-numeric value,
    // and 0 is a meaningful setting ("do not record"), so a typo would silently
    // switch recording off instead of falling back. Anything that is not a
    // plain in-range [0, kReplayKeepCountMax] integer becomes the default 5.
    replayKeepCountValue = 5;
    const char *replayKeepStr = iniparser_getstring(optDict, "Replay:KeepCount", nullptr);
    if (replayKeepStr != nullptr) {
        char *end = nullptr;
        errno = 0;
        const long parsed = std::strtol(replayKeepStr, &end, 10);
        if (end != replayKeepStr && *end == '\0' && errno == 0 &&
            parsed >= 0 && parsed <= kReplayKeepCountMax) {
            replayKeepCountValue = static_cast<int>(parsed);
        }
    }

    hostChainReactions = iniparser_getboolean(optDict, "Host:ChainReactions", true);
    hostSinglePlayerTargetting =
        iniparser_getboolean(optDict, "Host:SinglePlayerTargetting", true);
    hostVictoriesLimitIndex = iniparser_getint(optDict, "Host:VictoriesLimitIndex", 5);
    if (hostVictoriesLimitIndex < 0 || hostVictoriesLimitIndex > 17) hostVictoriesLimitIndex = 5;
    // Host:GameMode when this device has saved one; otherwise fall back to the
    // older Host:ClearMode boolean, so a settings file written before Race and
    // Timed existed still comes back on the mode it was left on. Range-checked
    // rather than trusted: an ini file is user-editable.
    hostGameMode = iniparser_getint(optDict, "Host:GameMode",
                                    iniparser_getboolean(optDict, "Host:ClearMode", false) ? 1 : 0);
    if (hostGameMode < 0 || hostGameMode > 3) hostGameMode = 0;
    hostRaceTargetIndex = iniparser_getint(optDict, "Host:RaceTargetIndex", 5);
    if (hostRaceTargetIndex < 0 || hostRaceTargetIndex > 9) hostRaceTargetIndex = 5;
    hostTimedSecondsIndex = iniparser_getint(optDict, "Host:TimedSecondsIndex", 1);
    if (hostTimedSecondsIndex < 0 || hostTimedSecondsIndex > 7) hostTimedSecondsIndex = 1;
    hostAttackMode = iniparser_getint(optDict, "Host:AttackMode", 0);
    if (hostAttackMode < 0 || hostAttackMode > 2) hostAttackMode = 0;
    // Host:TeamMode is no longer read: teams became a per-player setting
    // available in every game mode rather than a whole-room one, so there is
    // nothing left for that key to gate. An old ini file may still carry it;
    // it is simply ignored rather than migrated, since the per-player teams
    // it used to imply were never persisted here to migrate it onto.
    hostTeamCount = iniparser_getint(optDict, "Host:TeamCount", 5);
    if (hostTeamCount < 2 || hostTeamCount > 5) hostTeamCount = 5;
    hostBotSkill = iniparser_getint(optDict, "Host:BotSkill", 1);
    if (hostBotSkill < 0 || hostBotSkill > 2) hostBotSkill = 1;
    hostRoomSizeChoice = iniparser_getint(optDict, "Host:RoomSizeChoice", 2);
    if (hostRoomSizeChoice < 0 || hostRoomSizeChoice > 2) hostRoomSizeChoice = 2;

    LoadBlockedPlayers();

    LoadDefaultKeys();
}

// Same fixed-numbered-slot shape the P1-P5 key bindings use.
void GameSettings::LoadBlockedPlayers()
{
    blockedPlayers.clear();

    int count = iniparser_getint(optDict, "Blocked:NickCount", 0);
    if (count < 0) count = 0;
    if (count > kMaxBlockedPlayers) count = kMaxBlockedPlayers;

    for (int i = 0; i < count; i++) {
        char key[64];
        snprintf(key, sizeof(key), "Blocked:Nick%d", i);
        const char* nick = iniparser_getstring(optDict, key, "");
        if (!nick || !*nick) continue;
        blockedPlayers.push_back(nick);
    }
}

void GameSettings::SaveBlockedPlayers()
{
    // Section header has to exist or iniparser_dump_ini drops every key under it.
    iniparser_set(optDict, "Blocked", NULL);

    const int count = (int)blockedPlayers.size();
    iniparser_set(optDict, "Blocked:NickCount", std::to_string(count).c_str());

    for (int i = 0; i < kMaxBlockedPlayers; i++) {
        char key[64];
        snprintf(key, sizeof(key), "Blocked:Nick%d", i);
        iniparser_set(optDict, key, i < count ? blockedPlayers[i].c_str() : "");
    }
}

bool GameSettings::NicksEqual(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        unsigned char ca = (unsigned char)a[i], cb = (unsigned char)b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return true;
}

// Deliberately ASCII-only rather than tolower() from <cctype>: that one is
// locale-dependent, so the same nick could compare equal on one player's
// machine and not another's. Nicks here are whatever bytes the server passed
// through, and a block that works differently by locale is worse than one that
// only folds A-Z.
std::string GameSettings::NormalizeNick(const std::string& nick)
{
    size_t b = 0, e = nick.size();
    while (b < e && (nick[b] == ' ' || nick[b] == '\t')) b++;
    while (e > b && (nick[e - 1] == ' ' || nick[e - 1] == '\t')) e--;
    std::string out = nick.substr(b, e - b);
    if (out.size() > kMaxNickLength) out.resize(kMaxNickLength);
    return out;
}

bool GameSettings::IsPlayerBlocked(const std::string& nick) const
{
    for (const std::string& blocked : blockedPlayers) {
        if (NicksEqual(blocked, nick)) return true;
    }
    return false;
}

bool GameSettings::ToggleBlockedPlayer(const std::string& nick)
{
    // Normalize once, here, so every caller gets the same answer and the
    // stored form is one the server could actually report back.
    const std::string key = NormalizeNick(nick);

    for (size_t i = 0; i < blockedPlayers.size(); i++) {
        if (NicksEqual(blockedPlayers[i], key)) {
            blockedPlayers.erase(blockedPlayers.begin() + (long)i);
            return false;
        }
    }

    if (key.empty()) return false;
    if ((int)blockedPlayers.size() >= kMaxBlockedPlayers) return false;

    // Stored as typed (after trimming) rather than folded to lower case, so
    // /blocked shows the player back the name they actually saw in chat.
    // Matching is case-insensitive regardless.
    blockedPlayers.push_back(key);
    return true;
}

// Key bindings were cast straight from the ini integer to SDL_Scancode with no
// validation, so a stored 99999 reached PlayerKeys and IsKeyPressed then indexed
// SDL's 512-entry keyboard array far out of bounds (audit finding BUG-028). Two
// ranges are legitimate: a real scancode, or one of the virtual controller
// scancodes IsVirtualScancode recognises. Anything else falls back to the
// binding's own default.
static SDL_Scancode LoadScancode(dictionary* dict, const char* key, SDL_Scancode fallback)
{
    const int raw = iniparser_getint(dict, key, (int)fallback);
    const bool realKey    = raw > 0 && raw < SDL_SCANCODE_COUNT;
    const bool virtualKey = raw >= CTRL_SC_BASE && raw < CTRL_SC_BASE + CTRL_SC_COUNT;
    if (!realKey && !virtualKey) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Ignoring out-of-range key binding %s=%d; using default %d",
                    key, raw, (int)fallback);
        return fallback;
    }
    return static_cast<SDL_Scancode>(raw);
}

void GameSettings::LoadDefaultKeys()
{
    player1Keys.left = LoadScancode(optDict, "Keys:P1Left", SDL_SCANCODE_LEFT);
    player1Keys.right = LoadScancode(optDict, "Keys:P1Right", SDL_SCANCODE_RIGHT);
    player1Keys.fire = LoadScancode(optDict, "Keys:P1Fire", SDL_SCANCODE_UP);
    player1Keys.center = LoadScancode(optDict, "Keys:P1Center", SDL_SCANCODE_DOWN);
    player1Keys.fireNext = LoadScancode(optDict, "Keys:P1FireNext", SDL_SCANCODE_RSHIFT);

    player2Keys.left = LoadScancode(optDict, "Keys:P2Left", SDL_SCANCODE_X);
    player2Keys.right = LoadScancode(optDict, "Keys:P2Right", SDL_SCANCODE_V);
    player2Keys.fire = LoadScancode(optDict, "Keys:P2Fire", SDL_SCANCODE_C);
    player2Keys.center = LoadScancode(optDict, "Keys:P2Center", SDL_SCANCODE_D);
    player2Keys.fireNext = LoadScancode(optDict, "Keys:P2FireNext", SDL_SCANCODE_B);

    // P3: WASD
    player3Keys.left = LoadScancode(optDict, "Keys:P3Left", SDL_SCANCODE_A);
    player3Keys.right = LoadScancode(optDict, "Keys:P3Right", SDL_SCANCODE_D);
    player3Keys.fire = LoadScancode(optDict, "Keys:P3Fire", SDL_SCANCODE_W);
    player3Keys.center = LoadScancode(optDict, "Keys:P3Center", SDL_SCANCODE_S);
    player3Keys.fireNext = LoadScancode(optDict, "Keys:P3FireNext", SDL_SCANCODE_Q);

    // P4: IJKL
    player4Keys.left = LoadScancode(optDict, "Keys:P4Left", SDL_SCANCODE_J);
    player4Keys.right = LoadScancode(optDict, "Keys:P4Right", SDL_SCANCODE_L);
    player4Keys.fire = LoadScancode(optDict, "Keys:P4Fire", SDL_SCANCODE_I);
    player4Keys.center = LoadScancode(optDict, "Keys:P4Center", SDL_SCANCODE_K);
    player4Keys.fireNext = LoadScancode(optDict, "Keys:P4FireNext", SDL_SCANCODE_U);

    // P5: Numpad 4/6/8/5
    player5Keys.left = LoadScancode(optDict, "Keys:P5Left", SDL_SCANCODE_KP_4);
    player5Keys.right = LoadScancode(optDict, "Keys:P5Right", SDL_SCANCODE_KP_6);
    player5Keys.fire = LoadScancode(optDict, "Keys:P5Fire", SDL_SCANCODE_KP_8);
    player5Keys.center = LoadScancode(optDict, "Keys:P5Center", SDL_SCANCODE_KP_5);
    player5Keys.fireNext = LoadScancode(optDict, "Keys:P5FireNext", SDL_SCANCODE_KP_7);
}

void GameSettings::SaveKeys()
{
    // Ensure the [Keys] section header exists in the dict before writing any keys.
    // iniparser_dump_ini only outputs keys under sections that have a header entry.
    iniparser_set(optDict, "Keys", NULL);

    char speedBuf[16];
    snprintf(speedBuf, sizeof(speedBuf), "%.2f", speedMultiplier);
    iniparser_set(optDict, "Keys:SpeedMultiplier", speedBuf);
    iniparser_set(optDict, "Keys:MouseEnabled", mouseEnabled ? "true" : "false");

#ifndef __WASM_PORT__
    iniparser_set(optDict, "Keys:Nickname", savedNickname);
#endif

    iniparser_set(optDict, "Keys:P1Left", std::to_string(player1Keys.left).c_str());
    iniparser_set(optDict, "Keys:P1Right", std::to_string(player1Keys.right).c_str());
    iniparser_set(optDict, "Keys:P1Fire", std::to_string(player1Keys.fire).c_str());
    iniparser_set(optDict, "Keys:P1Center", std::to_string(player1Keys.center).c_str());
    iniparser_set(optDict, "Keys:P1FireNext", std::to_string(player1Keys.fireNext).c_str());

    iniparser_set(optDict, "Keys:P2Left", std::to_string(player2Keys.left).c_str());
    iniparser_set(optDict, "Keys:P2Right", std::to_string(player2Keys.right).c_str());
    iniparser_set(optDict, "Keys:P2Fire", std::to_string(player2Keys.fire).c_str());
    iniparser_set(optDict, "Keys:P2Center", std::to_string(player2Keys.center).c_str());
    iniparser_set(optDict, "Keys:P2FireNext", std::to_string(player2Keys.fireNext).c_str());

    iniparser_set(optDict, "Keys:P3Left", std::to_string(player3Keys.left).c_str());
    iniparser_set(optDict, "Keys:P3Right", std::to_string(player3Keys.right).c_str());
    iniparser_set(optDict, "Keys:P3Fire", std::to_string(player3Keys.fire).c_str());
    iniparser_set(optDict, "Keys:P3Center", std::to_string(player3Keys.center).c_str());
    iniparser_set(optDict, "Keys:P3FireNext", std::to_string(player3Keys.fireNext).c_str());

    iniparser_set(optDict, "Keys:P4Left", std::to_string(player4Keys.left).c_str());
    iniparser_set(optDict, "Keys:P4Right", std::to_string(player4Keys.right).c_str());
    iniparser_set(optDict, "Keys:P4Fire", std::to_string(player4Keys.fire).c_str());
    iniparser_set(optDict, "Keys:P4Center", std::to_string(player4Keys.center).c_str());
    iniparser_set(optDict, "Keys:P4FireNext", std::to_string(player4Keys.fireNext).c_str());

    iniparser_set(optDict, "Keys:P5Left", std::to_string(player5Keys.left).c_str());
    iniparser_set(optDict, "Keys:P5Right", std::to_string(player5Keys.right).c_str());
    iniparser_set(optDict, "Keys:P5Fire", std::to_string(player5Keys.fire).c_str());
    iniparser_set(optDict, "Keys:P5Center", std::to_string(player5Keys.center).c_str());
    iniparser_set(optDict, "Keys:P5FireNext", std::to_string(player5Keys.fireNext).c_str());

    SaveBlockedPlayers();

    SaveSettings();
}

void GameSettings::SaveSettings()
{
    // Nothing was loaded, so there is nothing to save -- and writing anyway
    // would replace the player's real settings.ini with an empty one. A test
    // that drives the menus without ReadSettings() did exactly that.
    if (!optDict) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "SaveSettings: settings were never loaded; not saving");
        return;
    }
    InitPrefPath();
    FILE *setFile;
    char setPath[256];
    char tempPath[256];
    snprintf(setPath, sizeof(setPath), "%ssettings.ini", prefPath);
    // Settings are now rewritten on every toggle, so the old truncate-in-place
    // save exposed the real file to a crash far more often. Build the new file
    // beside it and swap it in once it is complete.
    snprintf(tempPath, sizeof(tempPath), "%ssettings.ini.tmp", prefPath);

    if((setFile = fopen(tempPath, "w+")) == NULL)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not save settings to %s: %s", tempPath, strerror(errno));
        return;
    }
    iniparser_dump_ini(optDict, setFile);
    fclose(setFile);
    if (!ReplaceFileAtomically(tempPath, setPath)) return;
    RequestPersistentStorageFlush();
    SDL_Log("Settings saved to %s", setPath);
}

void GameSettings::SetReplayKeepCount(int count)
{
    // Clamp rather than reject, matching the other numeric settings: a caller
    // that overshoots gets the nearest legal value and the stored file can
    // never carry something ReadSettings() would then have to repair.
    if (count < 0) count = 0;
    if (count > kReplayKeepCountMax) count = kReplayKeepCountMax;
    replayKeepCountValue = count;

    // Section header has to exist or iniparser_dump_ini drops every key under it.
    iniparser_set(optDict, "Replay", NULL);
    iniparser_set(optDict, "Replay:KeepCount", std::to_string(count).c_str());
    SaveSettings();
}

void GameSettings::setLastCountry(const std::string& code) {
    if (!IsCountryCode(code) || code == lastCountryCode) return;
    lastCountryCode = code;
    iniparser_set(optDict, "Stats", NULL);
    iniparser_set(optDict, "Stats:Country", code.c_str());
    SaveSettings();
}

void GameSettings::setScoreTracks(int mask) {
    if (mask < 1 || mask > 3) return;
    scoreTrackMask = mask;
    iniparser_set(optDict, "Stats", NULL);
    iniparser_set(optDict, "Stats:ScoreTracks", std::to_string(mask).c_str());
    SaveSettings();
}

void GameSettings::setSoundEnabled(bool on) {
    playMusic = on;
    playSfx = on;
    iniparser_set(optDict, "Sound", NULL);
    iniparser_set(optDict, "Sound:EnableMusic", on ? "true" : "false");
    iniparser_set(optDict, "Sound:EnableSFX", on ? "true" : "false");
    SaveSettings();
}

void GameSettings::setMusicEnabled(bool on) {
    playMusic = on;
    iniparser_set(optDict, "Sound", NULL);
    iniparser_set(optDict, "Sound:EnableMusic", on ? "true" : "false");
    SaveSettings();
}

void GameSettings::setMusicVolume(int v) {
    musicVol = std::clamp(v, 1, 10);
    iniparser_set(optDict, "Sound", NULL);
    iniparser_set(optDict, "Sound:MusicVolume", std::to_string(musicVol).c_str());
    SaveSettings();
}

void GameSettings::setSfxVolume(int v) {
    sfxVol = std::clamp(v, 1, 10);
    iniparser_set(optDict, "Sound", NULL);
    iniparser_set(optDict, "Sound:SFXVolume", std::to_string(sfxVol).c_str());
    SaveSettings();
}

void GameSettings::setColorBlind(bool on) {
    SetValue("GFX:ColorblindBubbles", on ? "true" : "false");
}

void GameSettings::setSfxEnabled(bool on) {
    playSfx = on;
    iniparser_set(optDict, "Sound", NULL);
    iniparser_set(optDict, "Sound:EnableSFX", on ? "true" : "false");
    SaveSettings();
}

void GameSettings::SaveHostSettings(bool chainReactions, bool singlePlayerTargetting,
                                    int victoriesLimitIndex, int gameMode,
                                    int raceTargetIndex, int timedSecondsIndex, int attackMode,
                                    int teamCount, int botSkill,
                                    int roomSizeChoice)
{
    hostChainReactions = chainReactions;
    hostSinglePlayerTargetting = singlePlayerTargetting;
    hostVictoriesLimitIndex = victoriesLimitIndex;
    hostGameMode = gameMode;
    hostRaceTargetIndex = raceTargetIndex;
    hostTimedSecondsIndex = timedSecondsIndex;
    hostAttackMode = attackMode;
    hostTeamCount = teamCount;
    hostBotSkill = botSkill;
    hostRoomSizeChoice = roomSizeChoice;

    // Section header has to exist or iniparser_dump_ini drops every key under it.
    iniparser_set(optDict, "Host", NULL);
    iniparser_set(optDict, "Host:ChainReactions", chainReactions ? "true" : "false");
    iniparser_set(optDict, "Host:SinglePlayerTargetting",
                  singlePlayerTargetting ? "true" : "false");
    iniparser_set(optDict, "Host:VictoriesLimitIndex",
                  std::to_string(victoriesLimitIndex).c_str());
    iniparser_set(optDict, "Host:GameMode", std::to_string(gameMode).c_str());
    iniparser_set(optDict, "Host:RaceTargetIndex", std::to_string(raceTargetIndex).c_str());
    iniparser_set(optDict, "Host:TimedSecondsIndex", std::to_string(timedSecondsIndex).c_str());
    // Still written, and still only ever true for Clear: a build without Race
    // and Timed reads this key rather than Host:GameMode, and would otherwise
    // reset a returning player's room to Classic every time they downgrade.
    iniparser_set(optDict, "Host:ClearMode", gameMode == 1 ? "true" : "false");
    iniparser_set(optDict, "Host:AttackMode", std::to_string(attackMode).c_str());
    iniparser_set(optDict, "Host:TeamCount", std::to_string(teamCount).c_str());
    iniparser_set(optDict, "Host:BotSkill", std::to_string(botSkill).c_str());
    iniparser_set(optDict, "Host:RoomSizeChoice", std::to_string(roomSizeChoice).c_str());
    SaveSettings();
}

void GameSettings::SetValue(const char* option, const char* value)
{
    //update runtime options
    if (strcmp(option, "GFX:Quality") == 0) {
        // 1 is full effects, 3 the fewest. ENTER (and RIGHT) go 1 -> 3 -> 2
        // -> 1 as they always have; value "-1" (LEFT) goes the other way.
        if (value && strcmp(value, "-1") == 0) gfxQuality = gfxQuality % 3 + 1;
        else if (gfxQuality == 1) gfxQuality = 3;
        else gfxQuality--;

        // gfxQuality needs a hot reload
        iniparser_set(optDict, option, std::to_string(gfxQuality).c_str());
        SaveSettings();
        return;
    }
    else if (strcmp(option, "Menu:Theme") == 0) {
        // Forward through the themes, wrapping back to Classic, or back one
        // when value is "-1" (LEFT on the MENU STYLE row).
        const int step = (value && strcmp(value, "-1") == 0) ? kMenuThemeCount - 1 : 1;
        menuThemeId = (menuThemeId + step) % kMenuThemeCount;
        // Section header has to exist or iniparser_dump_ini drops every key
        // under it (see SetReplayKeepCount/SaveHostSettings for the same
        // guard). CreateDefaultSettings() writes this on a fresh install, but
        // a settings.ini carried over from a build that predates the Menu
        // Style feature never has it -- for those players this SaveSettings()
        // call silently wrote the new theme into an in-memory dictionary
        // entry that iniparser_dump_ini() then dropped on the floor, so the
        // theme applied for the rest of the session but reverted to Slate on
        // every restart.
        iniparser_set(optDict, "Menu", NULL);
        iniparser_set(optDict, option, std::to_string(menuThemeId).c_str());
        SaveSettings();
        return;
    }
    else if (strcmp(option, "GFX:Fullscreen") == 0) {
        useFullscreen = !useFullscreen;
        iniparser_set(optDict, option, useFullscreen ? "true" : "false");
        SaveSettings();
        return;
    }
    else if (strcmp(option, "GFX:ShowFPS") == 0) {
        showFps = !showFps;
        iniparser_set(optDict, option, showFps ? "true" : "false");
        SaveSettings();
        return;
    }
    else if (strcmp(option, "GFX:ColorblindBubbles") == 0) {
        colorblindBubbles = (strcmp(value, "true") == 0);
        iniparser_set(optDict, option, value);
        SaveSettings();
        return;
    }
    else if (strcmp(option, "GFX:ModernBubbles") == 0) {
        // The 1-player menu's "Bubbles" row; a flip.
        modernBubbleSet = !modernBubbleSet;
        iniparser_set(optDict, option, modernBubbleSet ? "true" : "false");
        SaveSettings();
        return;
    }
    else if (strcmp(option, "Game:SPAimGuide") == 0) {
        // The 1-player menu's "Aim guide" toggle; a flip, like the one below.
        spAimGuide = !spAimGuide;
        iniparser_set(optDict, "Game", NULL);
        iniparser_set(optDict, option, spAimGuide ? "true" : "false");
        SaveSettings();
        return;
    }
    else if (strcmp(option, "Stats:WorldHighscores") == 0) {
        // The 1-player submenu's "World highscores" toggle (SPPanelRender /
        // press() in mainmenu.cpp). On by default; off stops worldscores.cpp
        // sending runs, and viewing the board then goes unsigned.
        worldHighscores = !worldHighscores;
        iniparser_set(optDict, "Stats", NULL);
        iniparser_set(optDict, option, worldHighscores ? "true" : "false");
        SaveSettings();
        return;
    }

    //update ini file set
    iniparser_set(optDict, option, value);
    SaveSettings();
}
