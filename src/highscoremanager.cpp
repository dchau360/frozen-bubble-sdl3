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

#include "highscoremanager.h"
#include "shaderstuff.h"
#include "frozenbubble.h"
#include "ttftext.h"
#include "platform.h"
#include "menutextinput.h"
#include "menulist.h"
#include "worldscores.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <string>
#include <utility>

struct HighscoreData {
    int level;
    float time;
    std::string name;
    int picId;
    int shots = 0;  // shots the run took; 0 = from before the game counted them
    std::string version;  // game version (e.g. "v2.4.173"); "" = unknown
    std::string os;       // OS version token (e.g. "macOS-27.0.1"); "" = unknown
    TTFText layoutText;
    bool newHighscore = false;

    std::string formatTime(){
        int min = time / 60;
        int sec = time - min*60;
        char time[8];
        snprintf(time, sizeof(time), "%d'%02d\"", min, sec);
        return std::string(time);
    }

    void RefreshTextStatus(SDL_Renderer *rend, TTF_Font * /*fnt*/){
        layoutText.LoadFont(ASSET("/gfx/DroidSans.ttf").c_str(), 16);
        layoutText.UpdateColor({255, 255, 255, 255},  {0, 0, 0, 255});
        layoutText.UpdateAlignment(TTF_HORIZONTAL_ALIGN_CENTER);
        if (newHighscore) layoutText.UpdateStyle(TTF_STYLE_BOLD);
        std::string data = (name.size() > 12 ? name.substr(0, 9) + "..." : name) + "\n" + (level > 100 ? "won!" : "level " + std::to_string(level)) + "\n" + formatTime();
        layoutText.UpdateText(rend, data.c_str(), 0);
    }
};

// Two independent top-10 tables, indexed by HighscoreManager::InputMethod:
// [0] keyboard/gamepad, [1] mouse/touch. Kept as two vectors rather than one
// vector with a method field on each entry so every existing index-based
// access (CreateLevelImages' layout math, the fixed on-screen slot grid in
// RenderScoreScreen) stays exactly the same per table -- only which vector
// they iterate changes.
std::vector<HighscoreData> levelsetScores[2];

// The score screen's two tab boxes, KEYBOARD/GAMEPAD and MOUSE/TOUCH -- one
// fixed layout shared by RenderScoreScreen (drawing) and HandleInput
// (hit-testing a click/tap), so the two can never drift out of sync with
// each other. Logical (640x480) canvas coordinates.
static SDL_Rect ScoreTrackTabRect(int track) {
    constexpr int w = 160, h = 26, gap = 10;
    constexpr int totalW = w * 2 + gap;
    constexpr int x0 = 640 / 2 - totalW / 2;
    constexpr int y = 8;
    return { x0 + track * (w + gap), y, w, h };
}

// The input tag on an entry when both tables are shown at once. Two colours,
// so the inputs tell apart at a glance; the label for anyone who can't. The
// web page (site/scores.md) uses the same labels and colours.
static const char* const kTrackBadgeLabel[2] = {"KB", "M/T"};
static const SDL_Color kTrackBadgeFill[2] = {{62, 92, 150, 255}, {38, 128, 112, 255}};

// A world-board player's country, as its ISO code: no flag survives at this
// size, and DroidSans has no flag glyphs anyway. The web page shows the flag.
static const SDL_Color kCountryChipFill = {52, 48, 66, 255};

// A record's shot count (see RenderScoreScreen).
static const SDL_Color kShotsChipFill = {150, 82, 40, 255};

// Draws a small labelled chip with its top-left at (x, y); returns its width.
static int DrawChip(SDL_Renderer* rend, TTFText& t, const char* label, const SDL_Color& c,
                    int x, int y) {
    t.UpdateStyle(10, TTF_STYLE_BOLD);
    t.UpdateColor({245, 245, 250, 255}, {0, 0, 0, 0});
    t.UpdateText(rend, label, 0);
    const int w = t.Coords()->w + 8, h = t.Coords()->h + 2;
    SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(rend, c.r, c.g, c.b, c.a);
    SDL_FRect chip{(float)x, (float)y, (float)w, (float)h};
    SDL_RenderFillRect(rend, &chip);
    t.UpdatePosition({x + 4, y + 1});
    SDL_FRect fr = ToFRect(*t.Coords());
    SDL_RenderTexture(rend, t.Texture(), nullptr, &fr);
    return w;
}

static int DrawTrackBadge(SDL_Renderer* rend, TTFText& t, int track, int x, int y) {
    return DrawChip(rend, t, kTrackBadgeLabel[track], kTrackBadgeFill[track], x, y);
}

namespace {

// MY SCORES' grid: one track's table, or both merged in the same order
// CheckAndAddScore keeps each in (higher level, then faster), top 10.
// mask is GameSettings::scoreTracks().
struct Shown { HighscoreData* entry; int track; };
std::vector<Shown> ShownLocal(int mask) {
    std::vector<Shown> scores;
    for (int track = 0; track < 2; track++)
        if ((mask >> track) & 1)
            for (HighscoreData& d : levelsetScores[track]) scores.push_back({&d, track});
    std::stable_sort(scores.begin(), scores.end(), [](const Shown& a, const Shown& b) {
        if (a.entry->level != b.entry->level) return a.entry->level > b.entry->level;
        return a.entry->time < b.entry->time;
    });
    if (scores.size() > 10) scores.resize(10);
    return scores;
}

// One column of the world view (0 all-time, 1 this week) from whichever
// inputs are on, through Merge even for one so every entry carries its input
// for the badge; the ten rows the screen has room for.
std::vector<WorldBoard::Entry> WorldColumn(bool points, int mask, int column) {
    const std::vector<WorldBoard::Entry> none;
    const WorldBoard& kb = worldscores::Board(worldscores::BoardIndex(points, 0));
    const WorldBoard& ms = worldscores::Board(worldscores::BoardIndex(points, 1));
    std::vector<WorldBoard::Entry> list = WorldBoard::Merge(
        (mask & 1) ? (column ? kb.week : kb.alltime) : none,
        (mask & 2) ? (column ? ms.week : ms.alltime) : none, points);
    if (list.size() > 10) list.resize(10);
    return list;
}

// Where MY SCORES' grid puts entry i: the thumbnail's frame. The tap target
// is the whole cell, frame and the text under it.
SDL_Rect LocalFrameRect(int i) {
    const int col = i % 5, row = i / 5;
    return {105 * col + 85 - 7, 80 + 160 * row - 7, 81, 100};
}
SDL_Rect LocalCellRect(int i) {
    const SDL_Rect f = LocalFrameRect(i);
    return {f.x - 12, f.y, 105, 160};
}
// A world-view row: column c, row i.
SDL_Rect WorldRowRect(int c, int i) {
    return {22 + c * 304 + 4, 101 + i * 22, 292 - 8, 22};
}
constexpr SDL_Rect kLocalDetailsBox = {40, 427, 560, 22};
constexpr SDL_Rect kWorldDetailsBox = {22, 339, 596, 54};
const char* const kTrackName[2] = {"keyboard/gamepad", "mouse/touch"};

std::string LevelPhrase(int level) {
    return level > 100 ? "cleared all 100 levels" : "level " + std::to_string(level);
}

}  // namespace

HighscoreManager *HighscoreManager::ptrInstance = NULL;

HighscoreManager *HighscoreManager::Instance(SDL_Renderer *rend)
{
    if(ptrInstance == NULL)
        ptrInstance = new HighscoreManager(rend);
    return ptrInstance;
}

void HighscoreManager::LoadLevelsetHighscores(const char *path, int track) {
    std::ifstream scoreSet(path);
    std::string curLine;

    if(scoreSet.is_open())
    {
        std::string curChar;
        while(std::getline(scoreSet, curLine))
        {

            int task = 0;
            if (!curLine.empty())
            {
                std::stringstream ss(curLine);
                HighscoreData hs;
                // stoi/stof throw on a non-numeric or out-of-range field. This
                // runs during construction, so an uncaught throw took the whole
                // client down before the window appeared -- over a corrupt file
                // in the user's own preferences directory. Drop the bad line and
                // keep the rest of the table instead. The entry is only appended
                // once every field has parsed, so a partial row is not stored.
                try
                {
                    // level,name,time,picId[,shots[,version[,os]]]: newer
                    // fields are appended at the end so older files still load
                    // and older readers stop at picId.
                    while(std::getline(ss, curChar, ','))
                    {
                        if (task == 0) hs.level = stoi(curChar);
                        else if (task == 1) hs.name = curChar;
                        else if (task == 2) hs.time = stof(curChar);
                        else if (task == 3) hs.picId = stoi(curChar);
                        else if (task == 4) hs.shots = std::max(0, stoi(curChar));
                        else if (task == 5) hs.version = curChar;
                        else if (task == 6) hs.os = curChar;
                        task++;
                    }
                    if (task >= 4) levelsetScores[track].push_back(std::move(hs));
                }
                catch (const std::logic_error &)
                {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Skipping malformed highscore entry in %s: '%s'", path, curLine.c_str());
                }
                task = 0;
            }
        }
    }
    else if (track == 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not load highscore levels (%s).", path);
    } else {
        // Not logged as an error: the mouse/touch table (highscores_mouse)
        // is a new file that will not exist yet on any device upgrading from
        // before this feature, and that is the expected, ordinary case for
        // it, not a fault.
        SDL_Log("No highscore levelset file at %s yet.", path);
    }
}

