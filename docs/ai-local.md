# AI — Local AI / ML layer (Section F, part 2)

Nova ka **local AI layer**: `nova::Ai` namespace ke pure-computation tools —
Tensor, matrix ops, BPE tokenizer, vector store, embedding store + RAG
helpers, dataset loader, ek chhota neural network, aur ONNX Runtime ka
optional wrapper.

Sab kuch **offline** chalta hai: koi network call nahi, koi API key nahi,
koi third-party dependency nahi (ONNX Runtime chhod ke, wo bhi optional).
Sirf C++17 stdlib + jo repo me pehle se hai (`nova::Json`, `nova::Random`,
`nova::Csv`, `nova::File`).

> Ye layer **LLM API client nahi** hai. HTTP client / chat completion wala
> hissa isse alag hai — dono ek hi `nova::Ai` umbrella ke neeche aate hain.

```cpp
#include <nova/Ai/Tensor.hpp>
#include <nova/Ai/Matrix.hpp>
#include <nova/Ai/Tokenizer.hpp>
#include <nova/Ai/VectorStore.hpp>
#include <nova/Ai/Rag.hpp>
#include <nova/Ai/Dataset.hpp>
#include <nova/Ai/NeuralNet.hpp>
#include <nova/Ai/OnnxRuntime.hpp>

// (umbrella header nova/Ai.hpp se bhi sab aa jaata hai)
```

Har galti `nova::Ai::AiError` throw karta hai — jo `std::runtime_error` hi
hai, isliye normal `catch (const std::exception&)` bhi pakad leta hai.

---

## 1. `nova::Ai::Tensor` — n-dimensional array

Contiguous `double` storage + shape + stride. Koi BLAS nahi, koi GPU nahi.

```cpp
using nova::Ai::Tensor;

Tensor t({2, 3}, 0.0);          // 2x3 zeros
t(0, 1) = 5.0;                  // element access
t.at({1, 2}) = 7.0;             // index list se
t.at(1);                        // flat index (row-major)
t.item();                       // size()==1 par hi

Tensor z = Tensor::zeros({3, 2});
Tensor o = Tensor::ones({2, 2});
Tensor f = Tensor::full({2, 2}, 3.5);
Tensor a = Tensor::arange(5);                        // 0 1 2 3 4
Tensor r = Tensor::random({4, 4}, -1.0, 1.0, 123);   // seed ke saath deterministic
Tensor m = Tensor::fromData({2, 3}, {1, 2, 3, 4, 5, 6});
```

### Shape / stride

| method | kya deta hai |
|---|---|
| `shape()` | `std::vector<std::size_t>` |
| `strides()` | row-major strides |
| `rank()` | kitne axes |
| `size()` | total elements |
| `dim(axis)` | us axis ki length |
| `empty()` | khaali hai? |

### Shape change

```cpp
m.reshape({3, 2});        // wahi size, nayi shape (size galat -> AiError)
m.transpose();            // saare axes ulte — 2-D me matrix transpose
m.transpose(0, 2);        // do axes swap
m.slice(0, 0, 1);         // axis 0 par [0, 1) — pehli row
```

### Arithmetic + broadcasting

```cpp
auto s = a + b;           // elementwise: + - * /
auto s2 = a * 2.0;        // scalar
a += 1.0;                 // in-place scalar
auto n = -a;              // unary minus
auto g = a.apply([](double x) { return x * x; });
```

Broadcasting numpy jaisa hi hai (right-aligned, dim 1 stretch hota hai):

| shapes | chalega? |
|---|---|
| `{2,3}` + `{3}` | haan (row broadcast) |
| `{2,3}` + `{2,1}` | haan (column broadcast) |
| `{2,3}` + `{2}` | nahi -> `AiError` |

### Reduce

```cpp
m.sum();  m.mean();  m.max();  m.min();   // poore tensor par -> double
m.sum(0);                                  // axis 0 par -> shape {3}
m.mean(1);                                 // axis 1 par -> shape {2}
m.max(0); m.min(0);
```

Axis wala reduce us axis ko **hata** deta hai (squeeze); 1-D par reduce
karne se shape `{1}` milti hai.

### Printing

