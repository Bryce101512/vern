#include "websocket.h"

#include <cctype>

namespace vern::ws {
namespace {

// SHA-1. Obsolete for security, but it is what the WebSocket handshake specifies.
void sha1(const std::string& text, uint8_t out[20]) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::vector<uint8_t> m(text.begin(), text.end());
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    const uint64_t bits = uint64_t(text.size()) * 8;
    for (int i = 7; i >= 0; --i) m.push_back(uint8_t(bits >> (8 * i)));
    const auto rotl = [](uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[80];
        for (size_t i = 0; i < 16; ++i)
            w[i] = uint32_t(m[at + i * 4]) << 24 | uint32_t(m[at + i * 4 + 1]) << 16 | uint32_t(m[at + i * 4 + 2]) << 8 | m[at + i * 4 + 3];
        for (int i = 16; i < 80; ++i) w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            const uint32_t t = rotl(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rotl(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 20; ++i) out[i] = uint8_t(h[i / 4] >> (24 - 8 * (i % 4)));
}

}  // namespace

std::string base64(const uint8_t* data, size_t size) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t v = uint32_t(data[i]) << 16 | (i + 1 < size ? data[i + 1] : 0) << 8 | (i + 2 < size ? data[i + 2] : 0);
        out += table[v >> 18];
        out += table[v >> 12 & 63];
        out += i + 1 < size ? table[v >> 6 & 63] : '=';
        out += i + 2 < size ? table[v & 63] : '=';
    }
    return out;
}

std::string acceptKey(const std::string& clientKey) {
    uint8_t digest[20];
    sha1(clientKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", digest);
    return base64(digest, 20);
}

std::string header(const std::string& head, const std::string& name) {
    size_t line = head.find("\r\n");
    while (line != std::string::npos) {
        line += 2;
        const size_t end = head.find("\r\n", line), colon = head.find(':', line);
        if (end == std::string::npos || end == line) return "";
        if (colon != std::string::npos && colon < end && colon - line == name.size()) {
            bool same = true;
            for (size_t i = 0; i < name.size() && same; ++i)
                same = std::tolower(uint8_t(head[line + i])) == std::tolower(uint8_t(name[i]));
            if (same) {
                size_t from = colon + 1, to = end;
                while (from < to && head[from] == ' ') ++from;
                while (to > from && head[to - 1] == ' ') --to;
                return head.substr(from, to - from);
            }
        }
        line = end;
    }
    return "";
}

std::vector<uint8_t> frame(Op op, const uint8_t* data, size_t size, uint32_t mask) {
    std::vector<uint8_t> f;
    f.reserve(size + 14);
    f.push_back(uint8_t(0x80 | uint8_t(op)));
    const uint8_t masked = mask ? 0x80 : 0;
    if (size < 126) {
        f.push_back(uint8_t(masked | size));
    } else if (size < 65536) {
        f.push_back(masked | 126);
        f.push_back(uint8_t(size >> 8));
        f.push_back(uint8_t(size));
    } else {
        f.push_back(masked | 127);
        for (int i = 7; i >= 0; --i) f.push_back(uint8_t(uint64_t(size) >> (8 * i)));
    }
    uint8_t key[4] = {};
    if (mask) for (int i = 0; i < 4; ++i) f.push_back(key[i] = uint8_t(mask >> (8 * i)));
    for (size_t i = 0; i < size; ++i) f.push_back(data[i] ^ key[i % 4]);
    return f;
}

bool Parser::next(Op* op, std::vector<uint8_t>* message) {
    while (!broken_) {
        if (buffer_.size() < 2) return false;
        const bool fin = buffer_[0] & 0x80, masked = buffer_[1] & 0x80;
        const Op code = Op(buffer_[0] & 0x0f);
        uint64_t size = buffer_[1] & 0x7f;
        size_t at = 2;
        const int extra = size == 126 ? 2 : size == 127 ? 8 : 0;
        if (buffer_.size() < at + size_t(extra)) return false;
        if (extra) {
            size = 0;
            for (int i = 0; i < extra; ++i) size = size << 8 | buffer_[at + size_t(i)];
            at += size_t(extra);
        }
        if (size > max_ || partial_.size() + size > max_ || (buffer_[0] & 0x70)) { broken_ = true; return false; }
        uint8_t key[4] = {};
        if (masked) {
            if (buffer_.size() < at + 4) return false;
            for (size_t i = 0; i < 4; ++i) key[i] = buffer_[at + i];
            at += 4;
        }
        if (buffer_.size() < at + size) return false;
        std::vector<uint8_t> body(buffer_.begin() + long(at), buffer_.begin() + long(at + size));
        buffer_.erase(buffer_.begin(), buffer_.begin() + long(at + size));
        for (size_t i = 0; i < body.size(); ++i) body[i] ^= key[i % 4];

        if (uint8_t(code) >= 8) {  // control frames may sit between fragments
            if (!fin || size > 125) { broken_ = true; return false; }
            *op = code;
            *message = std::move(body);
            return true;
        }
        if (code != Op::Continue) { partialOp_ = code; partial_.clear(); }
        partial_.insert(partial_.end(), body.begin(), body.end());
        if (!fin) continue;
        *op = partialOp_;
        *message = std::move(partial_);
        partial_.clear();
        return true;
    }
    return false;
}

}  // namespace vern::ws
