# Install

`bloodmix` is tested on **Linux x86_64** (Arch, Fedora, Debian 13, Ubuntu 24.04 and 26.04), **Linux ARM64** (Ubuntu 24.04), and **macOS 15 (Apple silicon)**. Windows and Intel Mac are untested.

## Requirements

- **Blood `0.0.23`** (pinned version used for builds and tests)
- **`clang` 19 or newer on Linux** (required because `c_src/bloodmix_native.c` uses C23 `#embed` to pack lookup tables into the binary), or **stock `clang` on macOS 15** (Apple Command Line Tools)
- **`git`** (only needed at runtime if you use `--remote` or git diff/log sorting)

## 1. Install dependencies

### Ubuntu 24.04 (x86_64 and ARM64)

Ubuntu 24.04 ships an older default `clang`, so install `clang-19` explicitly and point `BLOOD_CC` at it:

```bash
sudo apt update
sudo apt install -y clang-19 curl git
export BLOOD_CC=/usr/bin/clang-19
```

### Arch Linux

Arch Linux ships a recent `clang` (19+):

```bash
sudo pacman -S --needed clang curl git
```

### macOS 15 (Apple silicon)

Stock Apple `clang` from Xcode Command Line Tools supports `#embed` out of the box (no `BLOOD_CC` needed):

```bash
xcode-select --install
```

Confirm your compiler version is 19 or newer:

```bash
clang --version
# or on Ubuntu:
clang-19 --version
```

## 2. Install Blood `0.0.23`

Review the official installer script first, then install Blood:

```bash
curl -fsSL https://raw.githubusercontent.com/anomalyco/blood/HEAD/tools/install/install.sh | sh -s -- --version 0.0.23
export PATH="$HOME/.blood/bin:$PATH"
blood --version
```

Add `export PATH="$HOME/.blood/bin:$PATH"` (and `export BLOOD_CC=/usr/bin/clang-19` on Ubuntu 24.04) to your shell profile if you want them to persist.

## 3. Build `bloodmix`

Download the source and build it:

```bash
git clone https://github.com/samonide/bloodmix.git
cd bloodmix
blood build bloodmix.main --release -o bloodmix
```

This produces a single executable (`bloodmix`, about 3.8 MB) with all BPE vocabularies and encoding tables compiled in. You do not need to keep extra data files next to it.

Optionally move it onto your `PATH`:

```bash
install -m 755 bloodmix "$HOME/.local/bin/bloodmix"
```

## 4. Check that it works

```bash
./bloodmix --version
# 1.19.0

./bloodmix --help
```

To confirm it packs a folder cleanly:

```bash
./bloodmix . --stdout --no-files
```

## Updating

Pull the latest commits and rebuild:

```bash
git pull
blood build bloodmix.main --release -o bloodmix
```

If you copied the binary to `$HOME/.local/bin/bloodmix`, copy the new build over it with `install -m 755 bloodmix "$HOME/.local/bin/bloodmix"`.

## Uninstalling

Remove the binary (and the source folder if you cloned it):

```bash
rm -f "$HOME/.local/bin/bloodmix" ./bloodmix
```

If you only installed Blood for `bloodmix`, you can remove `$HOME/.blood`.

## Common errors

### `clang` is too old (`#embed` error)

`c_src/bloodmix_native.c` uses C23 `#embed`, which fails on `clang` 18 and earlier. Install `clang` 19 or newer and check `clang-19 --version` (or `clang --version`).

### `BLOOD_CC` is not set or points to the wrong compiler

If `clang` on your `PATH` is older than 19 but `clang-19` is installed, export `BLOOD_CC` before building:

```bash
export BLOOD_CC=/usr/bin/clang-19
blood build bloodmix.main --release -o bloodmix
```

### `libc.so.6: version 'GLIBC_...' not found` (copied binary)

On Linux, `bloodmix` links dynamically against `libc.so.6`. A binary built on a newer distro (for example Arch Linux) may fail to run on an older distro (for example Ubuntu 24.04). Build `bloodmix` on the target machine, or on a machine with a glibc version equal to or older than the target.

Check your system glibc version with:

```bash
ldd --version
```
