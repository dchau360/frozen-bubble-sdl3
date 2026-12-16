#include "mainmenu.h"
#include "networkclient.h"
#include "menulist.h"
#include "sdl3_compat.h"
#include "audiomixer.h"
#include <algorithm>
#include <ctime>

// The online lobby's "Weekly rankings" screen: the connected server's top
// players this week (Monday 00:00 UTC onward) by round wins, round losses and
// bubbles popped, plus the player's own line. Full-screen like the tournament
// view it sits beside, and reached the same way -- a row in the lobby
// (LobbyWeeklyIndex()). Data comes from fb-server's WEEKLY command
// (NetworkClient::RequestWeekly()), fetched on open and on Refresh.

namespace {
enum WeeklyButton { kWeeklyRefresh = 0, kWeeklyTournaments = 1, kWeeklyBack = 2, kWeeklyButtonCount = 3 };
}

int MainMenu::LobbyWeeklyIndex(size_t roomCount) const {
    // Always present, even against a server too old to answer WEEKLY -- the
    // screen says so itself. Keeping the row unconditional keeps every index
    // after it (the Discord row) fixed regardless of which server this is.
    return LobbyRoomListStart() + (int)roomCount;
}

void MainMenu::OpenWeekly() {
    showingWeekly = true;
    weeklyShowingPlayer = false;
    weeklySelection = kWeeklyBack;
    weeklyPlayerNames.clear();
    SDL_StopTextInput(SDL_GetKeyboardFocus());
    NetworkClient::Instance()->RequestWeekly();
}

