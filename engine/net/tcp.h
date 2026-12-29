#pragma once
// TCP without waiting, asked from the main loop. A message on the wire is its length in 4 bytes (little-endian), then
// the content. Taken from our own re-gruntz, with longer messages: the first state of a game has some 100 KB.
#include <cstdint>
#include <memory>
#include <string>

#include "net/address.h"

namespace silver::net {

class TcpLink {
public:
    // Takes over the socket and one open Winsock reference. max_message: longer ones from the other side end the link.
    TcpLink(uintptr_t socket, bool connecting, size_t max_message);
    ~TcpLink();
    TcpLink(const TcpLink&) = delete;
    TcpLink& operator=(const TcpLink&) = delete;
    TcpLink(TcpLink&&) = delete;
    TcpLink& operator=(TcpLink&&) = delete;

    bool send(const Bytes& message);
    bool receive(Bytes& message);  // false: no whole message there
    // False once the other side is gone and everything it sent has been read.
    bool is_open() const;
    bool is_connecting() const { return connecting_; }
    size_t unsent() const { return out_.size(); }  // bytes still waiting for the network
    void close();                                  // what was sent still arrives

private:
    bool connected();
    void flush();
    void pump();
    void drop();
    size_t next_length() const;  // 0: not there yet

    uintptr_t socket_;
    bool connecting_;
    size_t max_message_;
    Bytes in_, out_;
};

class TcpListener {
public:
    // port 0: any free one, port() names it. nullptr with a message in error if it does not work. In background mode
    // only this computer gets in, otherwise the Windows firewall would ask with a dialog.
    static std::unique_ptr<TcpListener> open(uint16_t port, std::string& error);
    ~TcpListener();
    TcpListener(const TcpListener&) = delete;
    TcpListener& operator=(const TcpListener&) = delete;
    TcpListener(TcpListener&&) = delete;
    TcpListener& operator=(TcpListener&&) = delete;

    std::unique_ptr<TcpLink> accept(size_t max_message) const;
    uint16_t port() const { return port_; }

private:
    TcpListener(uintptr_t socket, uint16_t port) : socket_(socket), port_(port) {}
    uintptr_t socket_;
    uint16_t port_;
};

// Begins a connection to an IPv4 address or a name. It stands later, until then send collects. Looking up a name waits
// for the system. nullptr with a message for the log (without the address) if it fails at once.
std::unique_ptr<TcpLink> tcp_connect(const std::string& host, uint16_t port, size_t max_message, std::string& error);

}  // namespace silver::net