```cpp
m.toString();              // "[2D 2x3] [[1, 2, 3], [4, 5, 6]]"
m.print(std::cout);
```

---

## 2. `nova::Ai::Matrix` — matrix / linear algebra helpers

Namespace `Matrix` ke free functions hain, Tensor par kaam karte hain:

```cpp
using namespace nova::Ai;

Tensor c  = Matrix::matmul(a, b);      // (m,k)x(k,n) -> (m,n)
Tensor id = Matrix::identity(3);
Tensor at = Matrix::transpose(a);      // 2-D
Tensor p  = Matrix::softmax(logits);   // last axis, numerically stable
std::size_t i = Matrix::argmax(x);     // flat
std::vector<std::size_t> ai = Matrix::argmax(x, 1);   // axis par
// argmax(x, axis) ka result squeezed shape ka flat index hai, original axis
// order me: shape {2,3,4}, axis=0 -> size 12, index j*4+k (transposed nahi)
double d  = Matrix::dot(a, b);
double n  = Matrix::norm(a);           // L2
Tensor inv = Matrix::inverse(a);       // Gauss-Jordan, singular -> AiError
Tensor sol = Matrix::solve(a, rhs);    // A x = b
```

- `matmul` 1-D vectors bhi leta hai: `(k) x (k,n) -> (n)`,
  `(m,k) x (k) -> (m)`, `(k) x (k) -> {1}` (dot product).
- rank > 2 -> `AiError` (batch matmul support nahi hai).
- `softmax` max subtract karke `exp` leta hai, isliye `{1000, 1001, 1002}`
  jaise logits par bhi overflow nahi hota.
- `inverse` / `solve` partial pivoting use karte hain; singular matrix
  (pivot < 1e-12) par `AiError`.

---

## 3. `nova::Ai::BpeTokenizer` — BPE tokenizer

SentencePiece jaisa simple scheme:

1. space ko `▁` (U+2581) marker bana dete hain,
2. har word pehle **UTF-8 codepoints** me tootta hai,
3. training me sabse zyada frequent adjacent pair merge hota jaata hai,
4. `merge rank` = jis order me merge hua; encode me sabse kam rank wala
   pair pehle merge hota hai.

```cpp
nova::Ai::BpeTokenizer tok;
tok.train(corpusText, 300);              // vocabSize (special tokens included)

nova::Ai::Tokenized out = tok.encode("the cat sat");
out.ids;                                 // std::vector<int>
out.tokens;                              // std::vector<std::string> (wahi, string me)
out.size();

tok.decode(out.ids);                     // wapas text
tok.encodeIds("the cat");                // sirf ids

tok.vocabSize();  tok.mergeCount();
tok.tokenId("the");                      // -1 = vocab me nahi
tok.token(3);                            // id -> string (bahar ho to AiError)
tok.hasToken("t");
tok.addSpecial("<pad>");
tok.setUnkId(0);                         // default 0 = "<unk>"
```

### Unknown tokens

Jo symbol vocab me nahi milta, wo `unkId()` par map ho jaata hai (default
0 = `<unk>`). `train()` pehle hi `<unk>`, `<s>`, `</s>` daal deta hai.

### Save / load (JSON)

```cpp
tok.save("bpe.json");
auto again = nova::Ai::BpeTokenizer::load("bpe.json");

std::string json = tok.toJson();          // {"type":"bpe","unk_id":0,
                                          //  "vocab":[...],"merges":[["a","b"],...]}
auto fromJson = nova::Ai::BpeTokenizer::fromJson(json);
```

### SentencePiece `.vocab` (TEXT) loader

```cpp
auto spm = nova::Ai::BpeTokenizer::fromVocabFile("spm.vocab");
// ya string se:
auto spm2 = nova::Ai::BpeTokenizer::fromVocabText("▁the\t-1.5\ncat\t-2.0\n<unk>\t0\n");
```

Do format support hote hain (format poore file me ek hi hota hai, pehli
line se decide hota hai):

| format | matlab |
|---|---|
| `piece<TAB>score` | score float (jaise `-1.5`) -> **id = line number** |
| `piece<TAB>id` | doosra column pura integer -> **wahi id** |

