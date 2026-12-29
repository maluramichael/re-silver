#include "net/tcp.h"

#include <algorithm>

#include "net/sockets.h"
#include "platform/window.h"

namespace silver::net {

namespace {

constexpr size_t kHeader = 4;
constexpr size_t kMaxPending = 16u << 20;  // more than this waiting: the other side does not keep up

void set_nodelay(SOCKET s) {
    const int on = 1;  // orders are small and urgent
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&on), sizeof(on));
}

SOCKET raw(uintptr_t s) {
    return SOCKET(s);
}

constexpr uintptr_t kNone = uintptr_t(INVALID_SOCKET);

}  // namespace

TcpLink::TcpLink(uintptr_t socket, bool connecting, size_t max_message)
    : socket_(socket), connecting_(connecting), max_message_(max_message) {}

TcpLink::~TcpLink() {
    close();
    WSACleanup();
}

bool TcpLink::send(const Bytes& message) {
    if (socket_ == kNone || message.empty()) return false;
    if (out_.size() + message.size() + kHeader > kMaxPending) {
        drop();
        return false;
    }
    for (size_t i = 0; i < kHeader; ++i) out_.push_back(uint8_t(message.size() >> (8 * i)));
    out_.insert(out_.end(), message.begin(), message.end());
    flush();
    return socket_ != kNone;
}

size_t TcpLink::next_length() const {
    if (in_.size() < kHeader) return 0;
    size_t n = 0;
    for (size_t i = 0; i < kHeader; ++i) n |= size_t(in_[i]) << (8 * i);
    return n;
}

bool TcpLink::receive(Bytes& message) {
    pump();
    if (in_.size() < kHeader) return false;
    const size_t n = next_length();
    if (n == 0 || n > max_message_) {  // broken frame: nothing behind it makes sense
        drop();
        in_.clear();
        return false;
    }
    if (in_.size() - kHeader < n) return false;
    const auto first = in_.begin() + std::ptrdiff_t(kHeader);
    message.assign(first, first + std::ptrdiff_t(n));
    in_.erase(in_.begin(), first + std::ptrdiff_t(n));
    return true;
}

bool TcpLink::is_open() const {
    if (socket_ != kNone) return true;
    const size_t n = next_length();
    return n && n <= max_message_ && in_.size() - kHeader >= n;
}

void TcpLink::close() {
    if (socket_ == kNone) return;
    flush();
    if (socket_ != kNone) {
        // First end the sending and fetch what was not read: closing a socket with data in its receive buffer resets
        // the connection, and the other side would lose the last message.
        shutdown(raw(socket_), SD_SEND);
        char sink[4096];
        for (int i = 0; i < 64 && recv(raw(socket_), sink, sizeof(sink), 0) > 0; ++i) {
        }
        drop();
    }
    in_.clear();
}

void TcpLink::drop() {
    if (socket_ != kNone) closesocket(raw(socket_));
    socket_ = kNone;
    connecting_ = false;
    out_.clear();
}

bool TcpLink::connected() {
    if (socket_ == kNone) return false;
    if (!connecting_) return true;
    fd_set write, failed;
    FD_ZERO(&write);
    FD_ZERO(&failed);
    FD_SET(raw(socket_), &write);
    FD_SET(raw(socket_), &failed);
    timeval now{};  // not const: POSIX takes a plain pointer
    now.tv_sec = 0;
    const int n = select(nfds_of(raw(socket_)), nullptr, &write, &failed, &now);
    if (n == SOCKET_ERROR || FD_ISSET(raw(socket_), &failed)) {
        drop();
        return false;
    }
    if (n == 0 || !FD_ISSET(raw(socket_), &write)) return false;
    connecting_ = false;
    return true;
}

void TcpLink::flush() {
    if (!connected()) return;
    size_t done = 0;
    while (done < out_.size()) {
        // send and recv return ssize_t under POSIX: the cast is needed there only.
        // NOLINTNEXTLINE(readability-redundant-casting)
        const int n = int(::send(raw(socket_), reinterpret_cast<const char*>(out_.data() + done),
                                 int((std::min)(out_.size() - done, size_t(65536))), kSendFlags));
        if (n > 0) {
            done += size_t(n);
            continue;
        }
        if (n == SOCKET_ERROR && would_block()) break;
        drop();
        return;
    }
    out_.erase(out_.begin(), out_.begin() + std::ptrdiff_t(done));
}

void TcpLink::pump() {
    if (!connected()) return;
    flush();
    char buffer[16384];
    while (socket_ != kNone && in_.size() < max_message_ + kHeader) {
        // NOLINTNEXTLINE(readability-redundant-casting)
        const int n = int(recv(raw(socket_), buffer, sizeof(buffer), 0));
        if (n > 0) {
            in_.insert(in_.end(), buffer, buffer + n);
            continue;
        }
        if (n == SOCKET_ERROR && would_block()) return;
        drop();  // closed by the other side or an error, what was read stays
    }
}

std::unique_ptr<TcpListener> TcpListener::open(uint16_t port, std::string& error) {
    if (!wsa_start()) {
        error = "Winsock 2 not available";
        return nullptr;
    }
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(background_mode() ? INADDR_LOOPBACK : INADDR_ANY);
    SocketLen size = sizeof(addr);
#ifndef _WIN32
    // The port stays blocked for a minute after a game otherwise. Under Windows the option would let a second program
    // in.
    const int on = 1;
    if (s != INVALID_SOCKET) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
#endif
    if (s == INVALID_SOCKET || !set_nonblocking(s) ||
        bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 || listen(s, 8) != 0 ||
        getsockname(s, reinterpret_cast<sockaddr*>(&addr), &size) != 0) {
        error = socket_error("Port is not usable");
        if (s != INVALID_SOCKET) closesocket(s);
        WSACleanup();
        return nullptr;
    }
    return std::unique_ptr<TcpListener>(new TcpListener(uintptr_t(s), ntohs(addr.sin_port)));
}

TcpListener::~TcpListener() {
    closesocket(raw(socket_));
    WSACleanup();
}

std::unique_ptr<TcpLink> TcpListener::accept(size_t max_message) const {
    const SOCKET s = ::accept(raw(socket_), nullptr, nullptr);
    if (s == INVALID_SOCKET) return nullptr;
    if (!set_nonblocking(s) || !wsa_start()) {
        closesocket(s);
        return nullptr;
    }
    set_nodelay(s);
    return std::make_unique<TcpLink>(uintptr_t(s), false, max_message);
}

std::unique_ptr<TcpLink> tcp_connect(const std::string& host, uint16_t port, size_t max_message, std::string& error) {
    if (!wsa_start()) {
        error = "Winsock 2 not available";
        return nullptr;
    }
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* found = nullptr;
    if (host.empty() || getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || !found) {
        error = "unknown address";
        WSACleanup();
        return nullptr;
    }
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    bool ok = s != INVALID_SOCKET && set_nonblocking(s);
    if (ok && connect(s, found->ai_addr, SocketLen(found->ai_addrlen)) != 0) ok = connect_pending();
    if (!ok) error = socket_error("No connection");
    freeaddrinfo(found);
    if (!ok) {
        if (s != INVALID_SOCKET) closesocket(s);
        WSACleanup();
        return nullptr;
    }
    set_nodelay(s);
    return std::make_unique<TcpLink>(uintptr_t(s), true, max_message);
}

}  // namespace silver::net
