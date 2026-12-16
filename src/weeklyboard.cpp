#include "weeklyboard.h"

#include <cstdlib>
#include <sstream>

namespace {

bool ParseInt(const std::string& s, int64_t& out) {
    if (s.empty() || s.size() > 18) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    out = std::strtoll(s.c_str(), nullptr, 10);
    return true;
}

std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    out.push_back(cur);
    return out;
}

// "nick=12,nick2=9" or "-" (empty).
bool ParseList(const std::string& field, std::vector<std::pair<std::string, int>>& out) {
    out.clear();
    if (field == "-") return true;
    for (const std::string& item : Split(field, ',')) {
        const size_t eq = item.find('=');
        int64_t n = 0;
        if (eq == std::string::npos || eq == 0 || !ParseInt(item.substr(eq + 1), n)) return false;
        out.emplace_back(item.substr(0, eq), static_cast<int>(n));
    }
    return true;
}

}  // namespace

bool WeeklyBoard::Parse(const std::string& payload) {
    std::istringstream in(payload);
    std::string week, w, l, p, me, lobby = "-", meLife = "-";
    if (!(in >> week >> w >> l >> p >> me)) return false;
    in >> lobby;   // optional sixth field; stays "-" if a server omits it
    in >> meLife;  // optional seventh field; lifetime "W,L,P" or "-"

    WeeklyBoard b;
    if (!ParseInt(week, b.weekStart)) return false;
    if (!ParseList(w, b.wins) || !ParseList(l, b.losses) || !ParseList(p, b.popped)) return false;
    if (me != "-") {
        const auto parts = Split(me, ',');
        int64_t v[6];
        if (parts.size() != 6) return false;
        for (int i = 0; i < 6; ++i)
            if (!ParseInt(parts[i], v[i])) return false;
        b.hasMine = true;
        b.myWins = static_cast<int>(v[0]);
        b.myLosses = static_cast<int>(v[1]);
        b.myPopped = static_cast<int>(v[2]);
        b.myWinsRank = static_cast<int>(v[3]);
        b.myLossesRank = static_cast<int>(v[4]);
        b.myPoppedRank = static_cast<int>(v[5]);
    }
    std::vector<std::pair<std::string, int>> ranks;
    if (!ParseList(lobby, ranks)) return false;
    for (const auto& r : ranks) b.lobbyWinsRank[r.first] = r.second;
    if (meLife != "-") {
        const auto parts = Split(meLife, ',');
        int64_t v[4] = {0, 0, 0, 0};
        if ((parts.size() == 3 || parts.size() == 4) && ParseInt(parts[0], v[0]) &&
            ParseInt(parts[1], v[1]) && ParseInt(parts[2], v[2]) &&
            (parts.size() == 3 || ParseInt(parts[3], v[3]))) {
            b.hasLifetime = true;
            b.lifeWins = static_cast<int>(v[0]);
            b.lifeLosses = static_cast<int>(v[1]);
            b.lifePopped = static_cast<int>(v[2]);
            b.lifeSpGames = static_cast<int>(v[3]);
        }
    }
    *this = b;
    return true;
}

int WeeklyBoard::Rank(const std::vector<std::pair<std::string, int>>& list, size_t i) {
    // The list is sorted highest-first, so everyone with a strictly higher
    // count comes before i; stop at the first entry that ties it.
    size_t first = i;
    while (first > 0 && list[first - 1].second == list[i].second) --first;
    return static_cast<int>(first) + 1;
}

bool PlayerStatsInfo::Parse(const std::string& payload) {
    if (payload == "-") {
        *this = PlayerStatsInfo{};
        valid = true;
        found = false;
        return true;
    }
    std::istringstream in(payload);
    std::string nm, wk, lf, tr;
    if (!(in >> nm >> wk >> lf >> tr)) return false;
    const auto wp = Split(wk, ',');
    const auto lp = Split(lf, ',');
    const auto tp = Split(tr, ',');
    if (wp.size() != 6 || lp.size() != 3 || tp.size() != 2) return false;
    int64_t wv[6], lv[3], tv[2];
    for (int i = 0; i < 6; ++i) if (!ParseInt(wp[i], wv[i])) return false;
    for (int i = 0; i < 3; ++i) if (!ParseInt(lp[i], lv[i])) return false;
    for (int i = 0; i < 2; ++i) if (!ParseInt(tp[i], tv[i])) return false;
    PlayerStatsInfo out;
    out.valid = true;
    out.found = true;
    out.name = nm;
    out.weekWins = static_cast<int>(wv[0]);
    out.weekLosses = static_cast<int>(wv[1]);
    out.weekPopped = static_cast<int>(wv[2]);
    out.weekWinsRank = static_cast<int>(wv[3]);
    out.weekLossesRank = static_cast<int>(wv[4]);
    out.weekPoppedRank = static_cast<int>(wv[5]);
    out.lifeWins = static_cast<int>(lv[0]);
    out.lifeLosses = static_cast<int>(lv[1]);
    out.lifePopped = static_cast<int>(lv[2]);
    out.tourWins = static_cast<int>(tv[0]);
    out.tourRunnerUps = static_cast<int>(tv[1]);
    std::string spStr;
    if (in >> spStr) {
        int64_t spv = 0;
        if (ParseInt(spStr, spv)) out.spGames = static_cast<int>(spv);
    }
    *this = out;
    return true;
}
