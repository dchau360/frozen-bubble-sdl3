#include "mainmenu.h"
#include "networkclient.h"
#include "menulist.h"
#include "sdl3_compat.h"
#include "platform.h"
#include <algorithm>

void MainMenu::OpenTournament(int id) {
    showingTournament = true;
    tournamentViewId = id;
    tournamentShowingHistory = false;
    tournamentSelection = tournamentSection = 0;
    tournamentConfirm = false;
    tournamentButtons.clear();
    SDL_StopTextInput(SDL_GetKeyboardFocus());
    NetworkClient* net = NetworkClient::Instance();
    if (id) {
        net->TournamentCommand("WATCH " + std::to_string(id));
    } else {
        net->TournamentCommand("LIST");
        net->TournamentCommand("HISTORY");
    }
}

int MainMenu::LobbyTournamentIndex() const {
    // Fixed at slot 2, right under Create Game Room (2026-09-11 relayout --
    // it used to trail the room list and Discord row in the right sidebar,
    // but the organizer feature belongs beside the other room-management
    // action, not sharing a scrolling list with the "Online" player sidebar
    // that had nothing to do with it).
    auto* net = NetworkClient::Existing();
    return net && net->tournaments.supported ? 2 : -1;
}

std::vector<TournamentListing> MainMenu::LobbyJoinableTournaments() const {
    // Which tournaments get a "join this tournament" row between "Create
    // Tournament" and the room list (2026-09-11, user feedback: a tournament
    // that already exists should show up in the room list, not require a
    // trip into a separate browse screen to discover). A tournament that has
    // already finished or been cancelled is excluded -- it isn't joinable,
    // and the coordinator drops it entirely once RETAIN_SECONDS passes
    // (server/tournament.c), so a dead entry here would be a tap that does
    // nothing useful.
    std::vector<TournamentListing> out;
    auto* net = NetworkClient::Existing();
    if (!net || !net->tournaments.supported) return out;
    for (const auto& item : net->tournaments.list)
        if (item.state == "registration" || item.state == "running") out.push_back(item);
    return out;
}

int MainMenu::LobbyTournamentListCount() const {
    return (int)LobbyJoinableTournaments().size();
}

int MainMenu::LobbyRoomListStart() const {
    return LobbyTournamentIndex() >= 0 ? 3 + LobbyTournamentListCount() : 2;
}

