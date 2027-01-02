# Ffmpeg (core)

Header: `#include <nova/Ffmpeg.hpp>` (ya alag-alag `nova/Ffmpeg/Command.hpp`, `Filters.hpp`,
`Probe.hpp`, `Job.hpp`, `Error.hpp`)

`nova::Ffmpeg` ffmpeg aur ffprobe ka patla wrapper hai — sab kuch `nova::Process` ke upar
bana hai, isliye **koi shell nahi** chalta, arguments seedhe `execvp`/`CreateProcess` ko
jaate hain (command injection ka sawaal hi nahi).

Do hisse hain:

| Hisse | Kya hai |
| --- | --- |
| **core** (ye doc) | `Command` (argv builder), `Filters` (filtergraph), `probe()`/`MediaInfo`, progress parsing, `Job` (background run) |
| **ops** | ready-made kaam: thumbnail, gif, audio extract, concat, trim, watermark, hls, ... |

```cpp
#include <nova/Ffmpeg.hpp>

using namespace nova::Ffmpeg;

Command cmd;
cmd.input("in.mp4")
   .output("out.mp4")
   .videoCodec("libx264").crf(23).preset("fast")
   .audioCodec("aac").audioBitrate("128k")
   .overwrite();

std::cout << cmd.toString() << "\n";   // log/debug ke liye
cmd.run();                             // chalao (fail par FfmpegError)
```

## ffmpeg install karo

Nova ke andar ffmpeg **nahi** aata — system me hona chahiye. `available()` batata hai ki
`ffmpeg` PATH me hai ya nahi.

| OS | Command |
| --- | --- |
| Ubuntu / Debian | `sudo apt update && sudo apt install ffmpeg` |
| Fedora / RHEL | `sudo dnf install ffmpeg` (RPM Fusion se) |
| macOS | `brew install ffmpeg` |
| Windows | `winget install Gyan.FFmpeg` ya `choco install ffmpeg` (phir naya terminal kholo) |
| Android/Termux | `pkg install ffmpeg` |

Check: `ffmpeg -version` aur `ffprobe -version` dono chalne chahiye (`ffprobe` ffmpeg ke
saath hi aata hai).

```cpp
nova::Ffmpeg::available();   // true/false (Process::which(binary()))
nova::Ffmpeg::version();     // "ffmpeg version 6.1.1 ..." — pehla line ("" agar nahi mila)
```

## Binary badalna

| API | Kaam |
| --- | --- |
| `binary()` / `setBinary("ffmpeg")` | ffmpeg ka naam/path (default `"ffmpeg"`) |
| `probeBinary()` / `setProbeBinary("ffprobe")` | ffprobe ka naam/path (default `"ffprobe"`) |
| `setRunner(fn)` | test seam — neeche dekho |
| `runner()` | abhi ka runner |

## Command — fluent argv builder

Har method ek flag jodta hai, aur flags **usi order me** argv me jaate hain jis order me
call kiye gaye. `args()` me binary aur output nahi hote; `argv()` me binary sabse pehle
aur output sabse aakhir me lagta hai (ffmpeg ka rule).

| Method | Flag |
| --- | --- |
| `input(path)` | `-i path` (kitne bhi input) |
| `output(path)` | aakhri positional arg (run time par lagta hai) |
| `format(f)` | `-f f` |
| `videoCodec(c)` / `audioCodec(c)` | `-c:v c` / `-c:a c` |
| `crf(n)` | `-crf n` |
| `preset(p)` | `-preset p` |
| `videoBitrate(b)` / `audioBitrate(b)` | `-b:v b` / `-b:a b` |
| `resolution(w, h)` | `-s WxH` |
| `fps(f)` | `-r f` |
| `pixelFormat(p)` | `-pix_fmt p` |
| `videoFilter(f)` / `audioFilter(f)` | `-vf f` / `-af f` |
| `filters(Filters)` | video ho to `-vf`, audio ho to `-af` (dono ho to dono) |
| `filterComplex(f)` | `-filter_complex f` |
| `map(spec)` | `-map spec` |
| `metadata(key, value)` | `-metadata key=value` |
| `noVideo()` / `noAudio()` | `-vn` / `-an` |
| `overwrite(on = true)` | `-y` / `-n` |
| `duration(sec)` | `-t sec` |
| `start(sec)` | `-ss sec` (output seek — input ke baad) |
| `frames(n)` | `-frames:v n` |
| `threads(n)` | `-threads n` |
| `movflagsFaststart()` | `-movflags +faststart` |
| `progress()` | `-progress pipe:1 -nostats -hide_banner` |
| `quiet()` | `-v error` |
| `arg(raw)` / `args(vector)` | koi bhi extra flag (bina badle) |

