#pragma once
#include <atomic>
#include <cstddef>
#include <cstring>
#include <vector>

namespace fmradio
{
// Single-producer, single-consumer float ring (interleaved stereo).
class RingBuffer
{
public:
    void setSize (size_t capacity)
    {
        size_t n = 1;
        while (n < capacity) n <<= 1;
        buffer.assign (n, 0.0f);
        mask = n - 1;
        write.store (0);
        read.store (0);
    }

    size_t capacity() const { return mask + 1; }

    size_t writable() const
    {
        auto w = write.load (std::memory_order_relaxed);
        auto r = read.load (std::memory_order_acquire);
        return capacity() - 1 - ((w - r) & mask);
    }

    size_t readable() const
    {
        auto w = write.load (std::memory_order_acquire);
        auto r = read.load (std::memory_order_relaxed);
        return (w - r) & mask;
    }

    void push (const float* src, size_t n)
    {
        auto w = write.load (std::memory_order_relaxed);
        for (size_t i = 0; i < n; ++i)
            buffer[(w + i) & mask] = src[i];
        write.store ((w + n) & mask, std::memory_order_release);
    }

    size_t pop (float* dst, size_t n)
    {
        auto r = read.load (std::memory_order_relaxed);
        size_t avail = readable();
        if (n > avail) n = avail;
        for (size_t i = 0; i < n; ++i)
            dst[i] = buffer[(r + i) & mask];
        read.store ((r + n) & mask, std::memory_order_release);
        return n;
    }

    void clear()
    {
        write.store (0);
        read.store (0);
    }

private:
    std::vector<float> buffer;
    size_t mask = 0;
    std::atomic<size_t> write { 0 }, read { 0 };
};
} // namespace fmradio