void HighscoreManager::LoadHighscoreLevels(const char *path) {
    std::ifstream lvlSet(path);
    std::string curLine;

    highscoreLevels.clear();
    if(lvlSet.is_open())
    {
        int idx = 0;
        std::string curChar;
        std::array<std::vector<int>, 10> level;
        std::vector<int> line;
        while(std::getline(lvlSet, curLine))
        {
            if (curLine.empty())
            {
                if (idx > 0) {
                    highscoreLevels[(int)highscoreLevels.size()] = level;
                    idx = 0;
                    level = {};
                }
            }
            else {
                std::stringstream ss(curLine);
                // As above: a non-numeric cell must not abort construction.
                try
                {
                    while(std::getline(ss, curChar, ' '))
                    {
                        if(curChar.empty()) continue;
                        else if(curChar == "-") line.push_back(-1);
                        else {
                            line.push_back(stoi(curChar));
                        }
                    }
                }
                catch (const std::logic_error &)
                {
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                                "Skipping malformed level row in %s: '%s'", path, curLine.c_str());
                    line.clear();
                }

                if (idx < 10) {
                    level[idx] = line;
                }
                line.clear();
                idx++;
            }
        }
        // Flush last level if file doesn't end with a blank line
        if (idx > 0) {
            highscoreLevels[(int)highscoreLevels.size()] = level;
        }
    }
    else {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not load highscore levels (%s).", path);
    }
}

// The MY SCORES / WORLD POINTS / WORLD LEVEL tabs, a row under the track
// tabs; and the world view's one button. Shared by drawing and hit-testing,
// like ScoreTrackTabRect.
constexpr int kScopeTabs = 4;
static SDL_Rect ScoreScopeTabRect(int tab) {
    constexpr int w = 122, h = 22, gap = 8;
    constexpr int x0 = 640 / 2 - (w * kScopeTabs + gap * (kScopeTabs - 1)) / 2;
    return { x0 + tab * (w + gap), 40, w, h };
}

// The world view's buttons, side by side, or the one centred when the build
// has no web page for the board.
static SDL_Rect WorldButtonRect(int button, bool both) {
    if (!both) return { 640 / 2 - 95, 400, 190, 26 };
    return { 640 / 2 - 200 + button * 210, 400, 190, 26 };
}

void HighscoreManager::AppendToLevels(std::array<std::vector<int>, 10> lvl, int id){
    highscoreLevels[id] = lvl;
    CreateLevelImages();
    SaveNewHighscores();
}

bool HighscoreManager::CheckAndAddScore(int level, float time, InputMethod method, int shots) {
    const int track = (int)method;
    std::vector<HighscoreData>& scores = levelsetScores[track];

    // Determine if this score qualifies for top 10 (higher level = better; same level, lower time = better)
    bool qualifies = ((int)scores.size() < 10);
    for (const auto& s : scores) {
        if (level > s.level || (level == s.level && time < s.time)) {
            qualifies = true;
            break;
        }
    }
    if (!qualifies) return false;

    HighscoreData newEntry;
    newEntry.level = level;
    newEntry.time = time;
    newEntry.picId = rand() % 5 + 1;
    newEntry.shots = shots;
    newEntry.version = APP_VERSION;
    newEntry.os = OsVersion();
    newEntry.newHighscore = true;
    newEntry.RefreshTextStatus(rend, highscoreFont);
    scores.push_back(std::move(newEntry));

    // Sort: higher level first, then faster time
    std::sort(scores.begin(), scores.end(), [](const HighscoreData& a, const HighscoreData& b) {
        if (a.level != b.level) return a.level > b.level;
        return a.time < b.time;
    });
    if (scores.size() > 10) scores.resize(10);

    pendingHighscoreTrack = track;
    // So the score screen opens showing the table that was just earned,
    // alongside whatever else the player had on.
    if (!ShowsTrack(track)) gameSettings->setScoreTracks(gameSettings->scoreTracks() | (1 << track));

    SaveNewHighscores();

    return true;
}

HighscoreManager::HighscoreManager(SDL_Renderer *renderer)
{
    rend = renderer;
    gameSettings = GameSettings::Instance();

    backgroundSfc = IMG_Load(ASSET("/gfx/back_one_player.png").c_str());

    // The level thumbnails use the same bubbles as the game, picked once
    // here: a bubbles or colour-blind change shows on them after a restart.
    for (int i = 1; i <= 8; i++)
    {
        char rel[96];
        const bool modern = gameSettings->modernBubbles();
        snprintf(rel, sizeof(rel), "/gfx/balls/%s%s-%d.%s", modern ? "modern/" : "",
                 gameSettings->colorBlind() ? "bubble-colourblind" : "bubble", i, modern ? "png" : "gif");
        useBubbles[i - 1] = IMG_Load(ASSET(rel).c_str());
        if (!useBubbles[i - 1] && modern) {
            snprintf(rel, sizeof(rel), "/gfx/balls/%s-%d.gif",
                     gameSettings->colorBlind() ? "bubble-colourblind" : "bubble", i);
            useBubbles[i - 1] = IMG_Load(ASSET(rel).c_str());
        }
    }

    highscoresBG = IMG_LoadTexture(rend, ASSET("/gfx/back_hiscores.png").c_str());
    highscoreFrame = IMG_LoadTexture(rend, ASSET("/gfx/hiscore_frame.png").c_str());
    headerLevelset = IMG_LoadTexture(rend, ASSET("/gfx/hiscore-levelset.png").c_str());
    headerMptrain = IMG_LoadTexture(rend, ASSET("/gfx/hiscore-mptraining.png").c_str());

    highscoreFont = TTF_OpenFont(ASSET("/gfx/DroidSans.ttf").c_str(), 18);

    voidPanelBG = IMG_LoadTexture(rend, ASSET("/gfx/menu/void_panel.png").c_str());

    panelText.LoadFont(ASSET("/gfx/DroidSans.ttf").c_str(), 15);
    nameInput.LoadFont(ASSET("/gfx/DroidSans.ttf").c_str(), 15);
    trackLabelText.LoadFont(ASSET("/gfx/DroidSans.ttf").c_str(), 15);
    panelText.UpdateAlignment(TTF_HORIZONTAL_ALIGN_CENTER);
    nameInput.UpdateAlignment(TTF_HORIZONTAL_ALIGN_CENTER);
    trackLabelText.UpdateAlignment(TTF_HORIZONTAL_ALIGN_CENTER);
    panelText.UpdateColor({255, 255, 255, 255}, {0, 0, 0, 255});
    nameInput.UpdateColor({255, 255, 255, 255}, {0, 0, 0, 255});

    panelText.UpdateText(rend, "Congratulations!\n\nYou got a high score!\n\nEnter name:            \n", 0);
    panelText.UpdatePosition({(640/2) - (panelText.Coords()->w / 2), (480/2) - 120});
    nameInput.UpdatePosition({(640/2) - 45 - (panelText.Coords()->w / 2), (480/2) - 25});

    std::string historypath = gameSettings->prefPath + std::string("highlevelshistory");
    std::string levelsetpath = gameSettings->prefPath + std::string("highscores");
    std::string levelsetMousePath = gameSettings->prefPath + std::string("highscores_mouse");
    LoadHighscoreLevels(historypath.c_str());
    LoadLevelsetHighscores(levelsetpath.c_str(), (int)InputMethod::Keyboard);
    LoadLevelsetHighscores(levelsetMousePath.c_str(), (int)InputMethod::Mouse);

    CreateLevelImages();
}

HighscoreManager::~HighscoreManager(){
    levelsetScores[0].clear();
    levelsetScores[1].clear();
    TTF_CloseFont(highscoreFont);

    // Everything the constructor loaded, plus the per-level thumbnails built by
    // CreateLevelImages. Without this the surfaces and textures outlived the
    // manager -- roughly a megabyte, which shutdown then simply abandoned.
    for (SDL_Texture *&texture : smallBG) {
        if (texture) { SDL_DestroyTexture(texture); texture = nullptr; }
    }
    for (SDL_Texture *texture : {highscoresBG, highscoreFrame, headerLevelset,
                                 headerMptrain, voidPanelBG}) {
        if (texture) SDL_DestroyTexture(texture);
    }
    highscoresBG = highscoreFrame = headerLevelset = nullptr;
    headerMptrain = voidPanelBG = nullptr;

    if (backgroundSfc) { SDL_DestroySurface(backgroundSfc); backgroundSfc = nullptr; }
    for (SDL_Surface *&surface : useBubbles) {
        if (surface) { SDL_DestroySurface(surface); surface = nullptr; }
    }
}

void HighscoreManager::Dispose(){
    SaveNewHighscores();
    // Calling the destructor by hand ran the cleanup but never released the
    // object itself, so the allocation leaked along with everything it still
    // owned. delete does both, exactly once.
    ptrInstance = nullptr;
    delete this;
}

std::string levelToData(std::array<std::vector<int>, 10> lvl) {
    std::string current;
    for (int i = 0; i < 10; i++) {
        if (lvl[i].size() != 8) current += "  ";
        for (size_t j = 0; j < lvl[i].size(); j++) {
            if (lvl[i][j] != -1) current += std::to_string(lvl[i][j]);
            else current += "-";
            if (j < lvl[i].size() - 1) current += "   ";
            else current += "\n";
        }
    }
    current += "\n";
    return current;
}

// Writes contents to path without ever truncating the real file: the whole
// thing is staged beside it and swapped in, so a crash mid-write leaves the
// previous table intact rather than a half-written one.
static bool writeFileAtomically(const std::string &path, const std::string &contents) {
    const std::string temp = path + ".tmp";

    std::ofstream out(temp);
    out << contents;
    out.close();
    if (!out.good()) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not stage %s", temp.c_str());
        std::error_code ignored;
        std::filesystem::remove(temp, ignored);
        return false;
    }

    return ReplaceFileAtomically(temp, path);
}