| Padhne ke liye | Kya deta hai |
| --- | --- |
| `args()` | `vector<string>` — binary ke bina, output ke bina |
| `outputPath()` | output path |
| `argv()` | `{binary, ...args, output}` — ready to run |
| `toString()` | shell-quoted command line (debug/log ke liye) |
| `run()` | chalao; fail par `FfmpegError` |
| `run(onProgress)` | chalao + progress lines parse karke callback |

```cpp
Command c;
c.input("a.mp4").output("b.mp4").noAudio().resolution(640, 360).overwrite();
c.argv();      // {"ffmpeg", "-i", "a.mp4", "-an", "-s", "640x360", "-y", "b.mp4"}
c.toString();  // "ffmpeg -i a.mp4 -an -s 640x360 -y b.mp4"
```

## Filters — filtergraph builder (chainable)

Video aur audio filters alag list me jaate hain, isliye `Command::filters(f)` dono flags
khud lagata hai.

| Method | Banata hai |
| --- | --- |
| `scale(w, h)` | `scale=w:h` |
| `scaleWidth(w)` | `scale=w:-2` (height aspect ratio se) |
| `scaleHeight(h)` | `scale=-2:h` |
| `crop(w, h, x = 0, y = 0)` | `crop=w:h:x:y` |
| `fps(f)` | `fps=30` |
| `format(pixFmt)` | `format=yuv420p` |
| `hflip()` / `vflip()` | `hflip` / `vflip` |
| `rotate(degrees)` | `rotate=<radians>` (API degrees leta hai, ffmpeg radians) |
| `trim(start, end)` | `trim=start=1:end=2.5` |
| `fade(start, duration, out = false)` | `fade=t=in:st=0:d=1` (`out=true` -> `t=out`) |
| `overlay(position = "10:10")` | `overlay=10:10` |
| `drawtext(text, options = "")` | `drawtext=text='...'[:options]` |
| `subtitles(srtPath)` | `subtitles=/path/sub.srt` |
| `add(raw)` | jo diya wahi (video list me) |
| `volume(factor)` | `volume=0.8` |
| `loudnorm()` | `loudnorm` (EBU R128) |
| `atempo(factor)` | `atempo=1.25` (0.5..2.0, bahar ki value clamp) |

| Padhne ke liye | Kya deta hai |
| --- | --- |
| `empty()` | dono list khaali? |
| `video()` / `audio()` | comma-joined string |
| `videoList()` / `audioList()` | `vector<string>` |
| `toString()` | dono ho to `"video=...,audio=..."`, ek hi ho to wahi |

Escaping:

- `drawtext()` text me `\ : ' , %` backslash se escape hote hain
  (`"Time: 10"` -> `text='Time\: 10'`).
- `subtitles()` / `escapeFilterArg()` me `\ : ' , ; [ ]` escape hote hain
  (Windows path `C:/subs/sub.srt` -> `subtitles=C\:/subs/sub.srt`).

```cpp
Filters f;
f.scale(1280, 720).fps(30).format("yuv420p").volume(0.8);
f.video();     // "scale=1280:720,fps=30,format=yuv420p"
f.audio();     // "volume=0.8"
f.toString();  // "video=scale=1280:720,fps=30,format=yuv420p,audio=volume=0.8"

Command c;
c.input("in.mp4").output("out.mp4").filters(f);   // -vf ... -af ... dono lag jaate hain
```

## Probe — ffprobe JSON se MediaInfo

