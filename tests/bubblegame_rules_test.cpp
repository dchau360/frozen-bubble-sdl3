#include <SDL3_image/SDL_image.h>

#include "bubblegame.h"
#include "bubblegame_internal.h"
#include "localmultiplayer_settings.h"
#include "platform.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>

static int failures = 0;
#define CHECK(expression) do { \
    if (!(expression)) { \
        std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", \
                     __FILE__, __LINE__, #expression); \
        ++failures; \
    } \
} while (false)

struct BubbleGameTestAccess {
    static SetupSettings& settings(BubbleGame& game) { return game.currentSettings; }
    static BubbleArray& player(BubbleGame& game, int idx) { return game.bubbleArrays[idx]; }
    static bool finished(const BubbleGame& game) { return game.gameFinish; }
    static bool lost(const BubbleGame& game) { return game.gameLost; }
    static bool cleared(const BubbleGame& game) { return game.wonByClearing; }
    static bool matchOver(const BubbleGame& game) { return game.gameMatchOver; }
    static int winsP1(const BubbleGame& game) { return game.winsP1; }
    static int winsP2(const BubbleGame& game) { return game.winsP2; }
    static bool waiting(const BubbleGame& game) { return game.waitingForOpponentNewGame; }
    static void beginWaiting(BubbleGame& game) {
        game.waitingForOpponentNewGame = true;
        game.opponentReadyForNewGame = false;
        game.opponentsReadyCount = 0;
    }
    static void check(BubbleGame& game, int idx) { game.CheckGameState(game.bubbleArrays[idx]); }
    static void announce(BubbleGame& game, int winner, bool clear) {
        game.ResolveRoundOutcome(
            winner,
            clear ? BubbleGame::RoundWinCause::Clear : BubbleGame::RoundWinCause::Remote,
            false);
    }
    static void depart(BubbleGame& game, int idx) { game.HandlePlayerDeparture(idx); }
    static int connected(const BubbleGame& game) { return game.connectedPlayerCount; }
    static int& readyCount(BubbleGame& game) { return game.opponentsReadyCount; }
    // The condition ProcessNetworkMessages tests to decide the round-end
    // handshake is complete, in both the 'n' and 'l' branches.
    static bool everyoneAnswered(const BubbleGame& game) {
        return game.opponentsReadyCount >= game.connectedPlayerCount - 1;
    }
    static bool& chatting(BubbleGame& game) { return game.chattingMode; }
    static bool owns(const BubbleGame& game, int idx) {
        return game.OwnsArray(game.bubbleArrays[idx]);
    }
    static std::vector<int> opponentsOf(const BubbleGame& game, int idx) {
        return game.LivingOpponentsOf(game.bubbleArrays[idx]);
    }
    static void assignChains(BubbleGame& game, int idx) {
        game.AssignChainReactions(game.bubbleArrays[idx]);
    }
    static void checkDestroy(BubbleGame& game, int idx) {
        game.CheckPossibleDestroy(game.bubbleArrays[idx]);
    }
    static int checkAir(BubbleGame& game, int idx) {
        return game.CheckAirBubbles(game.bubbleArrays[idx]);
    }
    static void runMalus(BubbleGame& game, int idx, int frame) {
        game.frameCount = frame;
        game.ProcessMalusQueue(game.bubbleArrays[idx], frame);
    }
    static void updateAtScale(BubbleGame& game, float scale) {
        game.UpdateSingleBubblesAtScale(scale);
    }
    static void capturePostRoundTransition(BubbleGame& game) {
        game.testCapturePostRoundTransition = true;
        game.testQuitToTitleRequested = false;
        game.testReloadLevel = -1;
    }
    static bool quitRequested(const BubbleGame& game) {
        return game.testQuitToTitleRequested;
    }
    static int reloadLevel(const BubbleGame& game) {
        return game.testReloadLevel;
    }
    static void setLevel(BubbleGame& game, int level) { game.curLevel = level; }
    static void setDone(BubbleGame& game, int idx, bool done) {
        game.bubbleArrays[idx].mpDone = done;
    }
    static void pressContinue(BubbleGame& game) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.key = SDLK_RETURN;
        game.HandleInput(&event);
    }
    static void pressKey(BubbleGame& game, SDL_Keycode key) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.key = key;
        game.HandleInput(&event);
    }
    static bool continuePrompt(const BubbleGame& game) { return game.continuePrompt; }
    static int& runShots(BubbleGame& game) { return game.runShots; }
    static bool runCounts(const BubbleGame& game) { return game.RunCountsForScores(); }
    static void apply(BubbleGame& game, int idx, const PlayerControls& c) {
        game.ApplyPlayerControls(game.bubbleArrays[idx], c, 1.f);
    }
    static void levelClock(BubbleGame& game, Uint32 start, Uint32 now) {
        game.levelStartMs = start;
        game.stepGameClockMs = now;
    }
    static Uint32 levelClearMs(const BubbleGame& game) { return game.levelClearMs; }
    // Pause, as the frame loop does: RenderPaused() every paused frame, then
    // the first step after it resumes with stepGameClockMs = now.
    static void renderPaused(BubbleGame& game) {
        if (!game.audMixer) game.audMixer = AudioMixer::Instance();  // NewGame() sets it
        game.RenderPaused();
    }
    static void resumeAt(BubbleGame& game, Uint32 now) {
        game.stepGameClockMs = now;
        if (game.playedPause) game.ResumeFromPause();
    }
    static Uint32 levelStartMs(const BubbleGame& game) { return game.levelStartMs; }
    static int levelTimeBonus(const BubbleGame& game) { return game.levelTimeBonus; }
    static void levelStartScore(BubbleGame& game, int score) { game.levelStartScore = score; }
    static int levelPoints(const BubbleGame& game) { return game.levelPoints; }
    static std::vector<BubbleGame::ScorePopup>& scorePopups(BubbleGame& game) { return game.scorePopups; }
    static void penguin(BubbleGame& game, int idx) { game.UpdatePenguin(game.bubbleArrays[idx], 1.f); }
    static bool scoringMouse(const BubbleGame& game) {
        return game.scoringInputMethod == BubbleGame::ScoringInputMethod::Mouse;
    }
    static bool scoringKeyboard(const BubbleGame& game) {
        return game.scoringInputMethod == BubbleGame::ScoringInputMethod::Keyboard;
    }
    static void launch(BubbleGame& game, int array) { game.LaunchBubble(game.bubbleArrays[array]); }
    static void inbound(BubbleGame& game, int senderId, const std::string& data) {
        game.ApplyInboundGameMessage(senderId, data);
    }
    static bool focusStartOver(const BubbleGame& game) {
        return game.continueFocus == BubbleGame::kContinueFocusStartOver;
    }
    static bool focusHighscores(const BubbleGame& game) {
        return game.continueFocus == BubbleGame::kContinueFocusHighscores;
    }
    static bool hasHighscores(const BubbleGame& game) { return game.ContinueHasHighscores(); }
    static void stubOpenUrl(BubbleGame& game, bool (*fn)(const char*)) { game.openUrl = fn; }
    static void stubContinueAd(BubbleGame& game, void (*fn)()) { game.continueAd = fn; }
    static void resolveContinue(BubbleGame& game, bool startOver) { game.ResolveContinuePrompt(startOver); }
    static void setContinueButtons(BubbleGame& game, SDL_Rect cont, SDL_Rect startOver,
                                   SDL_Rect highscores = {}) {
        game.continueBtnRect = cont;
        game.startOverBtnRect = startOver;
        game.highscoresBtnRect = highscores;
    }
    static bool tapFinished(BubbleGame& game, float x, float y) { return game.HandleFinishedTap(x, y); }
    static void finishAsDraw(BubbleGame& game) { game.FinishRoundAsDraw(); }
    static void setTournamentRound(BubbleGame& game, bool value) { game.tournamentRound = value; }
    static bool tournamentReported(const BubbleGame& game) { return game.tournamentResultReported; }
    static void setTournamentReported(BubbleGame& game, bool value) { game.tournamentResultReported = value; }
    static void reportTournamentResult(BubbleGame& game, const std::string& winnerNick) {
        game.ReportTournamentResult(winnerNick);
    }

    // ---- Race / Timed (gamemode.h) ----
    static int leadingPopper(const BubbleGame& game) { return game.LeadingPopper(); }
    static void checkRaceTarget(BubbleGame& game) { game.CheckRaceTarget(); }
    static void updateTimedRound(BubbleGame& game) { game.UpdateTimedRound(); }
    static bool awaitingVerdict(const BubbleGame& game) { return game.ModeAwaitingVerdict(); }
    static int timedRemaining(const BubbleGame& game) { return game.TimedSecondsRemaining(); }
    static void startTimedClock(BubbleGame& game, Uint32 startedAt) {
        game.modeTimerStart = startedAt;
        // UpdateTimedRound()/TimedSecondsRemaining() read the per-step game
        // clock (R5b's stepGameClockMs seam) instead of calling SDL_GetTicks()
        // directly. These callers drive UpdateTimedRound() without a full
        // AdvanceSimulation() step, so pin the step clock to the real current
        // time -- exactly what the production AdvanceSimulation() would have
        // supplied for "now".
        game.stepGameClockMs = SDL_GetTicks();
    }
    static bool timerExpired(const BubbleGame& game) { return game.modeTimerExpired; }
    static int winner(const BubbleGame& game) { return game.roundWinnerIdx; }
    // Mirrors the flags a real single-player death leaves set (see the
    // playerCount < 2 branch in CheckGameState/DoFrozenAnimation), without
    // needing a live board to actually put the one player in the danger
    // zone.
    static void setGameOverState(BubbleGame& game, bool finish, bool lost) {
        game.gameFinish = finish;
        game.gameLost = lost;
    }
    static void setAnimationsDone(BubbleGame& game) { game.gameMpDone = true; }
    static void setGameWon(BubbleGame& game) { game.gameFinish = true; game.gameWon = true; }
    static void useResultPanel(BubbleGame& game, int idx, SDL_Texture* texture) {
        game.multiStatePanels[idx] = texture;
        game.panelRct = {0, 0, 1, 1};
    }
    static SDL_Texture* resultPanel(const BubbleGame& game, int idx) {
        return game.multiStatePanels[idx];
    }
    static void renderResultPanel(BubbleGame& game, SDL_Renderer* renderer) {
        game.RenderMultiplayerResultPanel(renderer);
    }

    static void reset(BubbleGame& game, int players, bool network, bool clearMode) {
        // Kept as a bool at this call site: every existing caller asks for
        // "clear mode or not", and GameMode's other two values are exercised
        // by their own cases below.
        singleBubbles.clear();
        malusBubbles.clear();
        game.currentSettings = {};
        game.currentSettings.playerCount = players;
        game.currentSettings.networkGame = network;
        game.currentSettings.gameMode = clearMode ? GameMode::Clear : GameMode::Classic;
        game.gameFinish = game.gameLost = game.gameMatchOver = false;
        game.gameMpDone = false;
        game.wonByClearing = false;
        game.roundWinnerIdx = -1;
        game.tournamentRound = false;
        game.connectedPlayerCount = players;
        game.curLevel = 1;
        game.winsP1 = game.winsP2 = 0;
        game.testCapturePostRoundTransition = false;
        game.testQuitToTitleRequested = false;
        game.testReloadLevel = -1;
        for (int i = 0; i < players; ++i) {
            BubbleArray& p = game.bubbleArrays[i];
            p.playerAssigned = i;
            p.playerState = BubbleArray::PlayerState::ALIVE;
            p.winCount = 0;
            p.mpWinner = false;
            p.lastAttackerIdx = -1;
            p.compressionDisabled = true;
            p.dangerZone = 12;
            for (int row = 0; row < 13; ++row)
                p.bubbleMap[row].assign((row % 2 == 0) ? 8 : 7, Bubble{});
        }
    }
};

// Minimal hooks onto the real NetworkClient singleton, only what the
// NewGame() seat-remap test below needs to fake a connected room without a
// real socket: every actual send (SendCommand/SendGameData) already no-ops
// safely once sockfd is unset, regardless of `state`, so setting these few
// fields is enough to drive NewGame's network branch headlessly.
struct NetworkClientTestAccess {
    static void SetPlayerNick(NetworkClient& nc, const std::string& nick) { nc.playerNick = nick; }
    static void SetCurrentGame(NetworkClient& nc, GameRoom* game) { nc.currentGame = game; }
    static void SetState(NetworkClient& nc, ConnectionState state) { nc.state = state; }
    static void SetMyPlayerId(NetworkClient& nc, int id) { nc.myPlayerId = (unsigned char)id; }
    static void SetPlayerIdToNick(NetworkClient& nc, const std::map<int, std::string>& m) {
        nc.playerIdToNick = m;
    }
};

static void PutDangerBubble(BubbleArray& player, int col = 0) {
    player.bubbleMap[12][col].bubbleId = 0;
}

static void ShapeBoard(BubbleArray& board, bool flipped) {
    for (int row = 0; row < 13; ++row) {
        const bool eightCells = ((row + (flipped ? 1 : 0)) % 2) == 0;
        board.bubbleMap[row].assign(eightCells ? 8 : 7, Bubble{});
    }
}

static SingleBubble FallingBubble(int array, int color, int y) {
    SingleBubble bubble{};
    bubble.assignedArray = array;
    bubble.bubbleId = color;
    bubble.posY = static_cast<float>(y);
    bubble.pos.y = y;
    bubble.falling = true;
    return bubble;
}

static SingleBubble VerticalLaunch(int array, int color, int x, int y,
                                   int size, int left, int right, int top) {
    SingleBubble bubble{};
    bubble.assignedArray = array;
    bubble.bubbleId = color;
    bubble.posX = bubble.oldPosX = static_cast<float>(x);
    bubble.posY = bubble.oldPosY = static_cast<float>(y);
    bubble.pos = bubble.oldpos = {x, y};
    bubble.direction = PI / 2.0f;
    bubble.launching = true;
    bubble.leftLimit = left;
    bubble.rightLimit = right;
    bubble.topLimit = top;
    bubble.bubbleSize = size;
    return bubble;
}

