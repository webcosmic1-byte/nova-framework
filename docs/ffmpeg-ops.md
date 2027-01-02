# Ffmpeg: convenience operations (`nova::Ffmpeg`)

Header: `#include <nova/Ffmpeg/Ops.hpp>`

Ye layer `nova::Ffmpeg::Command` (fluent argv builder) ke upar aam kaam ke
shortcuts deta hai — thumbnail, gif, audio nikaalna, trim, HLS, two-pass, concat.

**Har helper ek taiyaar `Command` lautata hai, khud nahi chalata.** Chalane ka
kaam aapka hai:

```cpp
#include <nova/Ffmpeg/Ops.hpp>

auto cmd = nova::Ffmpeg::thumbnail("clip.mp4", "thumb.jpg", 2.0, 320);
cmd.run();                                  // ffmpeg chalao (exit code / stderr)
std::cout << cmd.toString() << "\n";        // argv log ke liye
```

Do baatein sab commands me common hai:

- `-y` (overwrite) pehle se laga hota hai.
- `-ss` **hamesha `-i` se pehle** hota hai (input seek — fast aur keyframe par
  sateek), aur output hamesha aakhri positional argument hota hai.

Kyunki koi helper ffmpeg nahi chalata, `tests/Ffmpeg/FfmpegOpsTest.cpp` poora
offline chalta hai — wo sirf argv check karta hai.

## Saare helpers ek nazar me

| Helper | Kya karta hai | Khaas args |
|---|---|---|
| `transcode(in, out, opts)` | Sab kuch ek jagah: codec, quality, scale, fps, seek | `-c:v`, `-crf`/`-b:v`, `-preset`, `-vf scale=w:h`, `-r`, `-ss`, `-t`, `-movflags +faststart` |
| `toMp4(in, out)` | Web-friendly mp4 (libx264 + aac + faststart) | `-c:v libx264 -c:a aac -movflags +faststart` |
| `thumbnail(in, out, at, width)` | Ek frame ka thumbnail image | `-ss <at>` (input se pehle), `-vf scale=<w>:-2`, `-frames:v 1` |
| `extractFrame(in, out, at)` | Poora quality ek frame (png) | `-ss <at>`, `-frames:v 1` |
| `toGif(in, out, fps, width, start, duration)` | Animated GIF, sahi rang ke saath | `-filter_complex palettegen/paletteuse`, `fps=`, `scale=w:-1`, `-loop 0` |
| `extractAudio(in, out, copy)` | Sirf audio | `-vn`, aur `copy=true` par `-c:a copy` |
| `stripAudio(in, out)` | Video waise hi, audio hata do | `-c copy`, `-an` |
| `stripVideo(in, out)` | Audio waise hi, video hata do | `-c copy`, `-vn` |
| `resize(in, out, w, h)` | Naya size | `-vf scale=w:h` (0 ki jagah `-2`) |
| `compress(in, out, crf, preset)` | Chhoti file (default crf 28) | `-c:v libx264 -crf <n> -preset <p> -c:a aac` |
| `trim(in, out, start, end)` | `start` se `end` tak kaat lo | `-ss <start>` input se pehle, `-t <end-start>`, `-c copy` |
| `speed(in, out, factor)` | Tez/dheema (2 = dugna, 0.5 = aadha) | `-vf setpts=PTS/<f>`, `-af atempo=...` |
| `loudnorm(in, out)` | Audio loudness theek (EBU R128, -16 LUFS) | `-c:v copy`, `-af loudnorm=I=-16:TP=-1.5:LRA=11` |
| `watermark(in, img, out, pos)` | Logo video ke upar chipkao | do `-i`, `-filter_complex "[0:v][1:v]overlay=<pos>"`, `-c:a copy` |
| `burnSubtitles(in, srt, out)` | `.srt` video me jala do (burn-in) | `-vf subtitles=filename='<path>'` (path escape hota hai), `-c:a copy` |
| `hls(in, outDir, segSeconds)` | HLS playlist + `.ts` segments | `-f hls`, `-hls_time <n>`, `-hls_segment_filename outDir/segment_%03d.ts`, output `outDir/index.m3u8` |
| `writeConcatList(files, listPath)` | concat demuxer ki list file likhta hai | har line `file '<path>'`, `'` -> `'\''`; content wapas milta hai |
| `concat(files, out)` | Ek jaise clips jodo | `-f concat -safe 0 -i <temp list>`, `-c copy` |
| `mergeAudioVideo(video, audio, out)` | Alag video + alag audio ek file me | `-map 0:v -map 1:a -c copy` |
| `twoPassFirst(in, out, opts, prefix)` | 2-pass ka pehla pass (sirf stats) | `-pass 1`, `-passlogfile <prefix>`, `-an`, `-f null /dev/null` (Windows: `NUL`) |
| `twoPassSecond(in, out, opts, prefix)` | Doosra pass — asli output | `-pass 2`, `-passlogfile <prefix>`, audio + faststart |
| `twoPass(in, out, opts, prefix)` | Dono passes ek vector me | `{ twoPassFirst, twoPassSecond }` |

## TranscodeOptions

