/*
 * Frozen-Bubble SDL2 C++ Port
 * Copyright (c) 2000-2012 The Frozen-Bubble Team
 * Copyright (c) 2026 dchau360
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

// Android and iOS both need SDL's own entry point: SDL_main.h renames main() and
// supplies the platform launcher (a JNI-called native activity on Android, a
// UIApplicationMain shim on iOS). Defining SDL_MAIN_HANDLED there suppresses that
// shim, and the app links but never gets a UIApplication, so nothing is drawn.
// Desktop keeps SDL_MAIN_HANDLED so main() stays a plain main().
#if !defined(__ANDROID__) && !defined(__IOS_PORT__)
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL_main.h>
#include "platform.h"
#include "frozenbubble.h"

int main(int, char **) {
    InitDataDir();
#ifdef __ANDROID__
    // The activity's asset thread failed; it is showing why and finishing.
    if (g_dataDir.empty()) return 1;
#endif
    FrozenBubble *frozenBubble = FrozenBubble::Instance();
    return frozenBubble->RunForEver();
}
