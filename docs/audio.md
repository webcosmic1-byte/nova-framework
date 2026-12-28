# Audio (software mixer)

Header: `#include <nova/Game/Audio.hpp>` (ya sab ek saath: `#include <nova/Game.hpp>`)

Teen cheezein, ek hi header me — aur **koi OS audio device nahi**, koi external
library nahi, sirf C++17:

1. `nova::AudioClip` — float PCM samples (mono / stereo) + helpers.
2. `nova::AudioLoader` — WAV (RIFF/WAVE) PCM decode + 16-bit encode, `lastError()`.
3. `nova::AudioMixer` — voices, volume, equal-power pan, loop, 3D
   attenuation/pan, aur ek stereo buffer me `mix()`.

Sab deterministic hai: same input -> same output bytes, isliye test me sample
values seedha check hote hain.

| Type | Kya hai |
|---|---|
| `nova::AudioClip` (`nova::Sound`) | float samples (interleaved), `sampleRate`, `channels` |
| `nova::AudioLoader` | `loadWav`/`loadWavFile`, `writeWav`/`writeWavFile`, `lastError()` |
| `nova::AudioMixer` | voices + `mix()` (stereo interleaved out), 3D helpers |
| `nova::AudioVoice` | ek awaaz — clip, volume, pan, loop, cursor, position |
| `nova::AudioListener` | `position` + `right` vector |

## AudioClip — bas samples

```cpp
nova::AudioClip clip = nova::AudioClip::tone(440.0f, 0.5f);      // sine, mono, 44100 Hz
nova::AudioClip quiet = nova::AudioClip::silence(0.25f, 22050, 2); // 2 channel

clip.sampleRate;      // 44100
clip.channels;        // 1 ya 2
clip.frameCount();    // samples.size() / channels
clip.duration();      // seconds = frames / sampleRate
clip.valid();         // rate > 0, channels 1/2, samples theek
clip.sample(i, ch);   // bahar -> 0
clip.setSample(i, ch, value);
clip.resampled(22050);  // linear interpolation
```

Samples **-1.0 .. +1.0** me hote hain. mono me `samples = [f0, f1, ...]`,
stereo me interleaved `[L0, R0, L1, R1, ...]`.

Apne samples bhi de sakte ho:

```cpp
std::vector<float> data = {0.0f, 0.5f, -0.5f, 0.25f};
nova::AudioClip mine = nova::AudioClip::fromSamples(data, 44100, 1);
```

## WAV decode / encode

```cpp
nova::AudioLoader loader;

std::vector<std::uint8_t> bytes;
loader.writeWav(clip, bytes);                 // 16-bit PCM WAV

nova::AudioClip back;
if (loader.loadWav(bytes, back)) {            // bytes -> clip
    // back.sampleRate, back.channels, back.frameCount()
} else {
    std::cout << loader.lastError() << "\n";  // wajah yahan milti hai
}

loader.loadWavFile("beep.wav", back);         // file se
loader.writeWavFile(clip, "out.wav");         // file par
```

| Function | Matlab |
|---|---|
| `loadWav(bytes, out)` | RIFF/WAVE PCM bytes -> clip (`bool`) |
| `loadWavFile(path, out)` | file padh ke wahi kaam |
| `writeWav(clip, bytes)` | clip -> 16-bit PCM WAV bytes |
| `writeWavFile(clip, path)` | wahi bytes file me |
| `lastError()` | aakhri fail ki wajah (success par khaali) |
| `clearError()` | error saaf |

Decode kya karta hai:

- **8-bit unsigned** (128 = silence), **16 / 24 / 32-bit signed** LE
- **mono** aur **stereo**
- `fmt ` ke alawa doosre chunks (`LIST`, `fact`, ...) skip ho jaate hain, odd
  size chunk ka pad byte bhi sambhalta hai
- data chunk ka size file se bada bataya ho to jo bytes hain utne hi padhe jaate hain

Fail kab hota hai (`false` + `lastError()`): RIFF/WAVE magic nahi, `fmt ` ya
`data` chunk nahi, PCM ke alawa format tag (jaise 3 = float), 2 se zyada ya 0
channel, `sampleRate == 0`, `bitsPerSample` 8/16/24/32 se bahar, ya data chunk
me ek bhi frame na ho. Fail par `out` clip **chhua bhi nahi jaata** — purana
clip safe rehta hai.

### OGG / MP3 — nahi

OGG aur MP3 decode **nahi** hote. Unke liye decoder library chahiye hoti hai
(Vorbis / LAME / minimp3 ...), aur Nova me koi external library nahi hai.
API isliye **pluggable** hai: `AudioClip` bas float samples hai, to koi bhi
decoder (ya apna codec) samples bhar ke clip bana de — mixer ko farq nahi padta:

```cpp
std::vector<float> pcm = myOggDecoder(bytes);          // apna decoder
nova::AudioClip clip = nova::AudioClip::fromSamples(pcm, 44100, 2);
mixer.play(clip);
```

## AudioMixer — voices

```cpp
nova::AudioMixer mixer;                 // 44100 Hz stereo out
mixer.setMasterVolume(0.8f);            // 0..1

int id = mixer.play(clip, 1.0f, 0.0f, false);   // clip, volume, pan, loop
mixer.stop(id);
mixer.stopAll();
mixer.activeVoices();                   // kitni voice chal rahi hain

std::vector<float> out;
mixer.mix(out, 512);                    // 512 frames -> out.size() == 1024 (L,R,L,R...)
```

