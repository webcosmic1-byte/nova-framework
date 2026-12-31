// ============================================================
//  src/Ai/Tensor.cpp — n-dimensional tensor ka implementation
// ============================================================

#include <nova/Ai/Tensor.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <ostream>
#include <sstream>

#include <nova/Random.hpp>

namespace nova {
namespace Ai {

namespace {

// shape ka total size nikaalo (overflow se bachte hue)
std::size_t shapeSize(const std::vector<std::size_t>& shape)
{
    std::size_t total = 1;
    for (std::size_t d : shape) {
        if (d == 0) return 0;
        if (total > (std::numeric_limits<std::size_t>::max)() / d) {
            throw AiError("Tensor: shape bahut badi hai (overflow)");
        }
        total *= d;
    }
    return total;
}

// axes ko order ke hisaab se ulta-pulta karo (transpose ka core)
Tensor transposeAxes(const Tensor& t, const std::vector<std::size_t>& order)
{
    const std::size_t rank = t.rank();
    std::vector<std::size_t> newShape(rank);
    for (std::size_t i = 0; i < rank; ++i) newShape[i] = t.shape()[order[i]];
    Tensor out(newShape, 0.0);
    std::vector<std::size_t> src(rank, 0);
    std::vector<std::size_t> dst(rank, 0);
    for (std::size_t flat = 0; flat < out.size(); ++flat) {
        std::size_t rest = flat;
        for (std::size_t d = rank; d-- > 0;) {
            dst[d] = rest % newShape[d];
            rest /= newShape[d];
        }
        // naya index -> purana index
        for (std::size_t i = 0; i < rank; ++i) src[order[i]] = dst[i];
        out.data()[flat] = t.at(src);
    }
    return out;
}

} // namespace

// ---- constructors ----

Tensor::Tensor()
{
    shape_ = {0};
    strides_ = {1};
    data_.clear();
}

Tensor::Tensor(std::vector<std::size_t> shape, double fillValue)
{
    if (shape.empty()) throw AiError("Tensor: shape khaali nahi ho sakti (0-d support nahi hai)");
    shape_ = std::move(shape);
    computeStrides();
    data_.assign(shapeSize(shape_), fillValue);
}

Tensor::Tensor(std::vector<std::size_t> shape, std::vector<double> data)
{
    if (shape.empty()) throw AiError("Tensor: shape khaali nahi ho sakti (0-d support nahi hai)");
    const std::size_t expected = shapeSize(shape);
    if (expected != data.size()) {
        throw AiError("Tensor: data ka size (" + std::to_string(data.size()) +
                      ") shape se match nahi karta (" + std::to_string(expected) + ")");
    }
    shape_ = std::move(shape);
    computeStrides();
    data_ = std::move(data);
}

void Tensor::computeStrides()
{
    strides_.assign(shape_.size(), 1);
    // row-major: last axis ka stride 1, uske baad pichhle axis ka stride product
    std::size_t running = 1;
    for (std::size_t i = shape_.size(); i-- > 0;) {
        strides_[i] = running;
        running *= shape_[i];
    }
}

// ---- factories ----

Tensor Tensor::scalar(double value)
{
    return Tensor(std::vector<std::size_t>{1}, std::vector<double>{value});
}

Tensor Tensor::zeros(std::vector<std::size_t> shape) { return Tensor(std::move(shape), 0.0); }

Tensor Tensor::ones(std::vector<std::size_t> shape) { return Tensor(std::move(shape), 1.0); }

Tensor Tensor::full(std::vector<std::size_t> shape, double value)
{
    return Tensor(std::move(shape), value);
}

Tensor Tensor::arange(std::size_t count, double start, double step)
{
    Tensor out({count}, 0.0);
    for (std::size_t i = 0; i < count; ++i) out.data_[i] = start + static_cast<double>(i) * step;
    return out;
}

Tensor Tensor::random(std::vector<std::size_t> shape, double low, double high, std::uint64_t seed)
{
    Tensor out(shape, 0.0);
    nova::Random rng(seed);
    for (double& v : out.data_) v = rng.uniform(low, high);
    return out;
}

Tensor Tensor::fromData(std::vector<std::size_t> shape, const std::vector<double>& data)
{
    return Tensor(std::move(shape), data);
}

// ---- shape / size ----

std::size_t Tensor::dim(std::size_t axis) const
{
    if (axis >= shape_.size()) {
        throw AiError("Tensor: axis " + std::to_string(axis) + " rank " +
                      std::to_string(shape_.size()) + " se bahar hai");
    }
    return shape_[axis];
}

double Tensor::item() const
{
    if (data_.size() != 1) {
        throw AiError("Tensor::item: sirf ek element wale tensor par chalta hai (size " +
                      std::to_string(data_.size()) + ")");
    }
    return data_[0];
}

// ---- element access ----

std::size_t Tensor::flatIndex(const std::vector<std::size_t>& idx) const
{
    if (idx.size() != shape_.size()) {
        throw AiError("Tensor: index ki length (" + std::to_string(idx.size()) +
                      ") rank (" + std::to_string(shape_.size()) + ") se match nahi karti");
    }
    std::size_t flat = 0;
    for (std::size_t i = 0; i < idx.size(); ++i) {
        if (idx[i] >= shape_[i]) {
            throw AiError("Tensor: index " + std::to_string(idx[i]) + " axis " + std::to_string(i) +
                          " ki length " + std::to_string(shape_[i]) + " se bahar hai");
        }
        flat += idx[i] * strides_[i];
    }
    return flat;
}

double& Tensor::at(std::size_t flat)
{
    if (flat >= data_.size()) {
        throw AiError("Tensor: flat index " + std::to_string(flat) + " size " +
                      std::to_string(data_.size()) + " se bahar hai");
    }
    return data_[flat];
}

double Tensor::at(std::size_t flat) const
{
    if (flat >= data_.size()) {
        throw AiError("Tensor: flat index " + std::to_string(flat) + " size " +
                      std::to_string(data_.size()) + " se bahar hai");
    }
    return data_[flat];
}

double& Tensor::at(std::initializer_list<std::size_t> idx)
{
    return data_[flatIndex(std::vector<std::size_t>(idx))];
}

double Tensor::at(std::initializer_list<std::size_t> idx) const
{
    return data_[flatIndex(std::vector<std::size_t>(idx))];
}

double& Tensor::at(const std::vector<std::size_t>& idx) { return data_[flatIndex(idx)]; }

double Tensor::at(const std::vector<std::size_t>& idx) const { return data_[flatIndex(idx)]; }

double& Tensor::operator()(std::size_t i) { return at(std::initializer_list<std::size_t>{i}); }
double Tensor::operator()(std::size_t i) const { return at(std::initializer_list<std::size_t>{i}); }

double& Tensor::operator()(std::size_t i, std::size_t j)
{
    return at(std::initializer_list<std::size_t>{i, j});
}
double Tensor::operator()(std::size_t i, std::size_t j) const
{
    return at(std::initializer_list<std::size_t>{i, j});
}

double& Tensor::operator()(std::size_t i, std::size_t j, std::size_t k)
{
    return at(std::initializer_list<std::size_t>{i, j, k});
}
double Tensor::operator()(std::size_t i, std::size_t j, std::size_t k) const
{
    return at(std::initializer_list<std::size_t>{i, j, k});
}

// ---- shape change ----

Tensor& Tensor::reshape(std::vector<std::size_t> shape)
{
    if (shape.empty()) throw AiError("Tensor::reshape: nayi shape khaali nahi ho sakti");
    if (shapeSize(shape) != data_.size()) {
        throw AiError("Tensor::reshape: size match nahi hua (" + std::to_string(data_.size()) +
                      " vs " + std::to_string(shapeSize(shape)) + ")");
    }
    shape_ = std::move(shape);
    computeStrides();
    return *this;
}

Tensor Tensor::transpose(std::size_t a, std::size_t b) const
{
    if (a >= shape_.size() || b >= shape_.size()) {
        throw AiError("Tensor::transpose: axis rank se bahar hai");
    }
    std::vector<std::size_t> order(shape_.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::swap(order[a], order[b]);
    return transposeAxes(*this, order);
}

Tensor Tensor::transpose() const
{
    std::vector<std::size_t> order(shape_.size());
    for (std::size_t i = 0; i < shape_.size(); ++i) order[i] = shape_.size() - 1 - i;
    return transposeAxes(*this, order);
}

Tensor Tensor::slice(std::size_t axis, std::size_t begin, std::size_t end) const
{
    if (axis >= shape_.size()) {
        throw AiError("Tensor::slice: axis rank se bahar hai");
    }
    if (begin > end || end > shape_[axis]) {
        throw AiError("Tensor::slice: range [" + std::to_string(begin) + ", " + std::to_string(end) +
                      ") axis ki length " + std::to_string(shape_[axis]) + " ke andar nahi hai");
    }
    std::vector<std::size_t> newShape = shape_;
    newShape[axis] = end - begin;
    Tensor out(newShape, 0.0);

    // har output index ka source index nikaal ke copy karo
    std::vector<std::size_t> idx(newShape.size(), 0);
    for (std::size_t flat = 0; flat < out.data_.size(); ++flat) {
        std::size_t rest = flat;
        for (std::size_t d = newShape.size(); d-- > 0;) {
            idx[d] = rest % newShape[d];
            rest /= newShape[d];
        }
        std::vector<std::size_t> src = idx;
        src[axis] += begin;
        out.data_[flat] = data_[flatIndex(src)];
    }
    return out;
}

// ---- arithmetic ----

namespace {

Tensor binaryOp(const Tensor& a, const Tensor& b, const std::function<double(double, double)>& op,
                const char* name)
{
    const std::vector<std::size_t> outShape = broadcastShape(a.shape(), b.shape());
    if (outShape.empty()) {
        throw AiError(std::string("Tensor: ") + name + " me shapes broadcast nahi ho rahe");
    }
    const Tensor aa = broadcastTo(a, outShape);
    const Tensor bb = broadcastTo(b, outShape);
    Tensor out(outShape, 0.0);
    for (std::size_t i = 0; i < out.size(); ++i) out.data()[i] = op(aa.data()[i], bb.data()[i]);
    return out;
}

} // namespace

Tensor Tensor::operator+(const Tensor& other) const
{
    return binaryOp(*this, other, [](double x, double y) { return x + y; }, "add");
}

Tensor Tensor::operator-(const Tensor& other) const
{
    return binaryOp(*this, other, [](double x, double y) { return x - y; }, "sub");
}

Tensor Tensor::operator*(const Tensor& other) const
{
    return binaryOp(*this, other, [](double x, double y) { return x * y; }, "mul");
}

Tensor Tensor::operator/(const Tensor& other) const
{
    return binaryOp(*this, other, [](double x, double y) { return x / y; }, "div");
}

Tensor Tensor::operator+(double s) const { return apply([s](double x) { return x + s; }); }
Tensor Tensor::operator-(double s) const { return apply([s](double x) { return x - s; }); }
Tensor Tensor::operator*(double s) const { return apply([s](double x) { return x * s; }); }
Tensor Tensor::operator/(double s) const { return apply([s](double x) { return x / s; }); }

Tensor Tensor::operator-() const { return apply([](double x) { return -x; }); }

Tensor& Tensor::operator+=(double s)
{
    for (double& v : data_) v += s;
    return *this;
}
Tensor& Tensor::operator-=(double s)
{
    for (double& v : data_) v -= s;
    return *this;
}
Tensor& Tensor::operator*=(double s)
{
    for (double& v : data_) v *= s;
    return *this;
}
Tensor& Tensor::operator/=(double s)
{
    for (double& v : data_) v /= s;
    return *this;
}

Tensor Tensor::apply(const std::function<double(double)>& fn) const
{
    Tensor out = *this;
    for (double& v : out.data_) v = fn(v);
    return out;
}

// ---- reduce ----

double Tensor::sum() const
{
    double total = 0.0;
    for (double v : data_) total += v;
    return total;
}

double Tensor::mean() const
{
    if (data_.empty()) throw AiError("Tensor::mean: khaali tensor");
    return sum() / static_cast<double>(data_.size());
}

double Tensor::max() const
{
    if (data_.empty()) throw AiError("Tensor::max: khaali tensor");
    return *std::max_element(data_.begin(), data_.end());
}

double Tensor::min() const
{
    if (data_.empty()) throw AiError("Tensor::min: khaali tensor");
    return *std::min_element(data_.begin(), data_.end());
}

namespace {

// axis par reduce: output me us axis ki length 1 hoti hai, phir squeeze
Tensor reduceAxis(const Tensor& t, std::size_t axis, const std::function<double(const std::vector<double>&)>& fn)
{
    if (axis >= t.rank()) {
        throw AiError("Tensor: reduce ka axis rank se bahar hai");
    }
    const std::size_t len = t.dim(axis);
    if (len == 0) throw AiError("Tensor: khaali axis par reduce nahi ho sakta");

    std::vector<std::size_t> outShape = t.shape();
    outShape.erase(outShape.begin() + static_cast<std::ptrdiff_t>(axis));
    if (outShape.empty()) outShape.push_back(1);   // 1-D -> scalar shape {1}
    Tensor out(outShape, 0.0);

    std::vector<std::size_t> base(t.rank(), 0);
    std::vector<std::size_t> outIdx;
    for (std::size_t flat = 0; flat < out.size(); ++flat) {
        std::size_t rest = flat;
        outIdx.assign(outShape.size(), 0);
        for (std::size_t d = outShape.size(); d-- > 0;) {
            outIdx[d] = rest % outShape[d];
            rest /= outShape[d];
        }
        // outIdx ko wapas rank me daalo (axis ki jagah 0)
        std::size_t oi = 0;
        for (std::size_t d = 0; d < t.rank(); ++d) {
            base[d] = (d == axis) ? 0 : outIdx[oi++];
        }
        std::vector<double> values;
        values.reserve(len);
        for (std::size_t k = 0; k < len; ++k) {
            base[axis] = k;
            values.push_back(t.at(base));
        }
        out.data()[flat] = fn(values);
    }
    return out;
}

} // namespace

Tensor Tensor::sum(std::size_t axis) const
{
    return reduceAxis(*this, axis, [](const std::vector<double>& v) {
        double total = 0.0;
        for (double x : v) total += x;
        return total;
    });
}

Tensor Tensor::mean(std::size_t axis) const
{
    return reduceAxis(*this, axis, [](const std::vector<double>& v) {
        double total = 0.0;
        for (double x : v) total += x;
        return total / static_cast<double>(v.size());
    });
}

Tensor Tensor::max(std::size_t axis) const
{
    return reduceAxis(*this, axis, [](const std::vector<double>& v) {
        return *std::max_element(v.begin(), v.end());
    });
}

Tensor Tensor::min(std::size_t axis) const
{
    return reduceAxis(*this, axis, [](const std::vector<double>& v) {
        return *std::min_element(v.begin(), v.end());
    });
}

// ---- misc ----

void Tensor::fill(double value)
{
    std::fill(data_.begin(), data_.end(), value);
}

bool Tensor::allClose(const Tensor& other, double eps) const
{
    if (shape_ != other.shape_) return false;
    if (data_.size() != other.data_.size()) return false;
    for (std::size_t i = 0; i < data_.size(); ++i) {
        if (std::fabs(data_[i] - other.data_[i]) > eps) return false;
    }
    return true;
}

std::string Tensor::toString() const
{
    std::ostringstream out;
    out.precision(6);
    out << "[" << shape_.size() << "D ";
    for (std::size_t i = 0; i < shape_.size(); ++i) {
        if (i) out << "x";
        out << shape_[i];
    }
    out << "] ";
    if (shape_.size() <= 1) {
        out << "[";
        for (std::size_t i = 0; i < data_.size(); ++i) {
            if (i) out << ", ";
            out << data_[i];
        }
        out << "]";
        return out.str();
    }
    // 2-D aur usse aage: rows ki tarah print karo (pehle do axes)
    out << "[";
    const std::size_t rows = shape_[0];
    const std::size_t cols = shape_[1];
    const std::size_t rest = data_.size() / (rows * cols);
    for (std::size_t r = 0; r < rows; ++r) {
        if (r) out << ", ";
        out << "[";
        for (std::size_t c = 0; c < cols; ++c) {
            if (c) out << ", ";
            out << data_[r * cols + c];
        }
        out << "]";
    }
    if (rest > 1) out << " ...(" << rest << " blocks)";
    out << "]";
    return out.str();
}

void Tensor::print(std::ostream& out) const { out << toString(); }

// ---- broadcasting ----

std::vector<std::size_t> broadcastShape(const std::vector<std::size_t>& a,
                                        const std::vector<std::size_t>& b)
{
    const std::size_t rank = std::max(a.size(), b.size());
    std::vector<std::size_t> out(rank, 1);
    for (std::size_t i = 0; i < rank; ++i) {
        const std::size_t da = (i < rank - a.size()) ? 1 : a[i - (rank - a.size())];
        const std::size_t db = (i < rank - b.size()) ? 1 : b[i - (rank - b.size())];
        if (da == db) {
            out[i] = da;
        } else if (da == 1) {
            out[i] = db;
        } else if (db == 1) {
            out[i] = da;
        } else {
            return {};   // broadcast possible nahi
        }
    }
    return out;
}

Tensor broadcastTo(const Tensor& tensor, const std::vector<std::size_t>& shape)
{
    if (tensor.shape() == shape) return tensor;
    if (tensor.rank() > shape.size()) {
        throw AiError("broadcastTo: source ka rank target se bada hai");
    }
    const std::size_t pad = shape.size() - tensor.rank();
    for (std::size_t i = 0; i < tensor.rank(); ++i) {
        const std::size_t d = tensor.shape()[i];
        if (d != shape[pad + i] && d != 1) {
            throw AiError("broadcastTo: shape " + std::to_string(d) + " ko " +
                          std::to_string(shape[pad + i]) + " tak stretch nahi kar sakte");
        }
    }
    Tensor out(shape, 0.0);
    std::vector<std::size_t> src(tensor.rank(), 0);
    std::vector<std::size_t> idx(shape.size(), 0);
    for (std::size_t flat = 0; flat < out.size(); ++flat) {
        std::size_t rest = flat;
        for (std::size_t d = shape.size(); d-- > 0;) {
            idx[d] = rest % shape[d];
            rest /= shape[d];
        }
        for (std::size_t i = 0; i < tensor.rank(); ++i) {
            src[i] = (tensor.shape()[i] == 1) ? 0 : idx[pad + i];
        }
        out.data()[flat] = tensor.at(src);
    }
    return out;
}

} // namespace Ai
} // namespace nova