void HighscoreManager::SaveNewHighscores() {
    const std::string historypath = gameSettings->prefPath + std::string("highlevelshistory");
    // Track 0 (keyboard/gamepad) keeps the original filename, so an existing
    // install's table survives this change untouched; track 1 (mouse/touch)
    // is a new file that starts empty until the first mouse/touch highscore.
    const std::string levelsetpath[2] = {
        gameSettings->prefPath + std::string("highscores"),
        gameSettings->prefPath + std::string("highscores_mouse"),
    };

    // Iterate the map rather than indexing it: highscoreLevels is keyed by level
    // id, so operator[](i) over 0..size-1 default-inserted an empty grid for
    // every id that was not present -- and each insertion grew size(), extending
    // the loop that was feeding it. One completed level 17 turned a 1-entry map
    // into 19 entries and wrote 18 empty grids into the history file. Harmless
    // enough when this ran once at shutdown; it now runs on every save.
    std::string historyContents;
    for (const auto& [id, lvl] : highscoreLevels)
    {
        (void)id;
        historyContents += levelToData(lvl);
    }

    std::string levelsetContents[2];
    for (int track = 0; track < 2; track++) {
        std::ostringstream levelsetStream;
        for (const HighscoreData& a : levelsetScores[track]) {
            levelsetStream << a.level << "," << a.name << "," << a.time << "," << a.picId << "," << a.shots;
            if (!a.version.empty()) {
                levelsetStream << "," << a.version;
                if (!a.os.empty()) levelsetStream << "," << a.os;
            }
            levelsetStream << "\n";
        }
        levelsetContents[track] = levelsetStream.str();
    }

    // Saving eagerly means this runs on every mutation, but a given mutation
    // only ever touches one table -- finishing a level appends to the
    // history, beating a score appends to exactly one of the two score
    // tables. Comparing against what was last written keeps each save to the
    // file that actually changed instead of rewriting all three, and makes
    // the save at shutdown a no-op when nothing happened since. Each
    // mutation still persists on its own, so no caller has to save on
    // another's behalf.
    bool wrote = false;
    if (historyContents != lastSavedHistory &&
        writeFileAtomically(historypath, historyContents)) {
        lastSavedHistory = historyContents;
        wrote = true;
    }
    for (int track = 0; track < 2; track++) {
        if (levelsetContents[track] != lastSavedLevelset[track] &&
            writeFileAtomically(levelsetpath[track], levelsetContents[track])) {
            lastSavedLevelset[track] = levelsetContents[track];
            wrote = true;
        }
    }

    if (wrote) RequestPersistentStorageFlush();
}

void HighscoreManager::CreateLevelImages() {
    SDL_Log("CreateLevelImages: start, highscoreLevels.size=%zu, levelsetScores[0].size=%zu levelsetScores[1].size=%zu",
            highscoreLevels.size(), levelsetScores[0].size(), levelsetScores[1].size());
    SDL_Rect highRect = {(640/2)-128, 51, ((640/2)+128)-((640/2)-128), 340};

    int slot = 0;
    for (auto& [key, lvl] : highscoreLevels) {
        SDL_Log("CreateLevelImages: slot=%d key=%d", slot, key);
        if (slot >= 10) break;
        if (smallBG[slot] != nullptr) { SDL_DestroyTexture(smallBG[slot]); smallBG[slot] = nullptr; }
        SDL_Surface *bigOne = SDL_CreateSurface(640, 480, SDL_PIXELFORMAT_ARGB8888);
        if (!bigOne) { SDL_Log("CreateLevelImages: bigOne null!"); slot++; continue; }
        SDL_Surface *sfc = SDL_CreateSurface(highRect.w/4, highRect.h/4, SDL_PIXELFORMAT_ARGB8888);
        if (!sfc) { SDL_Log("CreateLevelImages: sfc null!"); SDL_DestroySurface(bigOne); slot++; continue; }
        SDL_Log("CreateLevelImages: blitting background (backgroundSfc=%p)", (void*)backgroundSfc);
        if (backgroundSfc) SDL_BlitSurface(backgroundSfc, nullptr, bigOne, nullptr);
        SDL_Log("CreateLevelImages: blitting bubbles");
        for (int j = 0; j < 10; j++){
            int smallerSep = lvl[j].size() % 2 == 0 ? 0 : 32 / 2;
            for (size_t k = 0; k < lvl[j].size(); k++) {
                int bid = lvl[j][k];
                if (bid < 0 || bid > 7 || !useBubbles[bid]) continue;
                SDL_Rect dest = {(smallerSep + 32 * ((int)k)) + 190, (32 * j) + 51, 64, 64};
                SDL_BlitSurface(useBubbles[bid], nullptr, bigOne, &dest);
            }
        }
        SDL_Log("CreateLevelImages: shrinking");
        shrink_(sfc, bigOne, 0, 0, &highRect, 4);
        SDL_Log("CreateLevelImages: creating texture");
        smallBG[slot] = SDL_CreateTextureFromSurface(rend, sfc);
        SDL_DestroySurface(sfc);
        SDL_DestroySurface(bigOne);
        SDL_Log("CreateLevelImages: slot %d done", slot);
        slot++;
    }

    for (int track = 0; track < 2; track++) {
        std::vector<HighscoreData>& scores = levelsetScores[track];
        SDL_Log("CreateLevelImages: refreshing %zu score texts for track %d", scores.size(), track);
        for (size_t i = 0; i < scores.size(); i++) {
            scores[i].RefreshTextStatus(rend, highscoreFont);
            SDL_Rect *c = scores[i].layoutText.Coords();
            // Same 5-columns-per-row, 2-row split as RenderScoreScreen's bgPos
            // (col = i%5, row = i/5) -- this formula used to split rows at
            // "(i+1) % 6 == 0" instead of the correct row boundary of 5, and
            // never wrapped the column back to 0 for row 2 either. That put
            // index 5's text at column 6 (x ~= 618, clipped against the
            // 640-wide canvas) and indices 6-9 further out still (x = 756..
            // 1080), entirely off-canvas -- only the first 5 score entries'
            // text was ever visible, even though CreateLevelImages' own
            // thumbnail loop above already renders all 10 mini-screenshots.
            if (c) {
                int col = (int)i % 5, row = (int)i / 5;
                scores[i].layoutText.UpdatePosition({108 * (col + 1) - c->w/2, 185 * (row + 1)});
            }
        }
    }
    SDL_Log("CreateLevelImages: done");
}

void HighscoreManager::ShowScoreScreen(int ls) {
    lastState = ls;
    viewWorld = false;  // a new local high score is what the player wants to see
    rowSelect = false;
    FrozenBubble::Instance()->currentState = Highscores;
}

