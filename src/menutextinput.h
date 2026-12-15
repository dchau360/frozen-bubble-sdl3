#ifndef MENUTEXTINPUT_H
#define MENUTEXTINPUT_H

#include <SDL3/SDL.h>
#include <cstddef>
#include <string>

// The one way a menu text field edits its buffer and opens/closes the soft
// keyboard. Every field used to do this itself, and each copy drifted: some
// dropped the '\b' an Android IME sends inside a TEXT_INPUT event, some left
// the keyboard up when the field closed, some cut UTF-8 in half.
//
// The buffers stay where they are (fixed char arrays the rest of the menu
// reads); these functions only edit them.
namespace menutext {

// What a field accepts. Everything but Any is ASCII only.
enum class Chars {
    Any,     // any UTF-8, never half a codepoint
    Name,    // fb-server's is_nick_ok(): [A-Za-z0-9_-]
    Digits,  // 0-9
    Host,    // a host name or address: [A-Za-z0-9.:-]
    CsvText, // Any but ',': one field of a comma-separated file
};

struct Field {
    char* buf;
    size_t bufSize;   // sizeof the array
    size_t maxBytes;  // at most this many bytes typed (clamped to bufSize - 1)
    Chars chars;
};

// The same over a std::string (the level picker, highscore names).
struct StrField {
    std::string* str;
    size_t maxBytes;
    Chars chars;
};

// Appends `text` as typed: characters the field does not take are dropped,
// a '\b' erases one codepoint, and nothing goes past maxBytes.
void Append(const Field& f, const char* text);
void Append(const StrField& f, const char* text);
// Erases the last codepoint.
void Backspace(const Field& f);
void Backspace(const StrField& f);
// Replaces the contents with `text`, filtered the same way.
void Set(const Field& f, const char* text);
void Set(const StrField& f, const char* text);

// The character a key types into a field of `chars` when no text input is
// running (a TV remote's digits, a key that never opened the IME): '0'-'9',
// and for Name/Host the letters (lower case) and their punctuation. 0 when
// the key types nothing there. With text input running the same key also
// arrives as TEXT_INPUT, so callers use this only when it is not.
char KeyChar(Chars chars, SDL_Keycode key);

// The editing part of a field's event handling: TEXT_INPUT, BACKSPACE and
// DELETE. True when the event was one of those (and so is consumed); the
// caller still handles ENTER, ESC and focus keys itself.
bool HandleEdit(const Field& f, const SDL_Event* e);
bool HandleEdit(const StrField& f, const SDL_Event* e);

// Opens the soft keyboard for a field at `area` (640x480 canvas coordinates),
// restarting it so an IME drops whatever the previous field left composed.
void Open(SDL_Renderer* renderer, SDL_Rect area);
// Closes it. Safe to call when it is not open.
void Close();

// The web build on a touch device has no soft keyboard (SDL3's Emscripten
// backend has none), so its fields ask through the browser's prompt().
// True there, and then Prompt() is the way to fill a field.
bool UsesBrowserPrompt();
// Shows the prompt prefilled with `current`; on OK replaces the field with
// the answer, filtered, and returns true. Cancel returns false and leaves the
// field alone. Always false off the web build.
bool Prompt(const Field& f, const char* title, const char* current);
bool Prompt(const StrField& f, const char* title, const char* current);

}  // namespace menutext

#endif
