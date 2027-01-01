#pragma once

#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::PriorityQueue<T, Compare> — binary heap
//
//      nova::PriorityQueue<int> maxQ;                       // sabse bada top
//      nova::PriorityQueue<int, std::greater<int>> minQ;    // sabse chhota top
//      maxQ.push(3); maxQ.push(9);
//      maxQ.top();   // 9
//      maxQ.pop();   // 9 (top hata ke deta hai)
//
//  Compare std::less -> max-heap, std::greater -> min-heap.
//  push/pop O(log n), top O(1). Khaali par top()/pop() std::out_of_range throw.
// ============================================================
template <typename T, typename Compare = std::less<T>>
class PriorityQueue {
public:
    explicit PriorityQueue(Compare compare = Compare()) : compare_(compare) {}

    void push(const T& value)
    {
        data_.push_back(value);
        siftUp(data_.size() - 1);
    }

    void push(T&& value)
    {
        data_.push_back(std::move(value));
        siftUp(data_.size() - 1);
    }

    // top hata ke wapas deta hai
    T pop()
    {
        if (data_.empty()) throw std::out_of_range("PriorityQueue::pop: queue khaali hai");
        T topValue = data_[0];
        data_[0] = data_.back();
        data_.pop_back();
        if (!data_.empty()) siftDown(0);
        return topValue;
    }

    const T& top() const
    {
        if (data_.empty()) throw std::out_of_range("PriorityQueue::top: queue khaali hai");
        return data_[0];
    }

    bool empty() const { return data_.empty(); }
    std::size_t size() const { return data_.size(); }

    void clear() { data_.clear(); }

    // andar ka heap (debug/test ke liye)
    const std::vector<T>& raw() const { return data_; }

private:
    void siftUp(std::size_t index)
    {
        while (index > 0) {
            const std::size_t parent = (index - 1) / 2;
            // parent ka priority kam hai to swap
            if (!compare_(data_[parent], data_[index])) break;
            std::swap(data_[parent], data_[index]);
            index = parent;
        }
    }

    void siftDown(std::size_t index)
    {
        const std::size_t n = data_.size();
        while (true) {
            const std::size_t left = index * 2 + 1;
            const std::size_t right = left + 1;
            std::size_t best = index;
            if (left < n && compare_(data_[best], data_[left])) best = left;
            if (right < n && compare_(data_[best], data_[right])) best = right;
            if (best == index) break;
            std::swap(data_[best], data_[index]);
            index = best;
        }
    }

    Compare compare_;
    std::vector<T> data_;
};

// ready-made helpers
template <typename T>
PriorityQueue<T, std::greater<T>> minQueue()
{
    return PriorityQueue<T, std::greater<T>>();
}

template <typename T>
PriorityQueue<T, std::less<T>> maxQueue()
{
    return PriorityQueue<T, std::less<T>>();
}

} // namespace nova
