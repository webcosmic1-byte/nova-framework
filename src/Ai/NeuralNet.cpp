// ============================================================
//  src/Ai/NeuralNet.cpp — Dense, Activation, losses, Sequential
// ============================================================

#include <nova/Ai/NeuralNet.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <nova/Ai/Matrix.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Random.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  Dense
// ============================================================

Dense::Dense(std::size_t inFeatures, std::size_t outFeatures, std::uint64_t seed)
    : in_(inFeatures), out_(outFeatures)
{
    if (inFeatures == 0 || outFeatures == 0) {
        throw AiError("Dense: in/out features 0 nahi ho sakte");
    }
    // Xavier uniform: +/- sqrt(6 / (in + out))
    const double limit = std::sqrt(6.0 / static_cast<double>(in_ + out_));
    weights_ = Tensor::random({in_, out_}, -limit, limit, seed);
    bias_ = Tensor::zeros({out_});
    gradWeights_ = Tensor::zeros({in_, out_});
    gradBias_ = Tensor::zeros({out_});
}

std::string Dense::configJson() const
{
    nova::Json obj = nova::Json::object();
    obj["in"] = nova::Json(static_cast<long long>(in_));
    obj["out"] = nova::Json(static_cast<long long>(out_));
    return obj.dump();
}

std::string Dense::weightsJson() const
{
    nova::Json obj = nova::Json::object();
    nova::Json w = nova::Json::array();
    for (std::size_t i = 0; i < in_; ++i) {
        nova::Json row = nova::Json::array();
        for (std::size_t j = 0; j < out_; ++j) row.pushBack(nova::Json(weights_(i, j)));
        w.pushBack(row);
    }
    obj["weights"] = w;
    nova::Json b = nova::Json::array();
    for (std::size_t j = 0; j < out_; ++j) b.pushBack(nova::Json(bias_(j)));
    obj["bias"] = b;
    return obj.dump();
}

void Dense::setWeights(const Tensor& weights, const Tensor& bias)
{
    if (weights.rank() != 2 || weights.dim(0) != in_ || weights.dim(1) != out_) {
        throw AiError("Dense::setWeights: weights ka shape [in, out] hona chahiye");
    }
    if (bias.size() != out_) {
        throw AiError("Dense::setWeights: bias ka size out ke barabar hona chahiye");
    }
    weights_ = weights;
    bias_ = bias;
}

Tensor Dense::forward(const Tensor& input)
{
    if (input.rank() != 1 && input.rank() != 2) {
        throw AiError("Dense::forward: input 1-D ya 2-D hona chahiye");
    }
    const std::size_t inDim = (input.rank() == 2) ? input.dim(1) : input.size();
    if (inDim != in_) {
        throw AiError("Dense::forward: input ka dim " + std::to_string(inDim) + " layer ke in " +
                      std::to_string(in_) + " se match nahi karta");
    }
    lastInput_ = input;
    Tensor out = Matrix::matmul(input, weights_);   // [batch, out] ya [out]
    return out + bias_;                             // bias last axis par broadcast
}

Tensor Dense::backward(const Tensor& gradOutput)
{
    const bool vectorInput = (lastInput_.rank() == 1);
    const std::size_t batch = vectorInput ? 1 : lastInput_.dim(0);
    if (gradOutput.size() != batch * out_) {
        throw AiError("Dense::backward: gradOutput ka size match nahi karta");
    }

    gradWeights_ = Tensor::zeros({in_, out_});
    gradBias_ = Tensor::zeros({out_});
    Tensor gradInput = vectorInput ? Tensor::zeros({in_}) : Tensor::zeros({batch, in_});

    for (std::size_t b = 0; b < batch; ++b) {
        for (std::size_t o = 0; o < out_; ++o) {
            const double g = vectorInput ? gradOutput(o) : gradOutput(b, o);
            gradBias_(o) += g;
            for (std::size_t i = 0; i < in_; ++i) {
                const double x = vectorInput ? lastInput_(i) : lastInput_(b, i);
                gradWeights_(i, o) += x * g;
                if (vectorInput) {
                    gradInput(i) += g * weights_(i, o);
                } else {
                    gradInput(b, i) += g * weights_(i, o);
                }
            }
        }
    }
    return gradInput;
}

