#pragma once

#include <cstddef>
#include <stdexcept>
#include <vector>

namespace nova {

// ============================================================
//  nova::RingBuffer<T> — fixed-size circular buffer
//
//  Usage:
//      nova::RingBuffer<int> ring(4);      // 4 elements ki capacity
//      ring.push(1); ring.push(2);
//      ring.size();        // 2
//      ring.front();       // 1
//      ring.back();        // 2
//      ring.pop();         // 1 hata diya
//      ring.push(3); ...
//      // bhar jaye to purana item khud nikal jata hai (overwrite)
//
//      ring[0];            // front se index
//      ring.toVector();    // saare elements ek vector me (purane se naye)
// ============================================================
template <typename T>
class RingBuffer {
public:
    explicit RingBuffer(std::size_t capacity = 0) : capacity_(capacity) {}

    void push(const T& value)
    {
        if (capacity_ == 0) return;
        if (buffer_.size() < capacity_) {
            // pehli baar bhar rahe hain (head_ 0 hi hai)
            buffer_.push_back(value);
            ++size_;
            return;
        }
        if (size_ == capacity_) {
            buffer_[head_] = value;          // purana overwrite
            head_ = (head_ + 1) % capacity_;
            return;
        }
        // pop ke baad wapas push: agla free slot (head_ + size_) % capacity_
        buffer_[(head_ + size_) % capacity_] = value;
        ++size_;
    }

    T pop()
    {
        if (size_ == 0) throw std::out_of_range("RingBuffer::pop: buffer khaali hai");
        T value = buffer_[head_];
        head_ = (head_ + 1) % capacity_;
        --size_;
        return value;
    }

    T& front() { return (*this)[0]; }
    const T& front() const { return (*this)[0]; }
    T& back()
    {
        if (size_ == 0) throw std::out_of_range("RingBuffer::back: buffer khaali hai");
        return (*this)[size_ - 1];
    }
    const T& back() const
    {
        if (size_ == 0) throw std::out_of_range("RingBuffer::back: buffer khaali hai");
        return (*this)[size_ - 1];
    }

    // capacity_ == 0 par % capacity_ = division by zero (SIGFPE), aur
    // size_ se bahar index par bhi kuch bhi mil jata tha.
    T& operator[](std::size_t index)
    {
        if (capacity_ == 0 || index >= size_) {
            throw std::out_of_range("RingBuffer::operator[]: index out of range");
        }
        return buffer_[(head_ + index) % capacity_];
    }
    const T& operator[](std::size_t index) const
    {
        if (capacity_ == 0 || index >= size_) {
            throw std::out_of_range("RingBuffer::operator[]: index out of range");
        }
        return buffer_[(head_ + index) % capacity_];
    }

    std::size_t size() const { return size_; }
    std::size_t capacity() const { return capacity_; }
    bool empty() const { return size_ == 0; }
    bool full() const { return size_ == capacity_; }

    void clear()
    {
        buffer_.clear();
        head_ = 0;
        size_ = 0;
    }

    std::vector<T> toVector() const
    {
        std::vector<T> out;
        out.reserve(size_);
        for (std::size_t i = 0; i < size_; ++i) out.push_back((*this)[i]);
        return out;
    }

private:
    std::vector<T> buffer_;
    std::size_t capacity_ = 0;
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};

} // namespace nova