**Kya nahi hota:** SentencePiece ka binary `.model` file (protobuf) parse
nahi hota — uske liye protobuf schema chahiye hota, jo is layer me nahi
hai. Isliye `.model` ki jagah SentencePiece se export kiya hua text
`.vocab` use karo (`spm_export_vocab` ya `sentencepiece` ke
`--vocab_file` output).

`.vocab` se load hone par koi merge table nahi hota, isliye encode
**greedy longest-match** chalta hai: jitna lamba token vocab me milta hai
wo pehle liya jaata hai, warna ek codepoint `unk` ban jaata hai.

### Space handling

- `decode()` me `▁` wapas space ban jaata hai aur shuru ka ek extra space
  hata diya jaata hai (SentencePiece jaisa). Isliye `" hello"` encode karke
  decode karne par `"hello"` milta hai.
- Ek se zyada space bhi `▁` me convert hote hain, isliye `"a  b"` bhi
  round-trip ho jaata hai.

---

## 4. `nova::Ai::VectorStore` — in-memory vector index

```cpp
nova::Ai::VectorStore store;
store.add("doc1", {0.1, 0.9, 0.0}, {{"lang", "hi"}});   // metadata optional
store.add("doc2", {0.8, 0.1, 0.1});
store.add("doc1", {0.2, 0.8, 0.0});                     // wahi id -> replace

store.size();  store.empty();  store.dimension();
store.contains("doc1");
store.vector("doc1");          // std::vector<double>
store.metadata("doc1");        // std::map<std::string,std::string>
store.ids();
store.remove("doc2");          // true = hataya gaya
store.clear();
```

### Search

```cpp
auto hits = store.search({0.9, 0.1, 0.0}, 3);                    // cosine (default)
auto d    = store.search(q, 3, nova::Ai::Metric::Dot);
auto l2   = store.search(q, 3, nova::Ai::Metric::L2);

hits[0].id;        hits[0].score;        hits[0].metadata;
```

| metric | score | behtar |
|---|---|---|
| `Metric::Cosine` | cosine similarity | bada |
| `Metric::Dot` | raw dot product | bada |
| `Metric::L2` | Euclidean distance | chhota |

Tie par id se order hota hai (deterministic). Sab vectors ki length same
honi chahiye — pehli entry se dim fix ho jaati hai, uske baad alag length
`AiError`.

`VectorStore::similarity(a, b, metric)` se ek hi jodi ka score nikaal sakte ho.

### Persistence

```cpp
// 1) ek JSON document
store.saveJson("vectors.json");
auto a = nova::Ai::VectorStore::loadJson("vectors.json");

// 2) simple persistent file format
store.save("vectors.nvs");
auto b = nova::Ai::VectorStore::load("vectors.nvs");
```

`.nvs` format (line-based text):

```
NOVA-VECTORSTORE-1
<entry count>
{"id":"doc1","vector":[0.1,0.9,0.0],"meta":{"lang":"hi"}}
{"id":"doc2","vector":[0.8,0.1,0.1],"meta":{}}
```

Magic header galat ho, JSON toota ho, ya count match na kare -> `AiError`.

---

## 5. Embedding store + RAG helpers

### Chunking

```cpp
nova::Ai::ChunkConfig cfg;
cfg.chunkSize = 200;      // characters
cfg.overlap   = 40;       // do chunks ka overlap (characters)

auto chunks = nova::Ai::TextChunker::split(text, cfg, "doc-1");
// chunks[i].id    = "doc-1#0"
// chunks[i].docId, .index, .text, .start, .end
```

Chunk khatam karte waqt pehle **sentence boundary** dhoondha jaata hai
(`.`, `!`, `?`, `।`, newline), na mile to **space**, wo bhi na mile to hard
cut. Overlap `chunkSize/2` se bada ho to usse clamp kar diya jaata hai.
Chunk ke aage-pichhe ka whitespace trim hota hai.

`TextChunker::splitSentences(text)` alag se bhi available hai.

### EmbeddingStore

Embedder user deta hai — koi bhi `std::function<std::vector<double>(const std::string&)>`:

