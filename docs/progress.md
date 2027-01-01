# Progress — progress bar aur parallel task runner

Header: `#include <nova/Progress.hpp>`

Namespace: `nova::Progress`.

## Bar — determinate / indeterminate progress bar

```cpp
#include <nova/Progress.hpp>

nova::Progress::Bar bar(100, "download");
for (int i = 0; i < 100; ++i) {
    bar.advance();
    bar.draw();                 // "\r" + render()
}
bar.done("download complete");
```

`render()` ek **pure string** deta hai (koi terminal I/O nahi) — isliye test me
deterministic check hota hai. `draw()`/`done()`/`clear()` hi stdout par likhte hain.

| Method | Kya karta hai |
|---|---|
| `Bar(total = 0, label = "", width = 30)` | `total = 0` -> indeterminate |
| `setTotal(n)` / `set(n)` / `advance(by = 1)` / `reset(total)` | value control (value clamp hoti hai) |
| `setLabel(s)` / `setWidth(n)` / `setStyle(Style)` | look; `Style`: `Block`, `Ascii`, `Hash` |
| `setFill(filled, empty)` | apne khud ke bar chars |
| `setShowPercent/Count/Rate/Eta(bool)` | kya dikhana hai |
| `setColor(bool)` | colour tabhi jab terminal colour support kare |
| `render()` / `draw()` / `finish()` / `done(msg)` / `clear()` | output |
| `value()` / `total()` / `width()` / `finished()` / `indeterminate()` | state |
| `percent()` / `elapsedSeconds()` / `rate()` / `eta()` | numbers (`eta()` = -1 jab pata na ho) |

Render ka format: `[####------]  50% 5/10 12.5/s ETA 1.2s label`
(percent 3 char me right-aligned hai, isliye `" 50%"`).

Indeterminate mode (`total == 0`) me ek chhota segment `advance()` ke saath
aage badhta hai.

## TaskRunner — N named tasks, thread pool

```cpp
nova::Progress::TaskRunner runner(4);          // 0 = hardware_concurrency
runner.add("compile", []{ /* ... */ });
runner.add("test",    []{ /* ... */ });
runner.onTaskDone([](const nova::Progress::TaskResult& r) {
    std::cout << r.name << " -> " << nova::Progress::taskStatusName(r.status) << "\n";
});
auto results = runner.run();                   // block karta hai, order same rehta hai
std::cout << runner.summaryTable() << "\n";
```

| Method | Kya karta hai |
|---|---|
| `TaskRunner(threads = 0)` | worker count |
| `add(name, fn)` | task add karo (index = add order) |
| `setThreads(n)` / `onTaskDone(cb)` / `setCancelFlag(shared_ptr<atomic<bool>>)` | config |
| `run()` | sab chalao, `vector<TaskResult>` order me |
| `runAsync()` / `wait()` / `running()` | background me chalao |
| `cancel()` / `cancelled()` | flag set; jo task shuru nahi hua wo `Pending` reh jaata hai |
| `results()` / `result(name)` / `summaryTable()` / `clear()` | results |
| `taskCount()` / `threadCount()` / `doneCount()` / `failedCount()` | counters |

`TaskStatus`: `Pending`, `Running`, `Done`, `Failed`, `Cancelled`
(`taskStatusName()` string deta hai).

`TaskResult`: `name`, `status`, `error` (exception ka `what()`), `seconds`, `index`.

- Task jo exception throw kare -> `Failed`, baaki tasks chalte rehte hain.
- Callback **task ke worker thread** par chalta hai — shared data par lock
  lagana aapki zimmedari hai.
- `summaryTable()` ek `nova::Terminal::Table` (ASCII border) deta hai:
  `# | task | status | time | error`.

Chhota helper:

```cpp
auto results = nova::Progress::runTasks({{"a", fnA}, {"b", fnB}}, 2);
```

> Note: `nova::Log.hpp` me bhi ek simple `nova::ProgressBar` hai. Ye
> `nova::Progress::Bar` zyada options deta hai.
