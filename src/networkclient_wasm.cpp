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

// Browser-only stubs for NetworkClient's TCP/UDP static helpers (LAN
// discovery, latency probing, the public server list). The connection itself
// is shared with native through LineTransport, in networkclient.cpp.

#ifdef __WASM_PORT__

#include "networkclient.h"
#include <SDL3/SDL.h>
#include <emscripten/emscripten.h>
#include <cstring>

// ---------------------------------------------------------------------------
// Static stubs — TCP/UDP not available in browser
// ---------------------------------------------------------------------------

std::vector<ServerInfo> NetworkClient::DiscoverLANServers() {
    SDL_Log("LAN discovery not available in WebAssembly");
    return {};
}

std::vector<ServerInfo> NetworkClient::FetchPublicServers() {
    // Return the known public server as default.
    // When served over HTTPS (e.g. itch.io), browsers require WSS on port 443
    // with a reverse proxy forwarding to fb-server on 1511.
    // Over plain HTTP (localhost dev), use ws:// on the native server port.
    bool isHttps = (bool)EM_ASM_INT({ return location.protocol === 'https:' ? 1 : 0; });
    std::vector<ServerInfo> servers;
    ServerInfo s;
    s.host = "fb.servequake.com";
    s.port = isHttps ? 443 : 1511;
    s.name = "fb.servequake.com (browser)";
    s.latencyMs = 0;
    servers.push_back(s);
    return servers;
}

std::string NetworkClient::DetectGeoLocation() {
    return "zz";
}

std::string NetworkClient::DetectCountry() {
    // No country lookup in the browser build, same as the "zz" above: the
    // shared implementation shells out to curl, which a WASM page has no
    // equivalent for here. Empty means "never reported", which every consumer
    // already renders as nothing.
    return "";
}

int NetworkClient::MeasureLatency(const char* /*host*/, int /*port*/, int /*timeoutMs*/) {
    // TCP latency probing is not available in a browser — return 0 so the
    // server list shows servers as available rather than "offline".
    return 0;
}

bool NetworkClient::IsReachable(const char* /*host*/, int /*port*/, int /*timeoutMs*/) {
    return true;
}

#endif // __WASM_PORT__
