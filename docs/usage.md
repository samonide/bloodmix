# Usage

```bash
bloodmix [options] [directories...]
```

By default, `bloodmix` packs the current directory into `repomix-output.xml` with the secret check turned on (`enableSecurityCheck: true`) and token encoding `o200k_base`.

## All CLI flags

Every flag shown by `bloodmix --help`, with a short example.

### General

| Flag | Example | What it does |
| --- | --- | --- |
| `-v, --version` | `bloodmix --version` | Print Repomix compatibility version (`1.19.0`) and exit. |
| `-h, --help` | `bloodmix --help` | Print help text and exit. |
| `--verbose` | `bloodmix --verbose` | Print debug timing output. |
| `--quiet` | `bloodmix --quiet -o out.xml` | Suppress summary output on the console. |
| `--stdout` | `bloodmix --stdout` | Write packed output to stdout instead of a file. |
| `--stdin` | `git ls-files '*.ts' \| bloodmix --stdin` | Read file paths (one per line) from stdin. |
| `--copy` | `bloodmix --copy` | Copy the packed output to the system clipboard. |
| `--token-count-tree [threshold]` | `bloodmix --token-count-tree 500` | Show a file tree with token counts (optional min token threshold). |
| `--top-files-len <number>` | `bloodmix --top-files-len 10` | Number of largest files shown in the summary (default: `5`). |

### Output

| Flag | Example | What it does |
| --- | --- | --- |
| `-o, --output <file>` | `bloodmix -o bundle.xml` | Output file path. Use `-` for stdout. |
| `--style <type>` | `bloodmix --style markdown` | Format: `xml` (default), `markdown`, `json`, or `plain`. |
| `--output-file-path-style <style>` | `bloodmix --output-file-path-style cwd-relative` | Use `target-relative` or `cwd-relative` paths. |
| `--parsable-style` | `bloodmix --parsable-style` | Escape XML/format output for strict parsing. |
| `--output-show-line-numbers` | `bloodmix --output-show-line-numbers` | Prefix each line with its line number. |
| `--no-file-summary` | `bloodmix --no-file-summary` | Omit the file summary section. |
| `--no-directory-structure` | `bloodmix --no-directory-structure` | Omit the directory tree section. |
| `--no-files` | `bloodmix --no-files` | Omit file contents (useful for inspecting structure and counts). |
| `--remove-comments` | `bloodmix --remove-comments` | Strip comments from supported languages. |
| `--remove-empty-lines` | `bloodmix --remove-empty-lines` | Remove blank lines from supported files. |
| `--truncate-base64` | `bloodmix --truncate-base64` | Truncate long base64 data URIs and strings. |
| `--header-text <text>` | `bloodmix --header-text "Review API auth"` | Add custom text to the output header. |
| `--instruction-file-path <path>` | `bloodmix --instruction-file-path prompt.md` | Include custom instructions from a file. |
| `--split-output <size>` | `bloodmix --split-output 2mb` | Split output into numbered parts (e.g. `500kb`, `2mb`). |
| `--include-empty-directories` | `bloodmix --include-empty-directories` | List empty directories in the directory structure. |
| `--include-full-directory-structure` | `bloodmix --include src/** --include-full-directory-structure` | Show the full repo tree even when using `--include`. |

### Git

| Flag | Example | What it does |
| --- | --- | --- |
| `--no-git-sort-by-changes` | `bloodmix --no-git-sort-by-changes` | Disable sorting files by git change frequency. |
| `--include-diffs` | `bloodmix --include-diffs` | Include working tree and staged git diffs. |
| `--include-logs` | `bloodmix --include-logs` | Include git commit history. |
| `--include-logs-count <count>` | `bloodmix --include-logs --include-logs-count 20` | Number of commits to include (default: `50`). |

### Filtering

| Flag | Example | What it does |
| --- | --- | --- |
| `--include <patterns>` | `bloodmix --include "src/**,README.md"` | Comma-separated include globs. |
| `-i, --ignore <patterns>` | `bloodmix -i "**/*.test.ts,docs/**"` | Comma-separated ignore globs. |
| `--no-gitignore` | `bloodmix --no-gitignore` | Do not read `.gitignore` (or `.git/info/exclude`). |
| `--no-dot-ignore` | `bloodmix --no-dot-ignore` | Do not read `.ignore` files. |
| `--no-default-patterns` | `bloodmix --no-default-patterns` | Disable built-in default ignore list. |

