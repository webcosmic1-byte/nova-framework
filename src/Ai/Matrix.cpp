// ============================================================
//  src/Ai/Matrix.cpp — matmul, softmax, inverse, solve
// ============================================================

#include <nova/Ai/Matrix.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace nova {
namespace Ai {
namespace Matrix {

Tensor matmul(const Tensor& a, const Tensor& b)
{
    if (a.rank() > 2 || b.rank() > 2) {
        throw AiError("Matrix::matmul: sirf 1-D / 2-D tensors (batch matmul support nahi hai)");
    }
    if (a.rank() == 1 && b.rank() == 1) {
        // dot product -> scalar (shape {1})
        if (a.size() != b.size()) {
            throw AiError("Matrix::matmul: vector lengths match nahi karti (" +
                          std::to_string(a.size()) + " vs " + std::to_string(b.size()) + ")");
        }
        return Tensor::scalar(dot(a, b));
    }
    if (a.rank() == 1) {
        // (k) x (k,n) -> (n) : ek row vector ki tarah treat karo
        const std::size_t k = a.size();
        const std::size_t n = b.dim(1);
        if (b.dim(0) != k) {
            throw AiError("Matrix::matmul: dimension mismatch (" + std::to_string(k) + " vs " +
                          std::to_string(b.dim(0)) + ")");
        }
        Tensor out({n}, 0.0);
        for (std::size_t j = 0; j < n; ++j) {
            double acc = 0.0;
            for (std::size_t i = 0; i < k; ++i) acc += a(i) * b(i, j);
            out(j) = acc;
        }
        return out;
    }
    if (b.rank() == 1) {
        // (m,k) x (k) -> (m)
        const std::size_t m = a.dim(0);
        const std::size_t k = a.dim(1);
        if (b.size() != k) {
            throw AiError("Matrix::matmul: dimension mismatch (" + std::to_string(k) + " vs " +
                          std::to_string(b.size()) + ")");
        }
        Tensor out({m}, 0.0);
        for (std::size_t i = 0; i < m; ++i) {
            double acc = 0.0;
            for (std::size_t p = 0; p < k; ++p) acc += a(i, p) * b(p);
            out(i) = acc;
        }
        return out;
    }

    const std::size_t m = a.dim(0);
    const std::size_t k = a.dim(1);
    const std::size_t n = b.dim(1);
    if (b.dim(0) != k) {
        throw AiError("Matrix::matmul: dimension mismatch: a hai " + std::to_string(m) + "x" +
                      std::to_string(k) + " aur b hai " + std::to_string(b.dim(0)) + "x" +
                      std::to_string(n));
    }
    Tensor out({m, n}, 0.0);
    // i-k-j order: cache ke liye behtar
    for (std::size_t i = 0; i < m; ++i) {
        for (std::size_t p = 0; p < k; ++p) {
            const double av = a(i, p);
            if (av == 0.0) continue;
            for (std::size_t j = 0; j < n; ++j) out(i, j) += av * b(p, j);
        }
    }
    return out;
}

Tensor transpose(const Tensor& a)
{
    if (a.rank() != 2) {
        throw AiError("Matrix::transpose: sirf 2-D tensor (rank " + std::to_string(a.rank()) + ")");
    }
    return a.transpose();
}

Tensor identity(std::size_t n)
{
    Tensor out({n, n}, 0.0);
    for (std::size_t i = 0; i < n; ++i) out(i, i) = 1.0;
    return out;
}

Tensor softmax(const Tensor& x, int axis)
{
    if (x.empty()) throw AiError("Matrix::softmax: khaali tensor");
    std::size_t ax = (axis < 0) ? x.rank() - 1 : static_cast<std::size_t>(axis);
    if (ax >= x.rank()) {
        throw AiError("Matrix::softmax: axis rank se bahar hai");
    }
    const std::size_t len = x.dim(ax);
    if (len == 0) throw AiError("Matrix::softmax: axis ki length 0 hai");

    // axis ko last par le aao (do axes swap), phir har row par softmax
    Tensor moved = x.transpose(ax, x.rank() - 1);

    const std::size_t rows = moved.size() / len;
    Tensor out = moved;
    std::vector<double> buffer(len);
    for (std::size_t r = 0; r < rows; ++r) {
        const std::size_t base = r * len;
        double maxValue = -std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < len; ++i) maxValue = std::max(maxValue, moved.data()[base + i]);
        double total = 0.0;
        for (std::size_t i = 0; i < len; ++i) {
            buffer[i] = std::exp(moved.data()[base + i] - maxValue);
            total += buffer[i];
        }
        if (total <= 0.0) total = 1.0;
        for (std::size_t i = 0; i < len; ++i) out.data()[base + i] = buffer[i] / total;
    }
    // wapas original axis order par
    return out.transpose(ax, out.rank() - 1);
}

std::size_t argmax(const Tensor& x)
{
    if (x.empty()) throw AiError("Matrix::argmax: khaali tensor");
    std::size_t best = 0;
    double bestValue = x.data()[0];
    for (std::size_t i = 1; i < x.size(); ++i) {
        if (x.data()[i] > bestValue) {
            bestValue = x.data()[i];
            best = i;
        }
    }
    return best;
}

std::vector<std::size_t> argmax(const Tensor& x, std::size_t axis)
{
    if (axis >= x.rank()) throw AiError("Matrix::argmax: axis rank se bahar hai");
    const std::size_t len = x.dim(axis);
    if (len == 0) throw AiError("Matrix::argmax: khaali axis");

    // Pehle axis ko last par transpose karke rows par reduce karte the, par result
    // ko wapas squeezed order me index nahi karte the — rank >= 3 aur axis != rank-1
    // par result transposed order me aata tha. Ab seedha squeezed flat index par
    // (jo original axis order me hai) reduce karte hain.
    const std::size_t rank = x.rank();

    // axis chhod kar baaki dims, original order me (squeezed shape)
    std::vector<std::size_t> origAxis;
    std::size_t outCount = 1;
    for (std::size_t d = 0; d < rank; ++d) {
        if (d == axis) continue;
        origAxis.push_back(d);
        outCount *= x.dim(d);
    }

    // row-major strides
    std::vector<std::size_t> stride(rank, 1);
    for (std::size_t d = rank - 1; d > 0; --d) stride[d - 1] = stride[d] * x.dim(d);

    std::vector<std::size_t> result(outCount, 0);
    for (std::size_t o = 0; o < outCount; ++o) {
        // squeezed flat index ko coords me kholo, phir original tensor ka base offset
        std::size_t rem = o;
        std::size_t base = 0;
        for (std::size_t k = origAxis.size(); k-- > 0;) {
            const std::size_t d = origAxis[k];
            const std::size_t coord = rem % x.dim(d);
            rem /= x.dim(d);
            base += coord * stride[d];
        }

        std::size_t best = 0;
        double bestValue = x.data()[base];
        for (std::size_t i = 1; i < len; ++i) {
            const double v = x.data()[base + i * stride[axis]];
            if (v > bestValue) {
                bestValue = v;
                best = i;
            }
        }
        result[o] = best;
    }
    return result;
}

double dot(const Tensor& a, const Tensor& b)
{
    if (a.size() != b.size()) {
        throw AiError("Matrix::dot: size match nahi karta (" + std::to_string(a.size()) + " vs " +
                      std::to_string(b.size()) + ")");
    }
    double total = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) total += a.data()[i] * b.data()[i];
    return total;
}

