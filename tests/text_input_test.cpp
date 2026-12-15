#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "bubblegame.h"
#include "mainmenu.h"
#include "menutextinput.h"
#include <SDL3_image/SDL_image.h>
#include "platform.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

static int failures = 0;
#define CHECK(expression) do { if (!(expression)) { \
    std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, #expression); \
    ++failures; } } while (false)

struct MainMenuTestAccess {
    static std::unique_ptr<MainMenu> create(SDL_Renderer* renderer) {
        return std::unique_ptr<MainMenu>(new MainMenu(renderer, MainMenu::HeadlessTestTag{}));
    }
    // The 1-player name prompt and the account screen's typed modes, which
    // go through menutext::HandleEdit.
    static char* spName(MainMenu& menu) {
        menu.spNamePrompt = true;
        menu.spNameInput[0] = '\0';
        return menu.spNameInput;
    }
    // The manual-entry host field with its keyboard open.
    static char* host(MainMenu& menu) {
        menu.showingNetPanel = true;
        menu.networkInLobby = false;
        menu.networkInputMode = 8;
        menu.networkManualFieldIndex = 0;
        menu.networkFieldEditing = true;
        menu.connectErrorMsg = "Connection refused";
        menu.networkHost[0] = '\0';
        return menu.networkHost;
    }
    static std::string& level(MainMenu& menu) {
        menu.showingNetPanel = false;
        menu.networkFieldEditing = false;
        menu.showingLevelPanel = true;
        menu.runDelay = false;
        menu.levelInput.clear();
        return menu.levelInput;
    }
    static void closeLevel(MainMenu& menu) { menu.showingLevelPanel = false; }
    // The chain-reaction "Y or N?" prompt, waiting for its answer.
    static void chainPrompt(MainMenu& menu) {
        menu.showingNetPanel = false;
        menu.networkFieldEditing = false;
        menu.showingLevelPanel = false;
        menu.showingOptPanel = menu.awaitKp = true;
        menu.optFocusYes = true;
        menu.lastOptInput = SDLK_UNKNOWN;
    }
    static bool chainAnswered(MainMenu& menu) { return !menu.awaitKp; }
    static SDL_Keycode chainAnswer(MainMenu& menu) { return menu.lastOptInput; }
    static bool chainFocusYes(MainMenu& menu) { return menu.optFocusYes; }
    static void closeChainPrompt(MainMenu& menu) {
        menu.showingOptPanel = menu.awaitKp = false;
        menu.lastOptInput = SDLK_UNKNOWN;
    }
    // Draws the level panel (registering its buttons) and taps at x,y,
    // feeding back the key the tap pushes, as the event loop would.
    static void tapLevel(MainMenu& menu, float x, float y) {
        menu.LevelPanelRender();
        CHECK(menu.HandlePanelTap(x, y, 0.f));
        SDL_Event ev;
        while (SDL_PollEvent(&ev))
            if (ev.type == SDL_EVENT_KEY_DOWN) menu.HandleInput(&ev);
    }
    static void drawLevel(MainMenu& menu) { menu.LevelPanelRender(); }
    static bool levelStarting(MainMenu& menu) { return menu.runDelay; }
    static int pickedLevel(MainMenu& menu) { return menu.pickedStartLevel; }
    static char* joinCreator(MainMenu& menu) {
        menu.showingNetPanel = true;
        menu.networkInLobby = true;
        menu.networkInputMode = 3;
        menu.networkJoinCreator[0] = '\0';
        return menu.networkJoinCreator;
    }
    static char* port(MainMenu& menu) {
        menu.showingNetPanel = true;
        menu.networkInLobby = false;
        menu.networkInputMode = 9;
        menu.networkManualFieldIndex = 1;
        menu.networkFieldEditing = true;
        menu.networkPortText[0] = '\0';
        return menu.networkPortText;
    }
    static int portValue(MainMenu& menu) { return menu.networkPort; }
    // A modal screen over the lobby's chat field: neither text nor a tap on
    // what is drawn underneath may reach it (MainMenu::TopOverlay()).
    static char* chatUnder(MainMenu& menu, bool help, bool teams, bool players) {
        menu.showingLevelPanel = false;
        menu.showingNetPanel = true;
        menu.networkInLobby = true;
        menu.networkInputMode = MainMenu::kNetChat;
        menu.networkChatInput[0] = '\0';
        menu.showingHelpPanel = help;
        menu.showingTeamsPanel = teams;
        menu.showingPlayersPanel = players;
        return menu.networkChatInput;
    }
    static void addChatLineTap(MainMenu& menu, SDL_Rect r) {
        menu.chatLineTaps.clear();
        menu.chatLineTaps.push_back({r, "someone"});
    }
    static bool tap(MainMenu& menu, float x, float y) { return menu.HandlePanelTap(x, y, 0.f); }
    static bool playersOpen(MainMenu& menu) { return menu.showingPlayersPanel; }
    static void closeOverlays(MainMenu& menu) {
        menu.showingHelpPanel = menu.showingTeamsPanel = menu.showingPlayersPanel = false;
        menu.chatLineTaps.clear();
        menu.networkInputMode = MainMenu::kNetLobby;
    }
    static bool errorShown(MainMenu& menu) { return !menu.connectErrorMsg.empty(); }
    static void closeSPName(MainMenu& menu) { menu.spNamePrompt = false; }
    static char* accountPin(MainMenu& menu) {
        menu.showingAccount = true;
        menu.accountMode = 5;  // kModeSetPin
        menu.accountCodeInput[0] = '\0';
        return menu.accountCodeInput;
    }
    static void closeAccount(MainMenu& menu) { menu.showingAccount = false; menu.accountMode = 0; }
    static char* edit(MainMenu& menu, int mode) {
        menu.showingNetPanel = true;
        menu.networkInLobby = mode != 11;
        menu.networkInputMode = mode;
        menu.selectedActionIndex = 0;
        char* buffer = mode == 11 ? menu.networkPreNick
                     : mode == 5 ? menu.networkUsername : menu.networkChatInput;
        buffer[0] = '\0';
        return buffer;
    }
};

