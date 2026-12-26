# Log, Logger, sinks, ProgressBar, Spinner, Stopwatch

Header: `#include <nova/Log.hpp>`

## Simple use (nova::Log)

`nova::Log` default logger ke static shortcuts hain.

```cpp
#include <nova/Log.hpp>

nova::Log::setLevel(nova::LogLevel::Debug);
nova::Log::info("server started");
nova::Log::warn("slow query: 1200 ms");
nova::Log::error("something broke");
nova::Log::setFile("app.log");                // console + file dono
nova::Log::setPattern("{time} [{level}] {msg}");
nova::Log::flush();
```

Levels (low -> high): `Trace`, `Debug`, `Info`, `Warn`, `Error`, `Fatal`, `Off`.
Logger sirf tab likhta hai jab message ka level logger ke level se >= ho.

Macros (file + line ke saath):

```cpp
NOVA_LOG_INFO("user login");
NOVA_LOG_ERROR("failed: " + reason);
```

## nova::Logger — apna named logger

```cpp
nova::Logger& log = nova::Logger::get("db");
log.setLevel(nova::LogLevel::Debug);
log.setPattern("{time} [{level}] {name}: {msg}");
log.addSink(std::make_shared<nova::ConsoleSink>());
log.addSink(std::make_shared<nova::FileSink>("db.log", 1024 * 1024, 3));  // rotate
log.info("connected");
```

`Logger::get(name)`, `Logger::defaultLogger()`, `Logger::reset()`.
`setLevel`, `level`, `shouldLog`, `setPattern`, `pattern`, `addSink`, `hasFileSink`,
`clearSinks`, `sinkCount`, `log(level, msg, file, line)`, `trace/debug/info/warn/error/fatal`,
`flush`.

## Sinks

| Class | Kya karta hai |
|---|---|
| `ConsoleSink(bool color, bool useStderr)` | console par likhta hai; `setColor`, `setStderr`, `setAutoFlush` |
| `FileSink(path, maxBytes, maxFiles)` | file me likhta hai, size par rotate (`app.log` -> `app.log.1` ...); `path()`, `isOpen()`, `written()`, `bytes()` |
| `MemorySink` | lines memory me rakhta hai: `lines()`, `count()`, `last()`, `join(sep)`, `clear()` |

## Pattern placeholders

`{time}`, `{level}`, `{msg}`, `{name}`, `{file}`, `{line}`, `{thread}`
(default: `"{time} [{level}] {msg}"`).

Colours: `LogColor` enum + `logColorCode(c)`, `logColorize(text, c)`,
`logColorEnabled()`, `logSetColorEnabled(bool)`, `logSupportsColor()`.

## ProgressBar

```cpp
nova::ProgressBar bar(100, "download");
for (int i = 0; i < 100; ++i) bar.increment();
bar.finish();          // "100% 100/100"
```

`set(n)`, `increment(by)`, `finish()`, `reset(total)`, `setLabel`, `setColor`,
`value()`, `total()`, `width()`, `percent()`, `elapsed()`, `rate()`, `eta()`, `render()`.

## Spinner

```cpp
nova::Spinner sp("loading");
while (working) sp.tick();
sp.stop("done");
```

## Stopwatch

```cpp
nova::Stopwatch sw;
// ... kaam ...
sw.stop();
std::cout << sw.elapsed() << "s (" << sw.elapsedText() << ")\n";
```

`start()`, `stop()`, `reset()`, `running()`, `elapsed()`, `elapsedText()` (`"1.23s"`,
`"1m 2s"`, `"1h 2m 3s"`).

Example file: `examples/log_example.cpp`
