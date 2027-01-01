// Keeps a connection to the game server alive in the background. The game
// thread only ever swaps messages with it and never waits for the network.
#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "protocol.h"
#include "stream.h"

namespace vern {

enum class LinkStatus { Off, Connecting, Waking, Online, UpdateNeeded, Full, TooMany };

// What the game needs from a connection. Tests provide a pretend one.
class Link {
public:
    virtual ~Link() = default;
    virtual LinkStatus status() const = 0;
    virtual bool receive(Bytes* message) = 0;  // a Welcome always comes first after (re)connecting
    virtual void send(Bytes message) = 0;
    virtual uint32_t room() const { return 0; }
    virtual void setRoom(uint32_t) {}            // leaves the current room and joins another
};

class NetClient final : public Link {
public:
    using MakeStream = std::function<std::unique_ptr<Stream>()>;
    NetClient(MakeStream makeStream, std::string host, int port, uint32_t room);
    ~NetClient() override;

    // Off while the headset is not being worn, so the server can sleep.
    void setActive(bool active);

    LinkStatus status() const override { return status_; }
    bool receive(Bytes* message) override;
    void send(Bytes message) override;
    uint32_t room() const override { return room_; }
    void setRoom(uint32_t code) override;

private:
    void run();
    bool session(Stream& stream);  // returns true if it got as far as playing
    void writeLoop(Stream* stream);
    void setStatus(LinkStatus s);

    MakeStream makeStream_;
    std::string host_;
    int port_;
    uint64_t token_;
    std::atomic<uint32_t> room_;
    std::atomic<LinkStatus> status_{LinkStatus::Off};

    std::mutex mutex_;
    std::condition_variable wake_;
    bool active_ = false, quit_ = false, writing_ = false, moved_ = false;
    std::deque<Bytes> incoming_, outgoing_;
    Stream* stream_ = nullptr;
    std::thread thread_;
};

}  // namespace vern