### Remote, config, security, and tokens

| Flag | Example | What it does |
| --- | --- | --- |
| `--remote <url>` | `bloodmix --remote owner/repo` | Clone and pack a public git repository. |
| `--remote-branch <name>` | `bloodmix --remote owner/repo --remote-branch main` | Branch, tag, or commit to check out for `--remote`. |
| `-c, --config <path>` | `bloodmix -c custom.jsonc` | Load a JSON, JSONC, or JSON5 config file. |
| `--init` | `bloodmix --init` | Create `repomix.config.json` (add `--global` for global config). |
| `--no-security-check` | `bloodmix --no-security-check` | Disable secretlint scanning. |
| `--token-count-encoding <enc>` | `bloodmix --token-count-encoding cl100k_base` | `o200k_base`, `cl100k_base`, `p50k_base`, `p50k_edit`, or `r50k_base`. |
| `--token-budget <number>` | `bloodmix --token-budget 100000` | Exit non-zero if total tokens exceed `<number>`. |

## Config files (JSON, JSONC, JSON5)

Create a starter config with:

```bash
bloodmix --init
```

`bloodmix` reads `repomix.config.json`, `repomix.config.jsonc`, and `repomix.config.json5` (or any path passed with `-c`). JS/TS config files are not supported in v1.

Full working example (`repomix.config.json`, matching `--init`):

```json
{
  "$schema": "https://repomix.com/schemas/latest/schema.json",
  "input": {
    "maxFileSize": 52428800
  },
  "output": {
    "filePath": "repomix-output.xml",
    "style": "xml",
    "parsableStyle": false,
    "fileSummary": true,
    "directoryStructure": true,
    "files": true,
    "removeComments": false,
    "removeEmptyLines": false,
    "compress": false,
    "topFilesLength": 5,
    "showLineNumbers": false,
    "truncateBase64": false,
    "copyToClipboard": false,
    "includeFullDirectoryStructure": false,
    "tokenCountTree": false,
    "git": {
      "sortByChanges": true,
      "sortByChangesMaxCommits": 100,
      "includeDiffs": false,
      "includeLogs": false,
      "includeLogsCount": 50
    }
  },
  "include": [],
  "ignore": {
    "useGitignore": true,
    "useDefaultPatterns": true,
    "customPatterns": []
  },
  "security": {
    "enableSecurityCheck": true
  },
  "tokenCount": {
    "encoding": "o200k_base"
  }
}
```

## Ignore files and their order

`bloodmix` matches Repomix 1.19.0's ignore sources. A file is excluded if it matches any enabled layer:

1. **Built-in default ignore list** (disabled with `--no-default-patterns` or `ignore.useDefaultPatterns: false`).
2. **Custom patterns** from `-i` / `--ignore` and `ignore.customPatterns`.
3. **`.repomixignore`** files found at the root and in subdirectories.
4. **`.gitignore`** files (root and subdirectories) and **`.git/info/exclude`** (disabled with `--no-gitignore` or `ignore.useGitignore: false`).
5. **`.ignore`** files (disabled with `--no-dot-ignore`).

If `--include` (or `include`) is set, only matching paths are packed, and any pattern that escapes above the project root exits with an error.

## Remote repositories (`--remote`)

Clone and pack a public repository into a single file:

```bash
bloodmix --remote owner/repo --remote-branch main -o remote.xml
```

`git` must be installed on `PATH`. Config files inside remote repositories are always ignored for security (`--remote-trust-config` is unsupported and exits non-zero).

## Reading file lists from stdin (`--stdin`)

Pipe any list of relative file paths (one per line) into `bloodmix`:

```bash
git ls-files '*.ts' | bloodmix --stdin -o ts-only.xml
```

Empty lines are ignored. Secret scanning still runs by default unless you pass `--no-security-check`.

## Splitting large outputs (`--split-output`)

Split a large bundle into numbered parts (such as `part.1.xml`, `part.2.xml`) using sizes like `500kb` or `2mb`:

```bash
bloodmix path/to/repo --split-output 2mb -o part.xml
```

## Token budget in CI

Fail a CI step when the packed output exceeds a token limit:

```bash
bloodmix . --token-count-encoding cl100k_base --token-budget 100000 --quiet -o /tmp/bundle.xml
```

If total tokens are greater than `100000`, `bloodmix` exits non-zero.
