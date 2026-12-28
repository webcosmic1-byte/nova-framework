#pragma once

#include <cstddef>
#include <initializer_list>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::SmallVector<T, N> — vector jisme chhote size ke liye
//  storage andar hi hoti hai (heap allocation nahi)
//
//  Usage:
//      nova::SmallVector<int, 8> v;     // 8 tak ints ke liye heap nahi
//      v.push_back(1);
//      v.push_back(2);
//      v.size();        // 2
//      v[0];            // 1
//      v.begin(); v.end();
//      v.pop_back(); v.clear(); v.empty();
//
//  N se zyada elements hone par std::vector (heap) use hota hai.
// ============================================================
template <typename T, std::size_t N>
class SmallVector {
public:
    SmallVector() = default;
    SmallVector(std::initializer_list<T> init) { for (const auto& value : init) push_back(value); }

    void push_back(const T& value)
    {
        if (!heap_ && size_ < N) {
            inline_[size_++] = value;
            return;
        }
        toHeap();
        heap_->push_back(value);
        ++size_;
    }

    void push_back(T&& value)
    {
        if (!heap_ && size_ < N) {
            inline_[size_++] = std::move(value);
            return;
        }
        toHeap();
        heap_->push_back(std::move(value));
        ++size_;
    }

    void pop_back()
    {
        if (size_ == 0) return;
        if (heap_) {
            heap_->pop_back();
            --size_;
            return;
        }
        --size_;
    }

    void clear()
    {
        if (heap_) heap_->clear();
        size_ = 0;
    }

    std::size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    std::size_t capacity() const { return heap_ ? heap_->capacity() : N; }

    T& operator[](std::size_t index) { return heap_ ? (*heap_)[index] : inline_[index]; }
    const T& operator[](std::size_t index) const { return heap_ ? (*heap_)[index] : inline_[index]; }

    T& front() { return (*this)[0]; }
    const T& front() const { return (*this)[0]; }
    T& back() { return (*this)[size_ - 1]; }
    const T& back() const { return (*this)[size_ - 1]; }

    T* data() { return heap_ ? heap_->data() : inline_; }
    const T* data() const { return heap_ ? heap_->data() : inline_; }

    T* begin() { return data(); }
    T* end() { return data() + size_; }
    const T* begin() const { return data(); }
    const T* end() const { return data() + size_; }

    bool onHeap() const { return heap_ != nullptr; }

private:
    T inline_[N > 0 ? N : 1]{};
    std::size_t size_ = 0;
    std::vector<T>* heap_ = nullptr;

    void toHeap()
    {
        if (heap_ != nullptr) return;
        heap_ = new std::vector<T>();
        heap_->reserve(N * 2);
        for (std::size_t i = 0; i < size_; ++i) heap_->push_back(std::move(inline_[i]));
    }

public:
    ~SmallVector() { delete heap_; }

    SmallVector(const SmallVector& other) : size_(other.size_)
    {
        if (other.heap_) {
            heap_ = new std::vector<T>(*other.heap_);
        } else {
            for (std::size_t i = 0; i < size_; ++i) inline_[i] = other.inline_[i];
        }
    }

    SmallVector& operator=(const SmallVector& other)
    {
        if (this == &other) return *this;
        delete heap_;
        heap_ = nullptr;
        size_ = other.size_;
        if (other.heap_) {
            heap_ = new std::vector<T>(*other.heap_);
        } else {
            for (std::size_t i = 0; i < size_; ++i) inline_[i] = other.inline_[i];
        }
        return *this;
    }
};

} // namespace nova