void HighscoreManager::RenderScoreScreen() {
    SDL_RenderTexture(rend, highscoresBG, nullptr, nullptr);

    if (curMode == 0) { // 0 = Levelset
        // The shown table: one track's, or both merged in the same order
        // CheckAndAddScore keeps each in (higher level, then faster), top 10.
        const std::vector<Shown> scores = ShownLocal(gameSettings->scoreTracks());
        if (rowSelect) ClampSelection();
        if (viewWorld) {
            if (viewTournaments) RenderTournamentBoard();
            else RenderWorldBoard();
        }
        if (showingPlayerStats) RenderPlayerStatsCard();
        for (size_t i = 0; i < scores.size() && !viewWorld; i++) {
            int sx = 64, sy = 85;
            if (smallBG[i]) { float fw, fh; SDL_GetTextureSize(smallBG[i], &fw, &fh); sx = (int)fw; sy = (int)fh; }
            // 5 columns per row, 2 rows of 5 (this table holds at most 10
            // entries -- see CheckAndAddScore()'s resize(10)). Both rows use
            // the same per-column x so the grid lines up cleanly; an earlier
            // version of this fix carried over a "-20 * row" left-shift for
            // row 2 from the previous (buggy) formula, which not only left
            // row 2 looking crooked against row 1 but also drifted away from
            // CreateLevelImages' row-independent score-text positions (up to
            // ~23px by the rightmost column, since that formula was never
            // shifted to match).
            int col = (int)i % 5, row = (int)i / 5;
            SDL_Rect bgPos = {105 * col + 85, 80 + 160 * row, sx, sy};
            SDL_Rect framePos = LocalFrameRect((int)i);
            if (rowSelect && (int)i == selIndex) {
                // The selected entry: a filled gold-edged cell behind the
                // frame and its text, so it reads at a glance.
                const SDL_Rect cell = {framePos.x - 5, framePos.y - 5, framePos.w + 10, 152};
                SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
                menulist::SetDrawColor(rend, menulist::kSelFill, 110);
                { SDL_FRect fr = ToFRect(cell); SDL_RenderFillRect(rend, &fr); }
                SDL_SetRenderDrawColor(rend, menulist::kGold.r, menulist::kGold.g, menulist::kGold.b, 255);
                for (int k = 0; k < 2; ++k) {
                    SDL_FRect fr{(float)(cell.x - k), (float)(cell.y - k), (float)(cell.w + 2 * k), (float)(cell.h + 2 * k)};
                    SDL_RenderRect(rend, &fr);
                }
            }
            { SDL_FRect fr = ToFRect(framePos); SDL_RenderTexture(rend, highscoreFrame, nullptr, &fr); }
            if (smallBG[i]) { SDL_FRect fr = ToFRect(bgPos); SDL_RenderTexture(rend, smallBG[i], nullptr, &fr); }
            // An entry's text was placed for its slot in its own table;
            // place it for the slot it is shown in.
            TTFText& lt = scores[i].entry->layoutText;
            if (SDL_Rect* c = lt.Coords())
                lt.UpdatePosition({108 * (col + 1) - c->w / 2, 185 * (row + 1)});
            { SDL_FRect fr = ToFRect(*lt.Coords()); SDL_RenderTexture(rend, lt.Texture(), nullptr, &fr); }
            DrawTrackBadge(rend, trackLabelText, scores[i].track, framePos.x + 4, framePos.y + 4);
            // The run's shot count as a chip in the thumbnail's bottom
            // corner: a fourth text line under the name/level/time runs
            // into the second row's thumbnails. None on a record from
            // before shots were counted.
            if (int shots = scores[i].entry->shots; shots > 0) {
                std::string label = std::to_string(shots) + (shots == 1 ? " SHOT" : " SHOTS");
                trackLabelText.UpdateStyle(10, TTF_STYLE_BOLD);
                trackLabelText.UpdateText(rend, label.c_str(), 0);
                const int w = trackLabelText.Coords()->w + 8, h = trackLabelText.Coords()->h + 2;
                DrawChip(rend, trackLabelText, label.c_str(), kShotsChipFill,
                         framePos.x + framePos.w - 4 - w, framePos.y + framePos.h - 4 - h);
            }
        }

        // Two tab boxes, each a toggle -- click/tap one to turn it on or off
        // (see HandleInput's MOUSE_BUTTON_DOWN/FINGER_DOWN cases), or LEFT/
        // RIGHT from a keyboard/gamepad to cycle keyboard, mouse, both. Own TTFText, not panelText: panelText's
        // style/color is shared mutable state that ShowNewScorePanel()/
        // RenderPanel() need left alone.
        for (int track = 0; track < 2 && !viewTournaments; track++) {
            SDL_Rect box = ScoreTrackTabRect(track);
            bool active = ShowsTrack(track);

            SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
            if (active) menulist::SetDrawColor(rend, menulist::kSelFill, 90);
            else        menulist::SetDrawColor(rend, menulist::kTextShadow, 150);
            { SDL_FRect fr = ToFRect(box); SDL_RenderFillRect(rend, &fr); }

            if (active) menulist::SetDrawColor(rend, menulist::kSelEdge, 240);
            else        menulist::SetDrawColor(rend, menulist::kMuted, 140);
            { SDL_FRect fr = ToFRect(box); SDL_RenderRect(rend, &fr); }

            trackLabelText.UpdateStyle(13, active ? TTF_STYLE_BOLD : TTF_STYLE_NORMAL);
            trackLabelText.UpdateColor(active ? menulist::kGold : menulist::kMuted,
                                        menulist::kTextShadow);
            trackLabelText.UpdateText(rend, track == (int)InputMethod::Mouse ? "MOUSE/TOUCH" : "KEYBOARD", 0);
            trackLabelText.UpdatePosition({box.x + box.w/2 - trackLabelText.Coords()->w/2,
                                           box.y + box.h/2 - trackLabelText.Coords()->h/2});
            { SDL_FRect fr = ToFRect(*trackLabelText.Coords()); SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr); }
        }

        if (worldscores::Available()) {
            static const char* kScopeLabels[kScopeTabs] = {"MY SCORES", "POINTS", "LEVEL", "TOURNAMENTS"};
            for (int tab = 0; tab < kScopeTabs; tab++) {
                SDL_Rect box = ScoreScopeTabRect(tab);
                bool active = (tab == ScopeTab());
                SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
                if (active) menulist::SetDrawColor(rend, menulist::kSelFill, 90);
                else        menulist::SetDrawColor(rend, menulist::kTextShadow, 150);
                { SDL_FRect fr = ToFRect(box); SDL_RenderFillRect(rend, &fr); }
                if (active) menulist::SetDrawColor(rend, menulist::kSelEdge, 240);
                else        menulist::SetDrawColor(rend, menulist::kMuted, 140);
                { SDL_FRect fr = ToFRect(box); SDL_RenderRect(rend, &fr); }
                trackLabelText.UpdateStyle(12, active ? TTF_STYLE_BOLD : TTF_STYLE_NORMAL);
                trackLabelText.UpdateColor(active ? menulist::kGold : menulist::kMuted, menulist::kTextShadow);
                trackLabelText.UpdateText(rend, kScopeLabels[tab], 0);
                trackLabelText.UpdatePosition({box.x + box.w/2 - trackLabelText.Coords()->w/2,
                                               box.y + box.h/2 - trackLabelText.Coords()->h/2});
                { SDL_FRect fr = ToFRect(*trackLabelText.Coords()); SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr); }
            }
        }
        // Where a level that used both inputs went (BubbleGame's
        // ScoringInputMethod): said on the keyboard table, where a player
        // would look for it and not find it.
        if (rowSelect && !viewWorld && selIndex < (int)scores.size()) {
            const Shown& s = scores[selIndex];
            std::string line = "#" + std::to_string(selIndex + 1) + "  " + s.entry->name + "  \u00b7  " +
                               LevelPhrase(s.entry->level) + "  \u00b7  " + s.entry->formatTime();
            if (s.entry->shots > 0) line += "  \u00b7  " + WorldBoard::ShotsLabel(s.entry->shots);
            line += "  \u00b7  " + std::string(kTrackName[s.track]);
            if (!s.entry->version.empty()) line += "  \u00b7  " + s.entry->version;
            if (!s.entry->os.empty()) line += "  \u00b7  " + FormatOsVersion(s.entry->os);
            DrawDetailsStrip(kLocalDetailsBox, line, "", s.track, "");
        } else if (ShowsTrack((int)InputMethod::Keyboard)) {
            trackLabelText.UpdateStyle(12, TTF_STYLE_NORMAL);
            trackLabelText.UpdateColor(menulist::kMuted, menulist::kTextShadow);
            trackLabelText.UpdateText(rend, "A level played with both mouse/touch and keyboard counts as MOUSE/TOUCH", 0);
            trackLabelText.UpdatePosition({320 - trackLabelText.Coords()->w / 2, menulist::kFooterY - 22});
            SDL_FRect fr = ToFRect(*trackLabelText.Coords());
            SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr);
        }
        if (!awaitKeyType && rowSelect) {
            menulist::DrawFooterHint(rend, trackLabelText,
                                     viewWorld && !viewTournaments
                                         ? "ARROWS: PICK   P / TAP STRIP: STATS   ESC / B: DONE"
                                         : "ARROWS: PICK A SCORE   SPACE / Y, ENTER OR ESC / B: DONE");
        } else if (!awaitKeyType) {
            const char* hint = !worldscores::Available()
                ? "LEFT/RIGHT: KEYBOARD / MOUSE / BOTH   SPACE / Y: DETAILS   ESC: BACK"
                : viewWorld
                    ? (worldscores::WebUrl()[0] ? "L/R: INPUT  U/D: BOARD  SPACE / Y: DETAILS  TAB / X: BUTTON  A: SELECT  B: BACK"
                                                : "L/R: INPUT  U/D: BOARD  SPACE / Y: DETAILS  A: ACCOUNT CODE  B: BACK")
                    : "LEFT/RIGHT: INPUT   UP/DOWN: ONLINE BOARDS   SPACE / Y: DETAILS   ESC / B: BACK";
            menulist::DrawFooterHint(rend, trackLabelText, hint);
        }
    }

    // The menus' top-left Back button. A tap there misses every tab and
    // button, so HandleInput already takes it back to the title like ESC.
    if (!awaitKeyType && curMode == 0)
        menulist::DrawBackButton(rend, trackLabelText, false);

    // Show name entry panel on top when awaiting input
    if (awaitKeyType) {
        RenderPanel();
    }
}

void HighscoreManager::SetScopeTab(int tab) {
    rowSelect = false;  // another board: its own rows
    if (tab == 0) {
        viewTournaments = false;
        SetViewWorld(false);
    } else if (worldscores::Available()) {
        viewTournaments = (tab == 3);
        viewPoints = (tab == 1);
        SetViewWorld(true);
    }
}

void HighscoreManager::SetViewWorld(bool world) {
    if (world && !worldscores::Available()) return;
    viewWorld = world;
    // Fetch on the way in, but not on every flick back and forth.
    if (world && worldscores::BoardStatus() != worldscores::Status::Loading &&
        (worldscores::BoardStatus() != worldscores::Status::Ready ||
         SDL_GetTicks() - worldFetchedAt > 30000)) {
        worldscores::RequestBoards();
        worldFetchedAt = SDL_GetTicks();
    }
}

void HighscoreManager::OpenPlayerStats(const std::string& name) {
    if (name.empty() || !worldscores::Available()) return;
    showingPlayerStats = true;
    playerStatsQuery = name;
    worldscores::RequestPlayerStats(name);
    AudioMixer::Instance()->PlaySFX("menu_selected");
}