void MainMenu::WeeklyPanelRender() {
    auto* net = NetworkClient::Instance();
    if (!net->IsConnected()) { showingWeekly = false; return; }
    auto* rend = const_cast<SDL_Renderer*>(renderer);
    menulist::SetDrawColor(rend, menulist::kDialogFill, 255);
    SDL_RenderClear(rend);
    panelText.UpdateStyle(13, TTF_STYLE_NORMAL);
    auto text = [&](const std::string& label, int x, int y, SDL_Color color = menulist::kText) {
        panelText.UpdateColor(color, menulist::kTextShadow);
        panelText.UpdateText(rend, label.c_str(), 0);
        panelText.UpdatePosition({x, y});
        SDL_FRect r = ToFRect(*panelText.Coords());
        SDL_RenderTexture(rend, panelText.Texture(), nullptr, &r);
    };
    auto textRight = [&](const std::string& label, int right, int y, SDL_Color color) {
        panelText.UpdateText(rend, label.c_str(), 0);
        text(label, right - panelText.Coords()->w, y, color);
    };

    text("RANKINGS & STATS", menulist::kBackBtn.x + menulist::kBackBtn.w + 12, 14, menulist::kGold);

    const WeeklyBoard& b = net->weekly;
    if (!net->WeeklySupported()) {
        text("This server doesn't have weekly rankings yet.", 18, 74);
        text("They appear once its operator updates fb-server.", 18, 98, menulist::kMuted);
    } else if (!net->weeklyLoaded) {
        text("Loading...", 18, 74, menulist::kMuted);
    } else {
        char sub[128];
        // Plain gmtime(): its shared static buffer is fine on the UI thread,
        // and it avoids gmtime_r/gmtime_s, which aren't both available on
        // every platform this builds for (MinGW declares neither by default).
        const time_t ws = (time_t)b.weekStart;
        char day[32] = "";
        if (const struct tm* tmv = gmtime(&ws))
            strftime(day, sizeof(day), "%b %d", tmv);
        snprintf(sub, sizeof(sub), "Week of %s  ·  resets Monday 00:00 UTC  ·  bots not counted", day);
        text(sub, 18, 40, menulist::kMuted);

        // A 1.6 server lists signed-in accounts as "nick#tag"; an older one,
        // or a connection that isn't signed in, lists bare nicks.
        const std::string me = net->accountId.empty()
            ? net->GetPlayerNick() : net->GetPlayerNick() + "#" + net->AccountTag();
        struct Column { const char* title; const std::vector<std::pair<std::string, int>>* list; };
        const Column cols[3] = {{"Round wins", &b.wins}, {"Round losses", &b.losses},
                                {"Bubbles popped", &b.popped}};
        weeklyPlayerNames.clear();
        struct RowTarget { std::string name; SDL_Rect rect; };
        std::vector<RowTarget> rowTargets;
        for (int c = 0; c < 3; ++c) {
            const int x = 18 + c * 208, w = 196;
            menulist::SetDrawColor(rend, menulist::kRowStripe, 255);
            SDL_FRect box{(float)x - 6, 68.f, (float)w, 250.f};
            SDL_RenderFillRect(rend, &box);
            text(cols[c].title, x, 72, menulist::kGold);
            const auto& list = *cols[c].list;
            if (list.empty()) text("Nobody yet", x, 100, menulist::kMuted);
            for (size_t i = 0; i < list.size() && i < 10; ++i) {
                const int y = 96 + (int)i * 22;
                const int targetIdx = kWeeklyButtonCount + static_cast<int>(weeklyPlayerNames.size());
                const bool focused = !weeklyShowingPlayer && weeklySelection == targetIdx;
                SDL_Rect rowRect{x - 4, y - 1, w - 4, 20};
                if (focused) {
                    menulist::SetDrawColor(rend, menulist::kButtonFocus, 255);
                    auto rf = ToFRect(rowRect);
                    SDL_RenderFillRect(rend, &rf);
                }
                const SDL_Color col = focused ? menulist::kGold : (list[i].first == me ? menulist::kGold : menulist::kText);
                char left[48];
                snprintf(left, sizeof(left), "%2d. %s", WeeklyBoard::Rank(list, i), list[i].first.c_str());
                text(left, x, y, col);
                textRight(std::to_string(list[i].second), x + w - 14, y, col);
                weeklyPlayerNames.push_back(list[i].first);
                rowTargets.push_back({list[i].first, rowRect});
            }
        }

        char mine[160];
        auto rank = [](int r) { return r > 0 ? "#" + std::to_string(r) : std::string("-"); };
        if (b.hasMine) {
            snprintf(mine, sizeof(mine), "This week: %d wins (%s)  ·  %d losses (%s)  ·  %d popped (%s)",
                     b.myWins, rank(b.myWinsRank).c_str(), b.myLosses, rank(b.myLossesRank).c_str(),
                     b.myPopped, rank(b.myPoppedRank).c_str());
        } else {
            snprintf(mine, sizeof(mine), "This week: no rounds finished yet.");
        }
        text(mine, 18, 329, b.hasMine ? menulist::kGold : menulist::kMuted);
        char life[160];
        if (b.hasLifetime) {
            snprintf(life, sizeof(life), "Lifetime:  %d wins  ·  %d losses  ·  %d popped  ·  %d solo games",
                     b.lifeWins, b.lifeLosses, b.lifePopped, b.lifeSpGames);
        } else if (b.hasMine) {
            snprintf(life, sizeof(life), "Lifetime:  %d wins  ·  %d losses  ·  %d popped (this server)",
                     b.myWins, b.myLosses, b.myPopped);
        } else {
            snprintf(life, sizeof(life), "Lifetime:  no rounds recorded yet.");
        }
        text(life, 18, 353, b.hasLifetime || b.hasMine ? menulist::kText : menulist::kMuted);
    }

    // Three buttons, keyboard focus drawn as the highlighted one (CLAUDE.md's
    // input-parity checklist: a choice between several must show which is
    // focused, not leave it to be inferred).
    static const char* kLabels[kWeeklyButtonCount] = {"Refresh", "Tournaments", "Back to lobby"};
    const int totalTargets = kWeeklyButtonCount + (weeklyShowingPlayer ? 0 : static_cast<int>(weeklyPlayerNames.size()));
    weeklySelection = std::clamp(weeklySelection, 0, std::max(0, totalTargets - 1));
    BeginPanelTapRows(&weeklySelection);
    if (!weeklyShowingPlayer) {
        for (int i = 0; i < kWeeklyButtonCount; ++i) {
            SDL_Rect r = {18 + i * 153, 396, 146, 26};
            const bool sel = i == weeklySelection;
            menulist::SetDrawColor(rend, sel ? menulist::kButtonFocus : menulist::kButtonFill, 255);
            auto fr = ToFRect(r);
            SDL_RenderFillRect(rend, &fr);
            text(kLabels[i], r.x + 7, r.y + 3, sel ? menulist::kGold : menulist::kText);
            AddPanelTapRow(i, r);
        }
        // Register every visible player row as a tap target (indices kWeeklyButtonCount..).
        int rIdx = 0;
        for (int c = 0; c < 3; ++c) {
            const int x = 18 + c * 208, w = 196;
            const auto* list = c == 0 ? &b.wins : c == 1 ? &b.losses : &b.popped;
            for (size_t i = 0; i < list->size() && i < 10; ++i) {
                const int y = 96 + (int)i * 22;
                AddPanelTapRow(kWeeklyButtonCount + rIdx++, {x - 4, y - 1, w - 4, 20});
            }
        }
    } else {
        menulist::SetDrawColor(rend, menulist::kDialogFill, 245);
        SDL_FRect card{90.f, 120.f, 460.f, 200.f};
        SDL_RenderFillRect(rend, &card);
        menulist::SetDrawColor(rend, menulist::kGold, 255);
        SDL_RenderRect(rend, &card);
        const std::string heading = net->playerStats.found ? net->playerStats.name : net->playerStatsQuery;
        text(heading, 112, 138, menulist::kGold);
        if (!net->playerStatsLoaded) {
            text("Loading stats...", 112, 178, menulist::kMuted);
        } else if (!net->playerStats.found) {
            text("No recorded stats for this player yet.", 112, 178, menulist::kMuted);
        } else {
            const auto& ps = net->playerStats;
            auto rk = [](int r) { return r > 0 ? " (#" + std::to_string(r) + ")" : std::string(""); };
            char buf1[160], buf2[160], buf3[160];
            snprintf(buf1, sizeof(buf1), "This week: %d wins%s · %d losses%s · %d popped%s",
                     ps.weekWins, rk(ps.weekWinsRank).c_str(),
                     ps.weekLosses, rk(ps.weekLossesRank).c_str(),
                     ps.weekPopped, rk(ps.weekPoppedRank).c_str());
            snprintf(buf2, sizeof(buf2), "Lifetime:  %d wins · %d losses · %d popped · %d solo",
                     ps.lifeWins, ps.lifeLosses, ps.lifePopped, ps.spGames);
            snprintf(buf3, sizeof(buf3), "Tournaments (last 20): %d win%s · %d runner-up%s",
                     ps.tourWins, ps.tourWins == 1 ? "" : "s",
                     ps.tourRunnerUps, ps.tourRunnerUps == 1 ? "" : "s");
            text(buf1, 112, 174, menulist::kText);
            text(buf2, 112, 202, menulist::kGold);
            text(buf3, 112, 230, menulist::kText);
        }
        SDL_Rect closeBtn{247, 276, 146, 26};
        menulist::SetDrawColor(rend, menulist::kButtonFocus, 255);
        auto cfr = ToFRect(closeBtn);
        SDL_RenderFillRect(rend, &cfr);
        text("Close", closeBtn.x + 52, closeBtn.y + 3, menulist::kGold);
        AddPanelTapRow(0, closeBtn);
    }
    menulist::DrawFooterHint(rend, panelText,
        weeklyShowingPlayer ? "ENTER / A / ESC / B: CLOSE"
                            : "ARROWS: MOVE   ENTER / TAP: PLAYER STATS   ESC / B: BACK");
    panelText.UpdateStyle(15, TTF_STYLE_NORMAL);
}

