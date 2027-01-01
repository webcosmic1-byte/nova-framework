#pragma once

#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::Deque<T> — dono taraf se push/pop (ring buffer)
//
//      nova::Deque<int> d;
//      d.push_back(2); d.push_front(1);
//      d.front();   // 1
//      d.pop_back(); // 2 hata
//
//  Andar ek circular buffer (std::vector) hai — push_front/push_back
//  amortized O(1), beech me random access bhi O(1).
//  Khaali deque par front()/back()/pop_* std::out_of_range throw karte hain.
// ============================================================
template <typename T>
class Deque {
public:
    explicit Deque(std::size_t initialCapacity = 8)
    {
        std::size_t cap = initialCapacity < 4 ? 4 : initialCapacity;
        data_.resize(cap);
    }

    void push_back(const T& value)
    {
        growIfNeeded();
        data_[(head_ + size_) % data_.size()] = value;
        ++size_;
    }

    void push_front(const T& value)
    {
        growIfNeeded();
        head_ = (head_ + data_.size() - 1) % data_.size();
        data_[head_] = value;
        ++size_;
    }

    void pop_back()
    {
        if (size_ == 0) throw std::out_of_range("Deque::pop_back: deque khaali hai");
        data_[(head_ + size_ - 1) % data_.size()] = T();
        --size_;
    }

    void pop_front()
    {
        if (size_ == 0) throw std::out_of_range("Deque::pop_front: deque khaali hai");
        data_[head_] = T();
        head_ = (head_ + 1) % data_.size();
        --size_;
    }

    T& front()
    {
        if (size_ == 0) throw std::out_of_range("Deque::front: deque khaali hai");
        return data_[head_];
    }

    const T& front() const
    {
        if (size_ == 0) throw std::out_of_range("Deque::front: deque khaali hai");
        return data_[head_];
    }

    T& back()
    {
        if (size_ == 0) throw std::out_of_range("Deque::back: deque khaali hai");
        return data_[(head_ + size_ - 1) % data_.size()];
    }

    const T& back() const
    {
        if (size_ == 0) throw std::out_of_range("Deque::back: deque khaali hai");
        return data_[(head_ + size_ - 1) % data_.size()];
    }

    // 0 = sabse aage wala
    T& at(std::size_t index)
    {
        if (index >= size_) throw std::out_of_range("Deque::at: index range me nahi hai");
        return data_[(head_ + index) % data_.size()];
    }

    const T& at(std::size_t index) const
    {
        if (index >= size_) throw std::out_of_range("Deque::at: index range me nahi hai");
        return data_[(head_ + index) % data_.size()];
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    std::size_t capacity() const { return data_.size(); }

    void clear()
    {
        for (std::size_t i = 0; i < size_; ++i) data_[(head_ + i) % data_.size()] = T();
        head_ = 0;
        size_ = 0;
    }

private:
    void growIfNeeded()
    {
        if (size_ < data_.size()) return;
        // capacity double, purane elements order me copy
        std::vector<T> fresh(data_.size() * 2);
        for (std::size_t i = 0; i < size_; ++i) {
            fresh[i] = data_[(head_ + i) % data_.size()];
        }
        data_.swap(fresh);
        head_ = 0;
    }

    std::vector<T> data_;
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};

} // namespace nova