void MainMenu::TournamentPanelRender() {
    auto* net = NetworkClient::Instance();
    if (!net->IsConnected()) { showingTournament = false; return; }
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
    auto textRight = [&](const std::string& label, int right, int y, SDL_Color color = menulist::kText) {
        panelText.UpdateText(rend, label.c_str(), 0);
        text(label, right - panelText.Coords()->w, y, color);
    };
    const auto* s = net->tournaments.Find(tournamentViewId);
    // A create/join response brings its participant to the newly received view.
    if (!tournamentViewId && net->tournaments.ActiveId()) {
        tournamentViewId = net->tournaments.ActiveId();
        s = net->tournaments.Find(tournamentViewId);
    }
    tournamentButtons.clear();
    text(tournamentConfiguring ? "CREATE TOURNAMENT" : tournamentShowingHistory ? "RECENT TOURNAMENT RESULTS" : s ? "TOURNAMENT #" + std::to_string(s->id) : "ONLINE TOURNAMENTS",
         menulist::kBackBtn.x + menulist::kBackBtn.w + 12, 14, menulist::kGold);

    // Per-button explicit rectangles built alongside tournamentButtons so every
    // screen gets its own tailored layout instead of cramming into one bottom bar.
    std::vector<SDL_Rect> btnRects;
    std::vector<std::string> btnRightLabels;
    auto pushBtn = [&](const std::string& label, const std::string& cmd, const SDL_Rect& rect,
                       const std::string& rightLabel = "") {
        tournamentButtons.push_back({label, cmd});
        btnRects.push_back(rect);
        btnRightLabels.push_back(rightLabel);
    };

    if (tournamentConfiguring) {
        text("Choose a ruleset — locked in for every match once created", 28, 45, menulist::kMuted);
        struct SettingRow { std::string label, value, cmd; };
        std::vector<SettingRow> rows;
        rows.push_back({"Game mode", GameModeName(netGameMode), "CFG_MODE"});
        if (netGameMode == GameMode::Race) {
            rows.push_back({"Race target", std::to_string(RaceTargetAt(netRaceTargetIndex)) + " bubbles", "CFG_MODE_VAL"});
        } else if (netGameMode == GameMode::Timed) {
            const int secs = TimedSecondsAt(netTimedSecondsIndex);
            char tbuf[32];
            snprintf(tbuf, sizeof(tbuf), "%d:%02d", secs / 60, secs % 60);
            rows.push_back({"Time limit", tbuf, "CFG_MODE_VAL"});
        }
        rows.push_back({"Attack bubbles", AttackModeName(netAttackMode), "CFG_ATTACK"});
        rows.push_back({"Chain reaction", chainReactionEnabled ? "ON" : "OFF", "CFG_CHAIN"});
        rows.push_back({"Aim guide", tournamentAimGuide ? "ON" : "OFF", "CFG_AIM"});
        rows.push_back({"Bubble colors", std::to_string(tournamentColors), "CFG_COLORS"});

        const int rowY0 = 76;
        const int rowStep = 40;
        for (size_t i = 0; i < rows.size(); ++i) {
            pushBtn(rows[i].label, rows[i].cmd, {28, rowY0 + static_cast<int>(i) * rowStep, 584, 34},
                    "<  " + rows[i].value + "  >");
        }
        text("Single elimination · 4–16 human players · First to 2 wins per match", 28, 356, menulist::kMuted);
        pushBtn("Create tournament", "CFG_CONFIRM", {28, 394, 210, 28});
        pushBtn("Back", "CFG_BACK", {252, 394, 146, 28});
    } else if (tournamentShowingHistory) {
        text("Latest 20 completed tournaments · Winner & players", 18, 45, menulist::kMuted);
        if (net->tournaments.history.empty()) {
            menulist::SetDrawColor(rend, menulist::kRowStripe, 255);
            SDL_FRect emptyBox{18.f, 84.f, 604.f, 84.f};
            SDL_RenderFillRect(rend, &emptyBox);
            menulist::SetDrawColor(rend, menulist::kRowRim, 255);
            SDL_RenderRect(rend, &emptyBox);
            text("No completed tournaments yet.", 36, 116, menulist::kMuted);
        } else {
            const size_t shown = std::min<size_t>(net->tournaments.history.size(), 20);
            for (size_t i = 0; i < shown; ++i) {
                const auto& h = net->tournaments.history[i];
                const int col = static_cast<int>(i / 10);
                const int row = static_cast<int>(i % 10);
                const int x = 18 + col * 308;
                const int y = 74 + row * 31;
                menulist::SetDrawColor(rend, row % 2 ? menulist::kRowStripe : menulist::kDialogFill, 255);
                SDL_FRect r{static_cast<float>(x), static_cast<float>(y), 296.0f, 27.0f};
                SDL_RenderFillRect(rend, &r);
                menulist::SetDrawColor(rend, i == 0 ? menulist::kGold : menulist::kRowRim, 255);
                SDL_RenderRect(rend, &r);
                std::string label = "#" + std::to_string(h.id) + " " + (h.champion.empty() ? "—" : h.champion);
                if (!h.runnerUp.empty()) label += " vs " + h.runnerUp;
                text(label, x + 7, y + 4, i == 0 ? menulist::kGold : menulist::kText);
                textRight(std::to_string(h.count) + "p", x + 289, y + 4, menulist::kMuted);
            }
        }
        pushBtn("Refresh", "HISTORY", {18, 396, 146, 26});
        pushBtn("Back", "HIST_BACK", {171, 396, 146, 26});
    } else if (!s) {
        text("Single elimination · 4–16 players · First to 2 wins", 18, 45, menulist::kMuted);
        if (net->tournaments.list.empty()) {
            menulist::SetDrawColor(rend, menulist::kRowStripe, 255);
            SDL_FRect emptyBox{18.f, 84.f, 604.f, 110.f};
            SDL_RenderFillRect(rend, &emptyBox);
            menulist::SetDrawColor(rend, menulist::kRowRim, 255);
            SDL_RenderRect(rend, &emptyBox);
            text("No active tournaments right now.", 36, 114, menulist::kText);
            text("Select Create tournament below to open a 4–16 player bracket.", 36, 144, menulist::kMuted);
        } else {
            for (size_t i = 0; i < net->tournaments.list.size(); ++i) {
                const auto& item = net->tournaments.list[i];
                const std::string badge = item.state == "registration" ? "OPEN"
                                        : item.state == "running" ? "LIVE"
                                        : item.state == "complete" ? "DONE" : "CANCELLED";
                pushBtn("#" + std::to_string(item.id) + "  " + item.owner + "'s tournament",
                        "VIEW " + std::to_string(item.id),
                        {18, 78 + static_cast<int>(i) * 36, 604, 31},
                        std::to_string(item.count) + " / 16  ·  " + badge);
            }
        }
        pushBtn("Create tournament", "CONFIGURE", {18, 396, 146, 26});
        pushBtn("Recent results", "SHOW_HISTORY", {171, 396, 146, 26});
        pushBtn("Refresh", "LIST", {324, 396, 146, 26});
        pushBtn("Back to lobby", "CLOSE", {477, 396, 146, 26});
    } else {
        std::string status = s->state;
        if (s->champion) status = "Champion: " + s->Name(s->champion);
        else if (const auto* mine = s->MyMatch()) {
            int remaining = mine->remaining;
            auto when = net->tournamentReceivedAt.find(s->id);
            if (when != net->tournamentReceivedAt.end()) remaining = std::max(0, remaining - static_cast<int>((SDL_GetTicks() - when->second) / 1000));
            status = "Your match: " + mine->state;
            if (remaining) status += " · " + std::to_string(remaining) + "s";
            if (mine->state == "disputed") status += " · Awaiting operator";
        } else if (s->state == "running") status = "Following bracket · Waiting for this stage";
        else if (s->state == "registration") {
            const int n = static_cast<int>(s->entrants.size());
            if (n < 4) {
                status = std::to_string(n) + " / 16 players · Need " + std::to_string(4 - n) + " more to start";
            } else {
                const int slots = n <= 4 ? 4 : n <= 8 ? 8 : 16;
                status = std::to_string(n) + " / 16 players · " + std::to_string(slots) + "-player bracket ready";
            }
        }
        text(status, 18, 45, menulist::kGold);
        if (s->state == "registration") {
            text("Seated entrants (organizer starts when ready)", 18, 74, menulist::kMuted);
            for (int i = 0; i < 16; ++i) {
                const int col = i / 8;
                const int row = i % 8;
                const int x = 18 + col * 308;
                const int y = 100 + row * 30;
                const bool filled = i < static_cast<int>(s->entrants.size());
                const bool isSelf = filled && s->entrants[i].id == s->self;
                menulist::SetDrawColor(rend, isSelf ? menulist::kRowMine
                                            : filled ? menulist::kRowStripe
                                            : menulist::kDialogFill, 255);
                SDL_FRect slot{static_cast<float>(x), static_cast<float>(y), 296.f, 26.f};
                SDL_RenderFillRect(rend, &slot);
                menulist::SetDrawColor(rend, isSelf ? menulist::kGold : menulist::kRowRim, filled ? 255 : 120);
                SDL_RenderRect(rend, &slot);
                const std::string idx = std::to_string(i + 1) + ".";
                if (filled) {
                    const auto& e = s->entrants[i];
                    text(idx + " " + e.nick, x + 8, y + 4, isSelf ? menulist::kGold : menulist::kText);
                    if (e.id == s->owner) textRight("HOST", x + 288, y + 4, menulist::kGold);
                } else {
                    text(idx + " Open slot", x + 8, y + 4, menulist::kMuted);
                }
            }
            text("Ruleset locked in by organizer · First to 2 wins · Leaving forfeits", 18, 354, menulist::kMuted);
        } else {
            auto card = [&](const TournamentMatch& m, int x, int y, int w) {
                const bool mine = s->self && (m.a == s->self || m.b == s->self);
                menulist::SetDrawColor(rend, mine ? menulist::kRowMine : menulist::kRowStripe, 255);
                SDL_FRect r{static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), 62.f};
                SDL_RenderFillRect(rend, &r);
                menulist::SetDrawColor(rend, mine ? menulist::kGold : menulist::kRowRim, 255);
                SDL_RenderRect(rend, &r);
                // Divider between the two player rows and the compact status footer.
                menulist::SetDrawColor(rend, menulist::kRowRim, 140);
                SDL_RenderLine(rend, static_cast<float>(x + 4), static_cast<float>(y + 42),
                               static_cast<float>(x + w - 4), static_cast<float>(y + 42));
                const bool aWon = m.winsA == 2;
                const bool bWon = m.winsB == 2;
                const SDL_Color colA = (aWon || (s->self && m.a == s->self)) ? menulist::kGold : menulist::kText;
                const SDL_Color colB = (bWon || (s->self && m.b == s->self)) ? menulist::kGold : menulist::kText;
                text(s->Name(m.a), x + 7, y + 3, colA);
                textRight(std::to_string(m.winsA), x + w - 8, y + 3, colA);
                text(s->Name(m.b), x + 7, y + 22, colB);
                textRight(std::to_string(m.winsB), x + w - 8, y + 22, colB);
                text("#" + std::to_string(m.id) + " · " + m.state, x + 7, y + 44, menulist::kMuted);
            };
            if (s->matches.size() <= 7) {
                const int numStages = s->matches.size() == 3 ? 2 : 3;
                const char* labels3[] = {"Quarterfinals", "Semifinals", "Final"};
                const char* labels2[] = {"Semifinals", "Final"};
                const char* const* labels = numStages == 3 ? labels3 : labels2;
                const int colW = numStages == 2 ? 240 : 196;
                const int colX0 = numStages == 2 ? 58 : 12;
                const int colStep = numStages == 2 ? 284 : 209;
                for (int stage = 0; stage < numStages; ++stage) {
                    const int cx = colX0 + stage * colStep;
                    text(labels[stage], cx + 4, 80, menulist::kMuted);
                    int row = 0, count = (static_cast<int>(s->matches.size()) + 1) / 2 >> stage;
                    std::vector<int> midYs;
                    for (const auto& m : s->matches) if (m.stage == stage) {
                        const int y = 108 + (row++ * 2 + 1) * 264 / (count * 2) - 31;
                        card(m, cx, y, colW);
                        midYs.push_back(y + 31);
                    }
                    // Draw proper tree connectors from pairs of matches to the next stage.
                    if (stage < numStages - 1) {
                        menulist::SetDrawColor(rend, menulist::kRowEdge, 255);
                        const float xOut = static_cast<float>(cx + colW);
                        const float xNext = static_cast<float>(colX0 + (stage + 1) * colStep);
                        const float xMid = (xOut + xNext) * 0.5f;
                        for (size_t k = 0; k + 1 < midYs.size(); k += 2) {
                            const float y1 = static_cast<float>(midYs[k]);
                            const float y2 = static_cast<float>(midYs[k + 1]);
                            const float ym = (y1 + y2) * 0.5f;
                            SDL_RenderLine(rend, xOut, y1, xMid, y1);
                            SDL_RenderLine(rend, xOut, y2, xMid, y2);
                            SDL_RenderLine(rend, xMid, y1, xMid, y2);
                            SDL_RenderLine(rend, xMid, ym, xNext, ym);
                        }
                    }
                }
            } else {
                // 16-player bracket: clickable section tabs across the top + 2x2 match cards.
                const int section = tournamentSection % 5;
                const int stage = section < 2 ? 0 : section - 1;
                const int start = section == 1 ? 4 : 0;
                const char* tabLabels[] = {"R16 1–4", "R16 5–8", "Quarterfinals", "Semifinals", "Final"};
                for (int t = 0; t < 5; ++t) {
                    const int tx = 18 + t * 122;
                    pushBtn(tabLabels[t], "SECTION_" + std::to_string(t), {tx, 76, 116, 24});
                }
                int index = 0, row = 0;
                for (const auto& m : s->matches) if (m.stage == stage) {
                    if (index++ < start || row >= 4) continue;
                    card(m, 18 + (row % 2) * 306, 118 + (row / 2) * 108, 291);
                    ++row;
                }
                if (stage > 0) text("Winners advance from the previous round", 18, 350, menulist::kMuted);
            }
        }
        auto actions = TournamentActions(s, net->tournaments.ActiveId() && net->tournaments.ActiveId() != s->id);
        for (size_t i = 0; i < actions.size(); ++i) {
            pushBtn(actions[i].label, actions[i].command,
                    {18 + static_cast<int>(i % 4) * 153, 396 + static_cast<int>(i / 4) * 29, 146, 26});
        }
    }
    if (tournamentConfirm) {
        menulist::SetDrawColor(rend, menulist::kDialogFill, 245);
        SDL_FRect overlay{90.f, 130.f, 460.f, 180.f};
        SDL_RenderFillRect(rend, &overlay);
        menulist::SetDrawColor(rend, menulist::kGold, 255);
        SDL_RenderRect(rend, &overlay);
        text("Withdraw from this tournament?", 130, 164, menulist::kGold);
        text("An active match will be forfeited.", 130, 198);
        tournamentButtons.clear();
        btnRects.clear();
        btnRightLabels.clear();
        pushBtn("Stay", "STAY", {150, 256, 150, 28});
        pushBtn("Withdraw", "LEAVE " + std::to_string(tournamentViewId), {340, 256, 150, 28});
    }
    tournamentSelection = std::clamp(tournamentSelection, 0, std::max(0, static_cast<int>(tournamentButtons.size()) - 1));
    BeginPanelTapRows(&tournamentSelection);
    for (size_t i = 0; i < tournamentButtons.size(); ++i) {
        const SDL_Rect& r = btnRects[i];
        const bool sel = i == static_cast<size_t>(tournamentSelection);
        const bool isActiveTab = tournamentButtons[i].command == ("SECTION_" + std::to_string(tournamentSection % 5));
        menulist::SetDrawColor(rend, sel ? menulist::kButtonFocus
                                    : isActiveTab ? menulist::kSelFill
                                    : menulist::kButtonFill, 255);
        auto fr = ToFRect(r);
        SDL_RenderFillRect(rend, &fr);
        menulist::SetDrawColor(rend, (sel || isActiveTab) ? menulist::kGold : menulist::kRowRim, 220);
        SDL_RenderRect(rend, &fr);
        const int ty = r.y + (r.h - 18) / 2;
        text(tournamentButtons[i].label, r.x + 8, ty, (sel || isActiveTab) ? menulist::kGold : menulist::kText);
        if (!btnRightLabels[i].empty())
            textRight(btnRightLabels[i], r.x + r.w - 10, ty, sel ? menulist::kGold : menulist::kMuted);
        AddPanelTapRow(static_cast<int>(i), r);
    }
    if (!net->tournamentError.empty()) {
        std::string error = net->tournamentError;
        std::replace(error.begin(), error.end(), '_', ' ');
        text(error, 18, 430, menulist::kBad);
    }
    menulist::DrawFooterHint(rend, panelText,
        tournamentConfiguring
            ? "UP/DOWN: MOVE   LEFT/RIGHT: CHANGE   ENTER / A: SELECT   ESC / B: BACK"
            : "ARROWS / D-PAD: MOVE   ENTER / A: SELECT   ESC / B: BACK");
    panelText.UpdateStyle(15, TTF_STYLE_NORMAL);
}

