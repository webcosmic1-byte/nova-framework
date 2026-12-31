# AI media & data clients (Section F, part 3)

Nova ke `nova::Ai` namespace me **media/data API clients** — chat ke alawa jo
OpenAI-compatible endpoints roz kaam aate hain:

| client | endpoint | kaam |
|---|---|---|
| `EmbeddingsClient` | `POST /embeddings` | text -> vector (single + batch), `cosine()` |
| `SpeechClient` | `POST /audio/transcriptions` | STT: audio bytes -> text (multipart upload) |
| `SpeechClient` | `POST /audio/speech` | TTS: text -> audio bytes |
| `ImageGenClient` | `POST /images/generations` | prompt -> image (URL ya base64) |
| `ModerationClient` | `POST /moderations` | flagged + per-category scores |

```cpp
#include <nova/Ai/Embeddings.hpp>
#include <nova/Ai/Speech.hpp>
#include <nova/Ai/ImageGen.hpp>
#include <nova/Ai/Moderation.hpp>
```

Sab chaar `nova::Ai::AiConfig` lete hain — wahi config jo `AiClient` use karta
hai (base URL, api key, organization, retry, timeout). Isliye ek hi config ek
saath sab clients ko de sakte ho:

```cpp
nova::Ai::AiConfig config;
config.apiKey = "sk-...";
config.baseUrl = "https://api.openai.com/v1";   // ya http://127.0.0.1:11434/v1
config.timeoutSeconds = 60;
config.maxRetries = 2;

nova::Ai::EmbeddingsClient emb(config);
nova::Ai::SpeechClient     speech(config);
nova::Ai::ImageGenClient   images(config);
nova::Ai::ModerationClient mod(config);
```

> **Note:** `AiConfig::model` chat model ke liye hai. Media clients ka apna
> default model hota hai (`text-embedding-3-small`, `whisper-1`, `tts-1`,
> `dall-e-3`, `omni-moderation-latest`) aur wo `setModel()` se badalta hai.

Sab clients me:

- `setBaseUrl()` / `setApiKey()` / `setTimeoutSeconds()` / `setRetries()` —
  per-client override, warna `AiConfig` ki value.
- `setTransport(std::shared_ptr<nova::Ai::Transport>)` — network pluggable,
  isliye poora test suite bina internet ke chalta hai.
- `requestCount()` / `retryCount()` — kitni HTTP calls gayi, unme se kitni
  retry thi.
- retry wahi rule: **429 / 5xx / network error (status 0)** par exponential
  backoff, `Retry-After` header ho to wo, aur `AiConfig::maxRetries` se zyada
  nahi. Baaki 4xx par turant `nova::Ai::AiError`.
- har galti `nova::Ai::AiError` (`std::runtime_error`) — `e.status()` HTTP
  status (0 = network), `e.retryable()` true/false.

---

## 1. `EmbeddingsClient` — text se vector

```cpp
nova::Ai::EmbeddingsClient emb(config);
emb.setModel("text-embedding-3-small");    // default yahi
emb.setDimensions(256);                    // 0 = bhejo hi nahi (default)

// ek text
nova::Ai::EmbeddingResponse res = emb.embeddings("namaste duniya");
res.vectors[0];                            // std::vector<double>
res.usage.totalTokens;                     // is request ke tokens

// batch
auto batch = emb.embeddings({"pehla", "doosra", "teesra"});
batch.vectors.size();                      // 3

// shortcuts
std::vector<double> v = emb.embed("hello");
auto all = emb.embedBatch({"a", "b"});

// similarity
double sim = nova::Ai::EmbeddingsClient::cosine(batch.vectors[0], batch.vectors[1]);
```

Request body (OpenAI-compatible):

```json
{"model":"text-embedding-3-small","input":"namaste duniya"}
{"model":"text-embedding-3-small","input":["pehla","doosra"],"dimensions":256}
```

- ek input -> `input` **string**, ek se zyada -> `input` **array**.
- `EmbeddingResponse`: `vectors`, `usage` (`Usage`), `model`, `raw` (provider
  ka poora JSON).

### Per-call override — `EmbeddingRequest`

```cpp
nova::Ai::EmbeddingRequest opts;
opts.model = "text-embedding-ada-002";     // client ke model ko haraata hai
opts.dimensions = 128;
opts.encodingFormat = "float";             // "float" / "base64"
opts.user = "nova-test";
opts.extraBody["truncate"] = "END";        // extra JSON fields

auto res = emb.embeddings({"a", "b"}, opts);
```

### Ordering

Provider `data[]` me `index` deta hai (kabhi ulta). Client `index` ke hisaab se
stable-sort karta hai, isliye `vectors[i]` hamesha `texts[i]` ka hota hai.
Vector ki ginti input se match na kare to `AiError` throw hota hai.

### `cosine(a, b)`

