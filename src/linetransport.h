/*
 * Frozen-Bubble SDL3 C++ Port
 * Copyright (c) 2026 dchau360
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2, as published by the Free Software Foundation.
 */

// One connection to fb-server, polled from the main thread: a non-blocking
// TCP socket on native builds, a WebSocket on the web build.
//
// Every client of fb-server in the game (NetworkClient, the lobby's bots,
// the world-score uploader) used to carry its own copy of this: name lookup
// on a worker, a non-blocking connect polled each frame, partial-send
// handling, WebSocket callback teardown. Each copy had a different subset of
// the bugs (IPv4-only lookups, sends that stalled the frame, callbacks left
// pointing at freed memory), so the transport now lives here once.
//
// It works in bytes, not lines: fb-server's in-game frames carry a sender
// byte ahead of the payload, and each caller already knows how it wants to
// split what arrives. PopLine() is there for the callers that only ever see
// plain text lines.
//
// Nothing here blocks. Sends are queued and written as the socket accepts
// them; a peer that stops reading long enough to fill the queue past
// Options::maxQueuedBytes fails the connection rather than stalling the game.

#ifndef LINETRANSPORT_H
#define LINETRANSPORT_H

#include <cstddef>
#include <memory>
#include <string>

class LineTransport {
public:
    enum class State { Connecting, Open, Closed };

    struct Options {
        // Native only: SO_RCVBUF for the socket, 0 = the OS default. The
        // level sync arrives faster than a frame drains it.
        int recvBufferBytes = 0;
        // Bytes waiting to be written; past this the connection fails.
        size_t maxQueuedBytes = 1u << 20;
        // Bytes received and not consumed; past this the connection fails
        // (a peer streaming without newlines must not grow it forever).
        size_t maxInboundBytes = 1u << 20;
    };

    // Starts connecting and returns at once; never null. On the web build
    // the scheme follows the page (wss:// over HTTPS, ws:// otherwise).
    static std::unique_ptr<LineTransport> Open(const std::string& host, int port,
                                               const Options& options);
    static std::unique_ptr<LineTransport> Open(const std::string& host, int port) {
        return Open(host, port, Options());
    }

    virtual ~LineTransport() = default;
    LineTransport(const LineTransport&) = delete;
    LineTransport& operator=(const LineTransport&) = delete;

    // Queue bytes to send, written in order with everything else queued.
    // While still connecting they wait for the connection. On the web build
    // a text send is one WebSocket text frame, which fb-server reads as a
    // protocol command; a binary send is one binary frame, which it routes
    // to its in-game relay. Native sends both the same way. Ignored once
    // closed.
    virtual void SendText(const std::string& bytes) = 0;
    virtual void SendBinary(const std::string& bytes) = 0;

    // Advance the connect, write what the socket accepts, read what has
    // arrived into Inbound(). Call once a frame; cheap when idle.
    virtual void Poll() = 0;

    State GetState() const { return state; }
    bool IsOpen() const { return state == State::Open; }
    bool IsClosed() const { return state == State::Closed; }
    // Still looking the host up (native only; false on the web build).
    virtual bool IsResolving() const { return false; }
    // Why it closed, for the log; empty while open.
    const std::string& Error() const { return error; }

    // Received bytes not yet consumed. A connection that closed still keeps
    // what arrived before it did.
    std::string& Inbound() { return inbound; }

    // Takes the next '\n'-terminated line from Inbound(), without the
    // newline or a trailing '\r'. False if no whole line is there yet.
    bool PopLine(std::string& line);

protected:
    explicit LineTransport(const Options& o) : opts(o) {}
    void Fail(const std::string& why) {
        if (state == State::Closed) return;
        state = State::Closed;
        error = why;
    }
    // Appends received bytes, failing the connection past maxInboundBytes.
    void Receive(const char* data, size_t len);

    Options opts;
    State state = State::Connecting;
    std::string error;
    std::string inbound;
};

#endif  // LINETRANSPORT_H