static std::pair<int, int> FindUniqueBubbleByColor(const BubbleArray& board,
                                                   int color) {
    for (int row = 0; row < 13; ++row)
        for (int col = 0;
             col < static_cast<int>(board.bubbleMap[row].size()); ++col)
            if (board.bubbleMap[row][col].bubbleId == color) return {row, col};
    return {-1, -1};
}

static int CountBubblesForColor(const BubbleArray& board, int color) {
    int count = 0;
    for (const auto& row : board.bubbleMap)
        for (const Bubble& bubble : row)
            if (bubble.bubbleId == color) ++count;
    return count;
}

static bool IsExpectedNeighbor(std::pair<int, int> cell) {
    static const std::set<std::pair<int, int>> expected = {
        {1, 2}, {1, 3}, {2, 2}, {2, 4}, {3, 2}, {3, 3}
    };
    return expected.count(cell) == 1;
}

static int CountChainsForColor(int color) {
    int count = 0;
    for (const SingleBubble& bubble : singleBubbles)
        if (bubble.bubbleId == color && bubble.chainExists) ++count;
    return count;
}

int main() {
    SDL_SetEnvironmentVariable(
        SDL_GetEnvironment(), "SDL_VIDEODRIVER", "dummy", true);
    SDL_Init(SDL_INIT_VIDEO);
    TTF_Init();
    InitDataDir();
    SDL_Window* window = SDL_CreateWindow(
        "bubblegame-rules-test", 64, 64, SDL_WINDOW_HIDDEN);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (renderer == nullptr) {
        std::fprintf(stderr, "headless renderer setup failed: %s\n", SDL_GetError());
        if (window != nullptr) SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    // ---- A pause stops the run's clock and the level's ------------------
    // RenderPaused() runs every paused frame; it used to restamp timePaused
    // on each one, so the unpause moved the clocks on by one frame and the
    // whole pause counted towards the run's TIME and the time bonus.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        const Uint32 t0 = SDL_GetTicks();
        FrozenBubble::Instance()->startTime = t0;
        BubbleGameTestAccess::levelClock(game, t0, t0);
        BubbleGameTestAccess::renderPaused(game);   // pause begins
        const Uint32 pauseBegan = SDL_GetTicks();   // (its first frame loads a sound)
        SDL_Delay(300);
        BubbleGameTestAccess::renderPaused(game);   // later paused frames
        BubbleGameTestAccess::renderPaused(game);
        const Uint32 resumed = SDL_GetTicks();
        BubbleGameTestAccess::resumeAt(game, resumed);
        // Both clocks moved on by the whole pause, so the run's clock reads
        // no more than it did when the pause began.
        CHECK(FrozenBubble::Instance()->startTime >= t0 + 290);
        CHECK(resumed - FrozenBubble::Instance()->startTime <= pauseBegan - t0 + 20);
        CHECK(BubbleGameTestAccess::levelStartMs(game) >= t0 + 290);
        FrozenBubble::Instance()->startTime = 0;
    }

    {
        BubbleGame game(renderer);

        LocalMultiplayerOptions options;
        options.playerCount = 4;
        options.chainReaction = true;
        options.victoriesIndex = 15;
        options.gameMode = GameMode::Classic;
        options.attackMode = AttackMode::Off;
        options.teamMode = true;
        options.colors = {5, 6, 7, 8, 8};
        options.aimGuide = {true, false, true, false, false};

        SetupSettings built = BuildLocalMultiplayerSettings(options);
        CHECK(built.localMultiplayer);
        CHECK(built.playerCount == 4);
        CHECK(built.victoriesLimit == 30);
        CHECK(built.playerTeams[0] == 1 && built.playerTeams[1] == 2);
        CHECK(built.playerColors[2] == 7);
        CHECK(built.aimGuide[2]);

        LocalMultiplayerOptions limited2P;
        limited2P.playerCount = 2;
        limited2P.victoriesIndex = 2;  // first to 2
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game) =
            BuildLocalMultiplayerSettings(limited2P);
        BubbleGameTestAccess::player(game, 0).winCount = 1;
        BubbleGameTestAccess::announce(game, 0, false);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 2);
        CHECK(BubbleGameTestAccess::matchOver(game));

        LocalMultiplayerOptions limited4P;
        limited4P.playerCount = 4;
        limited4P.victoriesIndex = 1;  // first to 1
        BubbleGameTestAccess::reset(game, 4, false, false);
        BubbleGameTestAccess::settings(game) =
            BuildLocalMultiplayerSettings(limited4P);
        BubbleGameTestAccess::announce(game, 3, false);
        CHECK(BubbleGameTestAccess::player(game, 3).winCount == 1);
        CHECK(BubbleGameTestAccess::matchOver(game));

        LocalMultiplayerOptions unlimited;
        unlimited.playerCount = 2;
        unlimited.victoriesIndex = 0;
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game) =
            BuildLocalMultiplayerSettings(unlimited);
        BubbleGameTestAccess::player(game, 0).winCount = 99;
        BubbleGameTestAccess::announce(game, 0, false);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 100);
        CHECK(!BubbleGameTestAccess::matchOver(game));

        // The real local post-round Enter consumer must return from a finite
        // match instead of reloading and clearing gameMatchOver.
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).localMultiplayer = true;
        BubbleGameTestAccess::settings(game).randomLevels = true;
        BubbleGameTestAccess::settings(game).victoriesLimit = 1;
        BubbleGameTestAccess::announce(game, 0, false);
        BubbleGameTestAccess::setDone(game, 0, true);
        BubbleGameTestAccess::setDone(game, 1, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        BubbleGameTestAccess::pressContinue(game);
        CHECK(BubbleGameTestAccess::quitRequested(game));
        CHECK(BubbleGameTestAccess::reloadLevel(game) == -1);

        // Local 3P and 4P rounds advance only after every participant's end
        // animation has completed. This drives the real HandleInput consumer,
        // with only ReloadGame's transition/board generation captured.
        for (int players : {3, 4}) {
            BubbleGameTestAccess::reset(game, players, false, false);
            BubbleGameTestAccess::settings(game).localMultiplayer = true;
            BubbleGameTestAccess::settings(game).randomLevels = true;
            BubbleGameTestAccess::settings(game).victoriesLimit = 2;
            BubbleGameTestAccess::setLevel(game, 6);
            BubbleGameTestAccess::announce(game, players - 1, false);
            CHECK(!BubbleGameTestAccess::matchOver(game));
            for (int i = 0; i < players; ++i) {
                BubbleGameTestAccess::setDone(game, i, i != players - 1);
            }
            BubbleGameTestAccess::capturePostRoundTransition(game);
            BubbleGameTestAccess::pressContinue(game);
            CHECK(BubbleGameTestAccess::reloadLevel(game) == -1);

            BubbleGameTestAccess::setDone(game, players - 1, true);
            BubbleGameTestAccess::pressContinue(game);
            CHECK(BubbleGameTestAccess::reloadLevel(game) == 7);
            CHECK(!BubbleGameTestAccess::quitRequested(game));
        }

        // A simultaneous draw has no winner texture. Exercise the render-facing
        // production method with a literal one-pixel panel and verify that it
        // leaves the render target untouched.
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::finishAsDraw(game);
        BubbleGameTestAccess::setAnimationsDone(game);
        SDL_Texture* oldPanel = BubbleGameTestAccess::resultPanel(game, 0);
        SDL_Texture* redPanel = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGBA8888,
            SDL_TEXTUREACCESS_TARGET, 1, 1);
        SDL_SetRenderTarget(renderer, redPanel);
        SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255);
        SDL_RenderClear(renderer);
        SDL_SetRenderTarget(renderer, nullptr);
        BubbleGameTestAccess::useResultPanel(game, 0, redPanel);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        BubbleGameTestAccess::renderResultPanel(game, renderer);
        SDL_Rect sampleRect{0, 0, 1, 1};
        SDL_Surface* sample = SDL_RenderReadPixels(renderer, &sampleRect);
        Uint8 red = 255, green = 255, blue = 255, alpha = 255;
        CHECK(sample != nullptr);
        if (sample != nullptr) {
            CHECK(SDL_ReadSurfacePixel(
                sample, 0, 0, &red, &green, &blue, &alpha));
            CHECK(red == 0 && green == 0 && blue == 0);
            SDL_DestroySurface(sample);
        }
        BubbleGameTestAccess::useResultPanel(game, 0, oldPanel);
        SDL_DestroyTexture(redPanel);

        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::check(game, 0);
        CHECK(!BubbleGameTestAccess::finished(game));

        BubbleGameTestAccess::reset(game, 2, false, true);
        BubbleGameTestAccess::check(game, 0);
        CHECK(BubbleGameTestAccess::finished(game));
        CHECK(BubbleGameTestAccess::cleared(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);

        // Clearing a single-player level scores it once and only once. Bubbles
        // already in flight keep driving CheckGameState after the win -- a late
        // chain landing on the empty board is dropped as unattached, leaving the
        // board clear again -- and that used to award the 1000 bonus a second
        // time and write a duplicate highscore row. The bonus is the time
        // bonus now (a 23.4s level: 23 whole seconds, 5000 - 84 * 18 = 3488),
        // and the win panel's figures are kept for it.
        //
        // networkGame is set purely so SubmitScore returns before it reaches the
        // highscore manager: this is about the scoring guard, not the save path.
        BubbleGameTestAccess::reset(game, 1, true, false);
        BubbleGameTestAccess::player(game, 0).score = 0;
        BubbleGameTestAccess::levelClock(game, 1000, 24400);
        BubbleGameTestAccess::check(game, 0);
        CHECK(BubbleGameTestAccess::finished(game));
        CHECK(BubbleGameTestAccess::player(game, 0).score == 3488);
        CHECK(BubbleGameTestAccess::levelClearMs(game) == 23400);
        CHECK(BubbleGameTestAccess::levelTimeBonus(game) == 3488);
        BubbleGameTestAccess::check(game, 0);
        CHECK(BubbleGameTestAccess::player(game, 0).score == 3488);

        // The win panel shows the level's own points, bonus included, not the
        // run's total: 2,000 carried in from earlier levels, 650 popped here.
        BubbleGameTestAccess::reset(game, 1, true, false);
        BubbleGameTestAccess::player(game, 0).score = 2650;
        BubbleGameTestAccess::levelStartScore(game, 2000);
        BubbleGameTestAccess::levelClock(game, 1000, 24400);
        BubbleGameTestAccess::check(game, 0);
        CHECK(BubbleGameTestAccess::player(game, 0).score == 2650 + 3488);
        CHECK(BubbleGameTestAccess::levelPoints(game) == 650 + 3488);

        // The time bonus: Puzzle Bobble's at a tenth of its size.
        CHECK(BubbleGame::TimeBonusFor(0) == 5000);
        CHECK(BubbleGame::TimeBonusFor(5999) == 5000);   // whole seconds
        CHECK(BubbleGame::TimeBonusFor(6000) == 4916);
        CHECK(BubbleGame::TimeBonusFor(10000) == 4580);
        CHECK(BubbleGame::TimeBonusFor(64999) == 44);
        CHECK(BubbleGame::TimeBonusFor(65000) == 0);
        CHECK(BubbleGame::TimeBonusFor(600000) == 0);

        BubbleGameTestAccess::reset(game, 2, false, false);
        PutDangerBubble(BubbleGameTestAccess::player(game, 0));
        PutDangerBubble(BubbleGameTestAccess::player(game, 1));
        BubbleGameTestAccess::check(game, 0);
        CHECK(BubbleGameTestAccess::finished(game));
        CHECK(BubbleGameTestAccess::lost(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 0);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 0);
        CHECK(BubbleGameTestAccess::winsP1(game) == 0);
        CHECK(BubbleGameTestAccess::winsP2(game) == 0);

        BubbleGameTestAccess::reset(game, 2, true, true);
        BubbleGameTestAccess::check(game, 1);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 1);
        CHECK(BubbleGameTestAccess::winsP2(game) == 1);

        BubbleGameTestAccess::reset(game, 2, true, true);
        BubbleGameTestAccess::announce(game, 1, false);
        BubbleGameTestAccess::check(game, 1);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 1);
        CHECK(BubbleGameTestAccess::cleared(game));

        BubbleGameTestAccess::reset(game, 2, true, true);
        BubbleGameTestAccess::check(game, 1);
        BubbleGameTestAccess::announce(game, 1, false);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 1);

        BubbleGameTestAccess::reset(game, 2, true, false);
        BubbleGameTestAccess::announce(game, 1, false);
        BubbleGameTestAccess::announce(game, 1, false);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 1);

        BubbleGameTestAccess::reset(game, 4, false, false);
        SetupSettings& teamSettings = BubbleGameTestAccess::settings(game);
        teamSettings.playerTeams[0] = teamSettings.playerTeams[2] = 1;
        teamSettings.playerTeams[1] = teamSettings.playerTeams[3] = 2;
        BubbleGameTestAccess::announce(game, 0, false);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        CHECK(BubbleGameTestAccess::player(game, 2).winCount == 1);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 0);
        CHECK(BubbleGameTestAccess::player(game, 3).winCount == 0);

        // Clear Mode credits the team exactly the same way elimination does --
        // via the actual CheckGameState path this time (board already empty
        // right after reset: default Bubble{} has bubbleId=-1, i.e. "no
        // bubble", so allClear() is true with no further setup), not the
        // announce() helper's synthetic ResolveRoundOutcome call.
        BubbleGameTestAccess::reset(game, 4, false, true);
        SetupSettings& clearTeamSettings = BubbleGameTestAccess::settings(game);
        clearTeamSettings.playerTeams[0] = clearTeamSettings.playerTeams[2] = 1;
        clearTeamSettings.playerTeams[1] = clearTeamSettings.playerTeams[3] = 2;
        BubbleGameTestAccess::check(game, 0);
        CHECK(BubbleGameTestAccess::finished(game));
        CHECK(BubbleGameTestAccess::cleared(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        CHECK(BubbleGameTestAccess::player(game, 2).winCount == 1);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 0);
        CHECK(BubbleGameTestAccess::player(game, 3).winCount == 0);

        // Continue enabled: the sole survivor receives one win, but a 2P match cannot restart alone.
        BubbleGameTestAccess::reset(game, 2, true, false);
        BubbleGameTestAccess::settings(game).continueWhenPlayersLeave = true;
        BubbleGameTestAccess::depart(game, 1);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        CHECK(BubbleGameTestAccess::matchOver(game));

        // Continue disabled: show the survivor, do not credit the abandoned round.
        BubbleGameTestAccess::reset(game, 2, true, false);
        BubbleGameTestAccess::settings(game).continueWhenPlayersLeave = false;
        BubbleGameTestAccess::depart(game, 1);
        CHECK(BubbleGameTestAccess::player(game, 0).mpWinner);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 0);
        CHECK(BubbleGameTestAccess::matchOver(game));

        // Four players on two teams: departure leaving one team resolves both teammates as winners.
        BubbleGameTestAccess::reset(game, 4, true, false);
        SetupSettings& departureTeamSettings = BubbleGameTestAccess::settings(game);
        departureTeamSettings.continueWhenPlayersLeave = true;
        departureTeamSettings.playerTeams[0] = departureTeamSettings.playerTeams[2] = 1;
        departureTeamSettings.playerTeams[1] = departureTeamSettings.playerTeams[3] = 2;
        BubbleGameTestAccess::depart(game, 1);
        BubbleGameTestAccess::depart(game, 3);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        CHECK(BubbleGameTestAccess::player(game, 2).winCount == 1);

        // A credited departure win reaches the configured limit.
        BubbleGameTestAccess::reset(game, 2, true, false);
        SetupSettings& limitSettings = BubbleGameTestAccess::settings(game);
        limitSettings.continueWhenPlayersLeave = true;
        limitSettings.victoriesLimit = 2;
        BubbleGameTestAccess::player(game, 0).winCount = 1;
        BubbleGameTestAccess::depart(game, 1);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 2);
        CHECK(BubbleGameTestAccess::matchOver(game));

        // An abandoned round that ends in a draw still ends the match.
        BubbleGameTestAccess::reset(game, 3, true, false);
        BubbleGameTestAccess::settings(game).continueWhenPlayersLeave = false;
        BubbleGameTestAccess::depart(game, 2);
        PutDangerBubble(BubbleGameTestAccess::player(game, 0));
        PutDangerBubble(BubbleGameTestAccess::player(game, 1));
        BubbleGameTestAccess::check(game, 0);
        CHECK(BubbleGameTestAccess::lost(game));
        CHECK(BubbleGameTestAccess::matchOver(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 0);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 0);

        // A late departure ends an already-finished match when continuation is disabled.
        BubbleGameTestAccess::reset(game, 3, true, false);
        BubbleGameTestAccess::settings(game).continueWhenPlayersLeave = false;
        BubbleGameTestAccess::announce(game, 0, false);
        CHECK(!BubbleGameTestAccess::matchOver(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        BubbleGameTestAccess::depart(game, 2);
        CHECK(BubbleGameTestAccess::matchOver(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);

        // A player leaving mid-match must not strand the survivors: the seat
        // that left will never send its 'n', so the count it is measured
        // against has to come down with it. This is the arithmetic behind the
        // re-check in ProcessNetworkMessages' 'l' branch -- without it, three
        // players minus one leaves two waiting forever on a third answer.
        {
            BubbleGameTestAccess::reset(game, 4, true, false);
            BubbleGameTestAccess::settings(game).continueWhenPlayersLeave = true;
            CHECK(BubbleGameTestAccess::connected(game) == 4);

            // Two of the three opponents have answered; the third has not.
            BubbleGameTestAccess::beginWaiting(game);
            BubbleGameTestAccess::readyCount(game) = 2;
            CHECK(!BubbleGameTestAccess::everyoneAnswered(game));

            // The silent one leaves. The round can now go ahead.
            BubbleGameTestAccess::depart(game, 3);
            CHECK(BubbleGameTestAccess::connected(game) == 3);
            CHECK(BubbleGameTestAccess::everyoneAnswered(game));

            // And a player who had already answered leaving cannot push the
            // count back below the line.
            BubbleGameTestAccess::depart(game, 2);
            CHECK(BubbleGameTestAccess::connected(game) == 2);
            CHECK(BubbleGameTestAccess::everyoneAnswered(game));
        }

        // A late departure cannot restart an already-finished 2P match alone.
        BubbleGameTestAccess::reset(game, 2, true, false);
        BubbleGameTestAccess::settings(game).continueWhenPlayersLeave = true;
        BubbleGameTestAccess::announce(game, 0, false);
        CHECK(!BubbleGameTestAccess::matchOver(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        BubbleGameTestAccess::beginWaiting(game);
        BubbleGameTestAccess::depart(game, 1);
        CHECK(BubbleGameTestAccess::matchOver(game));
        CHECK(!BubbleGameTestAccess::waiting(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);

        // Late departures cannot restart an already-finished match with one connected team.
        BubbleGameTestAccess::reset(game, 4, true, false);
        SetupSettings& lateTeamSettings = BubbleGameTestAccess::settings(game);
        lateTeamSettings.continueWhenPlayersLeave = true;
        lateTeamSettings.playerTeams[0] = lateTeamSettings.playerTeams[2] = 1;
        lateTeamSettings.playerTeams[1] = lateTeamSettings.playerTeams[3] = 2;
        BubbleGameTestAccess::announce(game, 0, false);
        CHECK(!BubbleGameTestAccess::matchOver(game));
        BubbleGameTestAccess::depart(game, 1);
        CHECK(!BubbleGameTestAccess::matchOver(game));
        BubbleGameTestAccess::depart(game, 3);
        CHECK(BubbleGameTestAccess::matchOver(game));
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        CHECK(BubbleGameTestAccess::player(game, 2).winCount == 1);

        // A flipped grid reserves the whole adjacent color group for one chain.
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleArray& flipped = BubbleGameTestAccess::player(game, 0);
        ShapeBoard(flipped, true);
        flipped.bubbleMap[0][0].bubbleId = 2;
        flipped.bubbleMap[1][1].bubbleId = 2;
        singleBubbles = {
            FallingBubble(0, 2, 200),
            FallingBubble(0, 2, 180),
        };
        BubbleGameTestAccess::assignChains(game, 0);
        CHECK(CountChainsForColor(2) == 1);

        // Removing the root chain's target group invalidates its dependent chain.
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleArray& standard = BubbleGameTestAccess::player(game, 0);
        ShapeBoard(standard, false);
        standard.bubbleMap[0][0].bubbleId = 0;
        standard.bubbleMap[0][1].bubbleId = 0;
        standard.bubbleMap[1][1].bubbleId = 1;
        standard.bubbleMap[1][2].bubbleId = 1;
        singleBubbles = {
            FallingBubble(0, 0, 200),
            FallingBubble(0, 1, 180),
        };
        BubbleGameTestAccess::assignChains(game, 0);
        CHECK(CountChainsForColor(0) == 1);
        CHECK(CountChainsForColor(1) == 0);

        // Maximum frame deltas must not tunnel a full-size launch through a bubble.
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleArray& full = BubbleGameTestAccess::player(game, 0);
        ShapeBoard(full, false);
        full.bubbleOffset = {354, 40};
        full.leftLimit = 354;
        full.rightLimit = 610;
        full.topLimit = 40;
        full.bubbleMap[2][3].bubbleId = 0;
        full.bubbleMap[2][3].pos = {450, 96};
        singleBubbles = {VerticalLaunch(0, 1, 450, 136, 32, 354, 610, 40)};
        for (int frame = 0; frame < 2 && !singleBubbles.empty(); ++frame)
            BubbleGameTestAccess::updateAtScale(game, 15.0f);
        const auto fullLanding = FindUniqueBubbleByColor(full, 1);
        CHECK(CountBubblesForColor(full, 1) == 1);
        CHECK(IsExpectedNeighbor(fullLanding));
        CHECK(fullLanding.first != 0);
        CHECK(full.bubbleMap[2][3].bubbleId == 0);
        CHECK(full.stickAnimPos.y > full.topLimit);

        // The same maximum delta must remain collision-safe on a mini board.
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleArray& mini = BubbleGameTestAccess::player(game, 1);
        ShapeBoard(mini, false);
        mini.bubbleOffset = {20, 19};
        mini.leftLimit = 20;
        mini.rightLimit = 148;
        mini.topLimit = 19;
        mini.bubbleMap[2][3].bubbleId = 0;
        mini.bubbleMap[2][3].pos = {68, 47};
        singleBubbles = {VerticalLaunch(1, 1, 68, 67, 16, 20, 148, 19)};
        for (int frame = 0; frame < 2 && !singleBubbles.empty(); ++frame)
            BubbleGameTestAccess::updateAtScale(game, 15.0f);
        const auto miniLanding = FindUniqueBubbleByColor(mini, 1);
        CHECK(CountBubblesForColor(mini, 1) == 1);
        CHECK(IsExpectedNeighbor(miniLanding));
        CHECK(miniLanding.first != 0);
        CHECK(mini.bubbleMap[2][3].bubbleId == 0);
        CHECK(mini.stickAnimPos.y > mini.topLimit);
    }

    // --- Colours from a peer are bounded to the bubble textures -----------
    // Every colour ends up indexing a BUBBLE_STYLES-sized texture array, so a
    // modified client sending 99 (or -1) must not reach a board, a launcher
    // or a falling malus.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, true, false);
        BubbleArray& remote = BubbleGameTestAccess::player(game, 1);
        remote.lobbyPlayerId = 7;
        remote.nextBubble = 2;
        remote.nextColors = {1, 1, 1, 1, 1, 1, 1, 1};

        // 'f': the shot still fires, the bad next colour is dropped.
        BubbleGameTestAccess::inbound(game, 7, "f1.571:99");
        CHECK(remote.mpFirePending);
        CHECK(remote.nextBubble == 2);
        BubbleGameTestAccess::inbound(game, 7, "f1.571:-1");
        CHECK(remote.nextBubble == 2);
        BubbleGameTestAccess::inbound(game, 7, "f1.571:5");
        CHECK(remote.nextBubble == 5);

        // A non-finite or wild angle is clamped to the mouse aim's range.
        BubbleGameTestAccess::inbound(game, 7, "fnan:5");
        CHECK(remote.pendingAngle == (float)PI / 2.0f);
        CHECK(remote.shooterSprite.angle == (float)PI / 2.0f);
        BubbleGameTestAccess::inbound(game, 7, "finf:5");
        CHECK(remote.pendingAngle == (float)PI / 2.0f);
        BubbleGameTestAccess::inbound(game, 7, "f1e30:5");
        CHECK(remote.pendingAngle == (float)PI - 0.1f);
        BubbleGameTestAccess::inbound(game, 7, "f-7:5");
        CHECK(remote.pendingAngle == 0.1f);
        BubbleGameTestAccess::inbound(game, 7, "f1.2:5");
        CHECK(remote.pendingAngle == 1.2f);
        BubbleGameTestAccess::inbound(game, 7, "f1.2:5;99");
        CHECK(remote.pendingLaunchColor == -1);
        BubbleGameTestAccess::inbound(game, 7, "f1.2:5;-2");
        CHECK(remote.pendingLaunchColor == -1);
        BubbleGameTestAccess::inbound(game, 7, "f1.2:5;3");
        CHECK(remote.pendingLaunchColor == 3);
        remote.pendingLaunchColor = -1;
        remote.mpFirePending = false;

        // 's': position kept, colour deferred to the bubble in flight, and a
        // queue with any bad entry leaves the old queue and next bubble.
        BubbleGameTestAccess::inbound(game, 7, "s3:0:99:3 3 3 3 3 3 3 99");
        CHECK(remote.mpStickPending);
        CHECK(remote.stickCx == 3 && remote.stickCy == 0);
        CHECK(!IsValidBubbleColor(remote.stickCol));
        CHECK(remote.nextBubble == 5);
        CHECK(remote.nextColors == std::vector<int>(8, 1));

        ShapeBoard(remote, false);
        remote.bubbleOffset = {20, 19};
        remote.leftLimit = 20;
        remote.rightLimit = 148;
        remote.topLimit = 19;
        singleBubbles = {VerticalLaunch(1, 4, 68, 300, 16, 20, 148, 19)};
        BubbleGameTestAccess::updateAtScale(game, 1.0f);
        CHECK(!remote.mpStickPending);
        CHECK(remote.bubbleMap[0][3].bubbleId == 4);
        for (const auto& row : remote.bubbleMap)
            for (const Bubble& bubble : row)
                CHECK(bubble.bubbleId == -1 || IsValidBubbleColor(bubble.bubbleId));

        // A well-formed 's' still syncs the queue and next bubble.
        BubbleGameTestAccess::inbound(game, 7, "s4:0:2:6 0 1 2 3 4 5 6");
        CHECK(remote.stickCol == 2);
        CHECK(remote.nextBubble == 6);
        CHECK(remote.nextColors == (std::vector<int>{6, 0, 1, 2, 3, 4, 5, 6}));
        remote.mpStickPending = false;

        // 'm': a malus with a bad colour never starts falling.
        singleBubbles.clear();
        malusBubbles.clear();
        BubbleGameTestAccess::inbound(game, 7, "m99:2:5:5");
        BubbleGameTestAccess::inbound(game, 7, "m-3:2:5:5");
        CHECK(malusBubbles.empty());
        BubbleGameTestAccess::inbound(game, 7, "m3:2:5:5");
        CHECK(malusBubbles.size() == 1);
        malusBubbles.clear();

        // The board itself refuses one, whoever asks.
        remote.PlacePlayerBubble(BUBBLE_STYLES, 1, 1);
        remote.PlacePlayerBubble(-1, 1, 1);
        CHECK(remote.bubbleMap[1][1].bubbleId == -1);
    }

    // --- IsTouchBackSwipe -------------------------------------------------
    // Touch is the only input with no other way out of a round, and the cost of
    // a false positive is a quit mid-game, so the gesture is deliberately hard
    // to trigger by accident.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);

        SDL_Rect& shooter = BubbleGameTestAccess::player(game, 0).shooterSprite.rect;
        shooter = {300, 400, 40, 48};
        const float barrel = 400.f + 48.f * 0.5f;   // shooter centre
        const float below = barrel + 20.f;          // inside the dead band
        const float above = barrel - 60.f;          // where aiming still acts

        // A long leftward swipe low on the screen: the intended gesture.
        CHECK(game.IsTouchBackSwipe(500.f, below, 300.f, below));

        // The same swipe higher up is someone aiming, and must not quit.
        CHECK(!game.IsTouchBackSwipe(500.f, above, 300.f, above));

        // Direction matters: rightward is not a back gesture.
        CHECK(!game.IsTouchBackSwipe(300.f, below, 500.f, below));

        // Too short to be deliberate.
        CHECK(!game.IsTouchBackSwipe(400.f, below, 330.f, below));

        // Long enough, but diagonal rather than a horizontal swipe.
        CHECK(!game.IsTouchBackSwipe(500.f, below, 380.f, below - 100.f));

        // A plain tap is not a swipe.
        CHECK(!game.IsTouchBackSwipe(400.f, below, 400.f, below));

        // Chatting swallows input; the gesture must not fire behind the prompt.
        BubbleGameTestAccess::chatting(game) = true;
        CHECK(!game.IsTouchBackSwipe(500.f, below, 300.f, below));
        BubbleGameTestAccess::chatting(game) = false;
        CHECK(game.IsTouchBackSwipe(500.f, below, 300.f, below));
    }

    // --- Malus landing rows -----------------------------------------------
    // A malus bubble rises from below and parks one row under whatever it
    // meets. When its column holds nothing at all there is no "whatever" to
    // park under, and parking at row 1 regardless leaves it hanging with an
    // empty ceiling cell above it. Nothing sweeps that up: detached grid
    // bubbles are only removed by CheckAirBubbles, which CheckPossibleDestroy
    // runs only after a pop, and a malus landing alone pops nothing. Boards
    // empty out columns routinely late in a round, and mini boards in 3+
    // player games take malus from every opponent at once, which is where this
    // was visible as bubbles stuck in mid-air.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 4, false, false);
        BubbleArray& mini = BubbleGameTestAccess::player(game, 1);
        ShapeBoard(mini, false);
        mini.bubbleOffset = {20, 19};
        mini.leftLimit = 20; mini.rightLimit = 148; mini.topLimit = 19;
        mini.numColors = 4;
        // Real per-cell positions, the way RandomLevel lays a mini board out.
        for (int row = 0; row < 13; ++row) {
            const int size = (int)mini.bubbleMap[row].size();
            const int sep = (size % 2 == 0) ? 0 : 8;
            for (int col = 0; col < size; ++col)
                mini.bubbleMap[row][col].pos = {sep + 16 * col + 20, 14 * row + 19};
        }
        // Cleared down to a single ceiling bubble in column 7, which is what a
        // round looks like just before a win. Malus columns are drawn from
        // 0..6, so whichever one comes up is guaranteed to be empty.
        mini.bubbleMap[0][7].bubbleId = 1;

        mini.malusQueue.push_back(0);
        BubbleGameTestAccess::runMalus(game, 1, 1000);
        CHECK(malusBubbles.size() == 1);
        if (malusBubbles.size() == 1) {
            // An empty column has to aim at the ceiling row itself, not one
            // row under it.
            CHECK(malusBubbles[0].cx >= 0 && malusBubbles[0].cx <= 6);
            CHECK(malusBubbles[0].stickY == 0);

            // The stick handler rescans the column when the bubble arrives,
            // because the board can change while it is still rising. That
            // rescan has to reach the same conclusion.
            malusBubbles[0].cx = 5;
            for (int frame = 0; frame < 4000 && !malusBubbles.empty(); ++frame)
                BubbleGameTestAccess::updateAtScale(game, 1.0f);
            CHECK(malusBubbles.empty());
            CHECK(mini.bubbleMap[0][5].bubbleId != -1);
            CHECK(mini.bubbleMap[1][5].bubbleId == -1);

            // The real proof: the connectivity sweep must not want to drop it.
            singleBubbles.clear();
            CHECK(BubbleGameTestAccess::checkAir(game, 1) == 0);
        }
    }

    // A column that does hold bubbles still takes the malus underneath them,
    // so the empty-column case above cannot have been fixed by always aiming
    // at the ceiling.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 4, false, false);
        BubbleArray& mini = BubbleGameTestAccess::player(game, 1);
        ShapeBoard(mini, false);
        mini.bubbleOffset = {20, 19};
        mini.leftLimit = 20; mini.rightLimit = 148; mini.topLimit = 19;
        mini.numColors = 4;
        for (int row = 0; row < 13; ++row) {
            const int size = (int)mini.bubbleMap[row].size();
            const int sep = (size % 2 == 0) ? 0 : 8;
            for (int col = 0; col < size; ++col)
                mini.bubbleMap[row][col].pos = {sep + 16 * col + 20, 14 * row + 19};
        }
        for (int row = 0; row <= 3; ++row)
            for (int col = 0; col < (int)mini.bubbleMap[row].size(); ++col)
                mini.bubbleMap[row][col].bubbleId = 1;

        mini.malusQueue.push_back(0);
        BubbleGameTestAccess::runMalus(game, 1, 1000);
        CHECK(malusBubbles.size() == 1);
        if (malusBubbles.size() == 1) {
            CHECK(malusBubbles[0].stickY == 4);
            malusBubbles[0].cx = 5;
            for (int frame = 0; frame < 4000 && !malusBubbles.empty(); ++frame)
                BubbleGameTestAccess::updateAtScale(game, 1.0f);
            CHECK(malusBubbles.empty());
            CHECK(mini.bubbleMap[4][5].bubbleId != -1);
        }
    }

    // --- Chain-reaction arc thresholds -------------------------------------
    // A chain bubble falls until it passes a screen-space threshold, then
    // swings back up to its target. The threshold belongs to the board's slot
    // (original bin/frozen-bubble line 2525), so a top mini board must turn
    // around while it is still near its own board rather than after crossing
    // the centre board on its way toward the bottom of the screen.
    {
        BubbleGame game(renderer);

        struct Case { int players; int array; int expected; const char* what; };
        const Case cases[] = {
            {2, 0, 380, "two-player left board"},
            {2, 1, 380, "two-player right board"},
            {4, 0, 380, "centre board"},
            {4, 1, 185, "top-left mini"},
            {4, 2, 185, "top-right mini"},
            {5, 3, 415, "bottom-left mini"},
            {5, 4, 415, "bottom-right mini"},
        };

        for (const Case& c : cases) {
            BubbleGameTestAccess::reset(game, c.players, false, false);
            BubbleArray& board = BubbleGameTestAccess::player(game, c.array);
            ShapeBoard(board, false);
            board.bubbleMap[0][0].bubbleId = 2;
            board.bubbleMap[1][0].bubbleId = 2;
            singleBubbles = {FallingBubble(c.array, 2, 100)};
            BubbleGameTestAccess::assignChains(game, c.array);
            CHECK(singleBubbles.size() == 1);
            if (singleBubbles.size() == 1) {
                CHECK(singleBubbles[0].chainExists);
                CHECK(singleBubbles[0].chainArcThreshold == c.expected);
                if (singleBubbles[0].chainArcThreshold != c.expected)
                    std::fprintf(stderr, "  (%s: got %d, wanted %d)\n",
                                 c.what, singleBubbles[0].chainArcThreshold,
                                 c.expected);
            }
        }

        // Above five players a board is parked into one of the same four
        // slots, so the threshold follows the slot rather than the array index.
        BubbleGameTestAccess::reset(game, 8, false, false);
        BubbleArray& parked = BubbleGameTestAccess::player(game, 6);
        ShapeBoard(parked, false);
        parked.parkedSlot = 3;  // bottom-right
        parked.bubbleMap[0][0].bubbleId = 2;
        parked.bubbleMap[1][0].bubbleId = 2;
        singleBubbles = {FallingBubble(6, 2, 100)};
        BubbleGameTestAccess::assignChains(game, 6);
        CHECK(singleBubbles.size() == 1);
        if (singleBubbles.size() == 1)
            CHECK(singleBubbles[0].chainArcThreshold == 415);
    }

    // And the threshold has to actually keep the swing inside the board: a
    // top-left mini board runs from y=19 to about y=201, so its chain bubble
    // must turn around near there. Under the old global 380 it sank to y=424
    // first -- through the centre board and into the bottom-left slot -- which
    // is what a player saw as a bubble adrift in someone else's board.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 4, false, false);
        BubbleArray& mini = BubbleGameTestAccess::player(game, 1);
        ShapeBoard(mini, false);
        mini.bubbleOffset = {20, 19};
        mini.leftLimit = 20; mini.rightLimit = 148; mini.topLimit = 19;
        for (int row = 0; row < 13; ++row) {
            const int size = (int)mini.bubbleMap[row].size();
            const int sep = (size % 2 == 0) ? 0 : 8;
            for (int col = 0; col < size; ++col)
                mini.bubbleMap[row][col].pos = {sep + 16 * col + 20, 14 * row + 19};
        }
        mini.bubbleMap[0][0].bubbleId = 2;
        mini.bubbleMap[1][0].bubbleId = 2;

        SingleBubble faller{};
        faller.assignedArray = 1;
        faller.bubbleId = 2;
        faller.posX = 60; faller.posY = 100;
        faller.pos = {60, 100};
        faller.falling = true;
        faller.bubbleSize = 16;
        faller.leftLimit = 20; faller.rightLimit = 148; faller.topLimit = 19;
        singleBubbles = {faller};
        BubbleGameTestAccess::assignChains(game, 1);

        float deepest = 0.0f;
        for (int frame = 0; frame < 600; ++frame) {
            bool inFlight = false;
            for (const SingleBubble& sb : singleBubbles) {
                if (sb.chainExists && !sb.shouldClear && !sb.chainReachedDest) {
                    if (sb.posY > deepest) deepest = sb.posY;
                    inFlight = true;
                }
            }
            if (!inFlight) break;
            BubbleGameTestAccess::updateAtScale(game, 1.0f);
        }
        CHECK(deepest > 0.0f);
        CHECK(deepest < 230.0f);
        if (deepest >= 230.0f)
            std::fprintf(stderr, "  (mini chain bubble sank to y=%.1f)\n", deepest);
    }

    // --- Board ownership ---------------------------------------------------
    // Which boards this client simulates. Every site that used to ask
    // "is this array 0?" now asks this, so a bot the host runs is simulated
    // and spoken for exactly as the player's own board is, while a remote
    // player's board stays replayed from their messages.
    {
        BubbleGame game(renderer);

        // Local game: every board is ours, bot or not.
        BubbleGameTestAccess::reset(game, 4, false, false);
        for (int p = 0; p < 4; ++p) CHECK(BubbleGameTestAccess::owns(game, p));

        // Network game: only our own player.
        BubbleGameTestAccess::reset(game, 4, true, false);
        CHECK(BubbleGameTestAccess::owns(game, 0));
        for (int p = 1; p < 4; ++p) CHECK(!BubbleGameTestAccess::owns(game, p));

        // ...plus any bot we are hosting, which is the whole point.
        BubbleGameTestAccess::player(game, 2).isBot = true;
        CHECK(BubbleGameTestAccess::owns(game, 0));
        CHECK(!BubbleGameTestAccess::owns(game, 1));
        CHECK(BubbleGameTestAccess::owns(game, 2));
        CHECK(!BubbleGameTestAccess::owns(game, 3));
    }

    // --- Malus targeting from a bot's board --------------------------------
    // SendMalusToOpponent was written throughout around array 0 being the
    // attacker. A bot attacks from its own board, so its own seat has to be
    // excluded and its own team consulted -- not the player's.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 5, true, false);
        BubbleGameTestAccess::player(game, 3).isBot = true;

        // A bot never targets itself, and does target the player.
        const std::vector<int> fromBot = BubbleGameTestAccess::opponentsOf(game, 3);
        CHECK(std::find(fromBot.begin(), fromBot.end(), 3) == fromBot.end());
        CHECK(std::find(fromBot.begin(), fromBot.end(), 0) != fromBot.end());
        CHECK(fromBot.size() == 4);

        // The player's own list is unchanged by any of this.
        const std::vector<int> fromPlayer = BubbleGameTestAccess::opponentsOf(game, 0);
        CHECK(std::find(fromPlayer.begin(), fromPlayer.end(), 0) == fromPlayer.end());
        CHECK(fromPlayer.size() == 4);

        // The dead are not targets.
        BubbleGameTestAccess::player(game, 1).playerState = BubbleArray::PlayerState::LOST;
        BubbleGameTestAccess::player(game, 4).playerState = BubbleArray::PlayerState::LEFT;
        const std::vector<int> living = BubbleGameTestAccess::opponentsOf(game, 3);
        CHECK(living.size() == 2);
        CHECK(std::find(living.begin(), living.end(), 1) == living.end());
        CHECK(std::find(living.begin(), living.end(), 4) == living.end());
    }

    // Team mode reads the attacker's team, so a bot does not shell its own
    // side just because the player is on a different one.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 4, true, false);
        SetupSettings& settings = BubbleGameTestAccess::settings(game);
        settings.playerTeams[0] = 1;
        settings.playerTeams[1] = 2;
        settings.playerTeams[2] = 1;
        settings.playerTeams[3] = 2;
        BubbleGameTestAccess::player(game, 1).isBot = true;

        // The bot is on team 2 with player 3, and attacks team 1 only.
        const std::vector<int> fromBot = BubbleGameTestAccess::opponentsOf(game, 1);
        CHECK(fromBot.size() == 2);
        CHECK(std::find(fromBot.begin(), fromBot.end(), 0) != fromBot.end());
        CHECK(std::find(fromBot.begin(), fromBot.end(), 2) != fromBot.end());
        CHECK(std::find(fromBot.begin(), fromBot.end(), 3) == fromBot.end());

        // The player, on team 1, attacks the other half.
        const std::vector<int> fromPlayer = BubbleGameTestAccess::opponentsOf(game, 0);
        CHECK(fromPlayer.size() == 2);
        CHECK(std::find(fromPlayer.begin(), fromPlayer.end(), 1) != fromPlayer.end());
        CHECK(std::find(fromPlayer.begin(), fromPlayer.end(), 3) != fromPlayer.end());
        CHECK(std::find(fromPlayer.begin(), fromPlayer.end(), 2) == fromPlayer.end());
    }

    // --- NewGame() network seat remap: playerTeams must follow the same
    // lobby-slot -> bubbleArray remap as colors/compression/aimGuide -------
    //
    // Reported live: "clear mode with teams set doesn't attribute win to
    // team," reproduced with 4 bots + Auto 3. Root cause was in NewGame(),
    // not the team-crediting logic exercised above (which was already
    // correct) -- setup.playerTeams[] is indexed by the room's own player
    // list order (host=slot 0, then join order), same as
    // setup.playerColors[]/disableCompression[]/aimGuide[]. But
    // bubbleArrays[0] is always the *local* player regardless of their room
    // slot, and every other array is seated by AssignRemoteSeats/SeatBots in
    // ascending player-id order, not room-list order -- the two orders agree
    // only when they happen to coincide. NewGame already remaps colors,
    // compression and aimGuide from slot order to array order for exactly
    // this reason; playerTeams was the one field that remap loop never
    // covered, so every array silently read whichever *other* player's team
    // happened to share its array index (or kNoTeam, if none did).
    //
    // Deliberately built so slot order and id order disagree: room-list
    // order is host, bot_b, bot_a (slots 0,1,2), but bot_a's id (10) sorts
    // before bot_b's (20), so AssignRemoteSeats seats them the other way
    // around: array 1 = bot_a, array 2 = bot_b.
    {
        BubbleGame game(renderer);
        NetworkClient* nc = NetworkClient::Instance();
        NetworkClientTestAccess::SetPlayerNick(*nc, "host");
        NetworkClientTestAccess::SetState(*nc, IN_GAME);
        NetworkClientTestAccess::SetMyPlayerId(*nc, 99);
        NetworkClientTestAccess::SetPlayerIdToNick(*nc, {{10, "bot_a"}, {20, "bot_b"}, {99, "host"}});

        GameRoom room;
        room.creator = "host";
        room.players.push_back({"host", "", false});
        room.players.push_back({"bot_b", "", false});
        room.players.push_back({"bot_a", "", false});
        NetworkClientTestAccess::SetCurrentGame(*nc, &room);

        SetupSettings settings;
        settings.playerCount = 3;
        settings.networkGame = true;
        settings.randomLevels = true;
        settings.gameMode = GameMode::Clear;
        // Indexed by room slot: host=team1, bot_b(slot1)=team2, bot_a(slot2)=team3.
        settings.playerTeams[0] = 1;
        settings.playerTeams[1] = 2;
        settings.playerTeams[2] = 3;
        for (int i = 0; i < 5; ++i) settings.playerColors[i] = 8;
        // New rows, slot-indexed like the teams: host 15, bot_b 12, bot_a 20.
        settings.newRowShots[0] = 15;
        settings.newRowShots[1] = 12;
        settings.newRowShots[2] = 20;

        game.NewGame(settings);

        // Remapped by nick with the rest, and the countdown starts from it.
        CHECK(BubbleGameTestAccess::player(game, 0).newRowShots == 15);
        CHECK(BubbleGameTestAccess::player(game, 1).newRowShots == 20);  // bot_a
        CHECK(BubbleGameTestAccess::player(game, 2).newRowShots == 12);  // bot_b
        CHECK(BubbleGameTestAccess::player(game, 1).turnsToCompress == 20);
        CHECK(BubbleGameTestAccess::player(game, 2).turnsToCompress == 12);

        // Seating landed where AssignRemoteSeats' id-ascending order says it
        // should -- confirms the mismatch this test is built around is real,
        // not just asserted.
        CHECK(BubbleGameTestAccess::player(game, 0).playerNickname == "host");
        CHECK(BubbleGameTestAccess::player(game, 1).playerNickname == "bot_a");
        CHECK(BubbleGameTestAccess::player(game, 2).playerNickname == "bot_b");

        // The actual fix: each array's team follows its own player, not
        // whichever room slot happens to share its array index.
        SetupSettings& after = BubbleGameTestAccess::settings(game);
        CHECK(after.playerTeams[0] == 1);  // host, slot 0 -- array index matched slot here anyway
        CHECK(after.playerTeams[1] == 3);  // bot_a is room slot 2 (team 3), not slot 1 (team 2)
        CHECK(after.playerTeams[2] == 2);  // bot_b is room slot 1 (team 2), not slot 2 (team 3)

        // The mini-board attack-flash blink (bubblegame_render.cpp) must
        // actually run its countdown for a 3-5 player room, not just >5.
        // Reported live: "not seeing mini-board blink when i send malus to
        // opponents" in a 3-player room. attackFlashFramesLeft is set by
        // SendMalusToOpponent for every network game regardless of room
        // size, but the render side used to gate the whole block (including
        // the decrement) on playerCount > 5 -- so in this 3-player game the
        // counter was set on every attack and then never touched again,
        // and the border code it guards never ran. Driving the real
        // Render() call and checking the counter actually moved is the
        // only way to pin the render-side gate itself, not just the value
        // SendMalusToOpponent wrote.
        BubbleGameTestAccess::player(game, 1).attackFlashFramesLeft = 40;
        game.Render();
        CHECK(BubbleGameTestAccess::player(game, 1).attackFlashFramesLeft == 39);

        // Don't leak this fake room into any test that runs after this one.
        NetworkClientTestAccess::SetCurrentGame(*nc, nullptr);
        NetworkClientTestAccess::SetState(*nc, DISCONNECTED);
    }

    // --- Host migration: the creator leaving mid-match hands the lead on ---
    // Every client picks the remaining human with the lowest player id (the
    // original's is_leader() rule), skipping bots; the next round's level then comes from them instead of everyone
    // timing out on a sync from a player who is gone.
    {
        CHECK(IsLobbyBotNick("bot1-low") && IsLobbyBotNick("bot12-high") && IsLobbyBotNick("bot2-med"));
        CHECK(!IsLobbyBotNick("bot") && !IsLobbyBotNick("bot-low") && !IsLobbyBotNick("bot1-max") &&
              !IsLobbyBotNick("robot1-low") && !IsLobbyBotNick("zoe"));

        BubbleGame game(renderer);
        NetworkClient* nc = NetworkClient::Instance();
        NetworkClientTestAccess::SetPlayerNick(*nc, "zed");
        NetworkClientTestAccess::SetState(*nc, IN_GAME);
        NetworkClientTestAccess::SetMyPlayerId(*nc, 40);
        NetworkClientTestAccess::SetPlayerIdToNick(*nc,
            {{10, "host"}, {20, "bot1-low"}, {30, "mia"}, {40, "zed"}});
        GameRoom room;
        room.creator = "host";
        for (const char* n : {"host", "bot1-low", "mia", "zed"}) room.players.push_back({n, "", false});
        NetworkClientTestAccess::SetCurrentGame(*nc, &room);

        SetupSettings settings;
        settings.playerCount = 4;
        settings.networkGame = true;
        settings.randomLevels = true;
        settings.continueWhenPlayersLeave = true;
        // NewGame as the leader (a joiner would wait for a level sync no
        // one sends here), then hand the room back to its real creator.
        room.creator = "zed";
        game.NewGame(settings);
        room.creator = "host";
        CHECK(!nc->IsLeader());

        int hostIdx = -1, miaIdx = -1;
        for (int i = 0; i < 4; ++i) {
            if (BubbleGameTestAccess::player(game, i).playerNickname == "host") hostIdx = i;
            if (BubbleGameTestAccess::player(game, i).playerNickname == "mia") miaIdx = i;
        }
        CHECK(hostIdx > 0 && miaIdx > 0);
        // A non-creator leaving changes nothing.
        if (miaIdx > 0) BubbleGameTestAccess::depart(game, miaIdx);
        CHECK(nc->RoomCreator() == "host");
        // The creator leaving: mia has gone and bot1-low is a bot, so zed
        // (this client) leads now.
        if (hostIdx > 0) BubbleGameTestAccess::depart(game, hostIdx);
        CHECK(nc->RoomCreator() == "zed");
        CHECK(nc->IsLeader());

        NetworkClientTestAccess::SetCurrentGame(*nc, nullptr);
        NetworkClientTestAccess::SetState(*nc, DISCONNECTED);
    }

    // --- SmoothTowards: damps the aim guide's per-frame deltaScale jitter --
    //
    // SDL_GetTicks() has whole-millisecond resolution, so a steady 60fps
    // frame's own "elapsed" alternates between 16ms and 17ms every single
    // frame -- an exact, persistent oscillation in deltaScale (see
    // FrozenBubble::RunOneFrame), not incidental noise. DrawAimGuide
    // re-simulates its entire multi-hundred-step preview path from scratch
    // every frame, so that oscillation used to accumulate over the path and
    // visibly shimmer the dotted line every frame even with the aim held
    // perfectly still (reported live: "the autoaim display is gittery").
    {
        // The 16/17ms pair at 60fps and speedMultiplier=1.0: deltaScale
        // alternates between (16/16.667) = 0.96 and (17/16.667) = 1.02.
        const float lo = 0.96f, hi = 1.02f;
        float smoothed = 1.0f;
        float minSeen = smoothed, maxSeen = smoothed;
        for (int i = 0; i < 40; i++) {
            smoothed = SmoothTowards(smoothed, (i % 2 == 0) ? lo : hi);
            minSeen = std::min(minSeen, smoothed);
            maxSeen = std::max(maxSeen, smoothed);
        }
        // The defect this pins: passed straight through (rate=1.0, the
        // pre-fix behavior of using deltaScale raw), the smoothed value
        // would alternate across the whole 0.96-1.02 range every step. The
        // fix must hold it far tighter than that once settled.
        CHECK(maxSeen - minSeen < (hi - lo) * 0.5f);

        // It must still track a real, sustained change (an actual
        // frame-rate drop, or the player raising the speed-multiplier
        // setting) within a handful of frames, not lag indefinitely.
        float tracking = 1.0f;
        for (int i = 0; i < 30; i++) tracking = SmoothTowards(tracking, 3.0f);
        CHECK(fabsf(tracking - 3.0f) < 0.01f);

        // A non-finite target (a stalled/garbage deltaScale reading) must
        // leave the running smoothed value alone rather than poisoning it.
        CHECK(SmoothTowards(1.5f, std::numeric_limits<float>::quiet_NaN()) == 1.5f);
    }

    // --- Mouse/touch fire must respect a dead player's board --
    //
    // Reported live in online multiplayer: a player who has already lost a
    // round (their board frozen, other players still going) could keep
    // firing bubbles. UpdatePenguin's keyboard/gamepad path already clears
    // shooterAction for a dead player, but HandleMouseFire/HandleMouseAim
    // are a separate injection path (mouseFirePending, applied
    // unconditionally in UpdatePenguin) that bypassed that gate entirely --
    // IsGameFinished() only covers the whole round ending, not this one
    // player losing while the round continues for everyone else.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, true, false);
        BubbleGameTestAccess::settings(game).mouseEnabled = true;
        BubbleArray& local = BubbleGameTestAccess::player(game, 0);

        // Sanity check: a live player's click/aim still goes through.
        local.playerState = BubbleArray::PlayerState::ALIVE;
        game.HandleMouseFire();
        CHECK(local.mouseFirePending);
        local.mouseFirePending = false;
        game.HandleMouseAim(local.shooterSprite.rect.x + local.shooterSprite.rect.w * 0.5f,
                             local.shooterSprite.rect.y - 40.f);
        CHECK(local.mouseTargetAngle >= 0.f);

        // A dead player must not be able to aim or fire by mouse/touch.
        local.playerState = BubbleArray::PlayerState::LOST;
        local.mouseTargetAngle = -1.f;
        game.HandleMouseFire();
        CHECK(!local.mouseFirePending);
        game.HandleMouseAim(local.shooterSprite.rect.x + local.shooterSprite.rect.w * 0.5f,
                             local.shooterSprite.rect.y - 40.f);
        CHECK(local.mouseTargetAngle < 0.f);
    }

    // --- Mixed input goes to mouse/touch, never nowhere -----------------
    //
    // Reported from a 1-player web run: played by mouse to level 64, the
    // online board stopped at 54. A level whose shots mixed inputs used to be
    // recorded nowhere, and the hurry timer's forced shot counts as keyboard,
    // so one long pause on a mouse level was enough. Now any mouse/touch
    // shot makes the level a mouse/touch one, in either order.
    for (int mouseFirst = 0; mouseFirst < 2; ++mouseFirst) {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleArray& p = BubbleGameTestAccess::player(game, 0);
        const int shots0 = BubbleGameTestAccess::runShots(game);
        auto mouseShot = [&] {
            p.newShoot = true;
            p.mouseFirePending = true;
            BubbleGameTestAccess::penguin(game, 0);
        };
        auto hurryShot = [&] {
            p.newShoot = true;
            p.hurryTimer = TIME_HURRY_MAX;
            BubbleGameTestAccess::penguin(game, 0);
        };
        if (mouseFirst) { mouseShot(); hurryShot(); }
        else {
            hurryShot();
            CHECK(BubbleGameTestAccess::scoringKeyboard(game));
            mouseShot();
        }
        CHECK(BubbleGameTestAccess::runShots(game) == shots0 + 2);
        CHECK(BubbleGameTestAccess::scoringMouse(game));
    }

    // ---- Fire next (1-player) ------------------------------------------
    // The swap button: the first press pockets the loaded bubble and brings
    // the next one up, firing nothing; every press after that fires the
    // pocketed bubble and pockets the loaded one. Bound here to a pad
    // button's virtual scancode, the one key state a headless test can hold.
    {
        GameSettings* gs = GameSettings::Instance();
        const PlayerKeys savedKeys = gs->player1Keys;
        const SDL_Scancode nextKey = VirtualScancode(0, SDL_GAMEPAD_BUTTON_WEST);
        const SDL_Scancode fireKey = VirtualScancode(0, SDL_GAMEPAD_BUTTON_SOUTH);
        gs->player1Keys.fire = fireKey;
        gs->player1Keys.fireNext = nextKey;
        auto hold = [](SDL_Scancode sc, bool down) { virtualKeyState[sc - CTRL_SC_BASE] = down; };

        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleArray& p = BubbleGameTestAccess::player(game, 0);
        p.bubbleMap[0][0].bubbleId = 5;     // the only colour left: the new next
        p.curLaunch = 1;
        p.nextBubble = 2;
        p.newShoot = true;
        CHECK(BubbleGameTestAccess::runCounts(game));

        CHECK(p.pocketColor == -1);

        // First press: pocket the 1, the 2 comes up, a new next is drawn.
        hold(nextKey, true);
        BubbleGameTestAccess::penguin(game, 0);
        CHECK(singleBubbles.empty());
        CHECK(p.pocketColor == 1);
        CHECK(p.curLaunch == 2);
        CHECK(p.nextBubble == 5);
        CHECK(p.newShoot);
        CHECK(p.lastControls.fire && p.lastControls.fireNext);

        // Still held: the release interlock covers the swap button too.
        BubbleGameTestAccess::penguin(game, 0);
        CHECK(singleBubbles.empty());
        CHECK(p.pocketColor == 1);
        hold(nextKey, false);
        BubbleGameTestAccess::penguin(game, 0);

        // Second press: fire the pocketed 1; the loaded 2 takes the pocket
        // and the 5 comes up.
        hold(nextKey, true);
        BubbleGameTestAccess::penguin(game, 0);
        CHECK(singleBubbles.size() == 1);
        if (!singleBubbles.empty()) CHECK(singleBubbles.back().bubbleId == 1);
        CHECK(p.pocketColor == 2);
        CHECK(p.curLaunch == 5);
        // It counts for highscores like any other shot (user decision).
        CHECK(BubbleGameTestAccess::runCounts(game));
        hold(nextKey, false);
        singleBubbles.clear();
        p.newShoot = true;
        BubbleGameTestAccess::penguin(game, 0);

        // The ordinary trigger fires the loaded bubble and leaves the pocket.
        hold(fireKey, true);
        BubbleGameTestAccess::penguin(game, 0);
        CHECK(singleBubbles.size() == 1);
        if (!singleBubbles.empty()) CHECK(singleBubbles.back().bubbleId == 5);
        CHECK(p.pocketColor == 2);
        CHECK(!p.lastControls.fireNext);
        hold(fireKey, false);

        // A v2.4.140 replay's skip shot still fires the next bubble and keeps
        // the loaded one, so old recordings play back as they were.
        {
            singleBubbles.clear();
            p.curLaunch = 1;
            p.nextBubble = 2;
            p.newShoot = true;
            PlayerControls c;
            c.fire = c.fireNext = c.skipShotLegacy = true;
            BubbleGameTestAccess::apply(game, 0, c);
            CHECK(singleBubbles.size() == 1);
            if (!singleBubbles.empty()) CHECK(singleBubbles.back().bubbleId == 2);
            CHECK(p.curLaunch == 1);
            CHECK(p.pocketColor == 2);   // untouched
        }

        // Mouse and touch: a right click, or a touch let go in the strip
        // around the launcher, is the swap button; a left click or a high
        // touch is not. With a 3 pocketed, the swap button fires the 3.
        BubbleGameTestAccess::settings(game).mouseEnabled = true;
        CHECK(game.RightClickIsSkipShot());
        p.shooterSprite.rect = {SCREEN_CENTER_X - 50, 480 - 123, 100, 100};   // the 1-player launcher
        CHECK(game.SkipShotTouchY() == 392.f);
        CHECK(!game.TouchIsSkipShot(391.f));
        CHECK(game.TouchIsSkipShot(392.f));
        struct { bool fromTouch, skip; int expect; } clicks[] = {
            {false, true, 3}, {true, true, 3}, {false, false, 1}, {true, false, 1},
        };
        for (const auto& c : clicks) {
            singleBubbles.clear();
            p.curLaunch = 1;
            p.nextBubble = 2;
            p.pocketColor = 3;
            p.newShoot = true;
            game.HandleMouseFire(c.fromTouch, c.skip);
            BubbleGameTestAccess::penguin(game, 0);
            CHECK(singleBubbles.size() == 1);
            if (!singleBubbles.empty()) CHECK(singleBubbles.back().bubbleId == c.expect);
            CHECK(p.lastControls.firedByMouse);
            CHECK(p.lastControls.fireNext == (c.expect == 3));
        }
        BubbleGameTestAccess::settings(game).mouseEnabled = false;
        CHECK(!game.RightClickIsSkipShot());   // no mouse aim: right click leaves, as before

        // A network game allows it (the wire carries the launched colour;
        // see the net-skip-shot case in bubblegame_replay_test.cpp).
        auto skipFires = [&](BubbleGame& g) {
            singleBubbles.clear();
            BubbleArray& n = BubbleGameTestAccess::player(g, 0);
            n.curLaunch = 1;
            n.nextBubble = 2;
            n.pocketColor = 3;
            n.newShoot = true;
            PlayerControls c;
            c.fire = c.fireNext = true;
            BubbleGameTestAccess::apply(g, 0, c);
            const int id = singleBubbles.empty() ? -1 : singleBubbles.back().bubbleId;
            singleBubbles.clear();
            return id;
        };
        BubbleGameTestAccess::reset(game, 2, true, false);
        CHECK(skipFires(game) == 3);
        BubbleGameTestAccess::settings(game).mouseEnabled = true;
        CHECK(game.RightClickIsSkipShot());

        // Local multiplayer too: every player has a swap key, and player 1's
        // right click and low touch work there as well.
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).localMultiplayer = true;
        BubbleGameTestAccess::settings(game).mouseEnabled = true;
        CHECK(skipFires(game) == 3);
        CHECK(game.TouchIsSkipShot(400.f));
        CHECK(game.RightClickIsSkipShot());

        // Player 2 swaps with their own key: pocket, then fire the pocket.
        {
            const PlayerKeys savedP2 = gs->player2Keys;
            const SDL_Scancode next2 = VirtualScancode(1, SDL_GAMEPAD_BUTTON_WEST);
            gs->player2Keys.fireNext = next2;
            BubbleGameTestAccess::reset(game, 2, false, false);
            BubbleGameTestAccess::settings(game).localMultiplayer = true;
            BubbleArray& q = BubbleGameTestAccess::player(game, 1);
            q.curLaunch = 1;
            q.nextBubble = 2;
            q.pocketColor = -1;
            q.newShoot = true;
            q.suppressFireUntilRelease = false;
            singleBubbles.clear();
            hold(next2, true);
            BubbleGameTestAccess::penguin(game, 1);
            CHECK(singleBubbles.empty());
            CHECK(q.pocketColor == 1);
            CHECK(q.curLaunch == 2);
            hold(next2, false);
            BubbleGameTestAccess::penguin(game, 1);
            hold(next2, true);
            BubbleGameTestAccess::penguin(game, 1);
            CHECK(singleBubbles.size() == 1);
            if (!singleBubbles.empty()) CHECK(singleBubbles.back().bubbleId == 1);
            CHECK(q.pocketColor == 2);
            hold(next2, false);
            singleBubbles.clear();
            gs->player2Keys = savedP2;
        }

        gs->player1Keys = savedKeys;
    }

    // ---- Attack bubbles: canceling, end to end -------------------------
    // The arithmetic is pinned below; this drives the real thing -- a genuine
    // match on a real board, through CheckPossibleDestroy -- so the queue
    // erase, the reduced send and the toast are all exercised, not just the
    // helper they are built on.
    //
    // Board: six matching bubbles across the ceiling row, one of them the
    // activator. CheckPossibleDestroy counts the group excluding the
    // activator (5), nothing is left hanging afterwards (0 falling), so the
    // attack earned is 5 + 0 - 2 = 3.
    auto SixInARow = [](BubbleArray& board) {
        for (int row = 0; row < 13; ++row)
            for (auto& b : board.bubbleMap[row]) { b.bubbleId = -1; b.playerBubble = false; }
        for (int col = 0; col < 6; ++col) board.bubbleMap[0][col].bubbleId = 1;
        board.bubbleMap[0][0].playerBubble = true;
    };

    // Control: with canceling OFF the queue is untouched and the full 3 goes out.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).attackMode = AttackMode::On;
        BubbleArray& me = BubbleGameTestAccess::player(game, 0);
        BubbleArray& foe = BubbleGameTestAccess::player(game, 1);
        SixInARow(me);
        me.malusQueue.push_back(0);
        me.malusQueue.push_back(0);
        singleBubbles.clear();
        BubbleGameTestAccess::checkDestroy(game, 0);
        CHECK(me.malusQueue.size() == 2);      // nothing blocked
        CHECK(foe.malusQueue.size() == 3);     // whole attack sent
        CHECK(me.malusAlerts.empty());         // no "Blocked" toast
    }

    // Partial: earn 3 while owing 2 -- both blocked, 1 sent, queue emptied.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).attackMode = AttackMode::Canceling;
        BubbleArray& me = BubbleGameTestAccess::player(game, 0);
        BubbleArray& foe = BubbleGameTestAccess::player(game, 1);
        SixInARow(me);
        me.malusQueue.push_back(0);
        me.malusQueue.push_back(0);
        singleBubbles.clear();
        BubbleGameTestAccess::checkDestroy(game, 0);
        CHECK(me.malusQueue.empty());          // both blocked
        CHECK(foe.malusQueue.size() == 1);     // surplus only
        CHECK(me.malusAlerts.size() == 1);     // one "Blocked" toast...
        if (me.malusAlerts.size() == 1) {
            CHECK(me.malusAlerts[0].blocked);
            CHECK(me.malusAlerts[0].count == 2);   // ...naming what it blocked
        }
    }

    // ---- "+N" score popup (1-player only) ------------------------------
    // A scoring shot in a solo game leaves one popup at the landed bubble,
    // worth exactly what the score went up by; a multiplayer board, none.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleArray& me = BubbleGameTestAccess::player(game, 0);
        SixInARow(me);
        me.chainLevel = 0;
        me.bubbleMap[0][0].pos = {200, 50};
        const int before = me.score;
        BubbleGameTestAccess::scorePopups(game).clear();
        BubbleGameTestAccess::checkDestroy(game, 0);
        auto& pops = BubbleGameTestAccess::scorePopups(game);
        CHECK(pops.size() == 1);
        if (pops.size() == 1) {
            CHECK(pops[0].points == me.score - before);
            CHECK(pops[0].points == 60);  // 6 popped x 10, nothing falling
            CHECK(pops[0].x == 216 && pops[0].y == 66);  // the bubble's centre
        }
    }
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        SixInARow(BubbleGameTestAccess::player(game, 0));
        BubbleGameTestAccess::scorePopups(game).clear();
        BubbleGameTestAccess::checkDestroy(game, 0);
        CHECK(BubbleGameTestAccess::scorePopups(game).empty());
    }

    // Fully absorbed: earn 3 while owing 5 -- 3 blocked, nothing sent, and the
    // queue keeps the 2 that were not paid off rather than going negative.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).attackMode = AttackMode::Canceling;
        BubbleArray& me = BubbleGameTestAccess::player(game, 0);
        BubbleArray& foe = BubbleGameTestAccess::player(game, 1);
        SixInARow(me);
        for (int i = 0; i < 5; ++i) me.malusQueue.push_back(0);
        singleBubbles.clear();
        BubbleGameTestAccess::checkDestroy(game, 0);
        CHECK(me.malusQueue.size() == 2);      // 5 owed - 3 blocked, not -3
        CHECK(foe.malusQueue.empty());         // nothing sent on
    }

    // Owing nothing: canceling must not eat the attack when there is no queue
    // to pay down -- the whole 3 still goes out.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).attackMode = AttackMode::Canceling;
        BubbleArray& me = BubbleGameTestAccess::player(game, 0);
        BubbleArray& foe = BubbleGameTestAccess::player(game, 1);
        SixInARow(me);
        singleBubbles.clear();
        BubbleGameTestAccess::checkDestroy(game, 0);
        CHECK(me.malusQueue.empty());
        CHECK(foe.malusQueue.size() == 3);
        CHECK(me.malusAlerts.empty());         // nothing was blocked, so no toast
    }

    // Attacks OFF still blocks nothing and sends nothing, even while owing.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).attackMode = AttackMode::Off;
        BubbleArray& me = BubbleGameTestAccess::player(game, 0);
        BubbleArray& foe = BubbleGameTestAccess::player(game, 1);
        SixInARow(me);
        me.malusQueue.push_back(0);
        me.malusQueue.push_back(0);
        singleBubbles.clear();
        BubbleGameTestAccess::checkDestroy(game, 0);
        CHECK(me.malusQueue.size() == 2);
        CHECK(foe.malusQueue.empty());
    }

    // ---- Attack bubbles: canceling ------------------------------------
    // The rule the setting promises is "what you earn pays down what you owe,
    // and it can never go negative". These pin both halves of that.
    {
        // Off and On never cancel, whatever is queued.
        CHECK(MalusCancelled(AttackMode::On, 5, 3) == 0);
        CHECK(MalusCancelled(AttackMode::Off, 5, 3) == 0);

        // Partial: 5 earned against 3 queued clears the queue and leaves 2 to send.
        CHECK(MalusCancelled(AttackMode::Canceling, 5, 3) == 3);

        // Fully absorbed: 2 earned against 6 queued blocks 2 and sends none.
        CHECK(MalusCancelled(AttackMode::Canceling, 2, 6) == 2);

        // Exactly even.
        CHECK(MalusCancelled(AttackMode::Canceling, 4, 4) == 4);

        // Nothing owed, nothing blocked -- the whole attack goes out.
        CHECK(MalusCancelled(AttackMode::Canceling, 7, 0) == 0);

        // No credit banked: blocking more than is owed still only blocks what
        // was owed, so the surplus stays positive rather than going negative.
        const int earned = 9, queued = 2;
        const int blocked = MalusCancelled(AttackMode::Canceling, earned, queued);
        CHECK(blocked == 2);
        CHECK(earned - blocked == 7);

        // Degenerate inputs cannot produce a negative or a phantom block.
        CHECK(MalusCancelled(AttackMode::Canceling, 0, 5) == 0);
        CHECK(MalusCancelled(AttackMode::Canceling, -3, 5) == 0);
        CHECK(MalusCancelled(AttackMode::Canceling, 5, -1) == 0);
    }

    // The setting's own cycle, in both directions, returning to where it began.
    {
        AttackMode m = AttackMode::On;
        m = NextAttackMode(m); CHECK(m == AttackMode::Canceling);
        m = NextAttackMode(m); CHECK(m == AttackMode::Off);
        m = NextAttackMode(m); CHECK(m == AttackMode::On);
        m = PrevAttackMode(m); CHECK(m == AttackMode::Off);
        m = PrevAttackMode(m); CHECK(m == AttackMode::Canceling);
        m = PrevAttackMode(m); CHECK(m == AttackMode::On);

        CHECK(std::string(AttackModeName(AttackMode::On)) == "ON");
        CHECK(std::string(AttackModeName(AttackMode::Off)) == "OFF");
        CHECK(std::string(AttackModeName(AttackMode::Canceling)) == "Cancelable");
    }

    // Single-player score must reset to 0 on death, not carry into the
    // retry. Classic solo campaign accumulates score across levels within
    // one life (see the isDefaultClassic comment in NewGame()), but dying
    // ends that life -- the ReloadGame(curLevel) retry a real death's
    // Enter/fire-key press drives (bubblegame_input.cpp's gameLost branch)
    // starts a new one, and must not inherit the score the life that just
    // ended built up. Reported live: score kept climbing across deaths
    // instead of resetting.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleGameTestAccess::setLevel(game, 4);
        BubbleGameTestAccess::player(game, 0).score = 12500;
        BubbleGameTestAccess::setGameOverState(game, true, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        // The first ENTER opens the CONTINUE? prompt instead of retrying.
        BubbleGameTestAccess::pressContinue(game);
        CHECK(BubbleGameTestAccess::continuePrompt(game));
        CHECK(BubbleGameTestAccess::reloadLevel(game) == -1);
        // ENTER again takes the focused default, Continue: retries the level
        // just lost on, not level 1 -- curLevel already means "the level
        // just lost on" everywhere else that reads it.
        CHECK(BubbleGameTestAccess::runCounts(game));
        BubbleGameTestAccess::pressContinue(game);
        CHECK(BubbleGameTestAccess::reloadLevel(game) == 4);
        CHECK(BubbleGameTestAccess::player(game, 0).score == 0);
        CHECK(!BubbleGameTestAccess::continuePrompt(game));
        // A continued run no longer reaches any highscore table (user
        // decision), for the rest of the run.
        CHECK(!BubbleGameTestAccess::runCounts(game));
    }

    // A 3-5 player game's mini boards launch from the cannon's centre, half
    // a mini bubble in from the full-size launch rect, at half speed, as the
    // original does. They used to leave 8px left of centre at full speed.
    {
        BubbleGame game(renderer);
        SetupSettings setup;
        setup.playerCount = 4;
        setup.localMultiplayer = true;
        setup.randomLevels = true;
        game.NewGame(setup);
        BubbleArray& mini = BubbleGameTestAccess::player(game, 1);
        singleBubbles.clear();
        mini.shooterSprite.angle = (float)PI / 2.0f;
        BubbleGameTestAccess::launch(game, 1);
        CHECK(!singleBubbles.empty());
        if (!singleBubbles.empty()) {
            const SingleBubble& b = singleBubbles.back();
            CHECK(b.bubbleSize == 16);
            CHECK(b.speedScale == 0.5f);
            // Straight up from there runs down the board's middle.
            CHECK(std::fabs(b.posX + 8 - (mini.leftLimit + mini.rightLimit) / 2.0f) < 0.5f);
        }
        // The centre board is full size and unchanged.
        singleBubbles.clear();
        BubbleArray& centre = BubbleGameTestAccess::player(game, 0);
        BubbleGameTestAccess::launch(game, 0);
        if (!singleBubbles.empty()) {
            CHECK(singleBubbles.back().speedScale == 1.0f);
            CHECK(singleBubbles.back().posX == (float)centre.curLaunchRct.x);
        }
        singleBubbles.clear();
    }

    // The run's shot count: every shot from the local board counts, and it
    // carries on through Continue like the run's clock; Start over zeroes it
    // (and so does NewGame()).
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        CHECK(BubbleGameTestAccess::runShots(game) == 0);
        BubbleGameTestAccess::launch(game, 0);
        BubbleGameTestAccess::launch(game, 0);
        CHECK(BubbleGameTestAccess::runShots(game) == 2);
        BubbleGameTestAccess::setLevel(game, 4);
        BubbleGameTestAccess::setGameOverState(game, true, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        BubbleGameTestAccess::pressContinue(game);
        BubbleGameTestAccess::pressContinue(game);  // Continue
        CHECK(BubbleGameTestAccess::runShots(game) == 2);
    }
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleGameTestAccess::runShots(game) = 9;
        BubbleGameTestAccess::setLevel(game, 4);
        BubbleGameTestAccess::setGameOverState(game, true, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        BubbleGameTestAccess::pressContinue(game);
        BubbleGameTestAccess::pressKey(game, SDLK_RIGHT);
        BubbleGameTestAccess::pressContinue(game);  // Start over
        CHECK(BubbleGameTestAccess::reloadLevel(game) == 1);
        CHECK(BubbleGameTestAccess::runShots(game) == 0);
        CHECK(BubbleGameTestAccess::runCounts(game));   // a new run counts
    }

    // CONTINUE? prompt: RIGHT moves focus to Start over, and taking it goes
    // back to level 1. LEFT/TAB move focus back and forth.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleGameTestAccess::setLevel(game, 9);
        BubbleGameTestAccess::player(game, 0).score = 700;
        BubbleGameTestAccess::setGameOverState(game, true, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        BubbleGameTestAccess::pressContinue(game);
        CHECK(!BubbleGameTestAccess::focusStartOver(game));
        BubbleGameTestAccess::pressKey(game, SDLK_RIGHT);
        CHECK(BubbleGameTestAccess::focusStartOver(game));
        BubbleGameTestAccess::pressKey(game, SDLK_LEFT);
        CHECK(!BubbleGameTestAccess::focusStartOver(game));
        BubbleGameTestAccess::pressKey(game, SDLK_TAB);
        CHECK(BubbleGameTestAccess::focusStartOver(game));
        BubbleGameTestAccess::pressContinue(game);
        CHECK(BubbleGameTestAccess::reloadLevel(game) == 1);
        CHECK(BubbleGameTestAccess::player(game, 0).score == 0);
    }

    // CONTINUE? prompt by tap: a tap off both buttons answers nothing (and
    // is consumed, so it can't fall through to "tap to continue"); a tap on
    // a button picks it regardless of keyboard focus.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleGameTestAccess::setLevel(game, 6);
        BubbleGameTestAccess::setGameOverState(game, true, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        BubbleGameTestAccess::pressContinue(game);
        BubbleGameTestAccess::setContinueButtons(game, {100, 400, 100, 30}, {300, 400, 100, 30});
        CHECK(BubbleGameTestAccess::tapFinished(game, 10.f, 10.f));
        CHECK(BubbleGameTestAccess::continuePrompt(game));
        CHECK(BubbleGameTestAccess::reloadLevel(game) == -1);
        CHECK(BubbleGameTestAccess::tapFinished(game, 350.f, 410.f));
        CHECK(BubbleGameTestAccess::reloadLevel(game) == 1);
    }

    // ONLINE HIGH SCORES, under the two: DOWN focuses it, ENTER opens the
    // web board's level page and leaves the prompt up, UP goes back to
    // Continue, TAB cycles all three; a tap on it opens the page too.
    {
        static std::string opened;
        static int opens = 0;
        opened.clear();
        opens = 0;
        BubbleGame game(renderer);
        BubbleGameTestAccess::stubOpenUrl(game, [](const char* url) { opened = url; ++opens; return true; });
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleGameTestAccess::setLevel(game, 5);
        BubbleGameTestAccess::setGameOverState(game, true, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        BubbleGameTestAccess::pressContinue(game);
        CHECK(BubbleGameTestAccess::hasHighscores(game));
        BubbleGameTestAccess::pressKey(game, SDLK_DOWN);
        CHECK(BubbleGameTestAccess::focusHighscores(game));
        BubbleGameTestAccess::pressContinue(game);
        CHECK(opens == 1);
        CHECK(opened.find("#level") != std::string::npos);
        CHECK(BubbleGameTestAccess::continuePrompt(game));
        CHECK(BubbleGameTestAccess::reloadLevel(game) == -1);
        BubbleGameTestAccess::pressKey(game, SDLK_UP);
        CHECK(!BubbleGameTestAccess::focusHighscores(game));
        CHECK(!BubbleGameTestAccess::focusStartOver(game));
        BubbleGameTestAccess::pressKey(game, SDLK_TAB);
        BubbleGameTestAccess::pressKey(game, SDLK_TAB);
        CHECK(BubbleGameTestAccess::focusHighscores(game));
        BubbleGameTestAccess::pressKey(game, SDLK_TAB);
        CHECK(!BubbleGameTestAccess::focusHighscores(game) && !BubbleGameTestAccess::focusStartOver(game));
        BubbleGameTestAccess::setContinueButtons(game, {100, 400, 100, 30}, {300, 400, 100, 30},
                                                 {100, 440, 300, 30});
        CHECK(BubbleGameTestAccess::tapFinished(game, 250.f, 450.f));
        CHECK(opens == 2);
        CHECK(BubbleGameTestAccess::continuePrompt(game));
        CHECK(BubbleGameTestAccess::tapFinished(game, 150.f, 410.f));   // Continue
        CHECK(BubbleGameTestAccess::reloadLevel(game) == 5);
    }

    // An ad break: CONTINUE after a death asks for an ad; START OVER does not,
    // and neither does a restart with no death card up (the in-game menu's
    // RESTART LEVEL goes through the same function).
    {
        static int ads = 0;
        ads = 0;
        auto count = []() { ++ads; };
        {
            BubbleGame game(renderer);
            BubbleGameTestAccess::stubContinueAd(game, count);
            BubbleGameTestAccess::reset(game, 1, false, false);
            BubbleGameTestAccess::setLevel(game, 4);
            BubbleGameTestAccess::setGameOverState(game, true, true);
            BubbleGameTestAccess::capturePostRoundTransition(game);
            BubbleGameTestAccess::pressContinue(game);          // opens the prompt
            CHECK(ads == 0);
            BubbleGameTestAccess::pressContinue(game);          // Continue
            CHECK(ads == 1);
        }
        {
            BubbleGame game(renderer);
            BubbleGameTestAccess::stubContinueAd(game, count);
            BubbleGameTestAccess::reset(game, 1, false, false);
            BubbleGameTestAccess::setLevel(game, 4);
            BubbleGameTestAccess::setGameOverState(game, true, true);
            BubbleGameTestAccess::capturePostRoundTransition(game);
            BubbleGameTestAccess::pressContinue(game);
            BubbleGameTestAccess::pressKey(game, SDLK_RIGHT);   // Start over
            BubbleGameTestAccess::pressContinue(game);
            CHECK(ads == 1);                                    // unchanged
        }
        {
            BubbleGame game(renderer);
            BubbleGameTestAccess::stubContinueAd(game, count);
            BubbleGameTestAccess::reset(game, 1, false, false);
            BubbleGameTestAccess::setLevel(game, 4);
            BubbleGameTestAccess::resolveContinue(game, false); // menu restart: no card up
            CHECK(ads == 1);                                    // unchanged
        }
    }

    // An ad break every 10 levels: leaving level 10's cleared card asks for
    // one, level 9's and 11's don't, and neither do training or local play.
    {
        static int ads = 0;
        ads = 0;
        auto count = []() { ++ads; };
        auto clearAndContinue = [&](int level, auto configure) {
            BubbleGame game(renderer);
            BubbleGameTestAccess::stubContinueAd(game, count);
            BubbleGameTestAccess::reset(game, 1, false, false);
            configure(game);
            BubbleGameTestAccess::setLevel(game, level);
            BubbleGameTestAccess::setGameWon(game);
            BubbleGameTestAccess::capturePostRoundTransition(game);
            BubbleGameTestAccess::pressContinue(game);
        };
        auto solo = [](BubbleGame&) {};
        clearAndContinue(9, solo);
        CHECK(ads == 0);
        clearAndContinue(10, solo);
        CHECK(ads == 1);
        clearAndContinue(11, solo);
        CHECK(ads == 1);
        clearAndContinue(20, [](BubbleGame& g) { BubbleGameTestAccess::settings(g).randomLevels = true; });
        CHECK(ads == 2);
        clearAndContinue(10, [](BubbleGame& g) { BubbleGameTestAccess::settings(g).mpTraining = true; });
        CHECK(ads == 2);
        clearAndContinue(10, [](BubbleGame& g) { BubbleGameTestAccess::settings(g).localMultiplayer = true; });
        CHECK(ads == 2);
    }

    // Other solo modes (random levels here) keep the plain retry: no prompt.
    // Random levels are an endless streak, so a death starts it again at 1.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 1, false, false);
        BubbleGameTestAccess::settings(game).randomLevels = true;
        BubbleGameTestAccess::setLevel(game, 3);
        BubbleGameTestAccess::setGameOverState(game, true, true);
        BubbleGameTestAccess::capturePostRoundTransition(game);
        BubbleGameTestAccess::pressContinue(game);
        CHECK(!BubbleGameTestAccess::continuePrompt(game));
        CHECK(BubbleGameTestAccess::reloadLevel(game) == 1);
    }

    // ---- Race mode ------------------------------------------------------
    // The player who reaches the target wins the round outright, without
    // anybody having to die for it.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Race;
        BubbleGameTestAccess::settings(game).raceTarget = 50;

        BubbleGameTestAccess::player(game, 0).rPopped = 49;
        BubbleGameTestAccess::player(game, 1).rPopped = 30;
        BubbleGameTestAccess::checkRaceTarget(game);
        CHECK(!BubbleGameTestAccess::finished(game));   // one short

        BubbleGameTestAccess::player(game, 0).rPopped = 50;
        BubbleGameTestAccess::checkRaceTarget(game);
        CHECK(BubbleGameTestAccess::finished(game));
        CHECK(BubbleGameTestAccess::winner(game) == 0);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 1);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 0);
    }

    // Overshooting the target still wins -- a shot that pops past it in one
    // group must not sail by a strict equality check.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Race;
        BubbleGameTestAccess::settings(game).raceTarget = 50;
        BubbleGameTestAccess::player(game, 1).rPopped = 57;
        BubbleGameTestAccess::checkRaceTarget(game);
        CHECK(BubbleGameTestAccess::winner(game) == 1);
    }

    // A player already eliminated cannot win on a count they reached earlier;
    // the round belongs to whoever is still playing.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Race;
        BubbleGameTestAccess::settings(game).raceTarget = 20;
        BubbleGameTestAccess::player(game, 0).rPopped = 25;
        BubbleGameTestAccess::player(game, 0).playerState = BubbleArray::PlayerState::LOST;
        BubbleGameTestAccess::checkRaceTarget(game);
        CHECK(!BubbleGameTestAccess::finished(game));
    }

    // Race does nothing in the other three modes, whatever the counts say.
    {
        for (GameMode gm : {GameMode::Classic, GameMode::Clear, GameMode::Timed}) {
            BubbleGame game(renderer);
            BubbleGameTestAccess::reset(game, 2, false, false);
            BubbleGameTestAccess::settings(game).gameMode = gm;
            BubbleGameTestAccess::settings(game).raceTarget = 10;
            BubbleGameTestAccess::player(game, 0).rPopped = 999;
            BubbleGameTestAccess::checkRaceTarget(game);
            CHECK(!BubbleGameTestAccess::finished(game));
        }
    }

    // ---- Timed mode: ranking --------------------------------------------
    // Most pops wins, and a dead player is still ranked on the count they
    // froze at rather than dropping out of the reckoning.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Timed;
        BubbleGameTestAccess::player(game, 0).rPopped = 12;
        BubbleGameTestAccess::player(game, 1).rPopped = 30;
        BubbleGameTestAccess::player(game, 2).rPopped = 7;
        BubbleGameTestAccess::player(game, 1).playerState = BubbleArray::PlayerState::LOST;
        CHECK(BubbleGameTestAccess::leadingPopper(game) == 1);
    }

    // A player who disconnected drops out entirely, even leading.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Timed;
        BubbleGameTestAccess::player(game, 0).rPopped = 12;
        BubbleGameTestAccess::player(game, 1).rPopped = 30;
        BubbleGameTestAccess::player(game, 2).rPopped = 7;
        BubbleGameTestAccess::player(game, 1).playerState = BubbleArray::PlayerState::LEFT;
        CHECK(BubbleGameTestAccess::leadingPopper(game) == 0);
    }

    // A tie at the top has no winner: -1, which the round turns into a draw.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Timed;
        BubbleGameTestAccess::player(game, 0).rPopped = 20;
        BubbleGameTestAccess::player(game, 1).rPopped = 20;
        BubbleGameTestAccess::player(game, 2).rPopped = 3;
        CHECK(BubbleGameTestAccess::leadingPopper(game) == -1);
    }

    // A tie below the top is not a tie: it does not stop the real leader
    // from being named.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Timed;
        BubbleGameTestAccess::player(game, 0).rPopped = 5;
        BubbleGameTestAccess::player(game, 1).rPopped = 5;
        BubbleGameTestAccess::player(game, 2).rPopped = 40;
        CHECK(BubbleGameTestAccess::leadingPopper(game) == 2);
    }

    // Teammates pool their pops: the side with the higher total takes the
    // round even when the single highest individual is on the losing side.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 3, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Timed;
        BubbleGameTestAccess::settings(game).playerTeams[0] = 1;
        BubbleGameTestAccess::settings(game).playerTeams[1] = 1;
        BubbleGameTestAccess::settings(game).playerTeams[2] = 2;
        BubbleGameTestAccess::player(game, 0).rPopped = 20;
        BubbleGameTestAccess::player(game, 1).rPopped = 18;  // team 1: 38
        BubbleGameTestAccess::player(game, 2).rPopped = 35;  // team 2: 35
        // The nominal winner is team 1's highest scorer; CommitRoundWin
        // extends the win to the rest of that team.
        const int lead = BubbleGameTestAccess::leadingPopper(game);
        CHECK(lead == 0);
    }

    // ---- Timed mode: the clock -------------------------------------------
    // Local multiplayer resolves the moment the clock runs out -- every count
    // is already this client's, so there is nobody to wait for.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Timed;
        BubbleGameTestAccess::settings(game).timedSeconds = 30;
        BubbleGameTestAccess::player(game, 0).rPopped = 11;
        BubbleGameTestAccess::player(game, 1).rPopped = 40;

        // Clock started 10s ago: still running, nothing decided, and the
        // board is not frozen.
        BubbleGameTestAccess::startTimedClock(game, SDL_GetTicks() - 10000);
        BubbleGameTestAccess::updateTimedRound(game);
        CHECK(!BubbleGameTestAccess::finished(game));
        CHECK(!BubbleGameTestAccess::awaitingVerdict(game));
        const int left = BubbleGameTestAccess::timedRemaining(game);
        CHECK(left > 15 && left <= 20);

        // Started 31s ago: past the buzzer, so the round ends on the counts.
        BubbleGameTestAccess::startTimedClock(game, SDL_GetTicks() - 31000);
        BubbleGameTestAccess::updateTimedRound(game);
        CHECK(BubbleGameTestAccess::timerExpired(game));
        CHECK(BubbleGameTestAccess::finished(game));
        CHECK(BubbleGameTestAccess::winner(game) == 1);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 1);
        CHECK(BubbleGameTestAccess::timedRemaining(game) == 0);
        // Once the round is decided nothing is being awaited any more, so
        // input is not left suppressed on a finished board.
        CHECK(!BubbleGameTestAccess::awaitingVerdict(game));
    }

    // A dead-level local Timed round is a draw and credits nobody a win.
    {
        BubbleGame game(renderer);
        BubbleGameTestAccess::reset(game, 2, false, false);
        BubbleGameTestAccess::settings(game).gameMode = GameMode::Timed;
        BubbleGameTestAccess::settings(game).timedSeconds = 30;
        BubbleGameTestAccess::player(game, 0).rPopped = 25;
        BubbleGameTestAccess::player(game, 1).rPopped = 25;
        BubbleGameTestAccess::startTimedClock(game, SDL_GetTicks() - 31000);
        BubbleGameTestAccess::updateTimedRound(game);
        CHECK(BubbleGameTestAccess::finished(game));
        CHECK(BubbleGameTestAccess::winner(game) == -1);
        CHECK(BubbleGameTestAccess::player(game, 0).winCount == 0);
        CHECK(BubbleGameTestAccess::player(game, 1).winCount == 0);
    }

    // The clock only runs in Timed mode: no other mode ends on its own.
    {
        for (GameMode gm : {GameMode::Classic, GameMode::Clear, GameMode::Race}) {
            BubbleGame game(renderer);
            BubbleGameTestAccess::reset(game, 2, false, false);
            BubbleGameTestAccess::settings(game).gameMode = gm;
            BubbleGameTestAccess::settings(game).timedSeconds = 30;
            BubbleGameTestAccess::startTimedClock(game, SDL_GetTicks() - 60000);
            BubbleGameTestAccess::updateTimedRound(game);
            CHECK(!BubbleGameTestAccess::finished(game));
            CHECK(!BubbleGameTestAccess::awaitingVerdict(game));
        }
    }

    // ---- Tournament rounds: duplicate outcomes and pre-return navigation --
    //
    // ReportTournamentResult() is the single choke point CommitRoundWin and
    // FinishRoundAsDraw both funnel through; each of those already guards
    // its own call with `gameFinish`, but the guard that actually matters
    // here -- the one this test is pinning -- lives inside
    // ReportTournamentResult() itself, independent of gameFinish. A local
    // outcome can be asserted more than once in principle (a stray repeat
    // call, or a future caller that forgets its own gameFinish check), and
    // once REPORT has already gone out for this round, ReportTournamentResult
    // must treat every later call as a no-op rather than re-sending. Proven
    // here by leaving NetworkClient::tournamentError set to a sentinel before
    // the call: TournamentCommand() clears it unconditionally as its first
    // line, so an unchanged sentinel after the call is direct evidence
    // TournamentCommand() -- and therefore any network send -- never ran the
    // second time.
    {
        BubbleGame game(renderer);
        NetworkClient* nc = NetworkClient::Instance();
        NetworkClientTestAccess::SetState(*nc, DISCONNECTED);
        nc->tournaments.assignment = TournamentAssignment{};
        nc->tournaments.assignment.tournament = 5;
        nc->tournaments.assignment.match = 2;
        nc->tournaments.assignment.round = 1;
        nc->tournaments.assignment.a = 1;
        nc->tournaments.assignment.b = 2;
        nc->tournaments.assignment.nickA = "Ada";
        nc->tournaments.assignment.nickB = "Bob";
        BubbleGameTestAccess::setTournamentRound(game, true);

        // Already reported (e.g. the round's real outcome already went out):
        // a second local call, even naming the actual assigned winner, must
        // not re-send.
        BubbleGameTestAccess::setTournamentReported(game, true);
        nc->tournamentError = "SENTINEL-UNCHANGED";
        BubbleGameTestAccess::reportTournamentResult(game, "Ada");
        CHECK(BubbleGameTestAccess::tournamentReported(game));
        CHECK(nc->tournamentError == "SENTINEL-UNCHANGED");

        // Pre-return bracket navigation: the coordinator has already retired
        // this match (assignment.returned) -- as happens once both sides'
        // reports are in, which can beat this client's own TOUR_RETURN
        // delivery if the player backs out to the bracket immediately after
        // their round ends. TournamentReportCommand() refuses to build a
        // REPORT for a returned assignment, so a late/duplicate local outcome
        // reaching ReportTournamentResult() after that point is silently
        // dropped rather than reported against a room the server no longer
        // has.
        BubbleGameTestAccess::setTournamentReported(game, false);
        nc->tournaments.assignment.returned = true;
        nc->tournamentError = "SENTINEL-UNCHANGED";
        BubbleGameTestAccess::reportTournamentResult(game, "Ada");
        CHECK(!BubbleGameTestAccess::tournamentReported(game));
        CHECK(nc->tournamentError == "SENTINEL-UNCHANGED");

        // A winner nick that matches neither assigned player (corrupted local
        // state, or a stale assignment from a different match) is refused the
        // same way: no command, no send, flag stays clear.
        nc->tournaments.assignment.returned = false;
        BubbleGameTestAccess::reportTournamentResult(game, "Mallory");
        CHECK(!BubbleGameTestAccess::tournamentReported(game));
        CHECK(nc->tournamentError == "SENTINEL-UNCHANGED");

        // Don't leak this fake assignment into any test that runs after this one.
        nc->tournaments.Reset();
        nc->tournamentError.clear();
    }

    // --- New rows: each local board drops a row every its own number of
    // shots (the Rows setting), the original's 12 when unset. ---
    {
        BubbleGame game(renderer);
        LocalMultiplayerOptions options;
        options.playerCount = 2;
        options.newRowShots = 15;
        SetupSettings settings = BuildLocalMultiplayerSettings(options);
        CHECK(settings.newRowShots[0] == 15 && settings.newRowShots[1] == 15);
        settings.newRowShots[1] = 8;  // under the original's 12: the default
        game.NewGame(settings);
        BubbleArray& p0 = BubbleGameTestAccess::player(game, 0);
        BubbleArray& p1 = BubbleGameTestAccess::player(game, 1);
        CHECK(p0.newRowShots == 15 && p0.turnsToCompress == 15);
        CHECK(p1.newRowShots == kNewRowShotsDefault && p1.turnsToCompress == 12);

        auto filled = [](const BubbleArray& b) {
            int n = 0;
            for (const auto& row : b.bubbleMap)
                for (const Bubble& c : row) if (c.bubbleId >= 0) ++n;
            return n;
        };
        const int before = filled(p0);
        for (int shot = 1; shot <= 14; ++shot) {
            BubbleGameTestAccess::check(game, 0);
            CHECK(p0.turnsToCompress == 15 - shot);
        }
        BubbleGameTestAccess::check(game, 0);  // the 15th: a new row, count restarts
        CHECK(p0.turnsToCompress == 15);
        CHECK(filled(p0) > before);  // a whole new row came in on top
        BubbleGameTestAccess::check(game, 1);
        CHECK(p1.turnsToCompress == 11);
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    if (failures == 0) std::printf("bubblegame rules tests passed\n");
    return failures == 0 ? 0 : 1;
}
