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
    }
    return false;
}

}  // namespace

void Append(const Field& f, const char* text) {
    if (!f.buf || f.bufSize == 0 || !text) return;
    const size_t cap = std::min(f.maxBytes, f.bufSize - 1);
    size_t length = std::strlen(f.buf);
    while (*text) {
        const char* start = text;
        const Uint32 c = SDL_StepUTF8(&text, nullptr);
        if (c == '\b') {
            length = Utf8BackspaceLength(f.buf, length);
        } else if (Accepts(f.chars, c)) {
            const size_t bytes = static_cast<size_t>(text - start);
            if (length + bytes <= cap) {
                std::memcpy(f.buf + length, start, bytes);
                length += bytes;
            }
        }
        f.buf[length] = '\0';
    }
}

void Backspace(const Field& f) {
    if (f.buf && f.bufSize) BackspaceUtf8(f.buf);
}

void Set(const Field& f, const char* text) {
    if (!f.buf || f.bufSize == 0) return;
    f.buf[0] = '\0';
    Append(f, text);
}

bool HandleEdit(const Field& f, const SDL_Event* e) {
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

}  // namespace menutext