```cpp
nova::Ai::EmbeddingStore store(myEmbedder, cfg);

store.indexDocument("intro", "Nova ek C++ framework hai. ...");  // -> kitne chunks
store.indexText("ek aur document");      // docId auto: "doc-1", "doc-2", ...

store.chunkCount();  store.documentCount();  store.chunks();
store.embed("kuch text");                // embedder direct call

auto hits = store.search("framework kya hai?", 3);
// hits[i].chunk.text, hits[i].chunk.docId, hits[i].score
```

Chunk ka text, docId, index, offsets sab vector store ke metadata me
jaate hain, isliye `search()` seedha `Hit` deta hai.

### Context building

```cpp
nova::Ai::Rag::ContextBudget budget;
budget.maxChars    = 2000;      // 0 = koi char limit nahi
budget.maxTokens   = 0;         // 0 = koi token limit nahi
budget.separator   = "\n\n---\n\n";

std::string ctx = nova::Ai::Rag::buildContext(hits, budget);
std::string prompt = nova::Ai::Rag::buildPrompt("framework kya hai?", ctx);
```

`buildContext` budget ke andar chunks jodta hai; jo chunk poora fit nahi
hota use **chhod** deta hai (aadha-adhura chunk context me nahi jaata),
taaki next chhota chunk aa sake.

`buildPrompt` `Context:\n...\n\nQuestion: ...\nAnswer:` jaisa prompt
banata hai (context khaali ho to `Context:` block nahi aata).

Token ka andaza `Rag::estimateTokens(text)` se — whitespace se words ginti
hai (koi asli tokenizer nahi). `Rag::truncate(text, maxChars)` text ko
word boundary par kaat deta hai.

---

## 6. `nova::Ai::Dataset` — CSV / JSONL rows

Ek row = `std::map<std::string, nova::Json>`. CSV se aane wali values
string hoti hain (`getDouble` unhe number me badal deta hai), JSONL se
aane wali apne asli type me.

```cpp
auto ds = nova::Ai::Dataset::fromCsv("name,age\nRam,20\nSita,21\n");
auto d2 = nova::Ai::Dataset::fromCsvFile("data.csv");
auto d3 = nova::Ai::Dataset::fromCsv("1,2\n3,4\n", /*hasHeader=*/false);  // column1, column2, ...
auto d4 = nova::Ai::Dataset::fromJsonl("{\"a\":1}\n{\"a\":2}\n");
auto d5 = nova::Ai::Dataset::fromJsonlFile("data.jsonl");

ds.size();  ds.empty();  ds.columns();  ds.hasColumn("age");
ds.row(0);                       // const Row&
ds.getString(0, "name");         // "Ram"
ds.getString(1, "missing", "n/a");
ds.getDouble(0, "age");          // 20.0
ds.getDouble(1, "missing", -1.0);
```

### Batching / shuffle / split

```cpp
for (const auto& batch : ds.batches(32)) { ... }              // original order
for (const auto& batch : ds.batches(32, true, 42)) { ... }    // shuffled copy, seed 42

ds.shuffle(42);                  // in-place, seeded (replay ke liye)

nova::Ai::Dataset train, test;
ds.split(0.8, train, test, 42);  // pehle shuffle hota hai
ds.slice(1, 3);                  // rows [1, 3)
```

### Iteration

```cpp
for (const auto& row : ds) { ... }        // begin()/end()
ds.forEach([](std::size_t i, const auto& row) { ... });
```

### Output

```cpp
std::string jsonl = ds.toJsonl();        // ek line = ek object
ds.saveJsonl("out.jsonl");
```

CSV parsing `nova::Csv` par hi based hai (quoted fields, CRLF/LF, andar
newline — sab chalte hain).

---

## 7. `nova::Ai` — chhota neural network

Layers, activations, losses, forward/backward aur plain SGD. Ye demo aur
seekhne ke liye hai, production training ke liye nahi.

### Layers

| class | kya karta hai |
|---|---|
| `Layer` | base: `forward`, `backward`, `params`, `kind` |
| `Dense(in, out, seed)` | `y = x·W + b`, Xavier-uniform init |
| `Activation(type)` | `Relu`, `Sigmoid`, `Tanh`, `Softmax` |

