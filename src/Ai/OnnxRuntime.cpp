// ============================================================
//  src/Ai/OnnxRuntime.cpp — ONNX Runtime ka optional wrapper
//
//  NOVA_HAS_ONNXRUNTIME define ho to asli ORT use hota hai,
//  warna ek stub jo saaf-saaf "runtime available nahi hai" batata hai.
//  Isliye ye file dono haal me compile hoti hai.
// ============================================================

#include <nova/Ai/OnnxRuntime.hpp>

#if defined(NOVA_HAS_ONNXRUNTIME)
#include <onnxruntime_cxx_api.h>
#if defined(_WIN32)
#include <filesystem>
#endif
#endif

namespace nova {
namespace Ai {

#if defined(NOVA_HAS_ONNXRUNTIME)
namespace {

// ORT model path ka type platform ke hisaab se badalta hai: Linux/macOS par
// char, Windows par wchar_t (ORTCHAR_T). Isliye ek chhota converter.
#if defined(_WIN32)
std::wstring ortPath(const std::string& path)
{
    // Windows par ORT wide path leta hai; UTF-8 -> wide (filesystem hi theek
    // conversion karta hai, isliye usse hi karne dete hain)
    return std::filesystem::path(path).wstring();
}
#else
const std::string& ortPath(const std::string& path) { return path; }
#endif

} // namespace
#endif

// ---- Impl: asli runtime ho to ORT ka session, warna khaali ----

struct OnnxModel::Impl {
    bool loaded = false;
#if defined(NOVA_HAS_ONNXRUNTIME)
    std::unique_ptr<Ort::Env> env;
    std::unique_ptr<Ort::Session> session;
    std::vector<std::string> inputNames;
    std::vector<std::string> outputNames;
    std::vector<const char*> inputNamePtrs;
    std::vector<const char*> outputNamePtrs;
#endif
};

OnnxModel::OnnxModel() : impl_(std::make_unique<Impl>()) {}

OnnxModel::~OnnxModel() = default;

OnnxModel::OnnxModel(OnnxModel&& other) noexcept = default;

OnnxModel& OnnxModel::operator=(OnnxModel&& other) noexcept = default;

// ---- runtime ki jaankari ----

bool OnnxModel::runtimeAvailable()
{
#if defined(NOVA_HAS_ONNXRUNTIME)
    return true;
#else
    return false;
#endif
}

std::string OnnxModel::runtimeVersion()
{
#if defined(NOVA_HAS_ONNXRUNTIME)
    return OrtGetApiBase()->GetVersionString();
#else
    return "not available (build NOVA_HAS_ONNXRUNTIME ke bina hua)";
#endif
}

bool OnnxModel::loaded() const { return impl_ && impl_->loaded; }

void OnnxModel::unload()
{
    if (!impl_) return;
    impl_->loaded = false;
#if defined(NOVA_HAS_ONNXRUNTIME)
    impl_->session.reset();
    impl_->env.reset();
    impl_->inputNames.clear();
    impl_->outputNames.clear();
    impl_->inputNamePtrs.clear();
    impl_->outputNamePtrs.clear();
#endif
}

// ---- load ----

void OnnxModel::load(const std::string& path)
{
    if (path.empty()) throw AiError("OnnxModel::load: path khaali hai");
#if defined(NOVA_HAS_ONNXRUNTIME)
    try {
        unload();
        impl_->env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "nova");
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(1);
        // ORTCHAR_T: Linux/macOS par char*, Windows par wchar_t*
        const auto ortModelPath = ortPath(path);
        impl_->session = std::make_unique<Ort::Session>(*impl_->env, ortModelPath.c_str(), options);

        Ort::AllocatorWithDefaultOptions allocator;
        const std::size_t inputCount = impl_->session->GetInputCount();
        for (std::size_t i = 0; i < inputCount; ++i) {
            auto name = impl_->session->GetInputNameAllocated(i, allocator);
            impl_->inputNames.emplace_back(name.get());
        }
        const std::size_t outputCount = impl_->session->GetOutputCount();
        for (std::size_t i = 0; i < outputCount; ++i) {
            auto name = impl_->session->GetOutputNameAllocated(i, allocator);
            impl_->outputNames.emplace_back(name.get());
        }
        for (const std::string& name : impl_->inputNames) impl_->inputNamePtrs.push_back(name.c_str());
        for (const std::string& name : impl_->outputNames) impl_->outputNamePtrs.push_back(name.c_str());
        impl_->loaded = true;
    } catch (const Ort::Exception& error) {
        unload();
        throw AiError(std::string("OnnxModel::load: ORT error: ") + error.what());
    }
#else
    (void)path;
    throw AiError("OnnxModel::load: ONNX Runtime is build me available nahi hai "
                  "(CMake me -DNOVA_ENABLE_ONNXRUNTIME=ON karke configure karo — docs/ai-local.md dekho)");
#endif
}

std::vector<std::string> OnnxModel::inputNames() const
{
    if (!loaded()) throw AiError("OnnxModel::inputNames: pehle load() karo");
#if defined(NOVA_HAS_ONNXRUNTIME)
    return impl_->inputNames;
#else
    return {};
#endif
}

std::vector<std::string> OnnxModel::outputNames() const
{
    if (!loaded()) throw AiError("OnnxModel::outputNames: pehle load() karo");
#if defined(NOVA_HAS_ONNXRUNTIME)
    return impl_->outputNames;
#else
    return {};
#endif
}

// ---- run ----

std::map<std::string, Tensor> OnnxModel::run(const std::map<std::string, Tensor>& inputs) const
{
    if (!loaded()) throw AiError("OnnxModel::run: pehle load() karo");
#if defined(NOVA_HAS_ONNXRUNTIME)
    Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

    // Tensor (double) -> ORT ka float32 tensor
    std::vector<std::vector<float>> buffers;
    std::vector<std::vector<int64_t>> shapes;
    std::vector<Ort::Value> inputValues;
    buffers.reserve(inputs.size());
    shapes.reserve(inputs.size());
    inputValues.reserve(inputs.size());

    for (const std::string& name : impl_->inputNames) {
        const auto it = inputs.find(name);
        if (it == inputs.end()) {
            throw AiError("OnnxModel::run: input '" + name + "' missing hai");
        }
        const Tensor& t = it->second;
        buffers.emplace_back(t.data().begin(), t.data().end());
        std::vector<int64_t> shape;
        shape.reserve(t.rank());
        for (std::size_t d : t.shape()) shape.push_back(static_cast<int64_t>(d));
        shapes.push_back(std::move(shape));
        inputValues.push_back(Ort::Value::CreateTensor<float>(
            memoryInfo, buffers.back().data(), buffers.back().size(), shapes.back().data(),
            shapes.back().size()));
    }

    // ORT ka har exception yahan AiError me badal jaata hai (API ek hi tarah ka
    // error deti rahe — input missing, shape galat, output float32 na ho, etc.)
    try {
        std::vector<Ort::Value> outputs = impl_->session->Run(
            Ort::RunOptions{nullptr}, impl_->inputNamePtrs.data(), inputValues.data(), inputValues.size(),
            impl_->outputNamePtrs.data(), impl_->outputNamePtrs.size());

        std::map<std::string, Tensor> result;
        for (std::size_t i = 0; i < outputs.size() && i < impl_->outputNames.size(); ++i) {
            const auto info = outputs[i].GetTensorTypeAndShapeInfo();
            const std::vector<int64_t> shape = info.GetShape();
            std::vector<std::size_t> dims;
            dims.reserve(shape.size());
            for (int64_t d : shape) dims.push_back(static_cast<std::size_t>(d));
            if (dims.empty()) dims.push_back(1);
            const std::size_t count = info.GetElementCount();
            const float* data = outputs[i].GetTensorData<float>();
            std::vector<double> values(data, data + count);
            result[impl_->outputNames[i]] = Tensor(dims, values);
        }
        return result;
    } catch (const Ort::Exception& error) {
        throw AiError(std::string("OnnxModel::run: ORT error: ") + error.what());
    }
#else
    (void)inputs;
    return {};
#endif
}

} // namespace Ai
} // namespace nova