void HighscoreManager::RenderPlayerStatsCard() {
    auto put = [&](const std::string& str, int x, int y, int size, int style, SDL_Color color) {
        trackLabelText.UpdateStyle(size, style);
        trackLabelText.UpdateColor(color, menulist::kTextShadow);
        trackLabelText.UpdateText(rend, str.c_str(), 0);
        trackLabelText.UpdatePosition({x, y});
        SDL_FRect fr = ToFRect(*trackLabelText.Coords());
        SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr);
    };
    SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
    menulist::SetDrawColor(rend, menulist::kDialogFill, 245);
    SDL_FRect card{90.f, 120.f, 460.f, 200.f};
    SDL_RenderFillRect(rend, &card);
    menulist::SetDrawColor(rend, menulist::kGold, 255);
    SDL_RenderRect(rend, &card);
    const auto& ps = worldscores::GetPlayerStats();
    const std::string heading = ps.found ? ps.name : playerStatsQuery;
    put(heading, 112, 138, 15, TTF_STYLE_BOLD, menulist::kGold);
    if (worldscores::PlayerStatsLoading()) {
        put("Loading stats...", 112, 178, 13, TTF_STYLE_NORMAL, menulist::kMuted);
    } else if (!ps.found) {
        put("No multiplayer or tournament stats yet.", 112, 178, 13, TTF_STYLE_NORMAL, menulist::kMuted);
    } else {
        auto rk = [](int r) { return r > 0 ? " (#" + std::to_string(r) + ")" : std::string(""); };
        char buf1[160], buf2[160], buf3[160];
        snprintf(buf1, sizeof(buf1), "This week: %d wins%s \u00b7 %d losses%s \u00b7 %d popped%s",
                 ps.weekWins, rk(ps.weekWinsRank).c_str(),
                 ps.weekLosses, rk(ps.weekLossesRank).c_str(),
                 ps.weekPopped, rk(ps.weekPoppedRank).c_str());
        snprintf(buf2, sizeof(buf2), "Lifetime:  %d wins \u00b7 %d losses \u00b7 %d popped \u00b7 %d solo",
                 ps.lifeWins, ps.lifeLosses, ps.lifePopped, ps.spGames);
        snprintf(buf3, sizeof(buf3), "Tournaments (last 20): %d win%s \u00b7 %d runner-up%s",
                 ps.tourWins, ps.tourWins == 1 ? "" : "s",
                 ps.tourRunnerUps, ps.tourRunnerUps == 1 ? "" : "s");
        put(buf1, 112, 174, 13, TTF_STYLE_NORMAL, menulist::kText);
        put(buf2, 112, 202, 13, TTF_STYLE_BOLD, menulist::kGold);
        put(buf3, 112, 230, 13, TTF_STYLE_NORMAL, menulist::kText);
    }
    SDL_FRect btn{247.f, 276.f, 146.f, 26.f};
    menulist::SetDrawColor(rend, menulist::kButtonFocus, 255);
    SDL_RenderFillRect(rend, &btn);
    put("Close", 299, 280, 13, TTF_STYLE_BOLD, menulist::kGold);
}

void HighscoreManager::RenderTournamentBoard() {
    auto text = [&](const std::string& str, int x, int y, SDL_Color color, int size = 13,
                    int style = TTF_STYLE_NORMAL) {
        trackLabelText.UpdateStyle(size, style);
        trackLabelText.UpdateColor(color, menulist::kTextShadow);
        trackLabelText.UpdateText(rend, str.c_str(), 0);
        trackLabelText.UpdatePosition({x, y});
        SDL_FRect fr = ToFRect(*trackLabelText.Coords());
        SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr);
        return trackLabelText.Coords()->w;
    };

    const auto& history = worldscores::TournamentHistory();
    const auto st = worldscores::BoardStatus();
    if (st == worldscores::Status::Loading && history.empty()) {
        text("Loading tournament results...", 220, 180, menulist::kMuted, 14);
        return;
    }
    if (st == worldscores::Status::Failed && history.empty()) {
        text(worldscores::LastError().empty() ? "Couldn't load tournament results." : worldscores::LastError(),
             160, 180, menulist::kMuted, 13);
        return;
    }
    text("LATEST 20 TOURNAMENT RESULTS", 206, 72, menulist::kGold, 13, TTF_STYLE_BOLD);
    if (history.empty()) {
        text("No completed tournaments yet.", 220, 180, menulist::kMuted, 14);
        return;
    }
    const size_t shown = std::min<size_t>(history.size(), 20);
    for (size_t i = 0; i < shown; ++i) {
        const auto& h = history[i];
        const int col = static_cast<int>(i / 10);
        const int row = static_cast<int>(i % 10);
        const int x = 18 + col * 308;
        const int y = 96 + row * 29;
        SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
        menulist::SetDrawColor(rend, row % 2 ? menulist::kRowStripe : menulist::kDialogFill, 200);
        SDL_FRect r{static_cast<float>(x), static_cast<float>(y), 296.0f, 25.0f};
        SDL_RenderFillRect(rend, &r);
        menulist::SetDrawColor(rend, i == 0 ? menulist::kGold : menulist::kRowRim, 220);
        SDL_RenderRect(rend, &r);
        std::string label = "#" + std::to_string(h.id) + " " + (h.champion.empty() ? "—" : h.champion);
        if (!h.runnerUp.empty()) label += " vs " + h.runnerUp;
        label += " · " + std::to_string(h.count) + "p";
        text(label, x + 7, y + 4, i == 0 ? menulist::kGold : menulist::kText, 12);
    }
}