| API | Kaam |
| --- | --- |
| `probe(path)` | ffprobe chalao: `-v error -print_format json -show_format -show_streams -i path` |
| `probeWithRunner(path, runner)` | wahi, par diye hue runner se (test ke liye) |
| `parseProbeJson(json, path = "")` | pure function — JSON se `MediaInfo` |
| `MediaInfo::ok()` | `duration > 0` ya koi stream hai |
| `MediaInfo::video()` / `audio()` | pehla video/audio stream (`nullptr` = nahi hai) |
| `MediaInfo::streamsOf("subtitle")` | us type ke saare streams |
| `MediaInfo::describe()` | `"mp4, 12.3s, 1280x720, h264, 29.97 fps, audio aac 48k stereo"` |

`MediaInfo` ke fields: `path`, `formatName`, `formatLongName`, `duration` (seconds),
`size` (bytes), `bitRate`, `streams`, `tags`, `raw` (poora ffprobe JSON).

`MediaStream` ke fields: `index`, `type` (`"video"`/`"audio"`/`"subtitle"`...), `codec`,
`codecLong`, `profile`, `pixelFormat`, `width`, `height`, `fps`, `sampleRate`, `channels`,
`bitRate`, `duration`, `tags`.

```cpp
const MediaInfo info = probe("clip.mp4");
std::cout << info.describe() << "\n";
if (const MediaStream* v = info.video()) {
    std::cout << v->codec << " " << v->width << "x" << v->height << " @ " << v->fps << " fps\n";
}
```

Notes:

- `fps` `avg_frame_rate` se aata hai (`"30000/1001"` -> 29.97); wo `"0/0"` ho to
  `r_frame_rate`.
- ffprobe numbers ko string me bhejta hai (`"duration": "12.345"`) — parser dono chalata hai.
- `format` me duration na ho to streams ka sabse lamba duration liya jaata hai.
- ffprobe fail ho (file nahi hai, exit != 0) ya output JSON na ho -> `FfmpegError`.

## Progress

`ffmpeg -progress pipe:1` ki output `key=value` lines hoti hain:

```
frame=120
fps=30.00
out_time_us=4000000
out_time_ms=4000000
out_time=00:00:04.000000
speed=1.5x
progress=continue
```

| API | Kaam |
| --- | --- |
| `parseProgressLine(line, totalDuration = 0)` | ek line se `Progress` |
| `parseProgressBlock(text, totalDuration = 0)` | poore output se ek `Progress` |
| `applyProgressLine(p, line, totalDuration = 0)` | maujooda `Progress` me line milao |

`Progress` ke fields: `seconds`, `frame`, `fps`, `speed` (`1.5` = realtime se 1.5x),
`bitrate`, `percent`, `done`.

**Zaroori baat — `out_time_ms` asal me MICROseconds hai** (ffmpeg ka purana bug:
`out_time_ms` aur `out_time_us` dono ek hi microsecond value dete hain). Isliye parser
dono ko `1e6` se divide karta hai, aur `out_time=HH:MM:SS.ffffff` ko sach maanta hai.

`percent` sirf tab nikalta hai jab `totalDuration` pata ho (`totalDuration > 0`).
ffmpeg khud koi percentage nahi deta, isliye:

```cpp
const MediaInfo info = probe("in.mp4");
const Progress p = parseProgressBlock(text, info.duration);   // percent 0..100
```

`progress=end` aane par `done = true` aur `percent = 100`.

```cpp
Command cmd;
cmd.input("in.mp4").output("out.mp4").videoCodec("libx264").progress();

cmd.run([](const Progress& p) {
    std::cout << p.seconds << "s  frame=" << p.frame << "  " << p.speed << "x\n";
});
```

## Job — background run

| API | Kaam |
| --- | --- |
| `Job::start(cmd, onProgress = nullptr)` | background thread me `cmd.run()` |
| `valid()` | koi job hai? |
| `running()` / `done()` | abhi chal raha / khatam |
| `progress()` | aakhri `Progress` (thread-safe copy) |
| `wait(timeoutMs = -1)` | `true` = khatam (`-1` = kabhi tak) |
| `cancel()` | cancel flag + thread join |
| `exitCode()` | process ka exit code (`-1` = abhi pata nahi) |
| `error()` / `stderrText()` | error message / ffmpeg ka stderr |

