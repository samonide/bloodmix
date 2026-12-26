# How it works

`bloodmix` is a single-binary port of Repomix 1.19.0 written in Blood, with a small C23 helper (`c_src/bloodmix_native.c`) for embedded lookup tables, executable `PATH` checks, and atomic file writes.

## Pipeline

1. **Config and CLI (`config.blood`, `main.blood`):** parses flags and loads JSON, JSONC, or JSON5 config files. Unsupported flags exit non-zero right away.
2. **Remote clone (`git_ops.blood`):** when `--remote` is passed, validates the URL and ref with no shell invocation and runs a shallow `git` clone. Remote config files are ignored.
3. **File discovery (`discover.blood`, `globby.blood`, `git_ignore.blood`, `ignore.blood`, `picomatch.blood`, `rx.blood`):** walks the target directories and applies default ignores, custom `--ignore`/`--include` globs, `.repomixignore`, `.gitignore`, `.git/info/exclude`, and `.ignore`.
4. **Read, binary check, and decode (`binary.blood`, `encoding.blood`, `jschardet.blood`):** checks file size, skips binary files (extension list plus 512-byte heuristic), strips BOMs, detects non-UTF-8 encodings, and decodes them with `iconv-lite` tables.
5. **Transforms (`transform.blood`):** applies `--remove-comments` (39 supported extensions), `--truncate-base64`, and `--remove-empty-lines`.
6. **Secret scan (`secret.blood`):** runs all 27 rules from `@secretlint/secretlint-rule-preset-recommend 13.1.0` plus comment filters (`secretlint-disable-line` / `disable-next-line`). Any scan error fails closed and excludes the file. Matched secret strings are never stored, logged, or printed.
7. **Sort and format (`sort.blood`, `output.blood`):** sorts paths directory-first in `en-US` bucket order (optionally by git change frequency), renders XML, Markdown, JSON, or plain text, counts tokens across multiple cores with `pulse` (`third_party/pulse/`), enforces `--token-budget`, and splits output if `--split-output` is set.
8. **Write (`assets.blood`, `c_src/bloodmix_native.c`):** writes to a sibling temp file and swaps it into place with `renameat2(..., RENAME_EXCHANGE)` on Linux (plain `rename` fallback if unsupported; in-place `O_NOFOLLOW` write for hardlinks or read-only directories).

## Module map (`src/`)

| File | Responsibility |
| --- | --- |
| `main.blood` | CLI entrypoint and orchestration. |
| `config.blood` | Schema, CLI flag parser, JSON/JSONC/JSON5 loader, and `--init`. |
| `discover.blood` | Directory walk matching Repomix's `searchFiles` pipeline. |
| `globby.blood` | Ignore-file reading, rebasing, pruning, and directory-to-glob expansion. |
| `git_ignore.blood` | Port of `ignore` 7.0.18 for `.gitignore`, `.ignore`, and `.repomixignore`. |
| `ignore.blood` | Default ignore list, `.git/info/exclude`, and custom `--ignore`/`--include` rules. |
| `picomatch.blood` | Port of `picomatch` 2.3.2 and `braces` 3.0.3 expansion. |
| `rx.blood` | Linear-time, ReDoS-safe regex compiler for patterns from ignore/glob matchers. |
| `binary.blood` | `maxFileSize`, extension and 512-byte binary heuristics, BOM and UTF-16 counting. |
| `encoding.blood` | Encoding detection order and `iconv-lite` SBCS/DBCS decoders. |
| `jschardet.blood` | Port of `jschardet` 4.1.0 language models and ranking rules. |
| `transform.blood` | Comment removal, base64 truncation, and empty-line removal. |
| `secret.blood` | 27 secretlint rules, allowlists, and comment-filter semantics. |
| `sort.blood` | `en-US` collation, directory tree builder, and git change-count sorting. |
| `git_ops.blood` | Git diffs, logs, and safe `--remote` shallow cloning. |
| `output.blood` | XML, Markdown, JSON, plain renderers, splitting, and token-count tree. |
| `assets.blood` | Bindings to `c_src/bloodmix_native.c` for embedded assets and atomic writes. |
| `bloodmix_tests.blood` | Unit and fixture tests (`blood test`). |

## How we check it against Repomix 1.19.0

- **Big public repositories:** packed with both tools (default and `--remove-comments`, secret check ON) and compared byte for byte with `cmp`. Tested sets include `rails`, `django`, `redis`, `godot`, `babel`, `cpython`, `blood`, `next.js`, `vuejs/core`, `express`, `prettier`, and `numpy`.
- **Option combinations:** `bench/parity.sh` checks 50 cases across all output styles (`xml`, `xml --parsable-style`, `markdown`, `json`, `plain`), line numbers, transforms, git diffs/logs, splitting, encodings, and stdin/stdout.
- **Random ignore setups:** generated trees with nested `.gitignore`, `.ignore`, `.repomixignore`, special folder names (`node_modules`, `coverage`, `flow-typed`, `dist`, `build`, `vendor`), symlinks, and varied `--include`/`--ignore` globs, compared file-for-file against Repomix.
- **Made-up secrets:** `bench/secret-corpus.mjs` runs 41 positive/negative cases plus `min-1`/`min`/`max`/`max+1` length boundaries across all 27 rules and EOF `disable-line`/`disable-next-line` edge cases.
