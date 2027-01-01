// The small part of WebSocket (RFC 6455) that VERN needs. Used by both ends.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vern::ws {

enum class Op : uint8_t { Continue = 0, Text = 1, Binary = 2, Close = 8, Ping = 9, Pong = 10 };

std::string base64(const uint8_t* data, size_t size);
// What a server must answer for a given Sec-WebSocket-Key.
std::string acceptKey(const std::string& clientKey);

// Value of a header in a raw HTTP head, or "" if absent. Names ignore case.
std::string header(const std::string& head, const std::string& name);

// One unfragmented frame. Clients must mask (pass any random number), servers must not (pass 0).
std::vector<uint8_t> frame(Op op, const uint8_t* data, size_t size, uint32_t mask);

// Collects raw bytes and hands back whole messages.
class Parser {
public:
    explicit Parser(size_t maxMessage) : max_(maxMessage) {}
    void feed(const uint8_t* data, size_t size) { buffer_.insert(buffer_.end(), data, data + size); }
    // True if a message was produced. Check broken() afterwards.
    bool next(Op* op, std::vector<uint8_t>* message);
    bool broken() const { return broken_; }

private:
    size_t max_;
    std::vector<uint8_t> buffer_, partial_;
    Op partialOp_ = Op::Continue;
    bool broken_ = false;
};

}  // namespace vern::ws