```cpp
Command cmd;
cmd.input("in.mp4").output("out.mp4").videoCodec("libx264").progress();

Job job = Job::start(cmd, [](const Progress& p) { std::cout << p.frame << "\n"; });

if (!job.wait(30000)) {          // 30 second me khatam nahi hua
    job.cancel();
}
std::cout << job.exitCode() << " " << job.error() << "\n";
```

Notes:

- `Job` **move-only** hai (copy nahi hota) — ek thread ka maalik ek hi `Job`.
- `onProgress` background thread se bulaya jaata hai — usme thread-safe kaam karo.
- `cancel()` **cooperative** hai: default runner (`nova::Process::run`) block karta hai,
  isliye `cancel()` process ke khatam hone tak join karta hai aur `error()` `"cancelled"`
  ho jaata hai. Turant maarna ho to apna `Runner` lagao jo `Process::Child::kill()` kar sake.
- Job ke `Progress::percent` ke liye total duration nahi pata hota (`0` rehta hai jab tak
  `progress=end` na aaye) — percent chahiye to `probe()` se duration nikaal ke
  `parseProgressBlock(text, duration)` use karo.

## Error handling

```cpp
try {
    cmd.run();
} catch (const nova::Ffmpeg::FfmpegError& e) {
    std::cerr << e.what() << "\n";        // "ffmpeg fail hua (exit code 1): Error opening output ..."
    std::cerr << e.exitCode() << "\n";    // process ka exit code (-1 = chala hi nahi)
    std::cerr << e.stderrTail() << "\n";  // ffmpeg ke stderr ka aakhri hissa (asli reason)
}
```

- `FfmpegError` `std::runtime_error` se aata hai, isliye `catch (const std::exception&)`
  bhi pakad leta hai.
- `what()` me stderr ka **aakhri** non-empty line hota hai (ffmpeg me asli error wahin hota hai).
- `stderrTail()` me stderr ke aakhri 2000 characters (`tailOf()`), poora dump nahi.
- ffmpeg chal hi na paye (binary PATH me nahi) to `exitCode() == -1`.

## Runner seam (tests offline)

`Runner` ek `std::function` hai:

```cpp
using Runner = std::function<ProcessResult(const std::vector<std::string>& args)>;
// args[0] = binary ka naam, baaki flags.  ProcessResult{exitCode, out, err}
```

```cpp
nova::Ffmpeg::setRunner([](const std::vector<std::string>& args) {
    // argv record karo, canned stdout/stderr do
    return nova::Ffmpeg::ProcessResult{0, "frame=10\nprogress=end\n", ""};
});
nova::Ffmpeg::setRunner(nullptr);   // wapas default: nova::Process::run(args[0], args[1..])
```

`Command::run`, `Command::run(onProgress)`, `probe()`, `version()` aur `Job` — sab isi seam
se guzarte hain, isliye **ffmpeg install kiye bina** poora module test ho jaata hai
(`tests/Ffmpeg/FfmpegCoreTest.cpp`).

## Example

```cpp
#include <nova/Ffmpeg.hpp>
#include <iostream>

int main() {
    using namespace nova::Ffmpeg;

    if (!available()) { std::cout << "ffmpeg install karo\n"; return 0; }

    Filters f;
    f.scale(1280, 720).fps(30).format("yuv420p");

    Command cmd;
    cmd.input("in.mp4").output("out_720p.mp4")
       .videoCodec("libx264").preset("fast").crf(23)
       .audioCodec("aac").audioBitrate("128k")
       .filters(f).movflagsFaststart().progress().overwrite();

    std::cout << cmd.toString() << "\n";
    std::cout << probe("in.mp4").describe() << "\n";

    Job job = Job::start(cmd, [](const Progress& p) { std::cout << p.seconds << "s\n"; });
    if (!job.wait(120000)) { job.cancel(); }
    std::cout << "exit=" << job.exitCode() << " error=" << job.error() << "\n";
    return 0;
}
```

Poora chalne wala example: `examples/ffmpeg_basic.cpp`.