`transcode()` aur `twoPass*()` ek hi struct lete hai:

```cpp
struct TranscodeOptions {
    std::string videoCodec = "libx264", audioCodec = "aac";
    int crf = 23;  std::string preset = "medium";
    int width = 0, height = 0;        // 0 = original; dono set ho to scale filter
    double fps = 0;                   // 0 = original
    std::string videoBitrate, audioBitrate;   // videoBitrate set ho to -crf ki jagah -b:v
    bool faststart = true, noAudio = false, noVideo = false;
    double start = 0, duration = 0;   // 0 = poora
    std::vector<std::string> extraArgs;   // sabse aakhir me
};
```

`videoBitrate` set karne par `-crf` nahi jaata (ffmpeg me dono ek saath kaam
nahi karte). `preset` khaali string ho to flag hi nahi lagta.

## Examples

### Thumbnail

```cpp
// 2 second par, 320px chauda
auto t = nova::Ffmpeg::thumbnail("clip.mp4", "thumb.jpg", 2.0, 320);
t.run();
// ffmpeg -y -ss 2 -i clip.mp4 -vf scale=320:-2 -frames:v 1 thumb.jpg
```

### GIF

```cpp
// 1 second se 5 second tak, 15 fps, 480px chauda
auto g = nova::Ffmpeg::toGif("clip.mp4", "clip.gif", 15, 480, 1.0, 5.0);
g.run();
```

`toGif` ek hi `-filter_complex` me palette banata hai aur lagata hai
(`palettegen` + `paletteuse`), isliye rang feeke nahi aate.

### HLS

```cpp
#include <nova/File/FileSystem.hpp>

nova::FileSystem::createDirectories("hls_out");     // folder pehle banao
auto h = nova::Ffmpeg::hls("clip.mp4", "hls_out", 6);
h.run();
// playlist : hls_out/index.m3u8
// segments : hls_out/segment_000.ts, segment_001.ts, ...
```

### Two-pass (file size control)

```cpp
nova::Ffmpeg::TranscodeOptions opts;
opts.videoBitrate = "2M";
opts.audioBitrate = "128k";
opts.preset = "slow";

for (const auto& pass : nova::Ffmpeg::twoPass("clip.mp4", "final.mp4", opts, "fflog")) {
    pass.run();          // pehla pass null par likhta hai, doosra asli file
}
```

`-passlogfile` ka prefix dono passes me same hona chahiye — isliye helper use
parameter leta hai (default `ffmpeg2pass`).

### Concat

```cpp
std::vector<std::string> parts = {"part1.mp4", "part2.mp4", "part3.mp4"};
auto c = nova::Ffmpeg::concat(parts, "joined.mp4");
c.run();
// list file temp folder me banti hai: file 'part1.mp4' ...
```

Concat demuxer relative path ko **list file ki jagah** ke hisaab se samajhta
hai, aur list temp folder me banti hai — isliye poore path (`/home/.../part1.mp4`)
dena sabse safe hai. Khud ki list file chahiye to:

```cpp
std::string content = nova::Ffmpeg::writeConcatList(parts, "/path/list.txt");
// content = "file 'part1.mp4'\nfile 'part2.mp4'\nfile 'part3.mp4'\n"
```

### Trim aur speed

```cpp
// 2s se 10s tak, bina re-encode (keyframe par cut)
nova::Ffmpeg::trim("clip.mp4", "part.mp4", 2.0, 10.0).run();

// 2x tez — video setpts, audio atempo
nova::Ffmpeg::speed("clip.mp4", "fast.mp4", 2.0).run();
```

`atempo` ek baar me sirf 0.5–2.0 leta hai; usse bahar ke factor ke liye helper
chain bana deta hai (3x -> `atempo=2.0,atempo=1.5`, 4x -> `atempo=2.0,atempo=2`).

### Watermark aur subtitles

```cpp
nova::Ffmpeg::watermark("clip.mp4", "logo.png", "wm.mp4", "W-w-10:H-h-10").run();

// srt ka path filter me escape hota hai (: , ; [ ] \ aur ' )
nova::Ffmpeg::burnSubtitles("clip.mp4", "/home/me/subs.srt", "subbed.mp4").run();
```

## Dhyan rakhne wali baatein

- `stripAudio` / `stripVideo` / `trim` `-c copy` use karte hai (fast, koi
  quality loss nahi) — accurate re-encode chahiye to `transcode()` se karo.
- `twoPass` ka asli fayda bitrate mode me hai. `videoBitrate` khaali chhodne
  par wahi `-crf` jaata hai jo `transcode()` me jaata.
- `hls` folder khud nahi banata (`FileSystem::createDirectories` aapki zimmedari).
- `concat` temp folder me ek list file chhod jaata hai (naam `nova-concat-*.txt`);
  safai aapke upar hai.
- `speed` me `factor <= 0` ka matlab hai kuch nahi badla (`atempo=1`).
- Sab helpers `Command` lautate hai — `cmd.run()`, `Job::start(cmd)`,
  `setRunner()` wala test seam, sab waise hi kaam karte hai jaise haath se
  banaye gaye `Command` par.
