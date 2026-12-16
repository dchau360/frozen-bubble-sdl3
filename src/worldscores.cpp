#include "worldscores.h"

#include "gamesettings.h"
#include "platform.h"
#include "playeraccount.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <vector>

#include "linetransport.h"

#ifdef __WASM_PORT__
#include <emscripten.h>
#endif

namespace worldscores {
namespace {

constexpr int kNativePort = 1511;
constexpr Uint64 kSessionTimeoutMs = 12000;
// After a failed send, wait this long before trying again on our own.
constexpr Uint64 kRetryAfterMs = 60000;
// The server's own protocol minor that has HISCORE/HISCORES, and SETPIN/LINKPIN.
constexpr int kMinProtoMinor = 7;
constexpr int kPinProtoMinor = 8;

struct Run {
    int level = 0;
    int timeMs = 0;
    int points = 0;  // most-points boards only
    int shots = 0;   // shots the run had taken (0 = not counted)
    std::string version;  // game version (e.g. APP_VERSION); empty = unknown
    std::string os;       // OS version token (e.g. OsVersion()); empty = unknown
};

// The server's order (hiscores.c better()): points first on a most-points
// board, then level, then time.
bool Better(int board, const Run& a, const Run& b) {
    if (board >= kTracks && a.points != b.points) return a.points > b.points;
    if (a.level != b.level) return a.level > b.level;
    return a.timeMs < b.timeMs;
}

std::string testHost;
int testPort = 0;
bool testMode = false;

Run pending[kBoards];
int pendingSpGames = 0;
bool pendingLoaded = false;

WorldBoard boards[kBoards];
std::vector<TournamentHistoryEntry> tourHistory;
PlayerStatsInfo playerStats;
std::string playerStatsQuery;
bool playerStatsWanted = false;
bool playerStatsLoading = false;
Status status = Status::Idle;
DeleteStatus deleteStatus = DeleteStatus::Idle;
std::string deleteError;
bool deleteWanted = false;  // asked while another session was in flight
enum class PinAction { None, Set, Link, PlayerStats };
PinStatus pinStatus = PinStatus::Idle;
std::string pinMessage;
PinAction pinWanted = PinAction::None;  // asked while another session was in flight
std::string pinName, pinCode;
// The id the server last answered AUTHSIG with: this device's own, or the
// account a PIN linked it to. Empty until a session has signed in.
// signedInFor is this device's own id at the time, so a code typed in or a
// new account since then makes it stale.
std::string signedInId, signedInFor;
void NoteSignedIn(const std::string& id) {
    signedInId = id;
    signedInFor = playeraccount::AccountIdHex();
}
std::string lastError;
bool boardsWanted = false;
Uint64 retryAt = 0;

#ifndef FROZEN_BUBBLE_TEST_ACCESS
// Test builds never touch the real one (same rule as playeraccount.cpp).
std::string PendingPath() {
    const char* pref = GameSettings::Instance()->prefPath;
    return std::string(pref ? pref : "") + "worldscores_pending";
}
#endif

void LoadPending() {
    if (pendingLoaded) return;
    pendingLoaded = true;
#ifndef FROZEN_BUBBLE_TEST_ACCESS
    if (testMode) return;
    // "<board> <level> <timeMs> <points> <shots> <version> <os>" per line;
    // older lines without trailing fields still load with empty defaults.
    std::ifstream in(PendingPath());
    std::string line;
    while (std::getline(in, line)) {
        int board, level, timeMs, points = 0, shots = 0;
        char ver[32] = "", os[32] = "";
        if (std::sscanf(line.c_str(), "%d %d %d %d %d %31s %31s", &board, &level, &timeMs, &points, &shots, ver, os) < 3) continue;
        if (board >= 0 && board < kBoards && level > 0 && timeMs > 0 &&
            (board >= kTracks ? points > 0 : points == 0))
            pending[board] = {level, timeMs, points, shots > 0 ? shots : 0, ver, os};
    }
#endif
}

void SavePending() {
#ifndef FROZEN_BUBBLE_TEST_ACCESS
    if (testMode) return;
    const std::string path = PendingPath();
    if (path.empty()) return;
    const std::string tmpPath = path + ".tmp";
    {
        std::ofstream out(tmpPath, std::ios::trunc);
        if (!out) return;
        for (int b = 0; b < kBoards; ++b)
            if (pending[b].level > 0) {
                out << b << ' ' << pending[b].level << ' ' << pending[b].timeMs << ' ' << pending[b].points
                    << ' ' << pending[b].shots;
                if (!pending[b].version.empty()) {
                    out << ' ' << pending[b].version;
                    if (!pending[b].os.empty()) out << ' ' << pending[b].os;
                }
                out << '\n';
            }
        out.flush();
        if (!out) return;
    }
    if (ReplaceFileAtomically(tmpPath, path)) {
        RequestPersistentStorageFlush();
    } else {
        std::remove(tmpPath.c_str());
    }
#endif
}

bool HasPending() {
    for (int b = 0; b < kBoards; ++b)
        if (pending[b].level > 0) return true;
    return false;
}

std::string Host() {
    if (testMode) return testHost;
    return kWorldScoresHost ? kWorldScoresHost : "";
}

// ---------------------------------------------------------------------------
// Session: banner -> AUTH -> AUTHSIG -> HISCORE/HISCORES -> close.
// ---------------------------------------------------------------------------

struct Session {
    std::unique_ptr<LineTransport> transport;
    // Queue one protocol line.
    void Send(const std::string& line) { transport->SendText(line + "\n"); }
    Uint64 deadline = 0;
    bool signIn = false;       // send AUTH (and any pending runs)
    bool fetchBoards = false;
    bool deleteAccount = false;  // DELETEACCOUNT instead of HISCORE/HISCORES
    bool deleted = false;        // ...and the server said OK
    PinAction pin = PinAction::None;  // SETPIN/LINKPIN instead of HISCORE/HISCORES
    bool pinOk = false;               // ...and the server said OK
    Run submitting[kBoards];
    int submittingSpGames = 0;
    int awaiting = 0;          // replies still owed
    bool sentRequests = false;
    bool failed = false;
    std::string error;
    WorldBoard gotBoards[kBoards];
    bool gotBoard[kBoards] = {};
    int boardOrder = 0;        // HISCORES replies arrive in the order asked
    TournamentState gotTour;
    bool gotTourHistory = false;
};

std::unique_ptr<Session> session;

// "FB/1.7 AUTH: CHALLENGE abc" -> payload after "AUTH: ", or "" if the line
// isn't that reply. Server lines are "FB/1.<m> <CMD>: <payload>".
bool ReplyTo(const std::string& line, const char* cmd, std::string& payload) {
    const std::string key = std::string(" ") + cmd + ": ";
    if (line.compare(0, 5, "FB/1.") != 0) return false;
    const size_t at = line.find(key);
    if (at == std::string::npos || line.find(' ') != at) return false;
    payload = line.substr(at + key.size());
    return true;
}

void SendRequests(Session& s) {
    s.sentRequests = true;
    if (s.deleteAccount) {
        s.Send("FB/1.3 DELETEACCOUNT");
        ++s.awaiting;
        return;
    }
    if (s.pin == PinAction::Set) {
        s.Send("FB/1.3 SETPIN " + pinCode + " " + SubmitNick());
        ++s.awaiting;
        return;
    }
    if (s.pin == PinAction::Link) {
        s.Send("FB/1.3 LINKPIN " + pinName + " " + pinCode);
        ++s.awaiting;
        return;
    }
    if (s.pin == PinAction::PlayerStats) {
        s.Send("FB/1.3 PLAYERSTATS " + playerStatsQuery);
        ++s.awaiting;
        return;
    }
    if (s.signIn) {
        const std::string nick = SubmitNick();
        // Shown beside this account's runs; the server keeps the last one it
        // was given, so a session without it changes nothing. Its "COUNTRY:"
        // reply is just not read.
        const std::string& country = GameSettings::Instance()->lastCountry();
        if (!country.empty()) s.Send("FB/1.3 COUNTRY " + country);
        if (s.submittingSpGames > 0) {
            s.Send("FB/1.3 SPGAME " + nick + " " + std::to_string(s.submittingSpGames));
            ++s.awaiting;
        }
        for (int b = 0; b < kBoards; ++b) {
            const Run& r = s.submitting[b];
            if (r.level <= 0) continue;
            std::string cmd = "FB/1.3 HISCORE " + std::to_string(b) + " " + std::to_string(r.level) +
                              " " + std::to_string(r.timeMs) + " " + std::to_string(r.points) +
                              " " + nick + " " + std::to_string(r.shots);
            if (!r.version.empty()) {
                cmd += " " + r.version;
                if (!r.os.empty()) cmd += " " + r.os;
            }
            s.Send(cmd);
            ++s.awaiting;
        }
    }
    if (s.fetchBoards) {
        for (int b = 0; b < kBoards; ++b) {
            s.Send("FB/1.3 HISCORES " + std::to_string(b));
            ++s.awaiting;
        }
        s.Send("FB/1.3 TOUR HISTORY");
        ++s.awaiting;
    }
}

void HandleLine(Session& s, const std::string& line) {
    std::string payload;
    if (line.find("SERVER_READY") != std::string::npos && line.compare(0, 5, "FB/1.") == 0) {
        const int minor = std::atoi(line.c_str() + 5);
        if (minor < kMinProtoMinor) {
            s.failed = true;
            s.error = "The online board server needs an update.";
            return;
        }
        if (s.pin != PinAction::None && s.pin != PinAction::PlayerStats && minor < kPinProtoMinor) {
            s.failed = true;
            s.error = "The server can't do PINs yet. Try again after it is updated.";
            return;
        }
        if (s.signIn) s.Send("FB/1.3 AUTH " + playeraccount::PublicKeyHex());
        else SendRequests(s);
    } else if (ReplyTo(line, "AUTH", payload)) {
        if (payload.compare(0, 10, "CHALLENGE ") == 0) {
            const std::string sig = playeraccount::SignChallenge(payload.substr(10));
            if (sig.empty()) { s.failed = true; s.error = "Couldn't sign in."; return; }
            s.Send("FB/1.3 AUTHSIG " + sig);
        } else {
            s.failed = true;
            s.error = "Couldn't sign in.";
        }
    } else if (ReplyTo(line, "AUTHSIG", payload)) {
        if (payload.compare(0, 3, "OK ") != 0) {
            s.failed = true;
            s.error = "Couldn't sign in.";
            return;
        }
        NoteSignedIn(payload.substr(3, 16));
        SendRequests(s);
    } else if (ReplyTo(line, "SPGAME", payload)) {
        pendingSpGames = std::max(0, pendingSpGames - s.submittingSpGames);
        s.submittingSpGames = 0;
        --s.awaiting;
    } else if (ReplyTo(line, "HISCORE", payload)) {
        // OK, or INVALID (which a retry would only repeat): either way the
        // server has answered for the oldest submission still owed.
        for (int b = 0; b < kBoards; ++b) {
            if (s.submitting[b].level <= 0) continue;
            if (!Better(b, pending[b], s.submitting[b])) pending[b] = Run{};
            s.submitting[b] = Run{};
            break;
        }
        SavePending();
        --s.awaiting;
    } else if (ReplyTo(line, "DELETEACCOUNT", payload)) {
        --s.awaiting;
        if (payload.compare(0, 2, "OK") == 0) {
            s.deleted = true;
        } else {
            s.failed = true;
            s.error = payload.compare(0, 15, "UNKNOWN_COMMAND") == 0
                ? "The server can't delete accounts yet. Try again after it is updated."
                : "The server couldn't delete the account.";
        }
    } else if (ReplyTo(line, "SETPIN", payload) || ReplyTo(line, "LINKPIN", payload)) {
        --s.awaiting;
        if (payload.compare(0, 2, "OK") == 0) {
            s.pinOk = true;
            if (s.pin == PinAction::Link && payload.size() >= 3 + 16) NoteSignedIn(payload.substr(3, 16));
        } else {
            s.failed = true;
            s.error = payload.compare(0, 10, "NAME_TAKEN") == 0
                ? "Another account already has a PIN under this name. Pick another name."
                : payload.compare(0, 9, "WRONG_PIN") == 0
                ? "That name and PIN don't match."
                : payload.compare(0, 14, "TOO_MANY_TRIES") == 0
                ? "Too many wrong PINs for this name. Try again in an hour."
                : payload.compare(0, 17, "TOO_MANY_REQUESTS") == 0
                ? "Too many requests. Wait a minute and try again."
                : payload.compare(0, 15, "UNKNOWN_COMMAND") == 0
                ? "The server can't do PINs yet. Try again after it is updated."
                : "The server refused that PIN.";
        }
    } else if (ReplyTo(line, "HISCORES", payload)) {
        const int b = s.boardOrder++;
        if (b < kBoards && s.gotBoards[b].Parse(payload)) s.gotBoard[b] = true;
        --s.awaiting;
    } else if (const size_t th = line.find("TOUR_HISTORY: "); th != std::string::npos) {
        if (s.gotTour.Apply(line.substr(th))) s.gotTourHistory = true;
    } else if (ReplyTo(line, "PLAYERSTATS", payload)) {
        if (s.pin == PinAction::PlayerStats) {
            playerStats.Parse(payload);
        }
        --s.awaiting;
    } else if (ReplyTo(line, "TOUR", payload)) {
        --s.awaiting;
    }
}

void Start(bool withBoards, bool deleteAccount = false, PinAction pin = PinAction::None) {
    const std::string host = Host();
    if (host.empty()) return;
    auto s = std::make_unique<Session>();
    s->deleteAccount = deleteAccount;
    s->pin = pin;
    const bool accountAction = deleteAccount || (pin != PinAction::None && pin != PinAction::PlayerStats);
    // Deleting needs the account's own signature whatever the setting says,
    // and sends nothing else: unsent runs belong to the account being deleted.
    // A PIN request likewise; the runs go in the next ordinary session, by
    // then under whichever account the device signs in as.
    s->signIn = (accountAction || SendingEnabled()) && pin != PinAction::PlayerStats;
    s->fetchBoards = withBoards && !accountAction && pin != PinAction::PlayerStats;
    if (s->signIn && !accountAction) {
        for (int b = 0; b < kBoards; ++b) s->submitting[b] = pending[b];
        s->submittingSpGames = pendingSpGames;
    }
    const int port = testMode ? testPort : 0;
#ifdef __WASM_PORT__
    // The browser reaches fb-server the way NetworkClient does: wss:// on 443
    // through the server's nginx when the page is HTTPS, fb-server's own
    // ws:// on 1511 otherwise.
    const bool https = EM_ASM_INT({ return location.protocol === 'https:' ? 1 : 0; });
    s->transport = LineTransport::Open(host, port > 0 ? port : (https ? 443 : kNativePort));
#else
    s->transport = LineTransport::Open(host, port > 0 ? port : kNativePort);
#endif
    s->deadline = SDL_GetTicks() + kSessionTimeoutMs;
    if (withBoards) {
        status = Status::Loading;
        lastError.clear();
    }
    session = std::move(s);
}

void Finish() {
    Session& s = *session;
    const bool complete = s.sentRequests && s.awaiting <= 0 && !s.failed;
    if (s.deleteAccount) {
        if (complete && s.deleted) {
            for (auto& p : pending) p = Run{};
            SavePending();
            playeraccount::StartNewAccount();
            deleteStatus = DeleteStatus::Done;
            deleteError.clear();
            // The boards on screen still list the deleted runs.
            status = Status::Idle;
        } else {
            deleteStatus = DeleteStatus::Failed;
            deleteError = !s.error.empty() ? s.error : "Couldn't reach the server to delete the account.";
        }
        session.reset();
        return;
    }
    if (s.pin == PinAction::PlayerStats) {
        playerStatsLoading = false;
        session.reset();
        return;
    }
    if (s.pin != PinAction::None) {
        if (complete && s.pinOk) {
            pinStatus = PinStatus::Done;
            pinMessage = s.pin == PinAction::Set
                ? "PIN set. On another device, pick Link with PIN and enter " + SubmitNick() + " and this PIN."
                : "Linked. This device now plays as " + pinName + "'s account.";
            // A link changes which account the boards' "you" line is.
            if (s.pin == PinAction::Link) status = Status::Idle;
        } else {
            pinStatus = PinStatus::Failed;
            pinMessage = !s.error.empty() ? s.error : "Couldn't reach the server.";
        }
        pinCode.clear();
        session.reset();
        return;
    }
    if (s.fetchBoards) {
        for (int b = 0; b < kBoards; ++b)
            if (s.gotBoard[b]) boards[b] = s.gotBoards[b];
        if (s.gotTourHistory) tourHistory = s.gotTour.history;
        if (complete) {
            status = Status::Ready;
        } else {
            status = Status::Failed;
            lastError = !s.error.empty() ? s.error : "Couldn't reach the online board.";
        }
    }
    if (!complete) retryAt = SDL_GetTicks() + kRetryAfterMs;
    session.reset();
}

}  // namespace

bool Available() {
    return !Host().empty();
}

bool SendingEnabled() {
    return Available() && GameSettings::Instance()->worldHighscoresEnabled();
}

void RecordSinglePlayerGame() {
    if (!SendingEnabled()) return;
    pendingSpGames = std::min(pendingSpGames + 1, 100);
}

void RecordRun(int track, int level, int timeMs, int shots) {
    if (track < 0 || track >= kTracks || level <= 0 || timeMs <= 0) return;
    if (!SendingEnabled()) return;
    LoadPending();
    const Run run{level, timeMs, 0, shots > 0 ? shots : 0, APP_VERSION, OsVersion()};
    if (pending[track].level <= 0 || Better(track, run, pending[track])) {
        pending[track] = run;
        SavePending();
    }
}

void RecordLife(int track, int points, int level, int timeMs, int shots) {
    if (track < 0 || track >= kTracks || points <= 0 || level <= 0 || timeMs <= 0) return;
    if (!SendingEnabled()) return;
    LoadPending();
    const int b = BoardIndex(true, track);
    const Run run{level, timeMs, points, shots > 0 ? shots : 0, APP_VERSION, OsVersion()};
    if (pending[b].level <= 0 || Better(b, run, pending[b])) {
        pending[b] = run;
        SavePending();
    }
}

void RequestBoards() {
    if (!Available()) return;
    LoadPending();
    if (session) {
        boardsWanted = true;  // after the one in flight
        status = Status::Loading;
        return;
    }
    Start(true);
}

void RequestDeleteAccount() {
    if (deleteStatus == DeleteStatus::Working) return;
    if (!Available()) {
        deleteStatus = DeleteStatus::Failed;
        deleteError = "This build has no account server.";
        return;
    }
    LoadPending();
    deleteStatus = DeleteStatus::Working;
    deleteError.clear();
    if (session) deleteWanted = true;  // after the one in flight
    else Start(false, true);
}

namespace {
void RequestPin(PinAction a, const std::string& name, const std::string& pin) {
    if (pinStatus == PinStatus::Working) return;
    if (!Available()) {
        pinStatus = PinStatus::Failed;
        pinMessage = "This build has no account server.";
        return;
    }
    pinName = name;
    pinCode = pin;
    pinStatus = PinStatus::Working;
    pinMessage.clear();
    if (session) pinWanted = a;  // after the one in flight
    else Start(false, false, a);
}
}  // namespace

bool PinShapeOk(const std::string& pin) {
    if (pin.size() < 4 || pin.size() > 8) return false;
    for (char c : pin)
        if (c < '0' || c > '9') return false;
    return true;
}

void RequestSetPin(const std::string& pin) { RequestPin(PinAction::Set, "", pin); }
void RequestLinkPin(const std::string& name, const std::string& pin) {
    RequestPin(PinAction::Link, name, pin);
}
PinStatus PinRequestStatus() { return pinStatus; }
const std::string& PinRequestMessage() { return pinMessage; }
void ClearPinRequestStatus() {
    if (pinStatus != PinStatus::Working) pinStatus = PinStatus::Idle;
}

DeleteStatus DeleteAccountStatus() { return deleteStatus; }
const std::string& DeleteAccountError() { return deleteError; }
void ClearDeleteAccountStatus() {
    if (deleteStatus != DeleteStatus::Working) deleteStatus = DeleteStatus::Idle;
}

Status BoardStatus() { return status; }
const WorldBoard& Board(int board) { return boards[board < 0 || board >= kBoards ? 0 : board]; }
const std::vector<TournamentHistoryEntry>& TournamentHistory() { return tourHistory; }

void RequestPlayerStats(const std::string& name) {
    if (name.empty() || !Available()) return;
    playerStats = PlayerStatsInfo{};
    playerStatsQuery = name;
    playerStatsLoading = true;
    if (session) {
        playerStatsWanted = true;
    } else {
        Start(false, false, PinAction::PlayerStats);
    }
}
bool PlayerStatsLoading() { return playerStatsLoading; }
const PlayerStatsInfo& GetPlayerStats() { return playerStats; }
void ClearPlayerStats() {
    playerStats = PlayerStatsInfo{};
    playerStatsQuery.clear();
    playerStatsLoading = false;
    playerStatsWanted = false;
}
const std::string& LastError() { return lastError; }

std::string SubmitNick() {
    // What fb-server's is_nick_ok() accepts: 1-10 of [A-Za-z0-9_-].
    std::string nick;
    for (const char* c = GameSettings::Instance()->savedNickname; *c && nick.size() < 10; ++c)
        if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') ||
            *c == '_' || *c == '-')
            nick += *c;
    return nick.empty() ? "unnamed" : nick;
}

