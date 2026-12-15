// The shared transport (src/linetransport.cpp) and the lobby bot built on it
// (src/netbot.cpp) against a real fb-server: lines queued before the connect
// opens still go out, a refused port and an unknown host fail instead of
// hanging, a name that resolves goes through the lookup worker, and a bot's
// JoinRoom returns at once and takes its seat from Update() alone.
//
// Usage: linetransport-live-test <path-to-fb-server>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <functional>
#include <string>

#include <SDL3/SDL.h>

#include "linetransport.h"
#include "netbot.h"
#include "test_ports.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static bool PumpUntil(LineTransport& t, const std::function<bool()>& done, Uint64 ms) {
    const Uint64 start = SDL_GetTicks();
    while (!done() && SDL_GetTicks() - start < ms) {
        t.Poll();
        SDL_Delay(5);
    }
    return done();
}

// Reads lines until one contains `needle`, polling for up to `ms`.
static bool WaitForLine(LineTransport& t, const std::string& needle, Uint64 ms) {
    const Uint64 start = SDL_GetTicks();
    std::string line;
    while (SDL_GetTicks() - start < ms) {
        t.Poll();
        while (t.PopLine(line))
            if (line.find(needle) != std::string::npos) return true;
        if (t.IsClosed()) return false;
        SDL_Delay(5);
    }
    return false;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <fb-server>\n", argv[0]);
        return 77;
    }
    SDL_Init(0);

    // A refused port fails rather than waiting forever.
    {
        auto t = LineTransport::Open("127.0.0.1", FreeTcpPort());
        CHECK(PumpUntil(*t, [&] { return t->IsClosed(); }, 5000));
        CHECK(!t->Error().empty());
    }
    // So does a name nobody can resolve (.invalid is reserved for exactly this).
    {
        auto t = LineTransport::Open("no-such-host.invalid", 1511);
        CHECK(PumpUntil(*t, [&] { return t->IsClosed(); }, 15000));
    }

    const int port = FreeTcpPort();
    char dir[] = "/tmp/fb-linetransport-live-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    const std::string base = dir;
    const pid_t server = fork();
    if (server == 0) {
        setenv("FB_SERVER_WEEKLY_FILE", (base + "/weekly.dat").c_str(), 1);
        setenv("FB_SERVER_STATS_FILE", (base + "/stats.dat").c_str(), 1);
        setenv("FB_SERVER_HISCORE_FILE", (base + "/hiscores.dat").c_str(), 1);
        const std::string portArg = std::to_string(port);
        execl(argv[1], argv[1], "-p", portArg.c_str(), "-q", "-z", "-d", (char*)nullptr);
        _exit(127);
    }

    // The server may still be starting: retry the greeting for a while.
    std::unique_ptr<LineTransport> host;
    for (int attempt = 0; attempt < 50; ++attempt) {
        host = LineTransport::Open("127.0.0.1", port);
        // Queued before the connect has even started.
        host->SendText("FB/1.3 NICK hostess\n");
        if (WaitForLine(*host, "SERVER_READY", 2000)) break;
        host.reset();
        SDL_Delay(100);
    }
    CHECK(host != nullptr);
    if (host) {
        CHECK(host->IsOpen());
        CHECK(WaitForLine(*host, "NICK: OK", 3000));
        host->SendText("FB/1.3 CREATE hostess 5\n");
        CHECK(WaitForLine(*host, "CREATE: OK", 3000));
    }

    // "localhost" goes through the lookup worker (IPv4 first).
    {
        auto t = LineTransport::Open("localhost", port);
        CHECK(WaitForLine(*t, "SERVER_READY", 5000));
    }

    // A bot: JoinRoom returns before anything is connected, and Update()
    // alone carries it through the connect, NICK, BOT and JOIN.
    {
        NetBotConnection bot;
        const Uint64 before = SDL_GetTicks();
        CHECK(bot.JoinRoom("127.0.0.1", port, "hostess", "bot1"));
        CHECK(SDL_GetTicks() - before < 200);
        CHECK(bot.IsConnected());
        bool seated = false;
        const Uint64 start = SDL_GetTicks();
        std::string line;
        while (!seated && SDL_GetTicks() - start < 5000 && host) {
            bot.Update();
            host->Poll();
            while (host->PopLine(line))
                if (line.find("JOINED: bot1") != std::string::npos) seated = true;
            SDL_Delay(5);
        }
        CHECK(seated);
        CHECK(bot.IsConnected());
        CHECK(!bot.WasJoinRejected());

        // Leaving sends PART on the way out.
        bot.Leave();
        CHECK(!bot.IsConnected());
        bool parted = false;
        const Uint64 t0 = SDL_GetTicks();
        while (!parted && SDL_GetTicks() - t0 < 3000 && host) {
            host->Poll();
            while (host->PopLine(line))
                if (line.find("bot1") != std::string::npos) parted = true;
            SDL_Delay(5);
        }
        CHECK(parted);
    }

    // A bot asked to join a room that isn't there is turned away and says so.
    {
        NetBotConnection bot;
        CHECK(bot.JoinRoom("127.0.0.1", port, "nobody", "bot2"));
        const Uint64 start = SDL_GetTicks();
        while (bot.IsConnected() && SDL_GetTicks() - start < 5000) {
            bot.Update();
            SDL_Delay(5);
        }
        CHECK(!bot.IsConnected());
        CHECK(bot.WasJoinRejected());
    }

    // A bot pointed at a dead port gives up instead of sitting connected.
    {
        NetBotConnection bot;
        CHECK(bot.JoinRoom("127.0.0.1", FreeTcpPort(), "hostess", "bot3"));
        const Uint64 start = SDL_GetTicks();
        while (bot.IsConnected() && SDL_GetTicks() - start < 7000) {
            bot.Update();
            SDL_Delay(5);
        }
        CHECK(!bot.IsConnected());
    }

    host.reset();
    kill(server, SIGTERM);
    waitpid(server, nullptr, 0);
    if (failures == 0) std::printf("linetransport live tests passed\n");
    return failures == 0 ? 0 : 1;
}
