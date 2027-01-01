// VERN dedicated server. One thread: accepts WebSocket connections, runs one
// world per room, and sends each player a picture of theirs thirty times a second.
// The port comes from the PORT environment variable (default 10000).
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../app/src/main/cpp/net/protocol.h"
#include "../app/src/main/cpp/net/server_world.h"
#include "../app/src/main/cpp/net/websocket.h"

using namespace vern;

namespace {

constexpr size_t kMaxConnections = 64;
constexpr size_t kMaxMessage = 4096;       // real messages are well under 1 KB
constexpr size_t kMaxUnsent = 256 * 1024;  // a reader this far behind is gone
constexpr double kGreetingTime = 10.0, kSilence = 10.0;
constexpr size_t kMaxRooms = 24;
constexpr double kRoomLinger = 40.0;       // an empty room waits this long for dropped players
constexpr size_t kMaxCodes = 15;           // different rooms one address may try...
constexpr double kCodeWindow = 600.0;      // ...in this many seconds, so codes cannot be guessed
constexpr float kStep = 1.0f / 60.0f;

volatile std::sig_atomic_t g_stop = 0;

double now() {
    static const auto start = std::chrono::steady_clock::now();
    return 1.0 + std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

struct Room {
    uint32_t code = 0;
    ServerWorld world;
    double emptySince = 0;
};

struct Connection {
    int fd = -1;
    std::shared_ptr<Room> room;
    std::string address;
    bool upgraded = false, closing = false;
    int player = -1;
    double openedAt = 0, heardAt = 0;
    double shapeAllowance = 30, shapeAt = 0;
    double speechAllowance = 50, speechAt = 0;
    bool needsEverything = true;
    std::string head;
    ws::Parser parser{kMaxMessage};
    std::vector<uint8_t> unsent;

    void push(const uint8_t* data, size_t size) { unsent.insert(unsent.end(), data, data + size); }
    void push(const Bytes& message) {
        const Bytes f = ws::frame(ws::Op::Binary, message.data(), message.size(), 0);
        push(f.data(), f.size());
    }
};

class Server {
public:
    bool listenOn(int port);
    void run();

private:
    void acceptAll();
    bool readFrom(Connection& c);          // false: drop it
    bool handleHead(Connection& c);
    bool handleMessage(Connection& c, const Bytes& m);
    void relay(Connection& from, VoicePacket voice);
    bool flush(Connection& c);
    void drop(Connection& c);
    bool mayTry(const std::string& address, uint32_t code);
    int players() const;

    int listener_ = -1;
    std::vector<std::unique_ptr<Connection>> connections_;
    std::map<uint32_t, std::shared_ptr<Room>> rooms_;
    std::map<std::string, std::deque<std::pair<double, uint32_t>>> tries_;  // recent codes per address
};

bool Server::listenOn(int port) {
    listener_ = socket(AF_INET, SOCK_STREAM, 0);
    const int on = 1;
    setsockopt(listener_, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(uint16_t(port));
    if (bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 || listen(listener_, 64) != 0) {
        std::perror("listen");
        return false;
    }
    fcntl(listener_, F_SETFL, O_NONBLOCK);
    std::printf("VERN server on port %d, protocol %d\n", port, int(kProtocolVersion));
    return true;
}

void Server::acceptAll() {
    for (;;) {
        const int fd = accept(listener_, nullptr, nullptr);
        if (fd < 0) return;
        if (connections_.size() >= kMaxConnections) { close(fd); continue; }
        fcntl(fd, F_SETFL, O_NONBLOCK);
        const int on = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
        auto c = std::make_unique<Connection>();
        c->fd = fd;
        c->openedAt = c->heardAt = now();
        connections_.push_back(std::move(c));
    }
}

// The HTTP part: either a health check or the switch to WebSocket.
bool Server::handleHead(Connection& c) {
    const size_t end = c.head.find("\r\n\r\n");
    if (end == std::string::npos) return c.head.size() < 8192;
    const std::string head = c.head.substr(0, end + 4), rest = c.head.substr(end + 4);
    c.head.clear();
    const std::string key = ws::header(head, "Sec-WebSocket-Key");
    if (head.rfind("GET /play ", 0) == 0 && !key.empty()) {
        const std::string answer = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
                                   ws::acceptKey(key) + "\r\n\r\n";
        c.push(reinterpret_cast<const uint8_t*>(answer.data()), answer.size());
        c.upgraded = true;
        // Behind Render every connection comes from a proxy, which notes the real address.
        c.address = ws::header(head, "CF-Connecting-IP");
        c.parser.feed(reinterpret_cast<const uint8_t*>(rest.data()), rest.size());
        return true;
    }
    const std::string body = "VERN server is running. Players: " + std::to_string(players()) + "\n";
    const bool headOnly = head.rfind("HEAD ", 0) == 0;
    const std::string answer = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\nContent-Length: " +
                               std::to_string(body.size()) + "\r\n\r\n" + (headOnly ? "" : body);
    c.push(reinterpret_cast<const uint8_t*>(answer.data()), answer.size());
    c.closing = true;
    return true;
}

bool Server::handleMessage(Connection& c, const Bytes& m) {
    if (c.player >= 0) {
        VoicePacket voice;
        if (decode(m, &voice)) {
            relay(c, std::move(voice));
            return true;
        }
        CarShape shape;
        if (decode(m, &shape)) {
            const double t = now();
            c.shapeAllowance = std::min(30.0, c.shapeAllowance + (t - c.shapeAt) * 25.0);
            c.shapeAt = t;
            if (c.shapeAllowance >= 1) { c.shapeAllowance -= 1; c.room->world.receiveShape(c.player, shape, t); }
            return true;
        }
        ClientState state;
        if (!decode(m, &state)) return false;
        c.room->world.receive(c.player, state, now());
        return true;
    }
    Hello hello;
    if (!decode(m, &hello)) {
        // An older or newer headset may greet differently; tell it why it cannot play.
        if (m.empty() || MessageType(m[0]) != MessageType::Hello) return false;
        hello.version = 0;
    }
    if (hello.version != kProtocolVersion) {
        c.push(encode(Reject{RejectReason::Version}));
        c.closing = true;
        return true;
    }
    const auto turnAway = [&](RejectReason why) {
        c.push(encode(Reject{why}));
        c.closing = true;
        return true;
    };
    if (!mayTry(c.address, hello.room)) return turnAway(RejectReason::TooMany);
    std::shared_ptr<Room>& room = rooms_[hello.room];
    if (!room) {
        if (rooms_.size() > kMaxRooms) {  // counts the empty entry just made
            rooms_.erase(hello.room);
            return turnAway(RejectReason::Full);
        }
        room = std::make_shared<Room>();
        room->code = hello.room;
        room->emptySince = now();
    }
    const int id = room->world.join(hello.token, now());
    if (id < 0) return turnAway(RejectReason::Full);
    for (auto& other : connections_)  // the same headset reconnecting
        if (other.get() != &c && other->room == room && other->player == id) { other->player = -1; other->closing = true; }
    c.room = room;
    c.player = id;
    c.push(encode(Welcome{uint8_t(id), uint8_t(room->world.propCount())}));
    // Codes stay out of the log: whoever reads it could otherwise walk in.
    std::printf("Player %d joined a room, %d in it, %zu rooms\n", id + 1, room->world.playerCount(), rooms_.size());
    return true;
}

// Speech goes straight on to everyone else, waiting for nothing.
void Server::relay(Connection& from, VoicePacket voice) {
    const double t = now();
    from.speechAllowance = std::min(50.0, from.speechAllowance + (t - from.speechAt) * 60.0);  // normal speech is 50 a second
    from.speechAt = t;
    if (from.speechAllowance < 1.0) return;
    from.speechAllowance -= 1.0;
    voice.player = uint8_t(from.player);
    const Bytes message = encode(voice);
    for (auto& c : connections_)
        if (c.get() != &from && c->room == from.room && c->player >= 0 && !c->closing && c->unsent.size() < 16384) c->push(message);
}

bool Server::readFrom(Connection& c) {
    uint8_t buffer[8192];
    for (;;) {
        const ssize_t n = recv(c.fd, buffer, sizeof(buffer), 0);
        if (n == 0) return false;
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
            return false;
        }
        c.heardAt = now();
        if (c.upgraded) {
            c.parser.feed(buffer, size_t(n));
        } else {
            c.head.append(reinterpret_cast<char*>(buffer), size_t(n));
            if (!handleHead(c)) return false;
        }
        ws::Op op;
        Bytes message;
        while (!c.closing && c.parser.next(&op, &message)) {
            if (op == ws::Op::Close) return false;
            if (op == ws::Op::Ping) {
                const Bytes pong = ws::frame(ws::Op::Pong, message.data(), message.size(), 0);
                c.push(pong.data(), pong.size());
            }
            if (op == ws::Op::Binary && !handleMessage(c, message)) return false;
        }
        if (c.parser.broken()) return false;
    }
    return true;
}

bool Server::flush(Connection& c) {
    size_t sent = 0;
    while (sent < c.unsent.size()) {
        const ssize_t n = send(c.fd, c.unsent.data() + sent, c.unsent.size() - sent, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
            return false;
        }
        sent += size_t(n);
    }
    c.unsent.erase(c.unsent.begin(), c.unsent.begin() + long(sent));
    return c.unsent.size() <= kMaxUnsent && !(c.closing && c.unsent.empty());
}

void Server::drop(Connection& c) {
    close(c.fd);
    c.fd = -1;
    if (c.player >= 0) {
        c.room->world.leave(c.player, now());
        std::printf("Player %d left, %d still in that room\n", c.player + 1, c.room->world.playerCount());
        c.player = -1;
    }
    c.room.reset();
}

int Server::players() const {
    int n = 0;
    for (const auto& [code, room] : rooms_) n += room->world.playerCount();
    return n;
}

// Returning to a room you already tried is always fine; only new codes count.
bool Server::mayTry(const std::string& address, uint32_t code) {
    const double t = now();
    for (auto it = tries_.begin(); it != tries_.end();) {
        while (!it->second.empty() && t - it->second.front().first > kCodeWindow) it->second.pop_front();
        it = it->second.empty() ? tries_.erase(it) : std::next(it);
    }
    auto& recent = tries_[address];
    for (const auto& [when, tried] : recent) if (tried == code) return true;
    if (recent.size() >= kMaxCodes) return false;
    recent.push_back({t, code});
    return true;
}

void Server::run() {
    double stepped = now(), snapshotAt = now();
    while (!g_stop) {
        std::vector<pollfd> watch{{listener_, POLLIN, 0}};
        for (const auto& c : connections_) watch.push_back({c->fd, short(POLLIN | (c->unsent.empty() ? 0 : POLLOUT)), 0});
        // With nobody playing there is nothing to simulate, so mostly sleep.
        const bool playing = players() > 0;
        const double wait = playing ? std::max(0.0, stepped + double(kStep) - now()) : 1.0;
        poll(watch.data(), nfds_t(watch.size()), int(wait * 1000.0 + 0.999));

        for (size_t i = 0; i < connections_.size(); ++i) {
            Connection& c = *connections_[i];
            bool keep = true;
            if (watch[i + 1].revents & (POLLIN | POLLHUP | POLLERR)) keep = readFrom(c);
            const double quiet = now() - c.heardAt;
            if (c.player < 0 && now() - c.openedAt > kGreetingTime) keep = false;
            if (c.player >= 0 && quiet > kSilence) keep = false;
            if (!keep) drop(c);
        }
        if (watch[0].revents & POLLIN) acceptAll();

        const double t = now();
        if (t - stepped > 0.25) stepped = t - double(kStep);  // after a nap, do not try to catch up
        while (stepped + double(kStep) <= t) {
            stepped += double(kStep);
            for (auto& [code, room] : rooms_)
                if (room->world.playerCount() > 0) room->world.step(kStep, stepped);
        }
        const bool snapshot = t >= snapshotAt;
        if (snapshot) snapshotAt = std::max(snapshotAt + double(kSendInterval), t);
        for (auto& c : connections_) {
            if (c->fd < 0) continue;
            // If the last ones are still queued, this player's network is slow: skip, do not pile up.
            if (snapshot && c->player >= 0) {
                if (c->unsent.size() < 16384) for (const CarShape& bent : c->room->world.shapesFor(c->player)) c->push(encode(bent));
                if (c->unsent.size() < 8192) c->push(encode(c->room->world.snapshotFor(c->player, stepped, c->needsEverything)));
                // Changes may have gone by while skipping, so the next one starts afresh.
                c->needsEverything = c->unsent.size() >= 8192;
            }
            if (!flush(*c)) drop(*c);
        }
        std::erase_if(connections_, [](const auto& c) { return c->fd < 0; });
        for (auto& [code, room] : rooms_) if (room->world.playerCount() > 0) room->emptySince = t;
        std::erase_if(rooms_, [&](const auto& r) { return t - r.second->emptySince > kRoomLinger; });
        std::fflush(stdout);
    }
    for (auto& c : connections_) drop(*c);
    close(listener_);
    std::printf("Stopped\n");
}

}  // namespace

int main() {
    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGTERM, [](int) { g_stop = 1; });
    std::signal(SIGINT, [](int) { g_stop = 1; });
    const char* port = std::getenv("PORT");
    Server server;
    if (!server.listenOn(port ? std::atoi(port) : 10000)) return 1;
    server.run();
}
