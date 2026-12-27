# Argv

Header: `#include <nova/Argv.hpp>`

Command line arguments ka chhota parser.

```cpp
#include <nova/Argv.hpp>

int main(int argc, char** argv)
{
    nova::Argv args(argc, argv);          // ya nova::Argv args({"app", "--port", "9000"});

    args.program();              // "myapp"
    args.has("verbose");         // --verbose ya -v diya?
    args.value("port", "8080");  // --port 9000 / --port=9000 / -p 9000
    args.intValue("port", 8080);
    args.positional();           // jo bina flag ke hain
    args.command();              // pehla positional (subcommand jaisa)
    args.all();                  // saare tokens
    args.size();                 // positional ki ginti
}
```

Kya chalta hai:

- `--flag`, `-f` — boolean flag (`has()` true, `value()` khaali)
- `--key value`, `--key=value`, `-k value` — option with value
- `--` ke baad ka sab kuch positional
- kuch bhi missing ho to `false` / default — koi throw nahi

Environment variables ke liye `nova::Config::env("KEY", "default")`, `Config::setEnv`,
`Config::hasEnv` already hain (docs/config.md).
