# Benchmarks

Measured with **security check ON** for both `bloodmix` and `repomix 1.19.0`, and `REPOMIX_TOKEN_CACHE=0` so Repomix does not reuse cached token counts between runs.

The numbers below were taken shortly before release. A re-run of the 16-thread race on the release code gave the same picture: 18.46x (`bloodmix`), 14.54x (`blood`), and 80.93x (`next.js`), all byte-identical.

## Method

- Alternating runs of the standalone `bloodmix` release binary (~3.8 MB) and `repomix 1.19.0` via `bench/race.sh`.
- Same `-o` output path reused across runs to include overwrite cost.
- Wall time and peak RSS collected from Linux `wait4`.
- Output checked byte for byte with `cmp` (exit code 0 required).
- Token totals compared separately (tiny deltas on huge repos are explained in [differences.md](differences.md)).

## 16-thread Linux PC

**Machine:** Arch Linux x86_64, 16 threads, 13 GiB RAM, ext4 on NVMe, `clang 23.1.7`, `blood 0.0.23`, `/usr/bin/git` on `PATH`.

| Repository | Files Packed | Suspicious Excluded | Output Size | `bloodmix` Median | `repomix` Median | Speedup | `bloodmix` Peak RSS | `repomix` Peak RSS | Output `cmp` |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `bloodmix` (small) | 48 | 0 | 1.39 MB | 0.014 s | 0.254 s | 18.27x | 31.7 MiB | 189.1 MiB | Byte-identical |
| `blood` (medium, large files) | 7,452 | 9 | 227.2 MB | 0.279 s | 4.001 s | 14.32x | 693.4 MiB | 3,932.1 MiB | Byte-identical |
| `next.js` (large, many files) | 34,876 | 9 | 90.8 MB | 0.402 s | 32.490 s | 80.85x | 335.0 MiB | 2,242.7 MiB | Byte-identical |

Speedup range on this machine: **14.32x to 80.85x** with **5.7x to 6.7x** lower peak RSS. **81x is the top end on a large multi-file tree with 16 threads, not typical.**

Per-run wall times:
- `bloodmix`: `bloodmix` `0.015, 0.014, 0.014, 0.014, 0.014 s`; `blood` `0.275, 0.289, 0.274, 0.281, 0.279 s`; `next.js` `2.226, 0.401, 0.534, 0.402, 0.401 s`.
- `repomix`: `bloodmix` `0.254, 0.256, 0.254 s`; `blood` `4.031, 3.968, 4.001 s`; `next.js` `32.490, 32.339, 32.498 s`.

Token totals:
- `bloodmix`: `460,238` vs `460,238` (exact match).
- `blood`: `68,733,181` vs `68,733,184` (3-token delta, 0.000004%).
- `next.js`: `22,828,449` vs `22,828,533` (84-token delta, 0.00037%).

## 4-core Ubuntu 24.04 cloud machine

**Machine:** Ubuntu 24.04, 4 cores, 16 GB RAM, x86_64. Median of 5 runs, security check ON, wall time. Memory was not measured on this machine.

**10x to 20x faster on a 4-core cloud machine.**

| Repository | `bloodmix` Median | `repomix` Median | Speedup |
| --- | ---: | ---: | ---: |
| `express` | 0.058 s | 1.146 s | 20x |
| `vuejs/core` | 0.100 s | 1.733 s | 17x |
| `prettier` | 0.353 s | 5.871 s | 17x |
| `django` | 0.590 s | 7.684 s | 13x |
| `rails` | 0.574 s | 6.233 s | 11x |
| `numpy` | 0.460 s | 4.765 s | 10x |

## Standard CI runners (single runs)

Measured on standard GitHub runners against Repomix 1.19.0, 5 option sets per project, single runs (not medians). Speedups vary by project and flags, so do not expect 81x or a guaranteed 10x on smaller machines:

- **Linux x86_64 (2 cores):** 24 public projects, 120/120 outputs byte-identical, about **4x to 29x faster**. Builds verified on Arch, Fedora, Debian 13, Ubuntu 24.04, and Ubuntu 26.04.
- **Linux ARM64 (Ubuntu 24.04, `clang-19`):** `react`, `tokio`, and `curl`, 15/15 outputs byte-identical, about **4x to 18x faster**.
- **macOS 15 Apple silicon (stock `clang`):** `flask`, `zod`, `vite`, `react`, `tokio`, and `curl`, 30/30 outputs byte-identical, about **3x to 28x faster**.

## Verification checks

- **Edge cases (36 cases):** tested across Linux x86_64, Linux ARM64, and macOS 15 Apple silicon; only `no_commits` differs (where Repomix itself fails on a Git repo with no commits).
- **4-core cloud machine:** 14 public projects packed 3 ways, 42 of 42 outputs byte-identical to Repomix 1.19.0.
- **Options matrix:** 92 option combinations produced identical files.
- **16-thread PC:** 12 big projects byte-identical with and without `--remove-comments`.
- **Random ignore setups:** matched Repomix except on patterns where Repomix itself crashes with `ENOTDIR`.

## How to reproduce

The scripts expect Node.js, Python 3, `repomix 1.19.0` installed under `$BENCH_DIR/npm/node_modules/.bin/repomix` (default `~/.cache/bloodmix-bench`), and benchmark repos (`blood`, `next`) under `$BENCH_DIR`.

```bash
# Build release binary
blood build bloodmix.main --release -o bloodmix

# Run Blood unit tests
blood test

# 41-case secret detection corpus vs Repomix 1.19.0
node bench/secret-corpus.mjs

# 50-case byte-for-byte parity matrix vs Repomix 1.19.0
./bench/parity.sh

# Alternating speed and memory race (security check ON for both tools)
./bench/race.sh
```
