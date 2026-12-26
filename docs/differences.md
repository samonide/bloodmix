# Differences from Repomix 1.19.0

`bloodmix` aims to match Repomix 1.19.0 byte for byte on the features it supports. Below is everything that differs in v1.

## Not included in v1

Unsupported flags exit non-zero with a clear error message instead of being silently ignored.

- **Untested platforms:** Windows and Intel Mac are untested (tested on Linux x86_64, Linux ARM64, and macOS 15 Apple silicon).
- **Tree-sitter code compression (`--compress`, `output.compress`):** omitted to avoid bundling the tree-sitter C runtime and 17 language grammars.
- **MCP server (`--mcp`, `--sandbox`):** out of scope for v1.
- **Skill generation (`--skill-generate`, `--skill-project-name`, `--skill-output`, `-f/--force`):** out of scope for v1.
- **Watch mode (`-w/--watch`):** out of scope for v1.
- **JS/TS config files (`repomix.config.{js,mjs,cjs,ts,mts,cts}`):** use `.json`, `.jsonc`, or `.json5` instead. Config hooks (`input.processors`, `output.patterns`) are also unsupported.
- **Remote config trust (`--remote-trust-config`):** config files inside cloned remote repositories are always ignored for security.

## Deliberately different

- **Paths outside the project root are refused:** `--include` / `include` patterns that escape above the project directory (such as `../**`, `./../out/**`, or `src/../../out/*`) or absolute `--include` paths exit non-zero with an error. Repomix allows reading files outside the project. Patterns that stay inside the root (such as `lib/../lib/**`) still work.
- **Stricter detection for short Google (GCP) JSON keys:** Repomix passes `ext: "json"` (without a leading dot) to `@secretlint/secretlint-rule-gcp`, so it only catches GCP JSON keys long enough to trigger the generic private-key rule. `bloodmix` checks `filePath.ends_with(".json")`, so short GCP service account keys in `.json` files are flagged more strictly.
- **No crash on `--include a/**` when `a` is a file:** Repomix 1.19.0 throws `ENOTDIR` on cases like `--include a/**` or `{a,b}/**` where `a` or `b` is a regular file; `bloodmix` finishes cleanly without crashing.
- **Git repos with no commits (`--include-diffs` / `--include-logs`):** Repomix 1.19.0 exits with an error on a freshly initialized Git repository that has no commits; `bloodmix` finishes cleanly and packs the repository with empty diff/log sections.
- **`--include-empty-directories`:** no known differences from Repomix 1.19.0 remain.
- **Atomic output overwrites:** `c_src/bloodmix_native.c` writes to a sibling temp file and swaps it in with `renameat2(..., RENAME_EXCHANGE)` on Linux or `renamex_np(..., RENAME_SWAP)` on macOS so a failed write or `SIGKILL` mid-write does not corrupt an existing output file (plain `rename` fallback if unsupported). For hardlinked targets (`st_nlink > 1`) or writable files in a read-only directory, it writes in place with `O_NOFOLLOW`, matching Repomix.

## Small known differences

- **Small C23 helper file (`c_src/bloodmix_native.c`):** while the packer, scanner, tokenizer, and CLI are written in Blood, this small C23 file embeds the compressed vocabulary and encoding word lists (`#embed`), checks `access(X_OK)` for `git` on absolute `PATH` entries, and performs atomic writes.
- **Token totals can differ slightly on huge repos:** even when the packed output file is byte-identical, reported `Total Tokens` can differ by a tiny fraction on very large or Unicode-heavy repos (for example, 3 out of 68.7M on `blood`, 84 out of 22.8M on `next.js`, about 11 out of 1.0M on mixed-Unicode fixtures). On small/medium ASCII repos, totals match exactly.
- **Sorting locale is always `en-US`:** `src/sort.blood` implements US English UCA/CLDR bucket order (99.9637% pairwise agreement with Node's `en-US` `localeCompare` on 3,060 mixed-script names). Repomix follows the system locale. Remaining edge cases are emoji-vs-emoji category order, ligature expansions (`æ` -> `ae`, `œ` -> `oe`, `ß` -> `ss`, `…` -> `...`), and fine intra-script CJK weights.
- **`--remote` requires `git` on `PATH`:** Repomix can fall back to other methods when `git` is absent in some cases.
- **Comment removal quirks match Repomix:** `--remove-comments` ports `@repomix/strip-comments 2.6.0` plus SFC/CSS/YAML rules, so it cuts or keeps the same edge cases Repomix does.
- **Deferred ignore-control-file patterns:** patterns targeting `.gitignore`, `.ignore`, or `.repomixignore` are evaluated with our `picomatch 2.3.2` port (Repomix uses `minimatch` for those).