void HighscoreManager::RenderWorldBoard() {
    auto text = [&](const std::string& str, int x, int y, SDL_Color color, int size = 13,
                    int style = TTF_STYLE_NORMAL) {
        trackLabelText.UpdateStyle(size, style);
        trackLabelText.UpdateColor(color, menulist::kTextShadow);
        trackLabelText.UpdateText(rend, str.c_str(), 0);
        trackLabelText.UpdatePosition({x, y});
        SDL_FRect fr = ToFRect(*trackLabelText.Coords());
        SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr);
        return trackLabelText.Coords()->w;
    };
    auto measure = [&](const std::string& str) {
        trackLabelText.UpdateStyle(13, TTF_STYLE_NORMAL);
        trackLabelText.UpdateText(rend, str.c_str(), 0);
        return trackLabelText.Coords()->w;
    };
    auto textRight = [&](const std::string& str, int right, int y, SDL_Color color) {
        trackLabelText.UpdateStyle(13, TTF_STYLE_NORMAL);
        trackLabelText.UpdateText(rend, str.c_str(), 0);
        text(str, right - trackLabelText.Coords()->w, y, color);
    };

    const bool both = ShowsBoth();
    const int onlyTrack = ShowsTrack(0) ? 0 : 1;
    const WorldBoard& kb = worldscores::Board(worldscores::BoardIndex(viewPoints, 0));
    const WorldBoard& ms = worldscores::Board(worldscores::BoardIndex(viewPoints, 1));
    const WorldBoard& b = onlyTrack ? ms : kb;
    const worldscores::Status st = worldscores::BoardStatus();
    const std::string me = worldscores::ShownName();
    SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);

    const std::vector<WorldBoard::Entry> mergedAll = WorldColumn(viewPoints, gameSettings->scoreTracks(), 0);
    const std::vector<WorldBoard::Entry> mergedWeek = WorldColumn(viewPoints, gameSettings->scoreTracks(), 1);
    struct Column { const char* title; const std::vector<WorldBoard::Entry>* list; };
    const Column cols[2] = {{"ALL-TIME", &mergedAll}, {"THIS WEEK", &mergedWeek}};
    for (int c = 0; c < 2; ++c) {
        const int x = 22 + c * 304, w = 292;
        menulist::SetDrawColor(rend, menulist::kTextShadow, 170);
        SDL_FRect box{(float)x, 72.f, (float)w, 262.f};
        SDL_RenderFillRect(rend, &box);
        text(cols[c].title, x + 10, 76, menulist::kGold, 13, TTF_STYLE_BOLD);
        const auto& list = *cols[c].list;
        // Level boards end each row with the run's shots, in a column of
        // its own under a SHOTS heading so the bare number reads.
        const int shotsW = viewPoints ? 0 : measure("8888");
        const int figuresRight = x + w - 10 - (shotsW ? shotsW + 12 : 0);
        if (shotsW) {
            trackLabelText.UpdateStyle(11, TTF_STYLE_BOLD);
            trackLabelText.UpdateText(rend, "SHOTS", 0);
            text("SHOTS", x + w - 10 - trackLabelText.Coords()->w, 78, menulist::kMuted, 11, TTF_STYLE_BOLD);
        }
        if (list.empty()) {
            const char* msg = st == worldscores::Status::Loading ? "Loading..."
                            : st == worldscores::Status::Ready   ? "Nobody yet -- be the first!"
                                                                 : "";
            text(msg, x + 10, 104, menulist::kMuted);
        }
        for (size_t i = 0; i < list.size() && i < 10; ++i) {
            const int y = 102 + (int)i * 22;
            const SDL_Color col = list[i].name == me ? menulist::kGold : menulist::kText;
            if (rowSelect && c == selColumn && (int)i == selIndex) {
                const SDL_Rect r = WorldRowRect(c, (int)i);
                menulist::SetDrawColor(rend, menulist::kSelFill, 120);
                { SDL_FRect fr = ToFRect(r); SDL_RenderFillRect(rend, &fr); }
                SDL_SetRenderDrawColor(rend, menulist::kGold.r, menulist::kGold.g, menulist::kGold.b, 255);
                { SDL_FRect fr = ToFRect(r); SDL_RenderRect(rend, &fr); }
            }
            // The same fields as the web page (site/scores.md): rank, player,
            // then points / level / time on a points board, level / time on
            // a level board, plus a shots column on a level board (a
            // points record is one life, which the run's shots don't
            // describe). Top three ranks in gold, silver and bronze.
            const int rank = WorldBoard::Rank(list, i);
            static const SDL_Color kMedal[3] = {{255, 210, 74, 255}, {214, 221, 232, 255}, {227, 154, 90, 255}};
            text(std::to_string(rank) + ".", x + 10, y, rank <= 3 ? kMedal[rank - 1] : col);
            const std::string shortLevel =
                list[i].level > 100 ? "won!" : "lv " + std::to_string(list[i].level);
            const std::string figures =
                viewPoints ? WorldBoard::PointsLabel(list[i].points) + "  " + shortLevel + "  " +
                                 WorldBoard::TimeLabel(list[i].timeMs)
                           : shortLevel + "  " + WorldBoard::TimeLabel(list[i].timeMs);
            const std::string& right = figures;
            // A wide nick next to a big score can run into the figures:
            // shorten the nick (never the #tag, which tells same-named
            // players apart) until the row fits.
            int nameX = x + 34;
            nameX += DrawTrackBadge(rend, trackLabelText, list[i].track, nameX, y + 2) + 6;
            if (!list[i].country.empty())
                nameX += DrawChip(rend, trackLabelText, list[i].country.c_str(), kCountryChipFill,
                                  nameX, y + 2) + 6;
            const int nameRoom = (figuresRight - measure(right)) - nameX - 8;
            std::string name = list[i].name;
            const size_t hashAt = name.rfind('#');
            std::string nick = hashAt == std::string::npos ? name : name.substr(0, hashAt);
            const std::string tag = hashAt == std::string::npos ? "" : name.substr(hashAt);
            while (nick.size() > 1 && measure(name) > nameRoom) {
                nick.pop_back();
                name = nick + "\u2026" + tag;
            }
            text(name, nameX, y, col);
            textRight(right, figuresRight, y, col);
            if (shotsW && list[i].shots > 0)
                textRight(std::to_string(list[i].shots), x + w - 10, y, col);
        }
    }

    // The selected row's whole record, where the status line and the note
    // otherwise go.
    if (rowSelect) {
        const auto& list = selColumn ? mergedWeek : mergedAll;
        if (selIndex < (int)list.size()) {
            const WorldBoard::Entry& e = list[selIndex];
            const std::string line1 = "#" + std::to_string(WorldBoard::Rank(list, selIndex)) +
                                      (selColumn ? " this week" : " all-time") + "   " + e.name;
            std::string line2 = viewPoints
                ? WorldBoard::PointsLabel(e.points) + " in one life  \u00b7  reached " + LevelPhrase(e.level)
                : LevelPhrase(e.level);
            line2 += "  \u00b7  " + WorldBoard::TimeLabel(e.timeMs);
            if (!viewPoints && e.shots > 0) line2 += "  \u00b7  " + WorldBoard::ShotsLabel(e.shots);
            line2 += "  \u00b7  " + std::string(kTrackName[e.track]);
            if (e.day > 0) line2 += "  \u00b7  set " + WorldBoard::DateLabel(e.day);
            if (!e.version.empty()) line2 += "  \u00b7  " + e.version;
            if (!e.os.empty()) line2 += "  \u00b7  " + FormatOsVersion(e.os);
            DrawDetailsStrip(kWorldDetailsBox, line1, line2, e.track, e.country);
        }
    }

    // Status / your own line.
    std::string line;
    SDL_Color lineColor = menulist::kMuted;
    if (st == worldscores::Status::Failed) {
        line = worldscores::LastError();
    } else if (!worldscores::SendingEnabled()) {
        line = "Your runs aren't sent: Online highscores is off in the 1-player menu.";
    } else if (both && ((kb.hasMine && (kb.myAlltime.rank || kb.myWeek.rank)) ||
                        (ms.hasMine && (ms.myAlltime.rank || ms.myWeek.rank)))) {
        // Each input is its own board on the server, so each has its own
        // rank: one short part per input.
        auto part = [&](const char* label, const WorldBoard& w) {
            if (!w.hasMine || (!w.myAlltime.rank && !w.myWeek.rank))
                return std::string(label) + " no run";
            auto r = [](int rank) { return rank ? "#" + std::to_string(rank) : std::string("-"); };
            return std::string(label) + " " + r(w.myAlltime.rank) + " all-time, " + r(w.myWeek.rank) + " week";
        };
        line = "You, " + me + ": " + part("KB", kb) + "  ·  " + part("M/T", ms);
        lineColor = menulist::kGold;
    } else if (!both && b.hasMine && (b.myAlltime.rank || b.myWeek.rank)) {
        auto part = [&](const char* scope, const WorldBoard::Mine& m) {
            const std::string detail = viewPoints
                ? WorldBoard::PointsLabel(m.points) + ", " + WorldBoard::LevelLabel(m.level)
                : WorldBoard::LevelLabel(m.level) + ", " + WorldBoard::TimeLabel(m.timeMs);
            return m.rank ? std::string("#") + std::to_string(m.rank) + " " + scope + " (" + detail + ")"
                          : std::string("no run ") + scope;
        };
        line = "You, " + me + ": " + part("all-time", b.myAlltime) + "  ·  " + part("this week", b.myWeek);
        lineColor = menulist::kGold;
    } else if (st == worldscores::Status::Ready) {
        line = std::string(viewPoints ? "Score points" : "Clear a level") +
               " in a classic game from level 1 to appear here as " + me + ".";
    }
    if (!line.empty() && !rowSelect) {
        trackLabelText.UpdateStyle(13, TTF_STYLE_NORMAL);
        trackLabelText.UpdateText(rend, line.c_str(), 0);
        text(line, 640 / 2 - trackLabelText.Coords()->w / 2, 346, lineColor);
    }
    if (!rowSelect) {
        static const char* kNote = "Scores are sent by each player's game and aren't verified.";
        trackLabelText.UpdateStyle(11, TTF_STYLE_NORMAL);
        trackLabelText.UpdateText(rend, kNote, 0);
        text(kNote, 640 / 2 - trackLabelText.Coords()->w / 2, 370, menulist::kMuted, 11);
    }

    static const char* kWorldButtonLabels[2] = {"Open in browser", "Account code"};
    const bool twoButtons = HasWorldButton(kWorldBtnBrowser);
    if (!HasWorldButton(worldButtonFocus)) worldButtonFocus = kWorldBtnAccount;
    for (int b = 0; b < 2; ++b) {
        if (!HasWorldButton(b)) continue;
        const SDL_Rect r = WorldButtonRect(b, twoButtons);
        const bool focused = b == worldButtonFocus;
        menulist::SetDrawColor(rend, focused ? menulist::kButtonFocus : menulist::kButtonFill, 230);
        { SDL_FRect fr = ToFRect(r); SDL_RenderFillRect(rend, &fr); }
        if (focused) {
            SDL_SetRenderDrawColor(rend, menulist::kGold.r, menulist::kGold.g, menulist::kGold.b, 255);
            SDL_FRect fr = ToFRect(r);
            SDL_RenderRect(rend, &fr);
        }
        trackLabelText.UpdateStyle(13, TTF_STYLE_BOLD);
        trackLabelText.UpdateText(rend, kWorldButtonLabels[b], 0);
        const int w = trackLabelText.Coords()->w, h = trackLabelText.Coords()->h;
        text(kWorldButtonLabels[b], r.x + r.w / 2 - w / 2, r.y + r.h / 2 - h / 2,
             focused ? menulist::kGold : menulist::kText, 13, TTF_STYLE_BOLD);
    }
}

int HighscoreManager::SelectableCount(int column) const {
    if (viewTournaments) return 0;
    if (!viewWorld) return column ? 0 : (int)ShownLocal(gameSettings->scoreTracks()).size();
    return (int)WorldColumn(viewPoints, gameSettings->scoreTracks(), column).size();
}

bool HighscoreManager::ClampSelection() {
    if (SelectableCount(selColumn) == 0) selColumn = 1 - selColumn;
    if (!viewWorld) selColumn = 0;
    const int n = SelectableCount(selColumn);
    if (n == 0) {
        rowSelect = false;
        return false;
    }
    selIndex = std::clamp(selIndex, 0, n - 1);
    return true;
}

void HighscoreManager::MoveSelection(SDL_Keycode key) {
    if (!ClampSelection()) return;
    const int was = selIndex, wasColumn = selColumn;
    const int n = SelectableCount(selColumn);
    if (!viewWorld) {
        // The grid: two rows of five, in reading order.
        const int step = key == SDLK_LEFT ? -1 : key == SDLK_RIGHT ? 1 : key == SDLK_UP ? -5 : 5;
        if (selIndex + step >= 0 && selIndex + step < n) selIndex += step;
    } else if (key == SDLK_UP || key == SDLK_DOWN) {
        selIndex = std::clamp(selIndex + (key == SDLK_DOWN ? 1 : -1), 0, n - 1);
    } else {
        // LEFT/RIGHT: across to the other column, at the same row or its last.
        const int other = 1 - selColumn;
        if ((key == SDLK_RIGHT) == (other == 1) && SelectableCount(other) > 0) {
            selColumn = other;
            selIndex = std::min(selIndex, SelectableCount(other) - 1);
        }
    }
    AudioMixer::Instance()->PlaySFX(selIndex != was || selColumn != wasColumn ? "menu_change" : "stick");
}

bool HighscoreManager::TapRow(float lx, float ly) {
    if (viewTournaments) return false;
    auto hit = [&](const SDL_Rect& r) { return lx >= r.x && lx < r.x + r.w && ly >= r.y && ly < r.y + r.h; };
    for (int c = 0; c < (viewWorld ? 2 : 1); ++c) {
        const int n = SelectableCount(c);
        for (int i = 0; i < n; ++i) {
            if (hit(viewWorld ? WorldRowRect(c, i) : LocalCellRect(i))) {
                if (!rowSelect || selColumn != c || selIndex != i)
                    AudioMixer::Instance()->PlaySFX("menu_change");
                rowSelect = true;
                selColumn = c;
                selIndex = i;
                return true;
            }
        }
    }
    return false;
}

void HighscoreManager::SelectLocalEntry(const HighscoreData* entry) {
    const std::vector<Shown> scores = ShownLocal(gameSettings->scoreTracks());
    for (size_t i = 0; i < scores.size(); ++i) {
        if (scores[i].entry == entry) {
            viewWorld = false;
            rowSelect = true;
            selColumn = 0;
            selIndex = (int)i;
            return;
        }
    }
}

