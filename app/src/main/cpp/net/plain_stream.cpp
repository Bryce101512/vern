#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>

#include "stream.h"

namespace vern {
namespace {

class PlainStream final : public Stream {
public:
    ~PlainStream() override {
        close();
        if (fd_ >= 0) ::close(fd_);
    }
    bool open(const std::string& host, int port) override {
        addrinfo hints{}, *found = nullptr;
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0) return false;
        for (addrinfo* a = found; a && fd_ < 0; a = a->ai_next) {
            const int fd = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
            if (fd < 0) continue;
            if (::connect(fd, a->ai_addr, a->ai_addrlen) == 0) fd_ = fd;
            else ::close(fd);
        }
        freeaddrinfo(found);
        if (fd_ < 0) return false;
        const int on = 1;
        setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
        const timeval patience{20, 0};
        setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
        return !closed_;
    }
    int read(uint8_t* data, int size) override {
        const ssize_t n = ::recv(fd_, data, size_t(size), 0);
        return n > 0 ? int(n) : 0;
    }
    bool write(const uint8_t* data, size_t size) override {
        while (size > 0) {
            const ssize_t n = ::send(fd_, data, size, MSG_NOSIGNAL);
            if (n <= 0) return false;
            data += n;
            size -= size_t(n);
        }
        return true;
    }
    void close() override {
        closed_ = true;
        if (fd_ >= 0) ::shutdown(fd_, SHUT_RDWR);
    }

private:
    std::atomic<int> fd_{-1};
    std::atomic<bool> closed_{false};
};

}  // namespace

std::unique_ptr<Stream> makePlainStream() { return std::make_unique<PlainStream>(); }

}  // namespace vern