std::vector<Param> Dense::params()
{
    return {Param{&weights_, &gradWeights_}, Param{&bias_, &gradBias_}};
}

// ============================================================
//  Activation
// ============================================================

Activation::Activation(ActivationType type) : type_(type) {}

std::string Activation::nameOf(ActivationType type)
{
    switch (type) {
    case ActivationType::Relu: return "relu";
    case ActivationType::Sigmoid: return "sigmoid";
    case ActivationType::Tanh: return "tanh";
    case ActivationType::Softmax: return "softmax";
    }
    return "relu";
}

ActivationType Activation::parse(const std::string& name)
{
    if (name == "relu") return ActivationType::Relu;
    if (name == "sigmoid") return ActivationType::Sigmoid;
    if (name == "tanh") return ActivationType::Tanh;
    if (name == "softmax") return ActivationType::Softmax;
    throw AiError("Activation: '" + name + "' naam ka activation nahi hai");
}

std::string Activation::kind() const { return nameOf(type_); }

Tensor Activation::forward(const Tensor& input)
{
    if (input.empty()) throw AiError("Activation::forward: khaali input");
    switch (type_) {
    case ActivationType::Relu:
        lastOutput_ = input.apply([](double x) { return x > 0.0 ? x : 0.0; });
        break;
    case ActivationType::Sigmoid:
        lastOutput_ = input.apply([](double x) { return 1.0 / (1.0 + std::exp(-x)); });
        break;
    case ActivationType::Tanh:
        lastOutput_ = input.apply([](double x) { return std::tanh(x); });
        break;
    case ActivationType::Softmax:
        lastOutput_ = Matrix::softmax(input, -1);
        break;
    }
    return lastOutput_;
}

Tensor Activation::backward(const Tensor& gradOutput)
{
    if (gradOutput.size() != lastOutput_.size()) {
        throw AiError("Activation::backward: gradOutput ka size match nahi karta");
    }
    switch (type_) {
    case ActivationType::Relu: {
        // gradient sirf wahan jahan output > 0 tha
        Tensor grad = gradOutput;
        for (std::size_t i = 0; i < grad.size(); ++i) {
            if (lastOutput_.data()[i] <= 0.0) grad.data()[i] = 0.0;
        }
        return grad;
    }
    case ActivationType::Sigmoid: {
        Tensor grad = gradOutput;
        for (std::size_t i = 0; i < grad.size(); ++i) {
            const double y = lastOutput_.data()[i];
            grad.data()[i] *= y * (1.0 - y);
        }
        return grad;
    }
    case ActivationType::Tanh: {
        Tensor grad = gradOutput;
        for (std::size_t i = 0; i < grad.size(); ++i) {
            const double y = lastOutput_.data()[i];
            grad.data()[i] *= (1.0 - y * y);
        }
        return grad;
    }
    case ActivationType::Softmax: {
        // softmax ka jacobian: dL/dx_i = y_i * (g_i - sum_j g_j * y_j)
        Tensor grad = gradOutput;
        const std::size_t len = lastOutput_.dim(lastOutput_.rank() - 1);
        const std::size_t rows = lastOutput_.size() / len;
        for (std::size_t r = 0; r < rows; ++r) {
            const std::size_t base = r * len;
            double sum = 0.0;
            for (std::size_t i = 0; i < len; ++i) {
                sum += gradOutput.data()[base + i] * lastOutput_.data()[base + i];
            }
            for (std::size_t i = 0; i < len; ++i) {
                const double y = lastOutput_.data()[base + i];
                grad.data()[base + i] = y * (gradOutput.data()[base + i] - sum);
            }
        }
        return grad;
    }
    }
    return gradOutput;
}

// ============================================================
//  Loss
// ============================================================

