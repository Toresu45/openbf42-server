// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_host.hpp"
#include "player_input.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <iostream>
#include <list>
#include <netinet/in.h>
#include <string>
#include <system_error>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <utility>

namespace bf::net {
namespace {
using Clock = std::chrono::steady_clock;
constexpr size_t maxPeers = 32;
constexpr size_t readBudget = 128;
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }

class Socket {
public:
    explicit Socket(int descriptor) : fd(descriptor) {
        if (fd < 0) throw std::system_error(errno, std::generic_category(), "socket");
        if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 || fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
            const int error = errno;
            close(fd);
            throw std::system_error(error, std::generic_category(), "fcntl");
        }
    }
    ~Socket() { if (fd >= 0) close(fd); }
    Socket(const Socket&) = delete;
    Socket(Socket&& other) noexcept : fd(std::exchange(other.fd, -1)) {}
    int fd;
};

bool retryLater() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

struct Peer {
    explicit Peer(Socket socket, uint64_t id) : socket(std::move(socket)), id(id) {}
    Socket socket;
    const uint64_t id;
    PlayerInputWindow input;
    Clock::time_point lastData = Clock::now();
    std::vector<uint8_t> partial;
    std::string replies;
    bool eof = false;
    bool lastTickHadAction = false;

    const char* receive() {
        std::array<uint8_t,readBudget> bytes{};
        const auto size = recv(socket.fd, bytes.data(), bytes.size(), 0);
        if (size < 0) return retryLater() ? nullptr : "read_error";
        if (size == 0) {
            eof = true;
            return partial.empty() ? nullptr : "truncated";
        }
        lastData = Clock::now();
        partial.insert(partial.end(), bytes.begin(), bytes.begin() + size);
        size_t pos = 0;
        while (pos < partial.size()) {
            const unsigned count = partial[pos] & 15;
            if (count > PlayerActionBlock::maxActions) return "invalid_count";
            const size_t length = playerActionBodyBytes(count);
            if (length > partial.size() - pos) break;
            NetworkBitReader stream(partial.data() + pos, length);
            input.submit(readPlayerActions(stream));
            pos += length;
        }
        partial.erase(partial.begin(), partial.begin() + pos);
        return nullptr;
    }

    const char* tick(uint64_t tickNumber) {
        if (!eof) {
            if (const char* error = receive()) return error;
        }
        if (Clock::now() - lastData >= std::chrono::seconds(30)) return "idle";
        const ServerControls controls = input.step();
        if (controls.sequence) {
            replies += "action " + std::to_string(tickNumber) + " " + std::to_string(*controls.sequence);
            for (auto axis : controls.axes) replies += " " + std::to_string(axis);
            replies += " " + std::to_string(controls.buttons) + "\n";
        } else if (lastTickHadAction) {
            replies += "neutral " + std::to_string(tickNumber) + "\n";
        }
        lastTickHadAction = controls.sequence.has_value();
        if (replies.size() > 4096) return "output_backlog";
        if (!replies.empty()) {
            const auto n = send(socket.fd, replies.data(), replies.size(), 0);
            if (n < 0 && !retryLater()) return "write_error";
            if (n > 0) replies.erase(0, static_cast<size_t>(n));
        }
        const auto& stats = input.counters();
        return eof && replies.empty() && stats.accepted == stats.consumed ? "closed" : nullptr;
    }

    void report(const char* reason) const {
        const auto& s = input.counters();
        std::clog << "input_session=" << id << " end=" << reason << " accepted=" << s.accepted << " consumed=" << s.consumed
                  << " redundant=" << s.redundant << " late=" << s.late << " ahead=" << s.ahead
                  << " neutral_ticks=" << s.neutral << '\n';
    }
};
}

void runInputHost() {
    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);
    std::signal(SIGPIPE, SIG_IGN);
    Socket listener(socket(AF_INET, SOCK_STREAM, 0));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener.fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0 ||
        listen(listener.fd, maxPeers) < 0)
        throw std::system_error(errno, std::generic_category(), "listen on loopback");
    socklen_t length = sizeof(address);
    if (getsockname(listener.fd, reinterpret_cast<sockaddr*>(&address), &length) < 0)
        throw std::system_error(errno, std::generic_category(), "getsockname");
    std::cout << "input_port=" << ntohs(address.sin_port) << std::endl;

    std::list<Peer> peers;
    uint64_t nextId = 1, tickNumber = 0;
    const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / 30.0));
    auto deadline = Clock::now();
    while (!stopping) {
        for (unsigned attempt = 0; attempt < 8; ++attempt) {
            const int fd = accept(listener.fd, nullptr, nullptr);
            if (fd < 0) {
                if (retryLater()) break;
                throw std::system_error(errno, std::generic_category(), "accept");
            }
            Socket connection(fd);
            if (peers.size() < maxPeers) peers.emplace_back(std::move(connection), nextId++);
        }
        ++tickNumber;
        for (auto it = peers.begin(); it != peers.end();) {
            if (const char* reason = it->tick(tickNumber)) {
                it->report(reason);
                it = peers.erase(it);
            } else ++it;
        }
        deadline += period;
        const auto now = Clock::now();
        if (deadline <= now) deadline = now + period;
        std::this_thread::sleep_until(deadline);
    }
    for (const auto& peer : peers) peer.report("shutdown");
}
}
