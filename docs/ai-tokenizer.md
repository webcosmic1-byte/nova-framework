# Tokenizer (BPE + SentencePiece `.model`)

`nova::Ai::BpeTokenizer` (`include/nova/Ai/Tokenizer.hpp`) ek chhota tokenizer
hai jo teen tarah se ban sakta hai:

1. `train(corpus, vocabSize)` — apne corpus se BPE merges seekhta hai.
2. `fromVocabFile(path)` / `fromVocabText(text)` — SentencePiece ka **text**
   `.vocab` file (`piece<TAB>score` ya `piece<TAB>id`).
3. `fromSentencePieceModel(path)` / `fromSentencePieceBytes(bytes)` —
   SentencePiece ka **binary** `.model` file.

Teesra wala asli SentencePiece model padhta hai; isi ke liye Viterbi unigram
encoding hai.

## SentencePiece `.model` kya hai

Ye ek protobuf `ModelProto` hai (binary, `spm_train` ka output). Wire format ke
field numbers SentencePiece me stable hain:

```
ModelProto
  1  repeated SentencePiece  pieces
  2  TrainerSpec              (ignore)
  3  NormalizerSpec           (field 3 = add_dummy_prefix, bool)
  4  SelfTestData             (ignore)
  5  DenormalizerSpec         (ignore)

SentencePiece
  1  string piece      UTF-8 piece ("▁the", "<unk>", "<0x41>", ...)
  2  float  score      fixed32
  3  enum   type       1 NORMAL, 2 UNKNOWN, 3 CONTROL, 4 USER_DEFINED,
                       5 UNUSED, 6 BYTE
```

Piece ka **id** uske aane ka order hai (0 se shuru). Model khud `vocab_size` nahi
batata — piece count hi vocab size hai.

Nova apna chhota, safe protobuf reader use karta hai (varint, length-delimited,
fixed32/fixed64, anjaan fields skip). Koi protobuf library nahi chahiye. Kata
hua ya galat input `AiError` throw karta hai (khaali bytes, adhura varint,
length buffer se lambi, galat wire type, khaali piece, ek bhi piece na ho).

## Use kaise karein

```cpp
#include <nova/Ai/Tokenizer.hpp>

nova::Ai::BpeTokenizer tok =
    nova::Ai::BpeTokenizer::fromSentencePieceModel("spm.model");   // ya
// nova::Ai::BpeTokenizer tok = nova::Ai::BpeTokenizer::fromSentencePieceBytes(bytes);

auto out  = tok.encode("the cat");          // Tokenized{ids, tokens}
auto text = tok.decode(out.ids);            // "the cat"

tok.pieceCount();        // vocab size
tok.unkId();             // UNKNOWN piece ka id
tok.bosId();             // CONTROL "<s>" ka id, warna -1
tok.eosId();             // CONTROL "</s>" ka id, warna -1
tok.pieceScore(3);       // piece ka score (float)
tok.pieceType(8);        // PieceType enum ka int
tok.hasModel();          // scores wala model load hua hai?
tok.addDummyPrefix();    // NormalizerSpec.add_dummy_prefix
tok.setAddDummyPrefix(false);   // runtime par band bhi kar sakte hain

tok.save("spm.json");                        // scores/types bhi jaate hain
auto back = nova::Ai::BpeTokenizer::load("spm.json");   // wahi Viterbi wapas
```

Purana API (train / `encodeIds` / `toJson` / `fromJson` / `tokenId` /
`hasToken` / `addSpecial` / `setUnkId`) waise hi kaam karta hai.

## Encoding (Viterbi unigram)

Scores wala model load hone par `encode()` purani greedy/merge wali jagah
Viterbi segmentation karta hai:

1. Normalise: har space `' '` ko `▁` (U+2581) banaya jaata hai; agar
   `add_dummy_prefix` true hai to text ke shuru me ek `▁` lagta hai.
2. Text ko UTF-8 codepoints me todte hain (positions `0..n`).
3. DP: `best[i]` = position `i` tak pahunchne ka sabse zyada score.
   `i` se har aisa vocab piece jodte hain jo yahan se match kare — score
   `best[i] + piece_score`. Control / Unused / Unknown / Byte pieces
   segmentation me match nahi hote.
4. Jo codepoint kisi piece se nahi milta uske liye ek "unknown" edge hai jiska
   score `min_score - 10.0` hai (`min_score` = sabse kam score wala NORMAL /
   USER_DEFINED piece) — SentencePiece jaisa penalty. Backtrack me wo `unkId()`
   deta hai.
5. Tie par zyada score jeetta hai, barabar score par **lamba** piece jeetta hai
   (deterministic).
6. **Byte fallback:** agar model me BYTE pieces hain (`<0x41>` jaise) aur
   unknown codepoint ke saare bytes ke pieces maujood hain, to `<unk>` ki jagah
   wahi byte pieces diye jaate hain.
7. Khaali input -> khaali output.

Scores kam hote hain (jaise `-1.0`, `-2.5`), yaani zyada negative = kam
probability. BPE-style model (bade negative scores, NORMAL type) par bhi wahi
Viterbi theek chalta hai.

## Decoding

`decode(ids)`:

- ids ko pieces me jodta hai,
- `CONTROL` aur `UNUSED` pieces chhod deta hai (`<s>`, `</s>`),
- `BYTE` piece `<0xHH>` ko wapas us raw byte me badal deta hai,
- `▁` ko space banata hai aur shuru ka ek extra space hata deta hai.

Isliye `decode(encode(x).ids) == x` rehta hai jab tak text ke pieces model me
hain (ya byte fallback se ban sakte hain).

## Supported / not supported

Supported:

- `ModelProto` ke repeated `SentencePiece` pieces (piece + score + type) aur
  `NormalizerSpec.add_dummy_prefix`.
- `encode` / `encodeIds` / `decode`, unk handling, byte fallback, Viterbi.
- Vocab info: `pieceCount`, `unkId`, `bosId`, `eosId`, `pieceScore`,
  `pieceType`, `addDummyPrefix`.
- `save` / `load` / `toJson` / `fromJson` — model wale tokenizer ke scores aur
  types bhi JSON me jaate hain, isliye load ke baad wahi behaviour milta hai.

Not supported (jaan bujh kar chhoda hai):

- `TrainerSpec` ke details (model_type, byte_fallback flag, user_defined
  symbols, unk surface, etc.) — ignore hote hain. `byte_fallback` andaza
  BYTE pieces ke hone se hi lag jaata hai.
- Poora normalisation chain (NFKC, `nmt_nfkc`, remove_extra_whitespaces,
  escape_whitespaces). Sirf space -> `▁` aur dummy prefix hota hai.
- `SelfTestData` / `DenormalizerSpec` (skip).
- Koi asli `SentencePieceProcessor` jaisa trainer — training `train()` wali
  apni BPE hi hai.

## Tests

`tests/Ai/AiSentencePieceTest.cpp` — protobuf bytes haath se banata hai
(9 pieces: `<unk>`, `<s>`, `</s>`, `▁the`, `▁cat`, `▁`, `the`, `cat`, `<0x41>`)
aur load, encode, decode, unknown, byte fallback, `add_dummy_prefix = false`,
malformed input (`AiError`) aur save/load round-trip check karta hai. Sab
offline hai.