std::string ShownName() {
    // Sending off means no account is needed, and working out the tag would
    // create one (playeraccount::Code() makes one on first use).
    if (!SendingEnabled()) return SubmitNick();
    const std::string own = playeraccount::AccountIdHex();
    const std::string id = !signedInId.empty() && signedInFor == own ? signedInId : own;
    return id.size() >= 4 ? SubmitNick() + "#" + id.substr(0, 4) : SubmitNick();
}

const char* WebUrl() {
    if (testMode || !kWorldScoresUrl || !kWorldScoresUrl[0]) return "";
    return kWorldScoresUrl;
}

void Pump(bool inGame) {
    if (session) {
        LineTransport& t = *session->transport;
        t.Poll();
        // Lines that arrived before a close are still read.
        std::string line;
        while (!session->failed && t.PopLine(line)) HandleLine(*session, line);
        const bool alive = !t.IsClosed();
        const bool done = session->sentRequests && session->awaiting <= 0;
        if (done || session->failed || !alive || SDL_GetTicks() > session->deadline) {
            Finish();
            if (deleteWanted) {
                deleteWanted = false;
                Start(false, true);
            } else if (playerStatsWanted) {
                playerStatsWanted = false;
                Start(false, false, PinAction::PlayerStats);
            } else if (pinWanted != PinAction::None) {
                const PinAction a = pinWanted;
                pinWanted = PinAction::None;
                Start(false, false, a);
            } else if (boardsWanted) {
                boardsWanted = false;
                Start(true);
            }
        }
        return;
    }
    if (inGame || !SendingEnabled()) return;
    LoadPending();
    if (HasPending() && SDL_GetTicks() >= retryAt) Start(false);
}

void SetBoardForTest(int board, const WorldBoard& b) {
    if (board < 0 || board >= kBoards) return;
    boards[board] = b;
    status = Status::Ready;
}

void SetServerForTest(const std::string& host, int port) {
    testMode = true;
    testHost = host;
    testPort = port;
    pendingLoaded = true;
    for (auto& p : pending) p = Run{};
    retryAt = 0;
    session.reset();
    status = Status::Idle;
    deleteStatus = DeleteStatus::Idle;
    deleteError.clear();
    deleteWanted = false;
    pinStatus = PinStatus::Idle;
    pinMessage.clear();
    pinWanted = PinAction::None;
    signedInId.clear();
    signedInFor.clear();
}

int PendingCountForTest() {
    int n = 0;
    for (const auto& p : pending) n += p.level > 0;
    return n;
}

}  // namespace worldscores