- lambai alag ya khali vector -> `AiError`.
- zero vector -> `0.0` (throw nahi).
- same direction -> `1.0`, ulta -> `-1.0`, orthogonal -> `0.0`.

---

## 2. `SpeechClient` — STT aur TTS

```cpp
nova::Ai::SpeechClient speech(config);
speech.setSttModel("whisper-1");           // default
speech.setTtsModel("tts-1");               // default
speech.setVoice("alloy");                  // default
speech.setSttResponseFormat("json");       // json | text | srt | verbose_json | vtt
speech.setTtsFormat("mp3");                // mp3 | opus | aac | flac | wav | pcm
```

### STT — `transcribe(audioBytes, filename, language)`

```cpp
std::string wav = nova::File::readAll("sawaal.wav");
nova::Ai::TranscriptionResult tr = speech.transcribe(wav, "sawaal.wav", "hi");
tr.text;                 // "namaste, mausam kaisa hai?"
tr.language;             // verbose_json me aata hai
tr.durationSeconds;      // verbose_json me aata hai
tr.raw;                  // provider ka poora JSON

std::string sirfText = speech.transcribeText(wav, "sawaal.wav", "hi");
```

`POST /audio/transcriptions` par **multipart/form-data** jaata hai. Body hum
khud banate hain (`MultipartForm`), koi third-party dependency nahi:

```
Content-Type: multipart/form-data; boundary=----nova1a2b3c4d5e6f7a8b
--boundary
Content-Disposition: form-data; name="model"

whisper-1
--boundary
Content-Disposition: form-data; name="language"

hi
--boundary
Content-Disposition: form-data; name="response_format"

json
--boundary
Content-Disposition: form-data; name="file"; filename="sawaal.wav"
Content-Type: audio/wav

<audio ke bytes>
--boundary--
```

- `language` khali -> field hi nahi jaata (provider khud detect karega).
- `filename` se file ka `Content-Type` guess hota hai:
  `.wav` -> `audio/wav`, `.mp3` -> `audio/mpeg`, `.ogg` -> `audio/ogg`,
  `.m4a` -> `audio/mp4`, `.flac` -> `audio/flac`, `.webm` -> `audio/webm`,
  `.mp4` -> `video/mp4`, baaki -> `application/octet-stream`
  (`SpeechClient::audioContentType()`).
- `response_format` JSON wala (`json` / `verbose_json`) ho to jawab parse hota
  hai; `text` / `srt` / `vtt` ho to jawab ka poora body hi `text` ban jaata hai.

### TTS — `speak(text, voice, format)`

```cpp
std::string mp3 = speech.speak("namaste duniya", "alloy", "mp3");
nova::File::writeAll("jawab.mp3", mp3);    // seedha audio bytes

speech.speak("default voice aur format ke saath");   // voice/format khali -> client ki setting
```

`POST /audio/speech` par JSON:

```json
{"model":"tts-1","input":"namaste duniya","voice":"alloy","response_format":"mp3"}
```

Jawab binary audio hai — JSON parse nahi hota. Khali audio aaye to `AiError`.
Error wala jawab (4xx/5xx) JSON hota hai, isliye error message provider se hi
aata hai.

### `MultipartForm` — chhota builder

```cpp
nova::Ai::MultipartForm form;                       // random boundary
form.add("model", "whisper-1");
form.addFile("file", "a.wav", wavBytes, "audio/wav");

form.boundary();      // "----nova1a2b3c4d5e6f7a8b"
form.contentType();   // "multipart/form-data; boundary=----nova..."
form.body();          // poora body (CRLF ke saath)
```

`MultipartForm::makeBoundary()` naya unique boundary deta hai
(`"----nova"` + 16 hex).

---

## 3. `ImageGenClient` — prompt se image

```cpp
nova::Ai::ImageGenClient images(config);
images.setModel("dall-e-3");               // default
images.setSize("1024x1024");               // default
images.setCount(1);                        // default
images.setResponseFormat("b64_json");      // "url" / "b64_json"; khali = provider default

nova::Ai::ImageGenerationResponse res = images.generate("ek chhota neela haathi");
res.images[0].url;             // provider ne URL diya to
res.images[0].base64;          // provider ka raw b64_json text
res.images[0].bytes;           // base64 decode karke asli image bytes
res.images[0].revisedPrompt;   // model ne prompt badla ho to
res.images[0].hasUrl(); res.images[0].hasBytes();

// per call: prompt, size, n, model
auto big = images.generate("pahad par subah ki dhoop", "1024x1024", 2, "dall-e-2");

// shortcut: sirf image bytes (b64_json wale jawab ke liye)
std::vector<std::string> pngs = images.generateBytes("namaste", "256x256", 2);
```

Request body:

```json
{"model":"dall-e-3","prompt":"ek chhota neela haathi","n":1,"size":"1024x1024"}
{"model":"dall-e-3","prompt":"...","n":1,"size":"1024x1024","response_format":"b64_json"}
```

