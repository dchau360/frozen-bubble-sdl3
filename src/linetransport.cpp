/*
 * Frozen-Bubble SDL3 C++ Port
 * Copyright (c) 2026 dchau360
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2, as published by the Free Software Foundation.
 */

#include "linetransport.h"

#include <utility>
#include <vector>

bool LineTransport::PopLine(std::string& line) {
    const size_t nl = inbound.find('\n');
    if (nl == std::string::npos) return false;
    line.assign(inbound, 0, nl);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    inbound.erase(0, nl + 1);
    return true;
}

void LineTransport::Receive(const char* data, size_t len) {
    if (state == State::Closed || len == 0) return;
    if (inbound.size() + len > opts.maxInboundBytes) {
        Fail("receive buffer overflowed with no complete message");
        return;
    }
    inbound.append(data, len);
}

#ifdef __WASM_PORT__

#include <emscripten.h>
#include <emscripten/websocket.h>

namespace {

class WebSocketLineTransport;

// The callbacks' user data. It outlives nothing: the destructor deletes the
// socket (which nulls every JS handler synchronously, libwebsocket.js) before
// freeing this, and the callbacks only ever set flags or append bytes -- they
// never tear the connection down themselves, which is what used to leave a
// callback running on a handle it had just freed.
struct WsHandle {
    WebSocketLineTransport* owner = nullptr;
};

class WebSocketLineTransport : public LineTransport {
public:
    WebSocketLineTransport(const std::string& host, int port, const Options& o) : LineTransport(o) {
        const bool https = EM_ASM_INT({ return location.protocol === 'https:' ? 1 : 0; });
        const std::string url = std::string(https ? "wss://" : "ws://") + host + ":" + std::to_string(port);
        EmscriptenWebSocketCreateAttributes attrs;
        emscripten_websocket_init_create_attributes(&attrs);
        attrs.url = url.c_str();
        attrs.protocols = nullptr;
        attrs.createOnMainThread = EM_TRUE;
        ws = emscripten_websocket_new(&attrs);
        if (ws <= 0) {
            ws = 0;
            Fail("could not create a WebSocket");
            return;
        }
        handle = new WsHandle();
        handle->owner = this;
        emscripten_websocket_set_onopen_callback(ws, handle, OnOpen);
        emscripten_websocket_set_onmessage_callback(ws, handle, OnMessage);
        emscripten_websocket_set_onclose_callback(ws, handle, OnClose);
        emscripten_websocket_set_onerror_callback(ws, handle, OnError);
    }

    ~WebSocketLineTransport() override {
        if (handle) handle->owner = nullptr;
        if (ws > 0) {
            emscripten_websocket_close(ws, 1000, "");
            emscripten_websocket_delete(ws);
        }
        delete handle;
    }

    void SendText(const std::string& bytes) override { Send(false, bytes); }
    void SendBinary(const std::string& bytes) override { Send(true, bytes); }

    void Poll() override {
        if (state == State::Connecting && opened) {
            state = State::Open;
            std::vector<std::pair<bool, std::string>> pending;
            pending.swap(queued);
            queuedBytes = 0;
            for (auto& p : pending) Write(p.first, p.second);
        }
        if (remoteClosed) Fail(closeReason);
    }

private:
    void Send(bool binary, const std::string& bytes) {
        if (state == State::Closed || bytes.empty()) return;
        if (state == State::Open) {
            Write(binary, bytes);
            return;
        }
        if (queuedBytes + bytes.size() > opts.maxQueuedBytes) {
            Fail("send queue full");
            return;
        }
        queuedBytes += bytes.size();
        queued.emplace_back(binary, bytes);
    }

    void Write(bool binary, const std::string& bytes) {
        if (state != State::Open) return;
        const EMSCRIPTEN_RESULT r =
            binary ? emscripten_websocket_send_binary(ws, const_cast<char*>(bytes.data()),
                                                      static_cast<uint32_t>(bytes.size()))
                   : emscripten_websocket_send_utf8_text(ws, bytes.c_str());
        if (r != EMSCRIPTEN_RESULT_SUCCESS) Fail("WebSocket send failed");
    }

