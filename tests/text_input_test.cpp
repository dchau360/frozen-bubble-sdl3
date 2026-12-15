#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include "bubblegame.h"
#include "mainmenu.h"
#include "menutextinput.h"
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
    SDL_Window* window = SDL_CreateWindow("text-input-test", 64, 64, SDL_WINDOW_HIDDEN);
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