namespace Loss {

double mse(const Tensor& predicted, const Tensor& target)
{
    if (predicted.size() != target.size()) {
        throw AiError("Loss::mse: predicted aur target ka size match nahi karta");
    }
    if (predicted.empty()) throw AiError("Loss::mse: khaali tensor");
    double total = 0.0;
    for (std::size_t i = 0; i < predicted.size(); ++i) {
        const double d = predicted.data()[i] - target.data()[i];
        total += d * d;
    }
    return total / static_cast<double>(predicted.size());
}

Tensor mseGrad(const Tensor& predicted, const Tensor& target)
{
    if (predicted.size() != target.size()) {
        throw AiError("Loss::mseGrad: predicted aur target ka size match nahi karta");
    }
    if (predicted.empty()) throw AiError("Loss::mseGrad: khaali tensor");
    Tensor grad = predicted;
    const double scale = 2.0 / static_cast<double>(predicted.size());
    for (std::size_t i = 0; i < grad.size(); ++i) {
        grad.data()[i] = scale * (predicted.data()[i] - target.data()[i]);
    }
    return grad;
}

double crossEntropy(const Tensor& predicted, const Tensor& target)
{
    if (predicted.size() != target.size()) {
        throw AiError("Loss::crossEntropy: predicted aur target ka size match nahi karta");
    }
    if (predicted.empty()) throw AiError("Loss::crossEntropy: khaali tensor");
    const double eps = 1e-12;
    double total = 0.0;
    for (std::size_t i = 0; i < predicted.size(); ++i) {
        const double p = std::max(predicted.data()[i], eps);
        total -= target.data()[i] * std::log(p);
    }
    return total / static_cast<double>(predicted.size());
}

Tensor crossEntropyGrad(const Tensor& predicted, const Tensor& target)
{
    if (predicted.size() != target.size()) {
        throw AiError("Loss::crossEntropyGrad: predicted aur target ka size match nahi karta");
    }
    if (predicted.empty()) throw AiError("Loss::crossEntropyGrad: khaali tensor");
    const double eps = 1e-12;
    const double scale = 1.0 / static_cast<double>(predicted.size());
    Tensor grad = predicted;
    for (std::size_t i = 0; i < grad.size(); ++i) {
        const double p = std::max(predicted.data()[i], eps);
        grad.data()[i] = -target.data()[i] * scale / p;
    }
    return grad;
}

} // namespace Loss

// ============================================================
//  Sequential
// ============================================================

Sequential& Sequential::add(std::unique_ptr<Layer> layer)
{
    if (!layer) throw AiError("Sequential::add: null layer");
    layers_.push_back(std::move(layer));
    return *this;
}

Layer* Sequential::layer(std::size_t index)
{
    if (index >= layers_.size()) {
        throw AiError("Sequential::layer: index " + std::to_string(index) + " layerCount " +
                      std::to_string(layers_.size()) + " se bahar hai");
    }
    return layers_[index].get();
}

std::vector<Layer*> Sequential::layers()
{
    std::vector<Layer*> out;
    out.reserve(layers_.size());
    for (auto& l : layers_) out.push_back(l.get());
    return out;
}

std::size_t Sequential::parameterCount() const
{
    std::size_t total = 0;
    for (const auto& l : layers_) {
        for (const Param& p : const_cast<Layer*>(l.get())->params()) total += p.value->size();
    }
    return total;
}

Tensor Sequential::forward(const Tensor& input)
{
    if (layers_.empty()) throw AiError("Sequential::forward: koi layer nahi hai");
    Tensor x = input;
    for (auto& l : layers_) x = l->forward(x);
    return x;
}

Tensor Sequential::backward(const Tensor& gradOutput)
{
    if (layers_.empty()) throw AiError("Sequential::backward: koi layer nahi hai");
    Tensor grad = gradOutput;
    for (std::size_t i = layers_.size(); i-- > 0;) grad = layers_[i]->backward(grad);
    return grad;
}

Tensor Sequential::predict(const Tensor& input)
{
    // predict ke baad backward nahi hota, lekin cache bharne me koi harm nahi
    return forward(input);
}

double Sequential::evaluate(const Tensor& input, const Tensor& target, LossType loss)
{
    const Tensor predicted = forward(input);
    return (loss == LossType::MSE) ? Loss::mse(predicted, target)
                                   : Loss::crossEntropy(predicted, target);
}