    static EM_BOOL OnOpen(int, const EmscriptenWebSocketOpenEvent*, void* user) {
        auto* h = static_cast<WsHandle*>(user);
        if (h && h->owner) h->owner->opened = true;
        return EM_TRUE;
    }
    static EM_BOOL OnMessage(int, const EmscriptenWebSocketMessageEvent* e, void* user) {
        auto* h = static_cast<WsHandle*>(user);
        if (h && h->owner && e && e->data && e->numBytes)
            h->owner->Receive(reinterpret_cast<const char*>(e->data), e->numBytes);
        return EM_TRUE;
    }
    static EM_BOOL OnClose(int, const EmscriptenWebSocketCloseEvent* e, void* user) {
        auto* h = static_cast<WsHandle*>(user);
        if (h && h->owner && !h->owner->remoteClosed) {
            h->owner->remoteClosed = true;
            h->owner->closeReason = "connection closed (code " + std::to_string(e ? e->code : 0) + ")";
        }
        return EM_TRUE;
    }
    static EM_BOOL OnError(int, const EmscriptenWebSocketErrorEvent*, void* user) {
        auto* h = static_cast<WsHandle*>(user);
        if (h && h->owner && !h->owner->remoteClosed) {
            h->owner->remoteClosed = true;
            h->owner->closeReason = "WebSocket error";
        }
        return EM_TRUE;
    }

    EMSCRIPTEN_WEBSOCKET_T ws = 0;
    WsHandle* handle = nullptr;
    bool opened = false;
    bool remoteClosed = false;
    std::string closeReason;
    std::vector<std::pair<bool, std::string>> queued;
    size_t queuedBytes = 0;
};

}  // namespace

std::unique_ptr<LineTransport> LineTransport::Open(const std::string& host, int port,
                                                   const Options& options) {
    return std::unique_ptr<LineTransport>(new WebSocketLineTransport(host, port, options));
}

#else  // native

#include "socket_compat.h"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <thread>
#ifndef _WIN32
#include <netdb.h>
#include <poll.h>
#endif

namespace {

bool Interrupted(int err) {
#ifdef _WIN32
    return err == WSAEINTR;
#else
    return err == EINTR;
#endif
}

bool ConnectInFlight(int err) {
#ifdef _WIN32
    return err == WSAEWOULDBLOCK || err == WSAEINPROGRESS;
#else
    return err == EINPROGRESS || err == EWOULDBLOCK || err == EINTR;
#endif
}

struct Address {
    sockaddr_storage storage{};
    socklen_t length = 0;
};

// Written by the lookup worker, read by the main thread once `done` is set.
// Shared ownership: a connection dropped (or the client destroyed) while the
// lookup is still running leaves the worker writing into memory that is still
// valid and simply no longer anybody's business. getaddrinfo() has no portable
// async form and no timeout of its own, so it cannot run on the main thread.
struct Resolve {
    std::atomic<bool> done{false};
    std::vector<Address> addresses;  // IPv4 first, then IPv6
};

class SocketLineTransport : public LineTransport {
public:
    SocketLineTransport(const std::string& host, int port, const Options& o)
        : LineTransport(o), resolve(std::make_shared<Resolve>()) {
        socket_init();
        auto r = resolve;
        std::thread([r, host, port]() {
            addrinfo hints;
            std::memset(&hints, 0, sizeof(hints));
            hints.ai_family = AF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;
            addrinfo* res = nullptr;
            const std::string portStr = std::to_string(port);
            if (getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res) == 0) {
                // IPv4 first: every server this game has talked to so far was
                // reached over IPv4, so trying it first keeps a host with a
                // broken IPv6 route connecting the way it always did. IPv6 is
                // the fallback that lets an IPv6-only network work at all.
                for (int pass = 0; pass < 2; ++pass) {
                    for (addrinfo* a = res; a; a = a->ai_next) {
                        const bool v4 = a->ai_family == AF_INET;
                        if ((pass == 0) != v4) continue;
                        if (a->ai_family != AF_INET && a->ai_family != AF_INET6) continue;
                        if (a->ai_addrlen > sizeof(sockaddr_storage)) continue;
                        Address addr;
                        std::memcpy(&addr.storage, a->ai_addr, a->ai_addrlen);
                        addr.length = static_cast<socklen_t>(a->ai_addrlen);
                        r->addresses.push_back(addr);
                    }
                }
            }
            if (res) freeaddrinfo(res);
            // Written last, read first on the other side: everything above
            // happens-before the main thread's read of `addresses`.
            r->done.store(true);
        }).detach();
    }

    ~SocketLineTransport() override { CloseSocket(); }

    bool IsResolving() const override { return state == State::Connecting && resolve != nullptr; }

    void SendText(const std::string& bytes) override { Queue(bytes); }
    void SendBinary(const std::string& bytes) override { Queue(bytes); }

    void Poll() override {
        if (state == State::Connecting) AdvanceConnect();
        if (state == State::Open) {
            Flush();
            Read();
        }
        if (state == State::Closed) CloseSocket();
    }

private:
    void Queue(const std::string& bytes) {
        if (state == State::Closed || bytes.empty()) return;
        if (out.size() + bytes.size() > opts.maxQueuedBytes) {
            // The peer has stopped reading. Waiting for it on the main thread
            // is what used to freeze the game; dropping part of a line would
            // leave the server parsing the next one at the wrong offset.
            Fail("send queue full: the server stopped reading");
            CloseSocket();
            return;
        }
        out += bytes;
        if (state == State::Open) {
            Flush();
            if (state == State::Closed) CloseSocket();
        }
    }