bool MainMenu::TournamentPanelKey(SDL_Event* e) {
    if (!showingTournament || e->type != SDL_EVENT_KEY_DOWN) return false;
    const auto key = e->key.key;
    const int count = static_cast<int>(tournamentButtons.size());
    if (key == SDLK_ESCAPE) {
        if (tournamentConfirm) { tournamentConfirm = false; tournamentSelection = 0; }
        else if (tournamentConfiguring) { tournamentConfiguring = false; tournamentSelection = 0; }
        else if (tournamentShowingHistory) { tournamentShowingHistory = false; tournamentSelection = 0; }
        else if (tournamentViewId) {
            NetworkClient::Instance()->TournamentCommand("WATCH 0");
            tournamentViewId = 0;
            showingTournament = false;
        }
        else showingTournament = false;
        return true;
    }
    // In Create Tournament setup, LEFT/RIGHT step the focused setting's value directly.
    if (tournamentConfiguring && !tournamentConfirm && count &&
        (key == SDLK_LEFT || key == SDLK_RIGHT)) {
        const bool forward = (key == SDLK_RIGHT);
        const auto cmd = tournamentButtons[std::clamp(tournamentSelection, 0, count - 1)].command;
        if (cmd == "CFG_MODE") { StepNetGameMode(forward); return true; }
        if (cmd == "CFG_MODE_VAL") { StepNetModeValue(forward); return true; }
        if (cmd == "CFG_ATTACK") { netAttackMode = forward ? NextAttackMode(netAttackMode) : PrevAttackMode(netAttackMode); return true; }
        if (cmd == "CFG_CHAIN") { chainReactionEnabled = !chainReactionEnabled; return true; }
        if (cmd == "CFG_AIM") { tournamentAimGuide = !tournamentAimGuide; return true; }
        if (cmd == "CFG_COLORS") {
            if (forward) { if (++tournamentColors > 8) tournamentColors = 2; }
            else { if (--tournamentColors < 2) tournamentColors = 8; }
            return true;
        }
    }
    if ((key == SDLK_UP || key == SDLK_LEFT) && count) tournamentSelection = (tournamentSelection + count - 1) % count;
    else if ((key == SDLK_DOWN || key == SDLK_RIGHT || key == SDLK_TAB) && count) tournamentSelection = (tournamentSelection + 1) % count;
    else if ((key == SDLK_RETURN || key == SDLK_SPACE) && count) {
        auto* net = NetworkClient::Instance();
        const auto command = tournamentButtons[std::clamp(tournamentSelection, 0, count - 1)].command;
        if (command == "CLOSE" || command == "BACK") {
            if (tournamentViewId) net->TournamentCommand("WATCH 0");
            tournamentViewId = 0;
            showingTournament = false;
        }
        else if (command == "SECTION") { ++tournamentSection; }
        else if (command.compare(0, 8, "SECTION_") == 0) { tournamentSection = std::stoi(command.substr(8)); }
        else if (command == "STAY") { tournamentConfirm = false; tournamentSelection = 0; }
        else if (command.compare(0, 9, "WITHDRAW ") == 0) { tournamentConfirm = true; tournamentSelection = 0; }
        else if (command.compare(0, 5, "VIEW ") == 0) OpenTournament(std::stoi(command.substr(5)));
        else if (command == "CONFIGURE") {
            tournamentConfiguring = true; tournamentSelection = 0;
            tournamentColors = playerColorCounts[0];
            tournamentAimGuide = playerAimGuide[0];
        }
        else if (command == "SHOW_HISTORY") {
            tournamentShowingHistory = true;
            tournamentSelection = 0;
            net->TournamentCommand("HISTORY");
        }
        else if (command == "HIST_BACK") { tournamentShowingHistory = false; tournamentSelection = 0; }
        else if (command == "LIST") {
            net->TournamentCommand("LIST");
            net->TournamentCommand("HISTORY");
        }
        else if (command == "CFG_BACK") { tournamentConfiguring = false; tournamentSelection = 0; }
        else if (command == "CFG_MODE") { StepNetGameMode(true); }
        else if (command == "CFG_MODE_VAL") { StepNetModeValue(true); }
        else if (command == "CFG_ATTACK") { netAttackMode = NextAttackMode(netAttackMode); }
        else if (command == "CFG_CHAIN") { chainReactionEnabled = !chainReactionEnabled; }
        else if (command == "CFG_AIM") { tournamentAimGuide = !tournamentAimGuide; }
        else if (command == "CFG_COLORS") { if (++tournamentColors > 8) tournamentColors = 2; }
        else if (command == "CFG_CONFIRM") {
            const int colors[5] = {tournamentColors, tournamentColors, tournamentColors, tournamentColors, tournamentColors};
            const bool noCompress[5] = {false, false, false, false, false};
            const bool aim[5] = {tournamentAimGuide, tournamentAimGuide, tournamentAimGuide, tournamentAimGuide, tournamentAimGuide};
            const int teams[5] = {0, 0, 0, 0, 0};
            std::string blob = NetworkClient::BuildOptionsBlob(chainReactionEnabled, /*continueWhenLeave=*/true,
                /*singleTarget=*/false, /*victoriesLimit=*/1, colors, noCompress, aim, /*mouseEnabled=*/false,
                netGameMode, RaceTargetAt(netRaceTargetIndex), TimedSecondsAt(netTimedSecondsIndex),
                netAttackMode, teams, /*teamCount=*/2);
            net->TournamentCommand("CREATE " + blob);
            SaveHostDefaults();
            tournamentConfiguring = false; tournamentSelection = 0;
        }
        else {
            net->TournamentCommand(command);
            if (command.compare(0, 6, "LEAVE ") == 0) { tournamentConfirm = false; tournamentSelection = 0; }
        }
    }
    return true;
}