void HighscoreManager::HandleTap(float lx, float ly) {
    if (showingPlayerStats) {
        showingPlayerStats = false;
        worldscores::ClearPlayerStats();
        AudioMixer::Instance()->PlaySFX("cancel");
        return;
    }
    if (viewTournaments) {
        const auto& history = worldscores::TournamentHistory();
        const size_t shown = std::min<size_t>(history.size(), 20);
        for (size_t i = 0; i < shown; ++i) {
            const int x = 18 + static_cast<int>(i / 10) * 308;
            const int y = 96 + static_cast<int>(i % 10) * 29;
            if (lx >= x && lx < x + 296 && ly >= y && ly < y + 25) {
                if (!history[i].champion.empty()) OpenPlayerStats(history[i].champion);
                return;
            }
        }
    }
    if (viewWorld && !viewTournaments && rowSelect) {
        const SDL_Rect& box = kWorldDetailsBox;
        if (lx >= box.x && lx < box.x + box.w && ly >= box.y && ly < box.y + box.h) {
            const auto col = WorldColumn(viewPoints, gameSettings->scoreTracks(), selColumn);
            if (selIndex >= 0 && selIndex < (int)col.size()) {
                OpenPlayerStats(col[selIndex].name);
                return;
            }
        }
    }
    if (TapScoreTrackTab(lx, ly) || TapWorldControls(lx, ly) || TapRow(lx, ly)) return;
    const SDL_Rect& back = menulist::kBackBtn;
    const bool onBack = lx >= back.x && lx < back.x + back.w && ly >= back.y && ly < back.y + back.h;
    if (rowSelect && !onBack) {
        // A tap off the rows puts the details away first.
        rowSelect = false;
        AudioMixer::Instance()->PlaySFX("cancel");
        return;
    }
    // A tap that misses every tab, button and row has nothing else to do on
    // this screen, so it goes back -- matching the keyboard's own "any other
    // key". Without this there was no way to leave this screen on a
    // touch-only device at all; the menus' Back button, drawn at the top
    // left since, lands here too.
    FrozenBubble::Instance()->currentState = TitleScreen;
}

void HighscoreManager::DrawDetailsStrip(const SDL_Rect& box, const std::string& line1,
                                        const std::string& line2, int track,
                                        const std::string& country) {
    SDL_SetRenderDrawBlendMode(rend, SDL_BLENDMODE_BLEND);
    menulist::SetDrawColor(rend, menulist::kTextShadow, 215);
    { SDL_FRect fr = ToFRect(box); SDL_RenderFillRect(rend, &fr); }
    SDL_SetRenderDrawColor(rend, menulist::kGold.r, menulist::kGold.g, menulist::kGold.b, 255);
    { SDL_FRect fr = ToFRect(box); SDL_RenderRect(rend, &fr); }

    auto put = [&](const std::string& str, int x, int y, int size, int style, SDL_Color color) {
        trackLabelText.UpdateStyle(size, style);
        trackLabelText.UpdateColor(color, menulist::kTextShadow);
        trackLabelText.UpdateText(rend, str.c_str(), 0);
        trackLabelText.UpdatePosition({x, y});
        SDL_FRect fr = ToFRect(*trackLabelText.Coords());
        SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr);
    };
    const bool twoLines = !line2.empty();
    const int y1 = twoLines ? box.y + 6 : box.y + (box.h - 16) / 2;
    int x = box.x + 8;
    x += DrawTrackBadge(rend, trackLabelText, track, x, y1 + 2) + 6;
    if (!country.empty()) x += DrawChip(rend, trackLabelText, country.c_str(), kCountryChipFill, x, y1 + 2) + 6;
    put(line1, x, y1, 13, TTF_STYLE_BOLD, menulist::kGold);
    if (twoLines) put(line2, box.x + 8, box.y + 28, 13, TTF_STYLE_NORMAL, menulist::kText);
    if (viewWorld && !viewTournaments && worldscores::Available()) {
        SDL_FRect sbtn{static_cast<float>(box.x + box.w - 68), static_cast<float>(box.y + 6), 60.f, 20.f};
        menulist::SetDrawColor(rend, menulist::kButtonFocus, 255);
        SDL_RenderFillRect(rend, &sbtn);
        put("Stats", box.x + box.w - 56, box.y + 8, 12, TTF_STYLE_BOLD, menulist::kGold);
    }
}

bool HighscoreManager::HasWorldButton(int b) const {
    return b == kWorldBtnAccount || (b == kWorldBtnBrowser && worldscores::WebUrl()[0]);
}

void HighscoreManager::ActivateWorldButton(int b) {
    AudioMixer::Instance()->PlaySFX("menu_selected");
    if (b == kWorldBtnBrowser) OpenWorldPage();
    else FrozenBubble::Instance()->ShowAccountFromHighscores();
}

void HighscoreManager::OpenWorldPage() {
    // The page reads a "#points" / "#level" / "#kb" / "#mouse" anchor
    // (site/scores.md) and opens on the same board this screen is showing;
    // no input anchor means both. The board is always named: the page opens
    // on points by default, but games before 2.4.128 sent nothing for level.
    std::string url = worldscores::WebUrl();
    std::string anchor = viewPoints ? "points" : "level";
    const char* input = ShowsBoth() ? nullptr : ShowsTrack((int)InputMethod::Mouse) ? "mouse" : "kb";
    if (input) anchor += (anchor.empty() ? "" : "-") + std::string(input);
    if (!anchor.empty()) url += "#" + anchor;
    if (!SDL_OpenURL(url.c_str()))
        SDL_Log("World board: SDL_OpenURL failed: %s", SDL_GetError());
}

bool HighscoreManager::TapWorldControls(float lx, float ly) {
    auto hit = [&](const SDL_Rect& r) { return lx >= r.x && lx < r.x + r.w && ly >= r.y && ly < r.y + r.h; };
    if (worldscores::Available()) {
        for (int tab = 0; tab < kScopeTabs; tab++) {
            if (hit(ScoreScopeTabRect(tab))) {
                if (tab != ScopeTab()) {
                    SetScopeTab(tab);
                    AudioMixer::Instance()->PlaySFX("menu_change");
                }
                return true;
            }
        }
    }
    if (viewWorld) {
        const bool both = HasWorldButton(kWorldBtnBrowser);
        for (int b = 0; b < 2; ++b) {
            if (HasWorldButton(b) && hit(WorldButtonRect(b, both))) {
                worldButtonFocus = b;
                ActivateWorldButton(b);
                return true;
            }
        }
    }
    return false;
}

void HighscoreManager::ShowNewScorePanel(int mode) {
    curMode = mode;
    awaitKeyType = true;
    newName.clear();
    panelText.UpdateText(rend, "Congratulations!\n\nYou got a high score!\n\nEnter name:            \n", 0);
    panelText.UpdatePosition({(640/2) - (panelText.Coords()->w / 2), (480/2) - 120});
    menutext::Open(rend, voidPanelRct);
    // The web build on a touch device has no keyboard to type with, so the
    // first frame of the panel asks in a browser prompt instead (RenderPanel).
    namePromptPending = menutext::UsesBrowserPrompt();
}

static menutext::StrField NewNameField(std::string& name);

// Saves the typed name to the most recent new high score entry -- in
// whichever table CheckAndAddScore() actually added it to, not necessarily
// whichever is on screen if the player switched tables while this was up.
// An empty name keeps the entry's default.
void HighscoreManager::FinishNameEntry() {
    std::vector<HighscoreData>& scores = levelsetScores[pendingHighscoreTrack];
    const HighscoreData* named = nullptr;
    for (int i = (int)scores.size() - 1; i >= 0; i--) {
        if (scores[i].newHighscore) {
            named = &scores[i];
            if (!newName.empty()) {
                scores[i].name = newName;
                scores[i].RefreshTextStatus(rend, highscoreFont);
            }
            scores[i].newHighscore = false;
            break;
        }
    }
    newName.clear();
    awaitKeyType = false;
    namePromptPending = false;
    menutext::Close();
    SaveNewHighscores();
    if (named) SelectLocalEntry(named);
}

// The name typed for a new local highscore: up to 11 bytes of any text but a
// comma, which would split the CSV row it is saved in.
static menutext::StrField NewNameField(std::string& name) {
    return {&name, 11, menutext::Chars::CsvText};
}

void HighscoreManager::NameEdited(size_t before) {
    if (newName.size() > before) {
        std::string nam = newName + "|";
        nameInput.UpdateText(rend, nam.c_str(), 0);
        showTick = true;
        textTickWait = TEXTANIM_TICKSPEED + 10;
        AudioMixer::Instance()->PlaySFX("typewriter");
    } else if (newName.size() < before) {
        AudioMixer::Instance()->PlaySFX("typewriter");
    } else {
        AudioMixer::Instance()->PlaySFX("stick");  // full, empty, or nothing it takes
    }
}

