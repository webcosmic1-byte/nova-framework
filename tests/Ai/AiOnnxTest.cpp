// ============================================================
//  tests/Ai/AiOnnxTest.cpp — nova::Ai::OnnxModel ka dono-taraf test
//
//  Do haalat:
//    - NOVA_HAS_ONNXRUNTIME defined (CMake: -DNOVA_ENABLE_ONNXRUNTIME=ON)
//      -> asli ONNX Runtime ke saath: runtimeAvailable() true,
//         runtimeVersion() asli version deta hai, ek chhote asli model
//         par load() + run() + unload() chalte hain.
//    - defined nahi (default) -> stub: runtimeAvailable() false, load()/run()
//      saaf AiError dete hain.
//
//  Koi network nahi. Model bytes file me hi embedded hain (120 bytes).
// ============================================================

#include <nova/Ai/AiError.hpp>
#include <nova/Ai/OnnxRuntime.hpp>
#include <nova/Ai/Tensor.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <cmath>
#include <map>
#include <string>
#include <vector>

using namespace nova::Ai;

namespace {

// Ek chhota-chhota asli ONNX model (120 bytes, protobuf):
//   input  "input"  float32 [1, 3]
//   const  "w"      float32 [3] = {1.0, 2.0, 3.0}
//   output "output" = Add(input, w)   ->  [1, 3]
//   opset 13, ir_version 8
// onnx.helper se banaya gaya tha; repo me binary fixture rakhne ki zaroorat
// nahi isliye bytes yahan hi pade hain.
const unsigned char kTinyModelBytes[] = {
    0x08, 0x08, 0x3a, 0x6e, 0x0a, 0x17, 0x0a, 0x05, 0x69, 0x6e, 0x70, 0x75, 0x74, 0x0a, 0x01, 0x77,
    0x12, 0x06, 0x6f, 0x75, 0x74, 0x70, 0x75, 0x74, 0x22, 0x03, 0x41, 0x64, 0x64, 0x12, 0x09, 0x6e,
    0x6f, 0x76, 0x61, 0x5f, 0x74, 0x69, 0x6e, 0x79, 0x2a, 0x15, 0x08, 0x03, 0x10, 0x01, 0x22, 0x0c,
    0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x40, 0x40, 0x42, 0x01, 0x77, 0x5a,
    0x17, 0x0a, 0x05, 0x69, 0x6e, 0x70, 0x75, 0x74, 0x12, 0x0e, 0x0a, 0x0c, 0x08, 0x01, 0x12, 0x08,
    0x0a, 0x02, 0x08, 0x01, 0x0a, 0x02, 0x08, 0x03, 0x62, 0x18, 0x0a, 0x06, 0x6f, 0x75, 0x74, 0x70,
    0x75, 0x74, 0x12, 0x0e, 0x0a, 0x0c, 0x08, 0x01, 0x12, 0x08, 0x0a, 0x02, 0x08, 0x01, 0x0a, 0x02,
    0x08, 0x03, 0x42, 0x04, 0x0a, 0x00, 0x10, 0x0d,
};

std::string tinyModelBytes()
{
    return std::string(reinterpret_cast<const char*>(kTinyModelBytes), sizeof(kTinyModelBytes));
}

} // namespace

NOVA_TEST_MAIN("AiOnnxTest")
{
    // ============================================================
    //  1. runtime ki jaankari (build ke hisaab se)
    // ============================================================
    {
        NOVA_CHECK_FALSE(OnnxModel::runtimeVersion().empty());
#if defined(NOVA_HAS_ONNXRUNTIME)
        // CMake me NOVA_ENABLE_ONNXRUNTIME=ON -> asli ORT link hua hai
        NOVA_CHECK_TRUE(OnnxModel::runtimeAvailable());
        NOVA_CHECK_TRUE(OnnxModel::runtimeVersion().find("not available") == std::string::npos);
#else
        // default (stub) build
        NOVA_CHECK_FALSE(OnnxModel::runtimeAvailable());
        NOVA_CHECK_TRUE(OnnxModel::runtimeVersion().find("not available") != std::string::npos);
#endif
    }

    // ============================================================
    //  2. stub path: unloaded model par har call saaf error deta hai
    //     (runtime ho ya na ho — ye behaviour dono me same hai)
    // ============================================================
    {
        OnnxModel model;
        NOVA_CHECK_FALSE(model.loaded());
        NOVA_CHECK_THROWS(model.load(""));
        NOVA_CHECK_THROWS(model.run({}));
        NOVA_CHECK_THROWS(model.inputNames());
        NOVA_CHECK_THROWS(model.outputNames());
        NOVA_CHECK_NO_THROW(model.unload());
        NOVA_CHECK_FALSE(model.loaded());
    }

#if defined(NOVA_HAS_ONNXRUNTIME)
    // ============================================================
    //  3. ASLI runtime: embedded model load + run
    // ============================================================
    {
        nova::TempFile file("nova_onnx");
        file.write(tinyModelBytes());

        OnnxModel model;
        NOVA_CHECK_NO_THROW(model.load(file.path()));
        NOVA_CHECK_TRUE(model.loaded());

        const std::vector<std::string> ins = model.inputNames();
        const std::vector<std::string> outs = model.outputNames();
        NOVA_CHECK_EQ(ins.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(outs.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(ins.at(0), std::string("input"));
        NOVA_CHECK_STR_EQ(outs.at(0), std::string("output"));

        // Add(input, {1,2,3}) — {1,2,3} daalo to {2,4,6} aana chahiye
        std::map<std::string, Tensor> inputs;
        inputs["input"] = Tensor({1, 3}, std::vector<double>{1.0, 2.0, 3.0});
        std::map<std::string, Tensor> outputs = model.run(inputs);
        NOVA_CHECK_EQ(outputs.size(), static_cast<std::size_t>(1));
        const Tensor& y = outputs.at("output");
        NOVA_CHECK_EQ(y.rank(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(y.shape().at(0), static_cast<std::size_t>(1));
        NOVA_CHECK_EQ(y.shape().at(1), static_cast<std::size_t>(3));
        NOVA_CHECK_NEAR(y.data().at(0), 2.0, 1e-6);
        NOVA_CHECK_NEAR(y.data().at(1), 4.0, 1e-6);
        NOVA_CHECK_NEAR(y.data().at(2), 6.0, 1e-6);

        // model ka naam hi nahi diya -> saaf AiError (silently ignore nahi)
        NOVA_CHECK_THROWS(model.run({{"galat_naam", Tensor::ones({1, 3})}}));

        // unload ke baad wapas se unloaded
        model.unload();
        NOVA_CHECK_FALSE(model.loaded());
        NOVA_CHECK_THROWS(model.run(inputs));

        // galat file -> ORT ka exception pakda jaata hai, AiError me badal jaata hai
        OnnxModel bad;
        NOVA_CHECK_THROWS(bad.load("/kabhi_na_milne_wala/nahi_hai.onnx"));
        NOVA_CHECK_FALSE(bad.loaded());

        // move ke baad bhi kaam karta hai
        OnnxModel again;
        NOVA_CHECK_NO_THROW(again.load(file.path()));
        OnnxModel moved(std::move(again));
        NOVA_CHECK_TRUE(moved.loaded());
        NOVA_CHECK_EQ(moved.run(inputs).size(), static_cast<std::size_t>(1));
    }
#endif
}
NOVA_TEST_END();