double norm(const Tensor& a)
{
    double total = 0.0;
    for (double v : a.data()) total += v * v;
    return std::sqrt(total);
}

Tensor inverse(const Tensor& a)
{
    if (a.rank() != 2 || a.dim(0) != a.dim(1)) {
        throw AiError("Matrix::inverse: square 2-D matrix chahiye");
    }
    const std::size_t n = a.dim(0);
    // augmented [A | I]
    Tensor work({n, 2 * n}, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < n; ++j) work(i, j) = a(i, j);
        work(i, n + i) = 1.0;
    }
    for (std::size_t col = 0; col < n; ++col) {
        // partial pivoting: is column me sabse bada pivot dhoondo
        std::size_t pivot = col;
        double bestAbs = std::fabs(work(col, col));
        for (std::size_t r = col + 1; r < n; ++r) {
            const double v = std::fabs(work(r, col));
            if (v > bestAbs) {
                bestAbs = v;
                pivot = r;
            }
        }
        if (bestAbs < 1e-12) throw AiError("Matrix::inverse: matrix singular hai");
        if (pivot != col) {
            for (std::size_t j = 0; j < 2 * n; ++j) std::swap(work(col, j), work(pivot, j));
        }
        const double div = work(col, col);
        for (std::size_t j = 0; j < 2 * n; ++j) work(col, j) /= div;
        for (std::size_t r = 0; r < n; ++r) {
            if (r == col) continue;
            const double factor = work(r, col);
            if (factor == 0.0) continue;
            for (std::size_t j = 0; j < 2 * n; ++j) work(r, j) -= factor * work(col, j);
        }
    }
    Tensor out({n, n}, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < n; ++j) out(i, j) = work(i, n + j);
    }
    return out;
}