    void AdvanceConnect() {
        if (resolve) {
            if (!resolve->done.load()) return;
            addresses = std::move(resolve->addresses);
            resolve.reset();
            if (addresses.empty()) {
                Fail("could not resolve host");
                return;
            }
            TryNextAddress();
            return;
        }
        if (fd < 0) return;

        // Poll, never wait. Writability only says the attempt finished, not
        // that it succeeded -- a refused connection also becomes writable --
        // so SO_ERROR is what tells them apart.
        if (!Writable()) return;
        int soErr = 0;
        socklen_t len = sizeof(soErr);
#ifdef _WIN32
        char* p = reinterpret_cast<char*>(&soErr);
#else
        void* p = &soErr;
#endif
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, p, &len) != 0 || soErr != 0) {
            CloseSocket();
            TryNextAddress();
            return;
        }
        state = State::Open;
    }

    // Starts a connect to the next address, or fails once there are none.
    void TryNextAddress() {
        while (nextAddress < addresses.size()) {
            const Address& a = addresses[nextAddress++];
            fd = static_cast<int>(socket(a.storage.ss_family, SOCK_STREAM, 0));
            if (fd == static_cast<int>(INVALID_SOCKET)) {
                fd = -1;
                continue;
            }
            Configure();
            const int rc = connect(fd, reinterpret_cast<const sockaddr*>(&a.storage), a.length);
            if (rc == 0) {  // completed at once, normal on loopback
                state = State::Open;
                return;
            }
            if (ConnectInFlight(SOCK_ERRNO)) return;
            CloseSocket();
        }
        Fail("could not connect");
    }

    void Configure() {
        if (opts.recvBufferBytes > 0) {
            const int size = opts.recvBufferBytes;
            setsockopt(fd, SOL_SOCKET, SO_RCVBUF, SETSOCKOPT_OPTVAL(size), sizeof(size));
        }
#ifdef SO_NOSIGPIPE
        // macOS/iOS have no MSG_NOSIGNAL (socket_compat maps it to 0), so
        // without this a write to a peer that just closed raises SIGPIPE and
        // kills the game.
        {
            const int one = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, SETSOCKOPT_OPTVAL(one), sizeof(one));
        }
#endif
        // Non-blocking before connect(): a blocking connect to an unreachable
        // host waits on the OS's own timeout, tens of seconds or more.
#ifdef _WIN32
        u_long nonblocking = 1;
        ioctlsocket(fd, FIONBIO, &nonblocking);
#else
        const int flags = fcntl(fd, F_GETFL, 0);
        if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif
    }

    bool Writable() const {
#ifdef _WIN32
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(static_cast<SOCKET>(fd), &wfds);
        timeval noWait{0, 0};
        return select(fd + 1, nullptr, &wfds, nullptr, &noWait) > 0;
#else
        // poll() rather than select(): an fd at or past FD_SETSIZE (a long
        // session that has opened many files) is undefined behaviour in an
        // fd_set.
        pollfd pfd{fd, POLLOUT, 0};
        return ::poll(&pfd, 1, 0) > 0;
#endif
    }

    void Flush() {
        while (!out.empty()) {
            const ssize_t n = send(fd, out.data(), out.size(), MSG_NOSIGNAL);
            if (n > 0) {
                out.erase(0, static_cast<size_t>(n));
                continue;
            }
            const int err = SOCK_ERRNO;
            if (n < 0 && Interrupted(err)) continue;
            if (n < 0 && SOCK_WOULD_BLOCK(err)) return;  // the rest goes next frame
            Fail("send failed");
            return;
        }
    }

    void Read() {
        char buf[16384];
        for (;;) {
            const ssize_t n = recv(fd, buf, sizeof(buf), 0);
            if (n > 0) {
                Receive(buf, static_cast<size_t>(n));
                if (state == State::Closed) return;
                continue;
            }
            if (n == 0) {
                Fail("closed by the server");
                return;
            }
            const int err = SOCK_ERRNO;
            if (Interrupted(err)) continue;
            if (SOCK_WOULD_BLOCK(err)) return;
            Fail("receive failed");
            return;
        }
    }

    void CloseSocket() {
        if (fd >= 0) {
            SOCKET_CLOSE(fd);
            fd = -1;
        }
    }

    std::shared_ptr<Resolve> resolve;
    std::vector<Address> addresses;
    size_t nextAddress = 0;
    int fd = -1;
    std::string out;
};

}  // namespace

std::unique_ptr<LineTransport> LineTransport::Open(const std::string& host, int port,
                                                   const Options& options) {
    return std::unique_ptr<LineTransport>(new SocketLineTransport(host, port, options));
}

#endif
