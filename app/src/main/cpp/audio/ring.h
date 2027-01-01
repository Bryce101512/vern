// Passes data from exactly one thread to exactly one other without locks. The
// audio thread must never wait, so this is the only way in or out of it.
#pragma once

#include <atomic>
#include <cstddef>
#include <vector>

namespace vern {

template <typename T>
class Ring {
public:
    explicit Ring(size_t powerOfTwo) : data_(powerOfTwo), mask_(powerOfTwo - 1) {}
    size_t size() const { return write_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire); }
    // Writes as many as fit and returns how many that was.
    size_t push(const T* items, size_t count) {
        const size_t w = write_.load(std::memory_order_relaxed);
        const size_t room = data_.size() - (w - read_.load(std::memory_order_acquire));
        if (count > room) count = room;
        for (size_t i = 0; i < count; ++i) data_[(w + i) & mask_] = items[i];
        write_.store(w + count, std::memory_order_release);
        return count;
    }
    bool push(const T& item) { return push(&item, 1) == 1; }
    size_t pop(T* items, size_t count) {
        const size_t r = read_.load(std::memory_order_relaxed);
        const size_t have = write_.load(std::memory_order_acquire) - r;
        if (count > have) count = have;
        for (size_t i = 0; i < count; ++i) items[i] = data_[(r + i) & mask_];
        read_.store(r + count, std::memory_order_release);
        return count;
    }
    size_t skip(size_t count) {
        const size_t r = read_.load(std::memory_order_relaxed);
        const size_t have = write_.load(std::memory_order_acquire) - r;
        if (count > have) count = have;
        read_.store(r + count, std::memory_order_release);
        return count;
    }

private:
    std::vector<T> data_;
    size_t mask_;
    std::atomic<size_t> write_{0}, read_{0};
};

}  // namespace vern