`Dense` input `[batch, in]` ya `[in]` leta hai; output `[batch, out]` ya
`[out]`. Bias last axis par broadcast hota hai.

```cpp
nova::Ai::Dense dense(2, 1, 7);
dense.weights();  dense.bias();
dense.gradWeights();  dense.gradBias();       // backward ke baad bharte hain
dense.setWeights(Tensor::fromData({2, 1}, {1.0, 2.0}), Tensor::fromData({1}, {0.0}));
```

### Losses

```cpp
nova::Ai::Loss::mse(predicted, target);              // mean squared error
nova::Ai::Loss::mseGrad(predicted, target);
nova::Ai::Loss::crossEntropy(probs, oneHot);         // predicted = softmax ke baad
nova::Ai::Loss::crossEntropyGrad(probs, oneHot);
```

### Sequential

```cpp
nova::Ai::Sequential model;
model.emplace<nova::Ai::Dense>(2, 4, 7);
model.emplace<nova::Ai::Activation>(nova::Ai::ActivationType::Tanh);
model.emplace<nova::Ai::Dense>(4, 1, 11);
model.emplace<nova::Ai::Activation>(nova::Ai::ActivationType::Sigmoid);

Tensor x = Tensor::fromData({4, 2}, {0, 0, 0, 1, 1, 0, 1, 1});
Tensor y = Tensor::fromData({4, 1}, {0, 1, 1, 0});

double loss = 0.0;
for (int step = 0; step < 20000; ++step) {
    loss = model.trainStep(x, y, nova::Ai::LossType::MSE, 0.5);   // lr = 0.5
}
// loss < 0.1 — XOR seekh gaya

model.evaluate(x, y, nova::Ai::LossType::MSE);   // forward + loss, update nahi
Tensor pred = model.predict(x);
model.parameterCount();
```

`trainStep` = forward -> loss -> backward -> `param -= lr * grad`.
Optimizer sirf plain SGD hai (momentum / Adam nahi).

### Weights save / load

```cpp
model.save("weights.json");
auto loaded = nova::Ai::Sequential::load("weights.json");

std::string json = model.toJson();          // format: "nova-sequential"
auto fromJson = nova::Ai::Sequential::fromJson(json);
```

JSON me har layer ka `kind`, `Dense` ke liye `in`/`out` aur
`params.weights` / `params.bias` hote hain. Isse model **architecture bhi**
wapas ban jaata hai — sirf weights nahi.

---

## 8. `nova::Ai::OnnxModel` — ONNX Runtime wrapper (OPTIONAL)

ONNX Runtime ek third-party library hai jo is repo ke saath **nahi aati**.
Isliye wrapper aise likha gaya hai ki dono haal me compile ho:

| haalat | kya hota hai |
|---|---|
| `NOVA_ENABLE_ONNXRUNTIME=OFF` (default) — `NOVA_HAS_ONNXRUNTIME` defined nahi | class compile hoti hai; `runtimeAvailable()` -> `false`; `load()` / `run()` saaf `AiError` dete hain |
| `NOVA_ENABLE_ONNXRUNTIME=ON` — CMake ORT dhoondh ke `NOVA_HAS_ONNXRUNTIME` define karta hai + link karta hai | asli `Ort::Session` use hota hai |

```cpp
nova::Ai::OnnxModel::runtimeAvailable();   // true/false
nova::Ai::OnnxModel::runtimeVersion();     // "1.17.0" ya "not available (…)"

nova::Ai::OnnxModel model;
model.load("model.onnx");                  // runtime na ho -> AiError
model.loaded();
model.inputNames();  model.outputNames();
auto out = model.run({{"input", nova::Ai::Tensor::ones({1, 3})}});
model.unload();
```

ORT ke headers public header me nahi aate — `OnnxModel` ke andar pimpl
(`struct Impl`) hai, saara ORT code sirf `src/Ai/OnnxRuntime.cpp` me hai.
Input/output tensors `float32` me convert hote hain (Tensor `double`
rakhta hai).

### Enable karne ka tarika (turnkey — CMake option)

Ab sab kuch `CMakeLists.txt` me hai. Default OFF hai, isliye aam build me
koi ONNX Runtime dependency nahi aati (stub wahi rehta hai).