struct BubbleGameTestAccess {
    static const char* chat(BubbleGame& game) {
        game.chattingMode = true;
        return game.chatInputBuf;
    }
};

template<class Editor>
static void type(Editor& editor, const char* text) {
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = text;
    editor.HandleInput(&event);
}

template<class Editor>
static void press(Editor& editor, SDL_Keycode key) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = key;
    editor.HandleInput(&event);
}

template<class Editor>
static void backspace(Editor& editor) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = SDLK_BACKSPACE;
    editor.HandleInput(&event);
}

int main() {
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "SDL_VIDEODRIVER", "dummy", true);
    SDL_Init(SDL_INIT_VIDEO);
    TTF_Init();
    InitDataDir();
    SDL_Window* window = SDL_CreateWindow("text-input-test", 640, 480, SDL_WINDOW_HIDDEN);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!renderer) return 1;
    {
        // menutext::Append on its own: filters, caps, UTF-8 and '\b'.
        char buf[8] = "";
        const menutext::Field any{buf, sizeof(buf), 7, menutext::Chars::Any};
        menutext::Append(any, u8"ab\tcé界");  // a tab is dropped; 界 would pass 7 bytes
        CHECK(std::string(buf) == u8"abcé");
        menutext::Append(any, "\b\b\b\bZ");
        CHECK(std::string(buf) == "Z");
        const menutext::Field host{buf, sizeof(buf), 7, menutext::Chars::Host};
        menutext::Set(host, "a b:1/2.c");
        CHECK(std::string(buf) == "ab:12.c");
        // maxBytes past the array is clamped to it.
        const menutext::Field wide{buf, sizeof(buf), 100, menutext::Chars::Digits};
        menutext::Set(wide, "1234567890");
        CHECK(std::string(buf) == "1234567");
        CHECK(!menutext::UsesBrowserPrompt());
        // The std::string form, and CsvText (a highscore name): no commas.
        std::string name;
        const menutext::StrField csv{&name, 11, menutext::Chars::CsvText};
        menutext::Append(csv, u8"a,b\nc界界界");
        CHECK(name == u8"abc界界");  // a third 界 would pass 11 bytes
        menutext::Append(csv, "\b");
        CHECK(name == u8"abc界");
        menutext::Backspace(csv);
        CHECK(name == "abc");
        CHECK(menutext::KeyChar(menutext::Chars::Digits, SDLK_KP_4) == '4');
        CHECK(menutext::KeyChar(menutext::Chars::Digits, SDLK_KP_0) == '0');
        CHECK(menutext::KeyChar(menutext::Chars::Digits, SDLK_KP_9) == '9');
        CHECK(menutext::KeyChar(menutext::Chars::Digits, SDLK_A) == 0);
        CHECK(menutext::KeyChar(menutext::Chars::Name, SDLK_Q) == 'q');
        CHECK(menutext::KeyChar(menutext::Chars::Host, SDLK_PERIOD) == '.');
        CHECK(menutext::KeyChar(menutext::Chars::Any, SDLK_Q) == 0);
        CHECK(!menutext::Prompt(wide, "x", ""));
        CHECK(std::string(buf) == "1234567");
    }
    {
        auto menu = MainMenuTestAccess::create(renderer);
        for (int mode : {11, 4, 5}) {
            char* buffer = MainMenuTestAccess::edit(*menu, mode);
            type(*menu, u8"Aé界🎮");
            backspace(*menu);
            CHECK(std::string(buffer) == u8"Aé界");
            backspace(*menu);
            CHECK(std::string(buffer) == u8"Aé");
            // Android IMEs can send a backspace inside a text event.
            type(*menu, "\bZ");
            CHECK(std::string(buffer) == "AZ");
            backspace(*menu);
            backspace(*menu);
            backspace(*menu);
            CHECK(std::string(buffer).empty());

            const size_t limit = mode == 11 ? 15 : mode == 5 ? 31 : 255;
            const std::string prefix(limit - 1, 'a');
            type(*menu, prefix.c_str());
            type(*menu, u8"é");
            CHECK(std::string(buffer) == prefix);
            type(*menu, "Z");
            CHECK(std::string(buffer) == prefix + "Z");
            // A full field must still accept deletion and subsequent input.
            type(*menu, "\bQ");
            CHECK(std::string(buffer) == prefix + "Q");
        }
        // The name prompt takes only is_nick_ok()'s characters, 10 of them,
        // and a backspace inside a text event (it used to append nothing
        // and drop the backspace).
        char* name = MainMenuTestAccess::spName(*menu);
        type(*menu, u8"ab c-é_9");
        CHECK(std::string(name) == "abc-_9");
        type(*menu, "\b\bX");
        CHECK(std::string(name) == "abc-X");
        backspace(*menu);
        CHECK(std::string(name) == "abc-");
        type(*menu, "0123456789");
        CHECK(std::string(name) == "abc-012345");
        MainMenuTestAccess::closeSPName(*menu);

        // The account screen's PIN field: digits only, at most 8.
        char* pin = MainMenuTestAccess::accountPin(*menu);
        type(*menu, "12a34\b5");
        CHECK(std::string(pin) == "1235");
        type(*menu, "678901");
        CHECK(std::string(pin) == "12356789");
        backspace(*menu);
        CHECK(std::string(pin) == "1235678");
        MainMenuTestAccess::closeAccount(*menu);

        // The host field takes a host or address, an IME's '\b' included,
        // and typing clears the last connect error.
        char* hostBuf = MainMenuTestAccess::host(*menu);
        type(*menu, "fb.example.org:15 11");
        CHECK(std::string(hostBuf) == "fb.example.org:1511");
        CHECK(!MainMenuTestAccess::errorShown(*menu));
        type(*menu, "\b\b\b\b\b");
        CHECK(std::string(hostBuf) == "fb.example.org");
        backspace(*menu);
        CHECK(std::string(hostBuf) == "fb.example.or");

        // A backspace an Android IME marks as a repeat still erases in chat
        // (it used to be dropped by the repeat filter).
        char* chatBuf = MainMenuTestAccess::edit(*menu, 4);
        type(*menu, "hi");
        {
            SDL_Event event{};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.key = SDLK_BACKSPACE;
            event.key.repeat = true;
            menu->HandleInput(&event);
        }
        CHECK(std::string(chatBuf) == "h");

        // The level picker: digits from text input (an IME's '\b' too) and,
        // with no text input running as here, from the keys; at most 3.
        // It used to take a digit from both, so a desktop keypress went in twice.
        std::string& level = MainMenuTestAccess::level(*menu);
        type(*menu, "1a2\b3");
        CHECK(level == "13");
        press(*menu, SDLK_5);
        CHECK(level == "135");
        press(*menu, SDLK_KP_7);
        CHECK(level == "135");
        backspace(*menu);
        CHECK(level == "13");
        MainMenuTestAccess::closeLevel(*menu);

        // Its buttons and their keys: UP/DOWN 10, LEFT/RIGHT 1, within 1-100,
        // and every button acts on the first tap (a touch screen has no other
        // way to pick a level; a tap anywhere used to just start level 1).
        {
            std::string& lv = MainMenuTestAccess::level(*menu);
            press(*menu, SDLK_UP);
            CHECK(lv == "11");
            press(*menu, SDLK_LEFT);
            CHECK(lv == "10");
            press(*menu, SDLK_DOWN);
            press(*menu, SDLK_DOWN);
            CHECK(lv == "1");
            lv = "95";
            press(*menu, SDLK_UP);
            CHECK(lv == "100");
            SDL_Event drain;
            while (SDL_PollEvent(&drain)) {}
            lv = "20";
            MainMenuTestAccess::tapLevel(*menu, 425, 308);  // +10
            CHECK(lv == "30");
            MainMenuTestAccess::tapLevel(*menu, 285, 308);  // -1
            CHECK(lv == "29");
            CHECK(!MainMenuTestAccess::levelStarting(*menu));
            MainMenuTestAccess::tapLevel(*menu, 320, 352);  // START
            CHECK(MainMenuTestAccess::levelStarting(*menu));
            CHECK(MainMenuTestAccess::pickedLevel(*menu) == 29);
            // FB_DUMP_DIR=<dir> saves the panel as level-panel.png to look at.
            if (const char* dir = SDL_getenv("FB_DUMP_DIR")) {
                SDL_Renderer* rend = renderer;
                SDL_SetRenderDrawColor(rend, 40, 40, 60, 255);
                SDL_RenderClear(rend);
                MainMenuTestAccess::drawLevel(*menu);
                if (SDL_Surface* sfc = SDL_RenderReadPixels(rend, nullptr)) {
                    IMG_SavePNG(sfc, (std::string(dir) + "/level-panel.png").c_str());
                    SDL_DestroySurface(sfc);
                }
            }
            MainMenuTestAccess::closeLevel(*menu);
        }

        // Join by creator: a name, typed or keyed (it used to take keys only,
        // so a soft keyboard could not type into it).
        char* creator = MainMenuTestAccess::joinCreator(*menu);
        type(*menu, "bo b!");
        press(*menu, SDLK_X);
        CHECK(std::string(creator) == "bobx");
        backspace(*menu);
        CHECK(std::string(creator) == "bob");
        // Letters there are text, never the lobby's shortcuts.
        press(*menu, SDLK_C);
        CHECK(std::string(creator) == "bobc");

        // The port: digits (typed now too, for a soft keyboard), never past 65535.
        char* portBuf = MainMenuTestAccess::port(*menu);
        type(*menu, "70000");
        CHECK(std::string(portBuf) == "7000");
        CHECK(MainMenuTestAccess::portValue(*menu) == 7000);
        backspace(*menu);
        type(*menu, "x1");
        CHECK(MainMenuTestAccess::portValue(*menu) == 7001);

        // Modal screens take all input: typed text no longer reaches a lobby
        // field under the guide, the team picker or the Report / Block page,
        // and a tap on a chat line under the guide no longer opens the
        // Report / Block page over it.
        for (int which = 0; which < 3; ++which) {
            char* under = MainMenuTestAccess::chatUnder(*menu, which == 0, which == 1, which == 2);
            type(*menu, "leak");
            CHECK(std::string(under).empty());
            MainMenuTestAccess::closeOverlays(*menu);
        }
        MainMenuTestAccess::chatUnder(*menu, true, false, false);
        MainMenuTestAccess::addChatLineTap(*menu, {100, 400, 200, 16});
        MainMenuTestAccess::tap(*menu, 150, 405);
        CHECK(!MainMenuTestAccess::playersOpen(*menu));
        MainMenuTestAccess::closeOverlays(*menu);
        // With nothing over the lobby the same tap still opens the page.
        MainMenuTestAccess::chatUnder(*menu, false, false, false);
        MainMenuTestAccess::addChatLineTap(*menu, {100, 400, 200, 16});
        CHECK(MainMenuTestAccess::tap(*menu, 150, 405));
        CHECK(MainMenuTestAccess::playersOpen(*menu));
        MainMenuTestAccess::closeOverlays(*menu);

        // The chain-reaction prompt: LEFT/RIGHT (a pad's D-pad) move focus
        // between Yes and No without answering, ENTER (a pad's A) answers
        // with the focused one; Y and N still answer at once. ENTER used to
        // answer No whatever the highlighted button said.
        MainMenuTestAccess::chainPrompt(*menu);
        press(*menu, SDLK_RETURN);
        CHECK(MainMenuTestAccess::chainAnswered(*menu));
        CHECK(MainMenuTestAccess::chainAnswer(*menu) == SDLK_Y);
        MainMenuTestAccess::chainPrompt(*menu);
        press(*menu, SDLK_RIGHT);
        CHECK(!MainMenuTestAccess::chainAnswered(*menu));
        CHECK(!MainMenuTestAccess::chainFocusYes(*menu));
        press(*menu, SDLK_RETURN);
        CHECK(MainMenuTestAccess::chainAnswer(*menu) == SDLK_N);
        MainMenuTestAccess::chainPrompt(*menu);
        press(*menu, SDLK_N);
        CHECK(MainMenuTestAccess::chainAnswer(*menu) == SDLK_N);
        MainMenuTestAccess::chainPrompt(*menu);
        press(*menu, SDLK_LEFT);
        press(*menu, SDLK_LEFT);
        press(*menu, SDLK_Y);
        CHECK(MainMenuTestAccess::chainAnswer(*menu) == SDLK_Y);
        MainMenuTestAccess::closeChainPrompt(*menu);

        // The lobby dock also supports Backspace outside its expanded editor.
        char* dock = MainMenuTestAccess::edit(*menu, 0);
        std::strcpy(dock, u8"Aé");
        backspace(*menu);
        CHECK(std::string(dock) == "A");

        BubbleGame game(renderer);
        const char* chat = BubbleGameTestAccess::chat(game);
        type(game, u8"Aé界🎮");
        for (const char* expected : {u8"Aé界", u8"Aé", "A", "", ""}) {
            backspace(game);
            CHECK(std::string(chat) == expected);
        }
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    return failures ? 1 : 0;
}