void HighscoreManager::RenderPanel() {
    if (awaitKeyType && namePromptPending) {
        namePromptPending = false;
        menutext::Prompt(NewNameField(newName), "Your name for the high score table:", "");
        FinishNameEntry();
        return;
    }
    { SDL_FRect fr = ToFRect(voidPanelRct); SDL_RenderTexture(rend, voidPanelBG, nullptr, &fr); }
    { SDL_FRect fr = ToFRect(*panelText.Coords()); SDL_RenderTexture(rend, panelText.Texture(), nullptr, &fr); }

    if (textTickWait <= 0) {
        if (awaitKeyType) {
            if (showTick) {
                nameInput.UpdateText(rend, newName.c_str(), 0);
                showTick = false;
            }
            else {
                std::string nam = newName + "|";
                nameInput.UpdateText(rend, nam.c_str(), 0);
                showTick = true;
            }
            textTickWait = TEXTANIM_TICKSPEED;
        }
    }
    else textTickWait--;

    { SDL_FRect fr = ToFRect(*nameInput.Coords()); SDL_RenderTexture(rend, nameInput.Texture(), nullptr, &fr); }

    // The record being named, in full: what the grid shows of it afterwards
    // is a thumbnail and three short lines.
    const std::vector<HighscoreData>& scores = levelsetScores[pendingHighscoreTrack];
    for (int i = (int)scores.size() - 1; i >= 0; i--) {
        if (!scores[i].newHighscore) continue;
        HighscoreData& d = levelsetScores[pendingHighscoreTrack][i];
        std::string first = LevelPhrase(d.level) + "  \u00b7  " + d.formatTime();
        if (d.shots > 0) first += "  \u00b7  " + WorldBoard::ShotsLabel(d.shots);
        if (!d.version.empty()) first += "  \u00b7  " + d.version;
        if (!d.os.empty()) first += "  \u00b7  " + FormatOsVersion(d.os);
        const std::string& line = first;
        const std::string line2 = std::string("#") + std::to_string(i + 1) + " on the " +
                                  kTrackName[pendingHighscoreTrack] + " table";
        int y = voidPanelRct.y + voidPanelRct.h - 64;
        for (const std::string* l : {&line, &line2}) {
            trackLabelText.UpdateStyle(14, l == &line ? TTF_STYLE_BOLD : TTF_STYLE_NORMAL);
            trackLabelText.UpdateColor(l == &line ? menulist::kGold : menulist::kText, menulist::kTextShadow);
            trackLabelText.UpdateText(rend, l->c_str(), 0);
            trackLabelText.UpdatePosition({640 / 2 - trackLabelText.Coords()->w / 2, y});
            SDL_FRect fr = ToFRect(*trackLabelText.Coords());
            SDL_RenderTexture(rend, trackLabelText.Texture(), nullptr, &fr);
            y += 22;
        }
        break;
    }
}

void HighscoreManager::HandleInput(SDL_Event *e){
    switch(e->type) {
        case SDL_EVENT_KEY_DOWN:
            // Android's IME may deliver single-press backspace with repeat=1.
            if (awaitKeyType && (e->key.key == SDLK_BACKSPACE || e->key.key == SDLK_DELETE)) {
                const size_t before = newName.size();
                menutext::Backspace(NewNameField(newName));
                NameEdited(before);
                break;
            }
            if(e->key.repeat) break;
            if (!awaitKeyType && curMode == 0) {
                const SDL_Keycode k = e->key.key;
                if (showingPlayerStats) {
                    if (k == SDLK_ESCAPE || k == SDLK_AC_BACK || k == SDLK_RETURN ||
                        k == SDLK_SPACE || k == SDLK_KP_ENTER) {
                        showingPlayerStats = false;
                        worldscores::ClearPlayerStats();
                        AudioMixer::Instance()->PlaySFX("cancel");
                    }
                    break;
                }
                if (viewWorld && !viewTournaments && rowSelect && k == SDLK_P) {
                    const auto col = WorldColumn(viewPoints, gameSettings->scoreTracks(), selColumn);
                    if (selIndex >= 0 && selIndex < (int)col.size()) {
                        OpenPlayerStats(col[selIndex].name);
                        break;
                    }
                }
                if (rowSelect) {
                    // Picking a row takes the arrows; these put it away.
                    if (k == SDLK_UP || k == SDLK_DOWN || k == SDLK_LEFT || k == SDLK_RIGHT) {
                        MoveSelection(k);
                    } else if (k == SDLK_SPACE || k == SDLK_F1 || k == SDLK_RETURN || k == SDLK_KP_ENTER ||
                               k == SDLK_ESCAPE || k == SDLK_AC_BACK) {
                        rowSelect = false;
                        AudioMixer::Instance()->PlaySFX("cancel");
                    }
                    break;
                }
                if (k == SDLK_SPACE || k == SDLK_F1) {
                    // SPACE, or a pad's Y (F1 in menus): pick a row.
                    selColumn = 0;
                    selIndex = 0;
                    rowSelect = true;
                    AudioMixer::Instance()->PlaySFX(ClampSelection() ? "menu_change" : "cancel");
                    break;
                }
            }
            switch(e->key.key) {
                case SDLK_ESCAPE:
                case SDLK_AC_BACK:
                    if (awaitKeyType) {
                        // Cancel name entry - keep any previously entered name
                        awaitKeyType = false;
                        newName.clear();
                        menutext::Close();
                        SaveNewHighscores();
                    }
                    FrozenBubble::Instance()->currentState = TitleScreen;
                    break;
                case SDLK_RETURN:
                    if (awaitKeyType) {
                        FinishNameEntry();
                        break;
                    }
                    // In the world view ENTER presses the focused button.
                    if (viewWorld && curMode == 0) {
                        if (!HasWorldButton(worldButtonFocus)) worldButtonFocus = kWorldBtnAccount;
                        ActivateWorldButton(worldButtonFocus);
                        break;
                    }
                    FrozenBubble::Instance()->currentState = TitleScreen;
                    break;
                case SDLK_TAB:
                    // The world view's two buttons; anywhere else TAB is any
                    // other key, as it always was.
                    if (!awaitKeyType && viewWorld && curMode == 0) {
                        if (HasWorldButton(kWorldBtnBrowser)) {
                            worldButtonFocus = 1 - worldButtonFocus;
                            AudioMixer::Instance()->PlaySFX("menu_change");
                        }
                        break;
                    }
                    if (!awaitKeyType) FrozenBubble::Instance()->currentState = TitleScreen;
                    break;
                case SDLK_UP:
                case SDLK_DOWN:
                    // MY SCORES -> WORLD POINTS -> WORLD LEVEL, round and
                    // round (UP goes back). Browsing only, like LEFT/RIGHT.
                    if (!awaitKeyType && curMode == 0 && worldscores::Available()) {
                        const int step = e->key.key == SDLK_DOWN ? 1 : kScopeTabs - 1;
                        SetScopeTab((ScopeTab() + step) % kScopeTabs);
                        AudioMixer::Instance()->PlaySFX("menu_change");
                    }
                    break;
                case SDLK_LEFT:
                case SDLK_RIGHT:
                    // Cycle keyboard/gamepad -> mouse/touch -> both (RIGHT;
                    // LEFT goes back). Only while browsing (not while naming
                    // a new entry -- awaitKeyType's own panel has no use for
                    // L/R, and pendingHighscoreTrack already picks the table).
                    if (!awaitKeyType && curMode == 0) {
                        // masks 1, 2, 3 in that order
                        const int m = gameSettings->scoreTracks();
                        gameSettings->setScoreTracks(e->key.key == SDLK_RIGHT ? m % 3 + 1 : (m + 1) % 3 + 1);
                        AudioMixer::Instance()->PlaySFX("menu_change");
                    }
                    break;
                default:
                    if (!awaitKeyType) {
                        FrozenBubble::Instance()->currentState = TitleScreen;
                    }
                    break;
            }
            break;
        case SDL_EVENT_TEXT_INPUT:
            if (!awaitKeyType) break;
            {
                const size_t before = newName.size();
                menutext::Append(NewNameField(newName), e->text.text);
                NameEdited(before);
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e->button.button == SDL_BUTTON_LEFT && !awaitKeyType && curMode == 0) {
                float lx = 0.f, ly = 0.f;
                SDL_RenderCoordinatesFromWindow(rend, e->button.x, e->button.y, &lx, &ly);
                // This screen never got the swipe-back gesture other panels
                // have (FrozenBubble::HandleInput returns right after
                // forwarding to HandleInput for the Highscores state), so a
                // tap on nothing is its way back. See HandleTap.
                HandleTap(lx, ly);
            }
            break;
        case SDL_EVENT_FINGER_DOWN:
            if (!awaitKeyType && curMode == 0) {
                // tfinger is normalized against the window -- scale back up,
                // then let the renderer undo the letterbox, mirroring
                // FrozenBubble::TouchToLogical (frozenbubble.cpp) exactly.
                float lx = 0.f, ly = 0.f;
                SDL_Window *win = SDL_GetRenderWindow(rend);
                int ww = 0, wh = 0;
                if (win) SDL_GetWindowSize(win, &ww, &wh);
                if (ww > 0 && wh > 0) {
                    SDL_RenderCoordinatesFromWindow(rend, e->tfinger.x * (float)ww,
                                                     e->tfinger.y * (float)wh, &lx, &ly);
                } else {
                    lx = e->tfinger.x * 640.f;
                    ly = e->tfinger.y * 480.f;
                }
                HandleTap(lx, ly);
            }
            break;
    }
}

bool HighscoreManager::TapScoreTrackTab(float lx, float ly) {
    if (viewTournaments) return false;
    for (int track = 0; track < 2; track++) {
        SDL_Rect box = ScoreTrackTabRect(track);
        if (lx >= box.x && lx < box.x + box.w && ly >= box.y && ly < box.y + box.h) {
            // A toggle; the last one on stays on, since an empty screen
            // would only look broken.
            const int m = gameSettings->scoreTracks() ^ (1 << track);
            if (m == 0) {
                AudioMixer::Instance()->PlaySFX("cancel");
            } else {
                gameSettings->setScoreTracks(m);
                AudioMixer::Instance()->PlaySFX("menu_change");
            }
            return true;
        }
    }
    return false;
}