```bash
# 1) official release download karo (headers + libonnxruntime.so)
#    https://github.com/microsoft/onnxruntime/releases
#    e.g. onnxruntime-linux-x64-1.20.1.tgz  ->  extract kar lo
#
# 2) configure karte waqt ON karo aur root batao:
cmake -S . -B build -DNOVA_ENABLE_ONNXRUNTIME=ON \
      -DONNXRUNTIME_ROOT=/path/to/onnxruntime-linux-x64-1.20.1
cmake --build build -j
```

CMake kya karta hai (`NOVA_ENABLE_ONNXRUNTIME=ON`):

| step | detail |
|---|---|
| header | `find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h)` |
| library | `find_library(ONNXRUNTIME_LIBRARY onnxruntime)` |
| define | `target_compile_definitions(nova PUBLIC NOVA_HAS_ONNXRUNTIME=1)` |
| link | `target_link_libraries(nova PRIVATE ${NOVA_ORT_LIBRARY})` + include dir PRIVATE |
| version | header ka `ORT_API_VERSION` padha jaata hai; minimum **API 16 (ORT 1.16)** |
| nahi mila | `FATAL_ERROR` — message me install/download ka poora tarika likha hota hai |
| OFF | `Nova: NOVA_ENABLE_ONNXRUNTIME=OFF -> OnnxModel stub mode me` |

Variables jo aap set kar sakte ho (jo bhi pehle mile wahi use hota hai):

| variable | matlab |
|---|---|
| `ONNXRUNTIME_ROOT` | extracted release ka root (`include/` aur `lib/` iske andar). Cache variable ya environment variable — dono chalta hai |
| `ONNXRUNTIME_INCLUDE_DIR` | seedha `onnxruntime_cxx_api.h` wala folder |
| `ONNXRUNTIME_LIBRARY` | `libonnxruntime.so` / `onnxruntime.lib` ka poora path |
| `NOVA_ENABLE_ONNXRUNTIME` | ONNX Runtime wrapper on/off (default **OFF**) |
| `NOVA_FETCH_ONNXRUNTIME` | ON karo to configure ke waqt hi official GitHub release archive download ho jaata hai (default OFF, network chahiye) |
| `NOVA_ONNXRUNTIME_VERSION` | fetch karne wala version (default `1.20.1`) |

Agar aapke paas ORT pehle se nahi hai to ek line me:

```bash
cmake -S . -B build -DNOVA_ENABLE_ONNXRUNTIME=ON -DNOVA_FETCH_ONNXRUNTIME=ON
```

Ye `https://github.com/microsoft/onnxruntime/releases/download/v<ver>/onnxruntime-<os>-<arch>-<ver>.tgz`
(Windows par `.zip`) download karke `include/` + `lib/` khud use kar leta hai
(linux-x64, linux-aarch64, osx-x86_64, osx-arm64, win-x64). **Sirf** is case me
configure ke waqt network chahiye.

> **Minimum version:** ORT **1.16** (API version 16). Jis version ke saath ye
> verify hua hai: **1.20.1** (API version 20), Linux x64, GCC/Clang compatible
> (yahan zig/clang se build kiya gaya). Purana ORT mila to configure
> `FATAL_ERROR` de deta hai.
>
> **Kya kaam karta hai:** `load()`, `inputNames()`, `outputNames()`,
> `run()` (float32 inputs/outputs), `unload()`, move, aur saare error paths.
> `runtimeAvailable()` -> `true`, `runtimeVersion()` -> asli version (e.g.
> `1.20.1`). Model ka koi input missing ho to `AiError` aata hai; galat/na
> hone wali file par ORT ka exception pakad ke `AiError` me badal jaata hai.
>
> **Kya nahi:** string/int64 tensors (sirf float32), dynamic shapes ka koi
> khaas handling nahi, aur `run()` me diya hua extra input naam chup-chaap
> ignore ho jaata hai (jo naam model me hai wahi use hota hai).
>
> **Dhyan do:** `tests/Ai/AiMlTest.cpp` ka ONNX section **stub build** ke liye
> likha hai (`runtimeAvailable() == false` check karta hai), isliye
> `NOVA_ENABLE_ONNXRUNTIME=ON` wale build me wo section fail karega. Asli
> runtime wala coverage `tests/Ai/AiOnnxTest.cpp` me hai — wo dono haalat me
> chalta hai (embedded 120-byte ONNX model par load + run + unload).