double Sequential::trainStep(const Tensor& input, const Tensor& target, LossType loss,
                             double learningRate)
{
    const Tensor predicted = forward(input);
    double value = 0.0;
    Tensor grad;
    if (loss == LossType::MSE) {
        value = Loss::mse(predicted, target);
        grad = Loss::mseGrad(predicted, target);
    } else {
        value = Loss::crossEntropy(predicted, target);
        grad = Loss::crossEntropyGrad(predicted, target);
    }
    backward(grad);

    // plain SGD update
    for (auto& l : layers_) {
        for (const Param& p : l->params()) {
            if (!p.value || !p.grad) continue;
            for (std::size_t i = 0; i < p.value->size(); ++i) {
                p.value->data()[i] -= learningRate * p.grad->data()[i];
            }
        }
    }
    return value;
}

// ---- weights save / load ----

std::string Sequential::toJson() const
{
    nova::Json root = nova::Json::object();
    root["format"] = nova::Json("nova-sequential");
    root["version"] = nova::Json(1);

    nova::Json layers = nova::Json::array();
    for (const auto& l : layers_) {
        nova::Json obj = nova::Json::object();
        nova::Json config;
        if (nova::Json::tryParse(l->configJson(), config) && config.isObject()) obj = config;
        obj["kind"] = nova::Json(l->kind());
        const std::string weights = l->weightsJson();
        if (!weights.empty()) {
            nova::Json w;
            if (nova::Json::tryParse(weights, w)) obj["params"] = w;
        }
        layers.pushBack(obj);
    }
    root["layers"] = layers;
    return root.dump(2);
}

Sequential Sequential::fromJson(const std::string& text)
{
    nova::Json root;
    if (!nova::Json::tryParse(text, root)) {
        throw AiError("Sequential::fromJson: JSON parse nahi hua");
    }
    if (!root.isObject()) throw AiError("Sequential::fromJson: object chahiye tha");
    if (root.contains("format") && root["format"].asString() != "nova-sequential") {
        throw AiError("Sequential::fromJson: format match nahi hua");
    }
    if (!root.contains("layers") || !root["layers"].isArray()) {
        throw AiError("Sequential::fromJson: 'layers' array missing");
    }

    Sequential model;
    for (const nova::Json& obj : root["layers"].getArray()) {
        if (!obj.isObject() || !obj.contains("kind")) {
            throw AiError("Sequential::fromJson: har layer me 'kind' hona chahiye");
        }
        const std::string kind = obj["kind"].asString();
        if (kind == "dense") {
            if (!obj.contains("in") || !obj.contains("out")) {
                throw AiError("Sequential::fromJson: dense layer me 'in'/'out' missing");
            }
            const std::size_t inDim = static_cast<std::size_t>(obj["in"].toLong());
            const std::size_t outDim = static_cast<std::size_t>(obj["out"].toLong());
            auto dense = std::make_unique<Dense>(inDim, outDim);
            if (obj.contains("params") && obj["params"].isObject()) {
                const nova::Json& params = obj["params"];
                if (params.contains("weights") && params.contains("bias")) {
                    Tensor w({inDim, outDim}, 0.0);
                    const nova::Json& wj = params["weights"];
                    if (!wj.isArray() || wj.size() != inDim) {
                        throw AiError("Sequential::fromJson: weights ka shape match nahi karta");
                    }
                    for (std::size_t i = 0; i < inDim; ++i) {
                        const nova::Json& row = wj[i];
                        if (!row.isArray() || row.size() != outDim) {
                            throw AiError("Sequential::fromJson: weights ki row match nahi karti");
                        }
                        for (std::size_t j = 0; j < outDim; ++j) w(i, j) = row[j].toDouble();
                    }
                    Tensor b({outDim}, 0.0);
                    const nova::Json& bj = params["bias"];
                    if (!bj.isArray() || bj.size() != outDim) {
                        throw AiError("Sequential::fromJson: bias ka size match nahi karta");
                    }
                    for (std::size_t j = 0; j < outDim; ++j) b(j) = bj[j].toDouble();
                    dense->setWeights(w, b);
                }
            }
            model.add(std::move(dense));
        } else {
            model.add(std::make_unique<Activation>(Activation::parse(kind)));
        }
    }
    return model;
}

void Sequential::save(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw AiError("Sequential::save: file likhi nahi ja saki: " + path);
    out << toJson();
}

Sequential Sequential::load(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw AiError("Sequential::load: file khuli nahi: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return fromJson(buffer.str());
}

} // namespace Ai
} // namespace nova