| Function | Matlab |
|---|---|
| `play(clip, volume, pan, loop)` | voice shuru — voice id wapas (invalid clip -> `kInvalidVoice` = 0) |
| `playAt(clip, position, volume, loop, minDist, maxDist)` | 3D voice |
| `stop(id)` / `stopAll()` | voice roko |
| `setVoiceVolume(id, v)` / `setVoicePan(id, p)` / `setVoicePosition(id, p)` | voice badlo (`bool`) |
| `setMasterVolume(v)` / `masterVolume()` | master gain (0..1 clamp) |
| `activeVoices()` | kitni voice zinda |
| `voices()` / `findVoice(id)` | voice list / ek voice (const) |
| `mix(float* out, frames)` | interleaved stereo buffer me mix |
| `mix(std::vector<float>& out, frames)` | wahi, vector resize karke |
| `sampleRate()` / `setSampleRate(rate)` | mixer ka output rate |

Rules:

- **`mix()` buffer ko overwrite karta hai** — pehle zero, phir sab voices. Aakhir
  me har sample `[-1, 1]` par clamp hota hai. Koi voice na ho to buffer zero.
- **Pan equal-power hai**: `left = cos(a)`, `right = sin(a)`, jahan
  `a = (pan + 1) * pi / 4`. Beech (pan 0) par dono `0.7071`, poora left par
  `(1, 0)`, poora right par `(0, 1)`. Isse volume beech me girta nahi.
- **Loop** — `loop = true` par clip khatam hone par shuru se chalu rehta hai.
- **Voice khatam** — jab cursor clip ke end se aage nikalta hai, voice `finished`
  ho jaati hai aur **mix ke ant me list se hat jaati hai**. (Bilkul clip ke
  end tak mix karne par voice abhi zinda rehti hai; agla frame use khatam karta
  hai.)
- **Sample rate** — clip ka `sampleRate` mixer se alag ho sakta hai: mixer
  `step = clipRate / mixerRate` ke saath **linear interpolation** se resample
  karta hai. Koi error nahi, koi restriction nahi — 22050 Hz ka clip 44100 Hz
  mixer me theek bajta hai (aur ulta bhi).
- Clip ki **copy** voice ke andar rehti hai (shared pointer), isliye original
  clip variable mar bhi jaye to voice chalta rehta hai.
- `mix()` ke baad bhi voice ka `cursor` aage badha hota hai — yani har frame
  512 frames mix karte jao, clip wahi se aage chalti hai.

## 3D sound

```cpp
mixer.setListenerPosition(nova::Vec3(0, 0, 0));   // sunne wala
mixer.setListenerRight(nova::Vec3(1, 0, 0));      // "right" kaunsi taraf hai
// ya dono ek saath:
mixer.setListenerOrientation(pos, right);

int id = mixer.playAt(clip, nova::Vec3(3, 0, 0), 1.0f, false, 1.0f, 12.0f);
//               clip,  position,              volume, loop, minD, maxD

// source ya listener hila -> dobara hisaab
mixer.setVoicePosition(id, nova::Vec3(1, 0, 0));
mixer.update3D();
```

- **Distance attenuation linear hai**: `distance <= minDistance` -> `1.0`,
  `distance >= maxDistance` -> `0.0`, beech me seedha line.
  `volume = baseVolume * attenuation` (`baseVolume` = play/playAt ke waqt diya
  volume). `maxDistance` se bahar voice chup rehti hai par **zinda** rehti hai —
  paas aa jaye to phir sunai deti hai.
- **Pan listener ke right vector se** aata hai: `source - listener` ko right par
  project karke distance se normalize — `-1..+1`. Bilkul saamne/peeche ho to pan 0.
- `update3D()` saari spatial voices ka volume + pan dobara nikalta hai. Baar-baar
  chalane se volume compound nahi hota (base se hi nikalta hai).
- 2D voices (`play()`) par `update3D()` ka koi asar nahi.
- `setListenerRight()` zero vector ignore karta hai; normalize khud kar leta hai.

Pure helpers (test ya apna hisaab):

```cpp
nova::AudioMixer::distanceAttenuation(5.5f, 1.0f, 10.0f);   // 0.5
nova::AudioMixer::panFromDirection(source, listenerPos, listenerRight);
nova::AudioMixer::equalPowerGains(0.0f, left, right);        // dono 0.7071
```

## Game loop ke saath

```cpp
nova::AudioMixer mixer;
nova::AudioClip boom = ...;              // WAV se ya apne decoder se

// ek frame:
mixer.setListenerPosition(camera.position);
mixer.update3D();
mixer.playAt(boom, enemy.position, 0.9f, false, 2.0f, 40.0f);

std::vector<float> out;
mixer.mix(out, 512);                     // out = 1024 floats (512 frames, L/R)
// ... apne device / file par bhej do
```

## Tips

- Ek hi clip ko baar-baar `play()` karna theek hai — voice uski copy rakhti hai,
  per-voice state (`cursor`, `volume`, `pan`) alag hoti hai.
- `mix()` ke output ko device ko dena ho to `out.data()` aur `frames * 2` floats
  hi bhejo (interleaved stereo, float32).
- 3D me `minDistance` itna rakho ki paas aane par clipping na ho; `maxDistance`
  se aage voice chup ho jaati hai, phir bhi memory me rehti hai — bahut zyada
  voices na banane dein, `stop()`/`stopAll()` use karo.
- WAV export se debug asaan hota hai: mix ke buffer ko
  `nova::AudioClip::fromSamples(out, mixer.sampleRate(), 2)` me daalo aur
  `writeWavFile` se likh do — phir kisi bhi player me sun lo.
- Sirf 16-bit PCM likha jaata hai (`writeWav`) — 8/24/32-bit sirf **padhe**
  jaate hain.
