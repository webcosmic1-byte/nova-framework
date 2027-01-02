# CI (GitHub Actions)

Do workflow hain, dono `.github/workflows/` me:

| File | Kab chalta hai | Kya karta hai |
|---|---|---|
| `ci.yml` | har `push`, har `pull_request`, aur manual (`workflow_dispatch`) | Ubuntu + Windows par configure → build → ctest → install check → artifacts upload |
| `release.yml` | `v*` tag push par | Windows/Linux/macOS teeno par build → `cmake --install` → per-OS zip → GitHub Release me attach |

## ci.yml

Matrix: `os: [ubuntu-latest, windows-latest]`, `fail-fast: false` (ek OS fail ho
to dusra band na ho).

Steps (order me):

1. `actions/checkout@v4`
2. **Configure** — `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`
3. **Build** — `cmake --build build --config Release`
4. **Artifacts upload karo** — `actions/upload-artifact@v4`
   - `name: nova-${{ matrix.os }}` (har OS ka apna artifact)
   - `path`: `build/**/*.exe`, `build/*`, `build/**/*.a`, `build/**/*.so`
     (Linux par binaries bina extension ke hote hain, Windows par `.exe`)
   - `if-no-files-found: ignore` — pattern na mile to job fail nahi hoti
   - `retention-days: 7` — artifact 7 din baad delete
5. **Test** — `ctest --test-dir build -C Release --output-on-failure --timeout 180`
6. **Install check** — `cmake --install build --config Release --prefix ./install-test`
   (yani install rules toote na)

### ctest timeout

`--timeout 180` — ek test ko 180 second (3 minute) milte hain, usse zyada lage
to ctest use fail mark kar deta hai. Tests khud CMakeLists.txt me
`add_test(NAME ... COMMAND ...)` se register hote hain; koi per-test `TIMEOUT`
property set nahi hai, isliye ye CLI timeout hi asli limit hai.

Poore job ka timeout GitHub ka default (6 ghante) hai — CI me configure+build
normal me kuch minute me ho jaata hai.

### Artifacts kahan milte hain

Actions run page → *Summary* → *Artifacts* section → `nova-ubuntu-latest.zip` /
`nova-windows-latest.zip`. Ye 7 din rehte hain.

## release.yml

Trigger: `v*` tag (jaise `git tag v0.2.2 && git push --tags`).

Matrix `include:` style me teen entries: `windows-x64`, `linux-x64`,
`macos-arm64`. Steps:

1. checkout → configure → build
2. `cmake --install build --config Release --prefix dist`
3. `dist` ko `nova-<name>.zip` me pack (`cmake -E tar cf ... --format=zip`)
4. `softprops/action-gh-release@v2` se zip ko GitHub Release me attach

Yani "har OS ke release binaries" ka kaam already release.yml karta hai —
ci.yml ke artifacts sirf debugging/CI ke liye hain.

`permissions: contents: write` isliye chahiye kyunki release me file attach karni hai.

## Naya job kaise add kare

`ci.yml` ke `jobs:` ke neeche ek naya sibling block (2-space indent):

```yaml
  lint:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4

      - name: clang-format check
        run: |
          sudo apt-get update && sudo apt-get install -y clang-format
          clang-format --version
```

Naye job ke liye dhyan rakho:

- `jobs:` ke andar har job ka indent 2 spaces, `steps:` ka 4, `- name:` ka 6.
  YAML me ek galat indent = poori CI red.
- Naya build job add kar rahe ho to matrix me `include:` use karo (release.yml
  jaisa) taaki `matrix.os` ke saath ek `name` bhi mile.
- Artifact upload karna hai to `actions/upload-artifact@v4` use karo (`v3` band ho
  chuka hai), aur `name:` unique rakho — same naam do jobs se conflict karta hai.
- wasm job add karna hai? Steps `docs/wasm.md` ke last section me hain.

## Local par CI jaisa run karna

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure --timeout 180
cmake --install build --config Release --prefix ./install-test
```

Windows par `-DCMAKE_BUILD_TYPE` ka asar nahi (multi-config generator hai),
isliye `--config Release` har command me diya jaata hai.
