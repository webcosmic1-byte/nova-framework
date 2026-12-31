#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iosfwd>
#include <string>
#include <vector>

#include <nova/Ai/AiError.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  nova::Ai::Tensor — n-dimensional array (double storage)
//
//  Contiguous storage + shape + stride. Koi BLAS nahi, koi GPU nahi —
//  sirf stdlib, taaki ye offline aur har platform par chale.
//
//  Usage:
//      nova::Ai::Tensor t({2, 3}, 0.0);     // 2x3 zeros
//      t(0, 1) = 5.0;                       // element access
//      t.at({1, 2}) = 7.0;                  // wahi cheez, index list se
//      auto r = t.reshape({3, 2});
//      auto c = t.transpose();              // 3x2
//      auto s = t + 1.0;                    // scalar broadcast
//      auto m = t.sum();                    // sab ka sum (double)
//      auto a = t.sum(0);                   // axis 0 par reduce -> shape {3}
//
//  Broadcasting: numpy jaisa hi right-aligned rule —
//  {2,3} + {3} theek, {2,3} + {2,1} theek, {2,3} + {2} galat (AiError).
// ============================================================
class Tensor {
public:
    Tensor();                                                  // khaali: shape {0}
    explicit Tensor(std::vector<std::size_t> shape, double fill = 0.0);
    Tensor(std::vector<std::size_t> shape, std::vector<double> data);

    // ---- factories ----
    static Tensor scalar(double value);                        // shape {1}
    static Tensor zeros(std::vector<std::size_t> shape);
    static Tensor ones(std::vector<std::size_t> shape);
    static Tensor full(std::vector<std::size_t> shape, double value);
    static Tensor arange(std::size_t count, double start = 0.0, double step = 1.0);
    static Tensor random(std::vector<std::size_t> shape, double low = -1.0, double high = 1.0,
                         std::uint64_t seed = 42);
    static Tensor fromData(std::vector<std::size_t> shape, const std::vector<double>& data);

    // ---- shape / size ----
    const std::vector<std::size_t>& shape() const { return shape_; }
    const std::vector<std::size_t>& strides() const { return strides_; }
    std::size_t rank() const { return shape_.size(); }
    std::size_t size() const { return data_.size(); }
    bool empty() const { return data_.empty(); }
    std::size_t dim(std::size_t axis) const;                   // us axis ki length

    // ---- raw data ----
    std::vector<double>& data() { return data_; }
    const std::vector<double>& data() const { return data_; }
    double* ptr() { return data_.data(); }
    const double* ptr() const { return data_.data(); }
    double item() const;                                       // size()==1 par hi theek

    // ---- element access ----
    double& at(std::size_t flat);                              // flat index
    double at(std::size_t flat) const;
    double& at(std::initializer_list<std::size_t> idx);
    double at(std::initializer_list<std::size_t> idx) const;
    double& at(const std::vector<std::size_t>& idx);
    double at(const std::vector<std::size_t>& idx) const;

    double& operator()(std::size_t i);                         // 1-D
    double operator()(std::size_t i) const;
    double& operator()(std::size_t i, std::size_t j);          // 2-D
    double operator()(std::size_t i, std::size_t j) const;
    double& operator()(std::size_t i, std::size_t j, std::size_t k);
    double operator()(std::size_t i, std::size_t j, std::size_t k) const;

    // ---- shape change ----
    Tensor& reshape(std::vector<std::size_t> shape);           // wahi size, nayi shape
    Tensor transpose() const;                                  // saare axes ulte (2-D me matrix transpose)
    Tensor transpose(std::size_t a, std::size_t b) const;      // do axes swap
    Tensor slice(std::size_t axis, std::size_t begin, std::size_t end) const;

    // ---- elementwise arithmetic ----
    Tensor operator+(const Tensor& other) const;
    Tensor operator-(const Tensor& other) const;
    Tensor operator*(const Tensor& other) const;
    Tensor operator/(const Tensor& other) const;
    Tensor operator+(double scalar) const;
    Tensor operator-(double scalar) const;
    Tensor operator*(double scalar) const;
    Tensor operator/(double scalar) const;
    Tensor operator-() const;
    Tensor& operator+=(double scalar);
    Tensor& operator-=(double scalar);
    Tensor& operator*=(double scalar);
    Tensor& operator/=(double scalar);
    Tensor apply(const std::function<double(double)>& fn) const;

    // ---- reduce ----
    double sum() const;                                        // poore tensor ka sum
    double mean() const;
    double max() const;
    double min() const;
    Tensor sum(std::size_t axis) const;                        // axis hat jaata hai (squeeze)
    Tensor mean(std::size_t axis) const;
    Tensor max(std::size_t axis) const;
    Tensor min(std::size_t axis) const;

    // ---- misc ----
    void fill(double value);
    bool allClose(const Tensor& other, double eps = 1e-9) const;
    std::string toString() const;                              // [2x3] [[1, 2, 3], [4, 5, 6]]
    void print(std::ostream& out) const;

private:
    std::vector<std::size_t> shape_;
    std::vector<std::size_t> strides_;
    std::vector<double> data_;

    void computeStrides();
    std::size_t flatIndex(const std::vector<std::size_t>& idx) const;
};

// ---- broadcasting helpers (public hain taaki Matrix / NeuralNet bhi use kar sake) ----
std::vector<std::size_t> broadcastShape(const std::vector<std::size_t>& a,
                                        const std::vector<std::size_t>& b);
Tensor broadcastTo(const Tensor& tensor, const std::vector<std::size_t>& shape);

} // namespace Ai
} // namespace nova
