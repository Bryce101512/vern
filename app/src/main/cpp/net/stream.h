// A two-way connection to a server. One thread may read while another writes;
// close() may be called from anywhere and makes both return.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace vern {

class Stream {
public:
    virtual ~Stream() = default;
    virtual bool open(const std::string& host, int port) = 0;
    virtual int read(uint8_t* data, int size) = 0;  // bytes read, or 0 when closed, failed or silent too long
    virtual bool write(const uint8_t* data, size_t size) = 0;
    virtual void close() = 0;
};

// Unencrypted. For tests and servers on your own network.
std::unique_ptr<Stream> makePlainStream();

}  // namespace vern
