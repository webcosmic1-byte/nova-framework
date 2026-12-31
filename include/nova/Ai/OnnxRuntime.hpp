#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Ai/AiError.hpp>
#include <nova/Ai/Tensor.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  nova::Ai::OnnxModel — ONNX Runtime ka OPTIONAL wrapper
//
//  ONNX Runtime ek third-party C++ library hai. Ye build me by default
//  NAHI hota (macro NOVA_HAS_ONNXRUNTIME default off hai). Isliye:
//
//    - runtime na ho to bhi ye class compile hoti hai, API wahi rehti hai
//    - runtimeAvailable() -> false
//    - load() / run() -> saaf-saaf AiError: "ONNX Runtime is build me nahi hai"
//    - koi ORT header public header me nahi aata (pimpl ke peeche chhupe hain)
//
//  Enable karne ka tarika (CMake option — turnkey):
//      cmake -S . -B build -DNOVA_ENABLE_ONNXRUNTIME=ON \
//            -DONNXRUNTIME_ROOT=/path/to/onnxruntime-linux-x64-1.20.1
//  CMake khud onnxruntime_cxx_api.h + libonnxruntime dhoondhta hai, aur
//  NOVA_HAS_ONNXRUNTIME define karke PRIVATE link karta hai.
//  Detail: docs/ai-local.md (minimum ORT 1.16).
//
//  Usage (runtime ke saath):
//      nova::Ai::OnnxModel model;
//      if (nova::Ai::OnnxModel::runtimeAvailable()) {
//          model.load("model.onnx");
//          auto out = model.run({{"input", nova::Ai::Tensor::ones({1, 3})}});
//      }
// ============================================================
class OnnxModel {
public:
    OnnxModel();
    ~OnnxModel();
    OnnxModel(OnnxModel&& other) noexcept;
    OnnxModel& operator=(OnnxModel&& other) noexcept;
    OnnxModel(const OnnxModel&) = delete;
    OnnxModel& operator=(const OnnxModel&) = delete;

    // ---- runtime ki jaankari ----
    static bool runtimeAvailable();                       // NOVA_HAS_ONNXRUNTIME hai ya nahi
    static std::string runtimeVersion();                  // version string, warna "not available"

    // ---- model ----
    void load(const std::string& path);                   // runtime na ho to AiError
    void unload();
    bool loaded() const;

    std::vector<std::string> inputNames() const;
    std::vector<std::string> outputNames() const;

    // inputs: naam -> Tensor (values float32 me convert hoti hain)
    // outputs: naam -> Tensor
    std::map<std::string, Tensor> run(const std::map<std::string, Tensor>& inputs) const;

private:
    struct Impl;                                          // ORT headers sirf .cpp me
    std::unique_ptr<Impl> impl_;
};

} // namespace Ai
} // namespace nova