- `size`/`n` khali/0 -> client ki default setting; `model` khali -> client ka model.
- `response_format` tabhi jaata hai jab `setResponseFormat()` se set kiya ho.
- Base64 decode `nova::Base64` (Encoding module) se hota hai:
  `ImageGenClient::decodeBase64("SGVsbG8=") == "Hello"`. Galat base64 par
  `AiError`.
- `data[]` khali ho (provider ne koi image nahi di) to `AiError`.
- `generateBytes()` tab `AiError` deta hai jab provider ne `b64_json` ke bajaye
  sirf `url` diya ho.

---

## 4. `ModerationClient` — flagged + category scores

```cpp
nova::Ai::ModerationClient mod(config);
mod.setModel("omni-moderation-latest");    // default

nova::Ai::ModerationResult r = mod.moderate("tum bevakoof ho");
r.flagged;                                 // true/false
r.categoryScores["harassment"];            // 0.0 .. 1.0  (std::map<std::string,double>)
r.categories;                              // jo categories true aayi
r.topCategory();                           // "harassment" — sabse zyada score wali
r.topScore();                              // 0.87
r.score("hate");                           // na ho to 0.0
r.isCategory("harassment");                // flagged category list me hai?

// batch
nova::Ai::ModerationResponse all = mod.moderate({"hello", "dhamki"});
all.results[1].flagged;

// shortcut
bool bura = mod.isFlagged("dhamki");       // khali text -> false, bina network ke
```

Request body:

```json
{"model":"omni-moderation-latest","input":"tum bevakoof ho"}
{"model":"omni-moderation-latest","input":["hello","dhamki"]}
```

- `results[]` ki ginti input se match na kare to `AiError`.
- `categories` / `category_scores` na ho to bhi chalta hai (`topCategory()` `""`,
  `topScore()` `0.0`).
- `topCategory()` barabar score par map ka pehla (alphabetical) naam deta hai.

---

## 5. Errors aur retry

```cpp
try {
    mod.moderate("kuch");
} catch (const nova::Ai::AiError& e) {
    e.what();       // provider ka message (JSON error body se nikaala hua)
    e.status();     // HTTP status; 0 = network/transport fail
    e.retryable();  // 429 / 5xx / network -> true
}
```

| situation | kya hota hai |
|---|---|
| 429 / 5xx / status 0 | `AiConfig::maxRetries` tak retry (exponential backoff, `Retry-After` respect), phir `AiError` |
| 400 / 401 / 404 ... | turant `AiError`, `retryable()` false |
| 200 par JSON nahi (jahan JSON chahiye) | `AiError` |
| khali input / khali text | bina network ke `AiError` |

---

## 6. Transport pluggable — offline testing

```cpp
class FakeTransport : public nova::Ai::Transport {
public:
    nova::Ai::TransportResponse send(const nova::Ai::TransportRequest& req) override;
};

emb.setTransport(std::make_shared<FakeTransport>());
```

Default `nova::Ai::HttpTransport` (`nova::Http::Client` ke upar) hai. Har request
`TransportRequest` me poori URL, headers (`Authorization: Bearer ...` /
`x-api-key` provider ke hisaab se, `Content-Type`) aur body ke saath jaati hai —
isliye test me URL, headers aur body (JSON ya multipart) sab check ho jaate hain.

---

## 7. Files

| file | kya hai |
|---|---|
| `include/nova/Ai/Embeddings.hpp` | `EmbeddingsClient`, `EmbeddingRequest`, `EmbeddingResponse` |
| `include/nova/Ai/Speech.hpp` | `SpeechClient`, `MultipartForm`, `TranscriptionResult` |
| `include/nova/Ai/ImageGen.hpp` | `ImageGenClient`, `GeneratedImage`, `ImageGenerationResponse` |
| `include/nova/Ai/Moderation.hpp` | `ModerationClient`, `ModerationResult`, `ModerationResponse` |
| `src/Ai/Embeddings.cpp` | `/embeddings` client + `cosine()` |
| `src/Ai/Speech.cpp` | `/audio/transcriptions` + `/audio/speech` + multipart builder |
| `src/Ai/ImageGen.cpp` | `/images/generations` + base64 decode |
| `src/Ai/Moderation.cpp` | `/moderations` |
| `src/Ai/MediaCommon.hpp` | internal helper (URL, headers, retry, error) — public nahi |
| `tests/Ai/AiMediaTest.cpp` | poora offline test suite |
| `examples/ai_media.cpp` | chalta-phirta example |

## 8. Test

```bash
cmake --build build --target AiMediaTest -j8
./build/AiMediaTest        # ALL CHECKS PASSED
```

Test me internet nahi chahiye: request mapping (URL, headers, JSON body,
multipart body ka shape), response parsing, batch ordering, base64 decode,
error handling aur retry sab `FakeTransport` se — aur ek asli HTTP round trip
`nova::Http::Server` ke fake endpoint (`127.0.0.1:0`) par.
