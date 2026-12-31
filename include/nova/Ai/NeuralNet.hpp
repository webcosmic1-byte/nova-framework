#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <nova/Ai/Tensor.hpp>

namespace nova {
namespace Ai {

// activation ke prakar
enum class ActivationType {
    Relu,
    Sigmoid,
    Tanh,
    Softmax
};

// loss ke prakar
enum class LossType {
    MSE,            // mean squared error
    CrossEntropy    // softmax ke baad wali probabilities par
};

// layer ke ek trainable parameter ka joda (value + uska gradient)
struct Param {
    Tensor* value = nullptr;
    Tensor* grad = nullptr;
};

// ============================================================
//  nova::Ai::Layer — sab layers ka base
//
//  forward(x)  -> output
//  backward(g) -> input ka gradient (aur andar parameters ke grad bhi bhar deta hai)
// ============================================================
class Layer {
public:
    virtual ~Layer() = default;

    virtual Tensor forward(const Tensor& input) = 0;
    virtual Tensor backward(const Tensor& gradOutput) = 0;
    virtual std::vector<Param> params() { return {}; }

    virtual std::string kind() const = 0;              // "dense", "relu", "sigmoid", ...
    virtual std::string configJson() const = 0;        // shape/type ki jaankari
    virtual std::string weightsJson() const { return ""; }
};

// ============================================================
//  nova::Ai::Dense — fully connected layer (y = x·W + b)
//
//  Input: [batch, in] ya [in]. Output: [batch, out] ya [out].
//  Weights [in, out], bias [out]. Xavier-uniform se init hote hain.
// ============================================================
class Dense : public Layer {
public:
    Dense(std::size_t inFeatures, std::size_t outFeatures, std::uint64_t seed = 42);

    Tensor forward(const Tensor& input) override;
    Tensor backward(const Tensor& gradOutput) override;
    std::vector<Param> params() override;

    std::string kind() const override { return "dense"; }
    std::string configJson() const override;
    std::string weightsJson() const override;

    std::size_t inFeatures() const { return in_; }
    std::size_t outFeatures() const { return out_; }
    const Tensor& weights() const { return weights_; }
    const Tensor& bias() const { return bias_; }
    const Tensor& gradWeights() const { return gradWeights_; }
    const Tensor& gradBias() const { return gradBias_; }
    void setWeights(const Tensor& weights, const Tensor& bias);

private:
    std::size_t in_ = 0;
    std::size_t out_ = 0;
    Tensor weights_;        // [in, out]
    Tensor bias_;           // [out]
    Tensor gradWeights_;    // [in, out]
    Tensor gradBias_;       // [out]
    Tensor lastInput_;      // backward ke liye cache
};

// ============================================================
//  nova::Ai::Activation — relu / sigmoid / tanh / softmax
// ============================================================
class Activation : public Layer {
public:
    explicit Activation(ActivationType type);

    Tensor forward(const Tensor& input) override;
    Tensor backward(const Tensor& gradOutput) override;

    ActivationType type() const { return type_; }
    std::string kind() const override;                  // "relu" / "sigmoid" / "tanh" / "softmax"
    std::string configJson() const override { return "{}"; }

    static ActivationType parse(const std::string& name);
    static std::string nameOf(ActivationType type);

private:
    ActivationType type_;
    Tensor lastOutput_;
};

// ============================================================
//  loss functions (free functions)
// ============================================================
namespace Loss {

double mse(const Tensor& predicted, const Tensor& target);
Tensor mseGrad(const Tensor& predicted, const Tensor& target);

// predicted = softmax ke baad ki probabilities, target = one-hot (ya probability) — same shape
double crossEntropy(const Tensor& predicted, const Tensor& target);
Tensor crossEntropyGrad(const Tensor& predicted, const Tensor& target);

} // namespace Loss

// ============================================================
//  nova::Ai::Sequential — layers ki line, SGD se train
//
//  Usage:
//      nova::Ai::Sequential model;
//      model.emplace<nova::Ai::Dense>(2, 4, 7);
//      model.emplace<nova::Ai::Activation>(nova::Ai::ActivationType::Tanh);
//      model.emplace<nova::Ai::Dense>(4, 1, 11);
//      model.emplace<nova::Ai::Activation>(nova::Ai::ActivationType::Sigmoid);
//
//      for (int step = 0; step < 5000; ++step) {
//          loss = model.trainStep(x, y, nova::Ai::LossType::MSE, 0.5);
//      }
//      auto pred = model.predict(x);
//      model.save("weights.json");
//      nova::Ai::Sequential loaded = nova::Ai::Sequential::load("weights.json");
//
//  Optimizer sirf plain SGD hai (koi momentum/adam nahi) — ye seekhne
//  aur demo ke liye kaafi hai.
// ============================================================
class Sequential {
public:
    Sequential() = default;

    Sequential& add(std::unique_ptr<Layer> layer);

    template <typename T, typename... Args>
    Sequential& emplace(Args&&... args)
    {
        return add(std::make_unique<T>(std::forward<Args>(args)...));
    }

    // ---- forward / backward ----
    Tensor forward(const Tensor& input);
    Tensor backward(const Tensor& gradOutput);          // gradInput wapas deta hai
    Tensor predict(const Tensor& input);

    // ek SGD step: forward -> loss -> backward -> param update
    double trainStep(const Tensor& input, const Tensor& target, LossType loss, double learningRate);
    double evaluate(const Tensor& input, const Tensor& target, LossType loss);

    std::size_t layerCount() const { return layers_.size(); }
    Layer* layer(std::size_t index);
    std::vector<Layer*> layers();
    std::size_t parameterCount() const;

    // ---- weights ----
    std::string toJson() const;
    static Sequential fromJson(const std::string& text);
    void save(const std::string& path) const;
    static Sequential load(const std::string& path);

private:
    std::vector<std::unique_ptr<Layer>> layers_;
};

} // namespace Ai
} // namespace nova