bool MainMenu::WeeklyPanelKey(SDL_Event* e) {
    if (!showingWeekly || e->type != SDL_EVENT_KEY_DOWN) return false;
    const auto key = e->key.key;
    if (weeklyShowingPlayer) {
        if (key == SDLK_ESCAPE || key == SDLK_RETURN || key == SDLK_SPACE) {
            weeklyShowingPlayer = false;
            weeklySelection = kWeeklyBack;
        }
        return true;
    }
    const int total = kWeeklyButtonCount + static_cast<int>(weeklyPlayerNames.size());
    if (key == SDLK_ESCAPE) {
        showingWeekly = false;
    } else if (key == SDLK_LEFT || key == SDLK_UP) {
        weeklySelection = (weeklySelection + total - 1) % total;
    } else if (key == SDLK_RIGHT || key == SDLK_DOWN || key == SDLK_TAB) {
        weeklySelection = (weeklySelection + 1) % total;
    } else if (key == SDLK_RETURN || key == SDLK_SPACE) {
        AudioMixer::Instance()->PlaySFX("menu_selected");
        if (weeklySelection == kWeeklyRefresh) {
            NetworkClient::Instance()->RequestWeekly();
        } else if (weeklySelection == kWeeklyTournaments) {
            showingWeekly = false;
            OpenTournament(0);
            tournamentShowingHistory = true;
            NetworkClient::Instance()->TournamentCommand("HISTORY");
        } else if (weeklySelection == kWeeklyBack) {
            showingWeekly = false;
        } else {
            const int pIdx = weeklySelection - kWeeklyButtonCount;
            if (pIdx >= 0 && pIdx < static_cast<int>(weeklyPlayerNames.size())) {
                weeklyShowingPlayer = true;
                NetworkClient::Instance()->RequestPlayerStats(weeklyPlayerNames[pIdx]);
            }
        }
    }
    return true;
}
