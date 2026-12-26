# bloodmix

Pack a whole code repository into one AI-ready file, fast.

`bloodmix` is a single-binary port of [Repomix](https://github.com/yamadashy/repomix) 1.19.0 (MIT) written in the [Blood](https://github.com/anomalyco/blood) programming language, with a small C23 helper (`c_src/bloodmix_native.c`) for embedded lookup tables and safe atomic writes.

If you paste code into Claude, ChatGPT, or Gemini, Repomix turns a repository into a single XML, Markdown, JSON, or plain-text file with token counts and secret scanning. `bloodmix` keeps the same output formats, flags, and 27 secretlint rules while using much less time and memory on Linux (x86_64, ARM64) and macOS (Apple silicon).

## Example output

Running `bloodmix` on a two-file folder (`README.md` and `src/math.js`):

```bash
bloodmix path/to/tiny-app --style xml --stdout
```

Output (abbreviated `file_summary` omitted here; full XML includes it):

```xml
<directory_structure>
src/
  math.js
README.md
</directory_structure>

<files>
This section contains the contents of the repository's files.

<file path="src/math.js">
// add two numbers
export function add(a, b) {
  return a + b;
}
</file>

<file path="README.md">
# Tiny App
Adds two numbers.
</file>

</files>
```

## Speed (secret check ON for both tools)

Numbers vary widely by hardware, core count, repository shape, and flags. **81x is the top end on a large multi-file repo with 16 threads, not typical, and smaller runners are not guaranteed 10x.**

### Standard CI runners (single runs, 5 option sets per project, byte-identical to Repomix 1.19.0)

- **Linux x86_64 (2 cores):** about **4x to 29x faster** across 24 public projects (120/120 outputs byte-identical).
- **Linux ARM64 (Ubuntu 24.04):** about **4x to 18x faster** across `react`, `tokio`, and `curl` (15/15 outputs byte-identical).
- **macOS 15 Apple silicon (stock `clang`):** about **3x to 28x faster** across `flask`, `zod`, `vite`, `react`, `tokio`, and `curl` (30/30 outputs byte-identical).

### 16-thread Linux PC (`bloodmix` vs `repomix 1.19.0`, median wall time)

| Repository | Files | Output Size | `bloodmix` | `repomix` | Speedup | Peak RAM (`bloodmix` / `repomix`) | Output `cmp` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `bloodmix` | 48 | 1.39 MB | 0.014 s | 0.254 s | 18.27x | 31.7 MiB / 189.1 MiB | Byte-identical |
| `blood` | 7,452 | 227.2 MB | 0.279 s | 4.001 s | 14.32x | 693.4 MiB / 3,932.1 MiB | Byte-identical |
| `next.js` | 34,876 | 90.8 MB | 0.402 s | 32.490 s | 80.85x | 335.0 MiB / 2,242.7 MiB | Byte-identical |

Peak memory was 5.7x to 6.7x lower on these runs.

### 4-core Ubuntu 24.04 cloud machine

**10x to 20x faster** than Repomix 1.19.0 (Ubuntu 24.04, 4 cores, 16 GB, x86_64, median of 5 runs, secret check ON; memory not measured there):

| Repository | `bloodmix` | `repomix` | Speedup |
| --- | ---: | ---: | ---: |
| `express` | 0.058 s | 1.146 s | 20x |
| `vuejs/core` | 0.100 s | 1.733 s | 17x |
| `prettier` | 0.353 s | 5.871 s | 17x |
| `django` | 0.590 s | 7.684 s | 13x |
| `rails` | 0.574 s | 6.233 s | 11x |
| `numpy` | 0.460 s | 4.765 s | 10x |

Full method, machine specs, and reproduction steps: [docs/benchmarks.md](docs/benchmarks.md).

## Install

Tested on Linux x86_64 (Arch, Fedora, Debian 13, Ubuntu 24.04 and 26.04), Linux ARM64 (Ubuntu 24.04), and macOS 15 on Apple silicon. Windows and Intel Mac are untested. Requires Blood `0.0.23` and `clang` 19 or newer on Linux (stock `clang` works on macOS 15).

```bash
# 1. Install Blood (review the script before running)
curl -fsSL https://raw.githubusercontent.com/anomalyco/blood/HEAD/tools/install/install.sh | sh -s -- --version 0.0.23
export PATH="$HOME/.blood/bin:$PATH"

# 2. Install clang 19+ (Ubuntu 24.04 example)
sudo apt install -y clang-19 curl git
export BLOOD_CC=/usr/bin/clang-19

# 3. Download and build the single ~3.8 MB binary
git clone https://github.com/samonide/bloodmix.git
cd bloodmix
blood build bloodmix.main --release -o bloodmix
```

Arch Linux steps, updating, uninstalling, and common errors: [docs/install.md](docs/install.md).

## Quick start

```bash
# Pack the current directory into repomix-output.xml (secret check ON)
./bloodmix

# Pack a folder as Markdown with line numbers and comments removed
./bloodmix path/to/repo --style markdown --output-show-line-numbers --remove-comments -o bundle.md

# Write to stdout instead of a file
./bloodmix path/to/repo --stdout

# Pack only files listed on stdin
git ls-files '*.ts' | ./bloodmix --stdin -o ts-only.xml

# Count tokens with cl100k_base and fail CI if over budget
./bloodmix path/to/repo --token-count-encoding cl100k_base --token-budget 100000

# Clone and pack a public remote repo (remote config ignored)
./bloodmix --remote owner/repo --remote-branch main -o remote.xml

# Split a large bundle into numbered files
./bloodmix path/to/repo --split-output 2mb -o bundle.xml
```

Full flag reference, config files, and ignore rules: [docs/usage.md](docs/usage.md).

## What's missing (v1)

`bloodmix` is not a full replacement for Repomix yet. Unsupported flags exit non-zero with a clear error:

- **Windows and Intel Mac are untested** (tested on Linux x86_64, Linux ARM64, and macOS 15 Apple silicon).
- **No `--compress`** (tree-sitter code compression).
- **No MCP server** (`--mcp`, `--sandbox`), **watch mode** (`-w/--watch`), or **skill generation** (`--skill-generate`, `-f/--force`).
- **No JS/TS config files** (`repomix.config.{js,mjs,cjs,ts,mts,cts}`). Use JSON, JSONC, or JSON5.
- **Refuses paths outside the project root** for `--include` / `include` (where Repomix allows them).
- **Includes a small C23 helper file** (`c_src/bloodmix_native.c`) for embedded tables, `PATH` checks, and atomic writes.
- **Token totals can differ slightly** on huge repos (for example, 3 out of 68.7M on `blood`) even when the packed output file is byte-identical.

Full list: [docs/differences.md](docs/differences.md).

## Docs

- [docs/install.md](docs/install.md): requirements, Ubuntu/Arch install, updates, uninstall, troubleshooting
- [docs/usage.md](docs/usage.md): all CLI flags, config files, ignore order, `--remote`, `--stdin`, splitting, CI budgets
- [docs/differences.md](docs/differences.md): everything that differs from Repomix 1.19.0
- [docs/benchmarks.md](docs/benchmarks.md): machines, method, final numbers, how to reproduce
- [docs/how-it-works.md](docs/how-it-works.md): pipeline, `src/` module map, and parity checks
- [CONTRIBUTING.md](CONTRIBUTING.md): build, test, and how to report a mismatch
- [SECURITY.md](SECURITY.md): private vulnerability reporting

## Credits

Built on the design and reference output of [Repomix](https://github.com/yamadashy/repomix) 1.19.0 (MIT) by Kazuki Yamada. Vendored and ported libraries are listed in [NOTICE](NOTICE), with full license texts in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

## License

MIT. See [LICENSE](LICENSE).
