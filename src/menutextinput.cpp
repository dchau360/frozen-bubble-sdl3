#include "menutextinput.h"

#include "platform.h"
#include "textinput.h"

#include <algorithm>
#include <cstring>

namespace menutext {
namespace {

bool Accepts(Chars chars, Uint32 c) {
    const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    switch (chars) {
    case Chars::Any:    return c >= 0x20 && c != 0x7f;
    case Chars::Name:   return alnum || c == '_' || c == '-';
    case Chars::Digits: return c >= '0' && c <= '9';
    case Chars::Host:   return alnum || c == '.' || c == '-' || c == ':';
    case Chars::CsvText: return c >= 0x20 && c != 0x7f && c != ',';
    }
    return false;
}

// One filtered append into any buffer: `length` is its current length, `cap`
// its byte limit, put(start, bytes) stores a codepoint, erase() drops the
// last one and returns the new length.
template<class Put, class Erase>
void AppendCore(Chars chars, const char* text, size_t length, size_t cap, Put put, Erase erase) {
    while (*text) {
        const char* start = text;
        const Uint32 c = SDL_StepUTF8(&text, nullptr);
        if (c == '\b') {
            length = erase();
        } else if (Accepts(chars, c)) {
            const size_t bytes = static_cast<size_t>(text - start);
            if (length + bytes <= cap) {
                put(start, bytes);
                length += bytes;
            }
        }
    }
}

}  // namespace

void Append(const Field& f, const char* text) {
    if (!f.buf || f.bufSize == 0 || !text) return;
    size_t length = std::strlen(f.buf);
    AppendCore(f.chars, text, length, std::min(f.maxBytes, f.bufSize - 1),
        [&](const char* start, size_t bytes) {
            std::memcpy(f.buf + length, start, bytes);
            length += bytes;
            f.buf[length] = '\0';
        },
        [&]() {
            length = Utf8BackspaceLength(f.buf, length);
            f.buf[length] = '\0';
            return length;
        });
}

void Append(const StrField& f, const char* text) {
    if (!f.str || !text) return;
    AppendCore(f.chars, text, f.str->size(), f.maxBytes,
        [&](const char* start, size_t bytes) { f.str->append(start, bytes); },
        [&]() { BackspaceUtf8(*f.str); return f.str->size(); });
}

void Backspace(const Field& f) {
    if (f.buf && f.bufSize) BackspaceUtf8(f.buf);
}

void Backspace(const StrField& f) {
    if (f.str) BackspaceUtf8(*f.str);
}

void Set(const StrField& f, const char* text) {
    if (!f.str) return;
    f.str->clear();
    Append(f, text);
}

char KeyChar(Chars chars, SDL_Keycode key) {
    char c = 0;
    if (key >= SDLK_0 && key <= SDLK_9) c = static_cast<char>('0' + (key - SDLK_0));
    // SDL numbers the keypad 1-9 and then 0, so 0 is not the start of a range.
    else if (key >= SDLK_KP_1 && key <= SDLK_KP_9) c = static_cast<char>('1' + (key - SDLK_KP_1));
    else if (key == SDLK_KP_0) c = '0';
    else if (key >= SDLK_A && key <= SDLK_Z) c = static_cast<char>('a' + (key - SDLK_A));
    else if (key == SDLK_PERIOD || key == SDLK_KP_PERIOD) c = '.';
    else if (key == SDLK_MINUS || key == SDLK_KP_MINUS) c = '-';
    if (!c) return 0;
    if (chars == Chars::Any || chars == Chars::CsvText) return 0;  // typed text only
    return Accepts(chars, static_cast<unsigned char>(c)) ? c : 0;
}

void Set(const Field& f, const char* text) {
    if (!f.buf || f.bufSize == 0) return;
    f.buf[0] = '\0';
    Append(f, text);
}

namespace {
template<class F>
bool HandleEditCore(const F& f, const SDL_Event* e) {
    if (e->type == SDL_EVENT_TEXT_INPUT) {
        Append(f, e->text.text);
        return true;
    }
    if (e->type == SDL_EVENT_KEY_DOWN &&
        (e->key.key == SDLK_BACKSPACE || e->key.key == SDLK_DELETE)) {
        Backspace(f);
        return true;
    }
    return false;
}
}  // namespace

bool HandleEdit(const Field& f, const SDL_Event* e) { return HandleEditCore(f, e); }
bool HandleEdit(const StrField& f, const SDL_Event* e) { return HandleEditCore(f, e); }

void Open(SDL_Renderer* renderer, SDL_Rect area) {
    SDL_Window* w = SDL_GetKeyboardFocus();
    SDL_StopTextInput(w);
    SDL_StartTextInput(w);
    if (renderer) SetTextInputAreaLogical(renderer, area);
}

void Close() {
    SDL_StopTextInput(SDL_GetKeyboardFocus());
}

bool UsesBrowserPrompt() {
#ifdef __WASM_PORT__
    return WasmHasTouch();
#else
    return false;
#endif
}

bool Prompt(const Field& f, const char* title, const char* current) {
#ifdef __WASM_PORT__
    char typed[512];
    if (!WasmPromptText(title, current ? current : "", typed, sizeof(typed))) return false;
    Set(f, typed);
    return true;
#else
    (void)f; (void)title; (void)current;
    return false;
#endif
}

bool Prompt(const StrField& f, const char* title, const char* current) {
#ifdef __WASM_PORT__
    char typed[512];
    if (!WasmPromptText(title, current ? current : "", typed, sizeof(typed))) return false;
    Set(f, typed);
    return true;
#else
    (void)f; (void)title; (void)current;
    return false;
#endif
}

}  // namespace menutext
