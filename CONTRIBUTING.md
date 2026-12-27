# Contributing to Nova

Nova ek chhota C++17 framework hai — contributions welcome hain.

## Build & test

```bash
cmake --preset tests
cmake --build --preset tests
ctest --preset tests
```

Ya bina presets ke:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DNOVA_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Naya module ka pattern

Har naya module isi tarah rakha jaata hai:

- `include/nova/<Module>/<Class>.hpp` — public header (ya `include/nova/<Class>.hpp` agar ek hi class ho)
- `src/<Module>/<Class>.cpp` — implementation
- `tests/<Module>/<Class>Test.cpp` — self-check (`NOVA_TEST_MAIN` + `NOVA_CHECK_*` + `NOVA_TEST_END()`)
- `docs/<module>.md` — guide
- `examples/<module>_example.cpp` — chhota chalne wala example
- `CMakeLists.txt` me source add karo, `README.md` ki table me line, `docs/README.md` me link

## Code style

- C++17, `.clang-format` follow karo (`clang-format -i <file>`)
- 4 spaces indent, 110 column limit
- Comments Hinglish me hain — naye code me bhi Hinglish chalega
- Existing features mat hatao — fix karo ya naya add karo

## Pull request

- Ek PR me ek module / ek fix
- Test + docs + example saath me bhejo
- `ctest` sab pass ho, build me warning na aaye