---

## 9. Tests

`tests/Ai/AiMlTest.cpp` — `AiMlTest` target. CMake `tests/**` ko
`GLOB_RECURSE` karta hai, isliye naya test file khud udta hai.

```bash
cmake --build build --target AiMlTest -j8
./build/AiMlTest | tail -5
# Total: 328 checks | PASS: 328 | FAIL: 0
# ALL CHECKS PASSED
```

Kya cover hota hai:

| section | checks |
|---|---|
| Tensor | shape/stride/size, access, factories, reshape, transpose, slice, arithmetic, scalar ops, broadcasting (row + column), reduce (all + axis), printing, error cases |
| Matrix | matmul (2-D + 1-D + dim mismatch), identity, transpose, softmax (stability), argmax (flat + axis), dot, norm, inverse, solve, singular cases |
| BPE tokenizer | train, encode/decode round-trip, unknown token, JSON save/load, file save/load, `.vocab` text loader (score + id dono format), empty-vocab errors |
| Vector store | add/replace/remove/clear, cosine/dot/L2, top-k, metadata, dim errors, JSON round-trip, `.nvs` file round-trip |
| RAG | sentence split, chunking (size, overlap, sentence boundary), embedding store index/search, context budget (char + token), prompt |
| Dataset | CSV (header + bina header), JSONL, getString/getDouble, batching, seeded shuffle, train/test split, slice, iteration, JSONL round-trip |
| Neural net | Dense forward/backward (haath se verify), sab activations, losses, 2-class linear separation (< 0.1 loss), XOR (< 0.1 loss), weights save/load |
| ONNX | `runtimeAvailable() == false`, `runtimeVersion()`, `load()`/`run()`/`inputNames()` errors, unload, move |

Aur `tests/Ai/AiOnnxTest.cpp` — `AiOnnxTest` target (naya). Ye **dono** build
ke liye chalta hai:

- default (stub): `runtimeAvailable() == false`, `runtimeVersion()` me
  "not available", unloaded model par saare errors
- `NOVA_ENABLE_ONNXRUNTIME=ON`: `runtimeAvailable() == true`,
  `runtimeVersion()` asli version, embedded 120-byte ONNX model
  (`Add(input, {1,2,3})`) par `load()` + `inputNames()` + `outputNames()` +
  `run()` ({1,2,3} -> {2,4,6}) + missing-input error + `unload()` + move

```bash
cmake --build build --target AiOnnxTest -j8 && ./build/AiOnnxTest | tail -5
# stub build: Total: 10 checks | PASS: 10 | FAIL: 0
# ORT ON    : Total: 31 checks | PASS: 31 | FAIL: 0
```

Poora test binary ~3 second me khatam hota hai (XOR training sabse bhaari
hissa hai). Koi network call nahi.

---

## 10. Example

`examples/ai_local.cpp` — tensor + matmul, chhota tokenizer, vector store
search, RAG context, dataset batching, aur ek XOR network jo seekh jaata
hai. Build:

```bash
cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
./build/example_ai_local
```

---

## Design notes

- **Sab `double`.** float32 ki jagah double — API simple rehti hai aur
  numerical checks (1e-12 tolerances) theek chalte hain. ONNX boundary par
  hi float32 me convert hota hai.
- **Contiguous storage, row-major.** Stride field hai lekin views nahi —
  `transpose()`/`slice()` naya tensor banate hain (copy). Ye chhote tensors
  ke liye kaafi hai aur code simple rakhta hai.
- **Deterministic.** `Tensor::random`, `Dataset::shuffle`, `Dataset::split`
  aur `Dense` init sab seed lete hain, isliye test aur replay exact hote hain.
- **Koi hidden dependency.** `src/Ai/*.cpp` sirf stdlib + `nova::Json` /
  `nova::Random` / `nova::Csv` use karte hain. `NOVA_HAS_ONNXRUNTIME` ke
  bina koi third-party include nahi.
