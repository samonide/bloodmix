# Contributing

Contributions, bug reports, and parity fixes are welcome. `bloodmix` is tested on **Linux x86_64**, **Linux ARM64**, and **macOS 15 (Apple silicon)** with Blood `0.0.23` and `clang` 19 or newer on Linux (stock `clang` on macOS 15). Windows and Intel Mac are untested. See [docs/install.md](docs/install.md) for setup details.

## Build

```bash
blood build bloodmix.main --release -o bloodmix
```

## Test

Run the unit tests:

```bash
blood test
```

If you have Node.js, Python 3, and Repomix `1.19.0` installed under `$BENCH_DIR/npm/node_modules/.bin/repomix` (default `~/.cache/bloodmix-bench`), you can also run the parity checks:

```bash
node bench/secret-corpus.mjs
./bench/parity.sh
```

## How to report a mismatch with Repomix

If `bloodmix` produces different output, different exit codes, or flags a different set of files than Repomix `1.19.0`, open an issue with:

1. **Repomix version** (this port targets `1.19.0`).
2. **Exact command** you ran for both `bloodmix` and `repomix`, plus any config file used.
3. **Smallest reproducing example:** a minimal folder layout or 2 to 5 files that trigger the mismatch, plus the expected vs actual output or exit code.
4. **Environment:** OS, CPU architecture, `blood --version`, `clang --version`, and `ldd --version`.

**Never paste real secrets, API keys, tokens, or private code in an issue.** Replace any secret-like string with a made-up placeholder that still triggers the bug.
