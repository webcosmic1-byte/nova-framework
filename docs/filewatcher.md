# FileWatcher

Header: `#include <nova/File/FileWatcher.hpp>`

Polling based file change detection — koi OS API nahi, har platform par chalta hai.

```cpp
#include <nova/File/FileWatcher.hpp>

nova::FileWatcher watcher;
watcher.add("config.json");          // ek file
watcher.addDirectory("views");       // folder (recursive = true default)

for (const auto& event : watcher.poll()) {
    // event.type: Created / Modified / Deleted
    // event.path: kaunsi file
}

watcher.hasChanged("config.json");   // true / false
watcher.watchedCount();
watcher.remove("config.json");
watcher.clear();
```

`poll()` mtime + size compare karta hai. Apne loop me har frame/thoda time par
bulao — ya `watcher.pollFor(std::chrono::milliseconds(500))` se wait karke check karo.

`addDirectory(dir, false)` sirf usi folder ki files dekhta hai (andar ke folders nahi).
