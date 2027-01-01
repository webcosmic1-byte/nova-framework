#pragma once

#include <cstddef>
#include <deque>
#include <stdexcept>
#include <utility>

namespace nova {

// ============================================================
//  nova::MinMaxQueue<T> — sliding window ka min aur max dono O(1) me
//
//      nova::MinMaxQueue<int> w;
//      for (int x : {4, 2, 7}) {
//          w.push(x);
//          if (w.size() > 2) w.pop();     // window size 2
//          w.min(); w.max();
//      }
//
//  Do monotonic deque: ek badhte hue (min), ek ghatte hue (max).
//  push/pop amortized O(1), min/max O(1). Khaali par min()/max() throw.
// ============================================================
template <typename T>
class MinMaxQueue {
public:
    void push(const T& value)
    {
        const std::size_t index = nextIndex_++;

        // min deque: bade elements peeche se hatao
        while (!minDeque_.empty() && !(minDeque_.back().second < value)) minDeque_.pop_back();
        minDeque_.push_back(std::make_pair(index, value));

        // max deque: chhote elements peeche se hatao
        while (!maxDeque_.empty() && !(maxDeque_.back().second > value)) maxDeque_.pop_back();
        maxDeque_.push_back(std::make_pair(index, value));

        ++size_;
    }

    // sabse purana element nikaalo
    void pop()
    {
        if (size_ == 0) throw std::out_of_range("MinMaxQueue::pop: queue khaali hai");
        const std::size_t index = frontIndex_++;
        if (!minDeque_.empty() && minDeque_.front().first == index) minDeque_.pop_front();
        if (!maxDeque_.empty() && maxDeque_.front().first == index) maxDeque_.pop_front();
        --size_;
    }

    const T& min() const
    {
        if (size_ == 0) throw std::out_of_range("MinMaxQueue::min: queue khaali hai");
        return minDeque_.front().second;
    }

    const T& max() const
    {
        if (size_ == 0) throw std::out_of_range("MinMaxQueue::max: queue khaali hai");
        return maxDeque_.front().second;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

    void clear()
    {
        minDeque_.clear();
        maxDeque_.clear();
        size_ = 0;
        frontIndex_ = 0;
        nextIndex_ = 0;
    }

private:
    std::deque<std::pair<std::size_t, T>> minDeque_;
    std::deque<std::pair<std::size_t, T>> maxDeque_;
    std::size_t frontIndex_ = 0;
    std::size_t nextIndex_ = 0;
    std::size_t size_ = 0;
};

} // namespace nova
