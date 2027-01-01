#include "net_client.h"

#include <chrono>
#include <random>

#include "../core/log.h"
#include "websocket.h"

namespace vern {
namespace {

constexpr size_t kMaxMessage = 64 * 1024;
constexpr size_t kMaxWaiting = 300;  // a few seconds of traffic

uint64_t randomNumber() {
    std::random_device device;
    return uint64_t(device()) << 32 | device();
}

}  // namespace

NetClient::NetClient(MakeStream makeStream, std::string host, int port, uint32_t room)
    : makeStream_(std::move(makeStream)), host_(std::move(host)), port_(port), token_(randomNumber() | 1), room_(room) {
    thread_ = std::thread([this] { run(); });
}

NetClient::~NetClient() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
        if (stream_) stream_->close();
    }
    wake_.notify_all();
    thread_.join();
}

void NetClient::setActive(bool active) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_ == active) return;
    active_ = active;
    if (!active && stream_) stream_->close();
    wake_.notify_all();
}

void NetClient::setRoom(uint32_t code) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (room_ == code && status_ == LinkStatus::Online) return;
    room_ = code;
    moved_ = true;  // skips the usual pause before reconnecting
    if (stream_) stream_->close();
    wake_.notify_all();
}

bool NetClient::receive(Bytes* message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (incoming_.empty()) return false;
    *message = std::move(incoming_.front());
    incoming_.pop_front();
    return true;
}

void NetClient::send(Bytes message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!writing_) return;
    if (outgoing_.size() >= kMaxWaiting) {  // the network is stuck: start over
        if (stream_) stream_->close();
        return;
    }
    outgoing_.push_back(std::move(message));
    wake_.notify_all();
}

void NetClient::setStatus(LinkStatus s) { status_ = s; }

void NetClient::run() {
    int failures = 0;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (!active_) setStatus(LinkStatus::Off);
            wake_.wait(lock, [&] { return quit_ || active_; });
            if (quit_) return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (moved_) { failures = 0; setStatus(LinkStatus::Connecting); }
            moved_ = false;
        }
        if (status_ != LinkStatus::UpdateNeeded && status_ != LinkStatus::Full && status_ != LinkStatus::TooMany)
            setStatus(failures == 0 ? LinkStatus::Connecting : LinkStatus::Waking);

        std::unique_ptr<Stream> stream = makeStream_();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (quit_ || !active_ || moved_) continue;
            stream_ = stream.get();
        }
        const bool played = session(*stream);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stream_ = nullptr;
            incoming_.clear();
        }
        stream->close();
        failures = played ? 0 : failures + 1;
        if (played) setStatus(LinkStatus::Connecting);

        // Wait a little longer after each failure, but never more than eight seconds.
        const int seconds = status_ == LinkStatus::UpdateNeeded || status_ == LinkStatus::TooMany ? 30 : std::min(1 + failures * 2, 8);
        std::unique_lock<std::mutex> lock(mutex_);
        const bool before = active_;
        wake_.wait_for(lock, std::chrono::seconds(seconds), [&] { return quit_ || moved_ || active_ != before; });
    }
}

bool NetClient::session(Stream& stream) {
    if (!stream.open(host_, port_)) return false;

    // Ask the web server to switch to WebSocket.
    uint8_t nonce[16];
    for (int i = 0; i < 2; ++i) {
        const uint64_t r = randomNumber();
        for (int b = 0; b < 8; ++b) nonce[i * 8 + b] = uint8_t(r >> (8 * b));
    }
    const std::string key = ws::base64(nonce, sizeof(nonce));
    const std::string request = "GET /play HTTP/1.1\r\nHost: " + host_ +
                                "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: " + key +
                                "\r\nSec-WebSocket-Version: 13\r\nUser-Agent: VERN\r\n\r\n";
    if (!stream.write(reinterpret_cast<const uint8_t*>(request.data()), request.size())) return false;
    std::string head;
    uint8_t buffer[8192];
    size_t end;
    while ((end = head.find("\r\n\r\n")) == std::string::npos) {
        const int n = stream.read(buffer, sizeof(buffer));
        if (n <= 0 || head.size() > 16384) return false;
        head.append(reinterpret_cast<char*>(buffer), size_t(n));
    }
    if (head.compare(0, 12, "HTTP/1.1 101") != 0 || ws::header(head.substr(0, end + 4), "Sec-WebSocket-Accept") != ws::acceptKey(key)) {
        VLOGI("Server not ready: %s", head.substr(0, head.find("\r\n")).c_str());
        return false;
    }
    ws::Parser parser(kMaxMessage);
    parser.feed(reinterpret_cast<const uint8_t*>(head.data()) + end + 4, head.size() - end - 4);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        outgoing_.clear();
        outgoing_.push_back(encode(Hello{kProtocolVersion, token_, room_}));
        writing_ = true;
    }
    std::thread writer([&] { writeLoop(&stream); });

    bool played = false, open = true;
    while (open) {
        ws::Op op;
        Bytes message;
        while (open && parser.next(&op, &message)) {
            if (op == ws::Op::Close) { open = false; break; }
            if (op != ws::Op::Binary || message.empty()) continue;  // the server judges us by our messages, not pongs
            Reject reject;
            if (decode(message, &reject)) {
                setStatus(reject.reason == RejectReason::Version   ? LinkStatus::UpdateNeeded
                          : reject.reason == RejectReason::TooMany ? LinkStatus::TooMany
                                                                   : LinkStatus::Full);
                VLOGW("Turned away by the server: %d", int(reject.reason));
                open = false;
                break;
            }
            const bool welcome = MessageType(message[0]) == MessageType::Welcome;
            std::lock_guard<std::mutex> lock(mutex_);
            if (welcome) {
                incoming_.clear();
                played = true;
                setStatus(LinkStatus::Online);
                VLOGI("Online");
            }
            // If the game is not keeping up, only the newest snapshots matter.
            if (incoming_.size() >= kMaxWaiting) incoming_.erase(incoming_.begin() + 1);
            incoming_.push_back(std::move(message));
        }
        if (!open || parser.broken()) break;
        const int n = stream.read(buffer, sizeof(buffer));
        if (n <= 0) break;
        parser.feed(buffer, size_t(n));
    }
    stream.close();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        writing_ = false;
    }
    wake_.notify_all();
    writer.join();
    if (played) VLOGI("Connection ended");
    return played;
}

void NetClient::writeLoop(Stream* stream) {
    uint32_t mask = uint32_t(randomNumber()) | 1;
    for (;;) {
        Bytes message;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [&] { return !writing_ || !outgoing_.empty(); });
            if (!writing_) return;
            message = std::move(outgoing_.front());
            outgoing_.pop_front();
        }
        mask = mask * 1664525u + 1013904223u;
        const Bytes f = ws::frame(ws::Op::Binary, message.data(), message.size(), mask | 1);
        if (!stream->write(f.data(), f.size())) {
            stream->close();
            return;
        }
    }
}

}  // namespace vern