Tensor solve(const Tensor& a, const Tensor& b)
{
    if (a.rank() != 2 || a.dim(0) != a.dim(1)) {
        throw AiError("Matrix::solve: square 2-D matrix chahiye");
    }
    const std::size_t n = a.dim(0);
    const bool vectorRhs = (b.rank() == 1);
    if (vectorRhs) {
        if (b.size() != n) {
            throw AiError("Matrix::solve: rhs ki length " + std::to_string(b.size()) +
                          " n=" + std::to_string(n) + " se match nahi karti");
        }
    } else if (b.rank() != 2 || b.dim(0) != n) {
        throw AiError("Matrix::solve: rhs ka shape match nahi karta");
    }

    // A ko copy karo, aur b ko ek column-major style kaam ke liye n x cols bana lo
    Tensor m = a;
    const std::size_t cols = vectorRhs ? 1 : b.dim(1);
    Tensor rhs({n, cols}, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        if (vectorRhs) {
            rhs(i, 0) = b(i);
        } else {
            for (std::size_t j = 0; j < cols; ++j) rhs(i, j) = b(i, j);
        }
    }

    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivot = col;
        double bestAbs = std::fabs(m(col, col));
        for (std::size_t r = col + 1; r < n; ++r) {
            const double v = std::fabs(m(r, col));
            if (v > bestAbs) {
                bestAbs = v;
                pivot = r;
            }
        }
        if (bestAbs < 1e-12) throw AiError("Matrix::solve: matrix singular hai");
        if (pivot != col) {
            for (std::size_t j = 0; j < n; ++j) std::swap(m(col, j), m(pivot, j));
            for (std::size_t j = 0; j < cols; ++j) std::swap(rhs(col, j), rhs(pivot, j));
        }
        const double div = m(col, col);
        for (std::size_t j = col; j < n; ++j) m(col, j) /= div;
        for (std::size_t j = 0; j < cols; ++j) rhs(col, j) /= div;
        for (std::size_t r = 0; r < n; ++r) {
            if (r == col) continue;
            const double factor = m(r, col);
            if (factor == 0.0) continue;
            for (std::size_t j = col; j < n; ++j) m(r, j) -= factor * m(col, j);
            for (std::size_t j = 0; j < cols; ++j) rhs(r, j) -= factor * rhs(col, j);
        }
    }

    if (vectorRhs) {
        Tensor out({n}, 0.0);
        for (std::size_t i = 0; i < n; ++i) out(i) = rhs(i, 0);
        return out;
    }
    return rhs;
}

} // namespace Matrix
} // namespace Ai
} // namespace nova
