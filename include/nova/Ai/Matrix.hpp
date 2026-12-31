#pragma once

#include <cstddef>
#include <vector>

#include <nova/Ai/Tensor.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  nova::Ai::Matrix — tensor par matrix / linear-algebra helpers
//
//  Sab free functions hain (koi class nahi), Tensor par kaam karte hain.
//
//  Usage:
//      auto a = nova::Ai::Matrix::identity(3);
//      auto b = nova::Ai::Tensor::random({3, 3});
//      auto c = nova::Ai::Matrix::matmul(a, b);      // 3x3
//      auto p = nova::Ai::Matrix::softmax(logits);   // numerically stable
//      auto i = nova::Ai::Matrix::inverse(a);
//      auto x = nova::Ai::Matrix::solve(a, rhs);
// ============================================================
namespace Matrix {

// (m,k) x (k,n) -> (m,n). 1-D vector bhi chalte hain:
//   (k) x (k,n) -> (n)      (m,k) x (k) -> (m)
// rank > 2 -> AiError (batch matmul support nahi hai).
Tensor matmul(const Tensor& a, const Tensor& b);

Tensor transpose(const Tensor& a);                        // 2-D matrix transpose

Tensor identity(std::size_t n);                           // n x n identity

// Last axis (ya diya gaya axis) par softmax — max subtract karke, taaki
// bade logits par overflow na ho.
Tensor softmax(const Tensor& x, int axis = -1);

std::size_t argmax(const Tensor& x);                      // flat, sabse bada element ka index
std::vector<std::size_t> argmax(const Tensor& x, std::size_t axis);

double dot(const Tensor& a, const Tensor& b);             // same size, L2 dot product
double norm(const Tensor& a);                             // L2 norm

Tensor inverse(const Tensor& a);                          // Gauss-Jordan, singular -> AiError
Tensor solve(const Tensor& a, const Tensor& b);           // A x = b

} // namespace Matrix

} // namespace Ai
} // namespace nova
