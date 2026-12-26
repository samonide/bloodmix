#!/usr/bin/env bash
# Byte-for-byte parity matrix: bloodmix vs Repomix 1.19.0 on small fixtures + blood/.
# Strict `cmp` everywhere (zero loosened comparisons).
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BLOODMIX_BIN="${BLOODMIX_BIN:-$REPO_ROOT/bloodmix}"
BENCH_DIR="${BENCH_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/bloodmix-bench}"
REPOMIX_BIN="${REPOMIX_BIN:-$BENCH_DIR/npm/node_modules/.bin/repomix}"
SKIP_REMOTE="${SKIP_REMOTE:-0}"

if [[ -z "${WORK_DIR:-}" ]]; then
  RUN_DIR="$(mktemp -d "$(dirname "$REPO_ROOT")/.bloodmix-parity-work.XXXXXX")"
else
  mkdir -p "$WORK_DIR"
  RUN_DIR="$(mktemp -d "$WORK_DIR/.bloodmix-parity-run.XXXXXX")"
fi
trap 'rm -rf "$RUN_DIR"' EXIT

# Prefer /usr/bin/git so local git wrappers on PATH don't skew diff/log comparisons.
if [[ -x /usr/bin/git ]]; then
  export PATH="/usr/bin:/bin:$PATH"
fi

python3 - "$BLOODMIX_BIN" "$REPOMIX_BIN" "$BENCH_DIR" "$RUN_DIR" "$SKIP_REMOTE" <<'PY'
import os, re, shutil, subprocess, sys

bm_bin, rm_bin, bench_dir, work_dir, skip_remote = sys.argv[1:6]
env_base = os.environ.copy()
env_base["REPOMIX_TOKEN_CACHE"] = "0"
# Ensure reference Repomix invokes native git (not a #! CLI output-rewriting wrapper on PATH)
path_parts = env_base.get("PATH", "").split(os.pathsep)
clean_parts = []
for d in path_parts:
    g = os.path.join(d, "git")
    if os.path.isfile(g) and os.access(g, os.X_OK):
        try:
            with open(g, "rb") as fh:
                if fh.read(2) == b"#!":
                    continue
        except OSError:
            pass
    clean_parts.append(d)
env_base["PATH"] = os.pathsep.join(clean_parts)

# Create a rich small git fixture repo for testing every flag & transform
fix = os.path.join(work_dir, "fixture")
os.makedirs(os.path.join(fix, "src"), exist_ok=True)
os.makedirs(os.path.join(fix, "docs"), exist_ok=True)
os.makedirs(os.path.join(fix, "empty_folder"), exist_ok=True)
os.makedirs(os.path.join(fix, "build"), exist_ok=True)

def wfile(rel, content):
    p = os.path.join(fix, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8") as f:
        f.write(content)

wfile(".gitignore", "*.ignored\n")
wfile(".ignore", "dot_ignored.txt\n")
wfile("README.md", "# Demo\n\nCode block:\n```js\nconst x = 1;\n```\n")
wfile("src/app.js", '// line comment\nconst msg = "a < b & c > d"; /* inline */\n\nconst b64 = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==";\n\nconsole.log(msg, b64);\n')
wfile("src/helper.py", '# py comment\ndef add(a, b):\n    return a + b  # trailing\n\n\nprint(add(1, 2))\n')
wfile("src/main.go", '//go:build linux\n// normal comment\npackage main\nfunc main() {}\n')
wfile("src/script.sh", '#!/bin/sh\n# shell comment\necho "hi # not comment"\n')
wfile("src/style.css", '/* css comment */\nbody { color: red; }\n')
wfile("src/data.yaml", '# yaml comment\nkey: value # inline\n')
wfile("docs/guide.md", "Guide text here.\n")
wfile("docs/temp.tmp", "temporary file\n")
wfile("skip.ignored", "ignored by gitignore\n")
wfile("dot_ignored.txt", "ignored by .ignore\n")
wfile("build/artifact.js", "default ignored build output\n")
wfile("plain.txt", "Line one\n\nLine three\n")

# Initialize git history + working tree diff + staged diff
subprocess.run(["git", "-C", fix, "init", "-q"], check=True)
subprocess.run(["git", "-C", fix, "config", "user.email", "test@example.invalid"], check=True)
subprocess.run(["git", "-C", fix, "config", "user.name", "Test"], check=True)
subprocess.run(["git", "-C", fix, "add", "-A"], check=True)
subprocess.run(["git", "-C", fix, "commit", "-q", "-m", "initial commit"], check=True)
wfile("docs/guide.md", "Guide text here.\nSecond commit line.\n")
subprocess.run(["git", "-C", fix, "add", "docs/guide.md"], check=True)
subprocess.run(["git", "-C", fix, "commit", "-q", "-m", "update guide"], check=True)
# Create a staged change and a worktree change
wfile("plain.txt", "Line one\n\nLine three\nStaged line.\n")
subprocess.run(["git", "-C", fix, "add", "plain.txt"], check=True)
wfile("docs/guide.md", "Guide text here.\nSecond commit line.\nUnstaged line.\n")

# Second directory for multi-dir test
fix2 = os.path.join(work_dir, "fixture2")
os.makedirs(fix2, exist_ok=True)
with open(os.path.join(fix2, "extra.txt"), "w") as f:
    f.write("Extra directory file.\n")

# Custom instruction file
instr_path = os.path.join(work_dir, "instructions.txt")
with open(instr_path, "w") as f:
    f.write("Focus on clarity and safety.\n")

neutral_cwd = os.path.join(work_dir, "cwd")
os.makedirs(neutral_cwd, exist_ok=True)

passed = 0
failed = 0
failures = []

def run_cmp(name, extra_args, targets=None, cwd=None, check_tokens=False):
    global passed, failed
    if targets is None:
        targets = [fix]
    if cwd is None:
        cwd = neutral_cwd
    rm_out = os.path.join(work_dir, f"rm_{name.replace(' ', '_').replace('/', '_')}.out")
    bm_out = os.path.join(work_dir, f"bm_{name.replace(' ', '_').replace('/', '_')}.out")
    for p in (rm_out, bm_out):
        if os.path.exists(p): os.remove(p)

    rm_cmd = ["node", rm_bin, *targets, "-o", rm_out, *extra_args]
    bm_cmd = [bm_bin, *targets, "-o", bm_out, *extra_args]

    rp = subprocess.run(rm_cmd, cwd=cwd, env=env_base, capture_output=True, text=True)
    bp = subprocess.run(bm_cmd, cwd=cwd, env=env_base, capture_output=True, text=True)
    if rp.returncode != 0 or bp.returncode != 0:
        failed += 1
        msg = f"FAIL | {name:42} | exit rm={rp.returncode} bm={bp.returncode} | bm_err={bp.stderr.strip()[:120]}"
        print(msg)
        failures.append(msg)
        return
    c = subprocess.run(["cmp", rm_out, bm_out], capture_output=True, text=True)
    tok_note = ""
    tok_ok = True
    if check_tokens:
        rm_m = re.search(r"Total Tokens:\s*([0-9,]+)", rp.stdout)
        bm_m = re.search(r"Total Tokens:\s*([0-9,]+)", bp.stdout)
        rt = rm_m.group(1) if rm_m else "?"
        bt = bm_m.group(1) if bm_m else "?"
        tok_ok = (rt == bt)
        tok_note = f" | tokens rm={rt} bm={bt}"
    if c.returncode == 0 and tok_ok:
        passed += 1
        print(f"PASS | {name:42} | cmp=BYTE-IDENTICAL{tok_note}")
    else:
        failed += 1
        diff_info = (c.stdout + c.stderr).strip() if c.returncode != 0 else "token mismatch"
        msg = f"FAIL | {name:42} | {diff_info}{tok_note}"
        print(msg)
        failures.append(msg)

# 1. Output styles
run_cmp("style_xml_default", [], check_tokens=True)
run_cmp("style_xml_parsable", ["--style", "xml", "--parsable-style"])
run_cmp("style_markdown", ["--style", "markdown"])
run_cmp("style_json", ["--style", "json"])
run_cmp("style_plain", ["--style", "plain"])

# 2. Output flags & transforms
run_cmp("line_numbers", ["--output-show-line-numbers"])
run_cmp("no_file_summary", ["--no-file-summary"])
run_cmp("no_directory_structure", ["--no-directory-structure"])
run_cmp("no_files", ["--no-files"])
run_cmp("remove_comments", ["--remove-comments"])
run_cmp("remove_empty_lines", ["--remove-empty-lines"])
run_cmp("truncate_base64", ["--truncate-base64"])
run_cmp("header_text", ["--header-text", "Custom header text for parity"])
run_cmp("instruction_file", ["--instruction-file-path", instr_path])
run_cmp("include_empty_dirs", ["--include-empty-directories"])
run_cmp("include_full_tree", ["--include", "src/**", "--include-full-directory-structure"])
run_cmp("no_git_sort", ["--no-git-sort-by-changes"])
run_cmp("include_diffs", ["--include-diffs"])
run_cmp("include_logs", ["--include-logs", "--include-logs-count", "5"])
run_cmp("path_style_cwd_relative", ["--output-file-path-style", "cwd-relative"], cwd=work_dir)
run_cmp("no_security_check", ["--no-security-check"])

# 3. File selection
run_cmp("include_globs", ["--include", "src/**/*.js,*.md"])
run_cmp("ignore_custom", ["-i", "*.tmp,docs/**"])
run_cmp("no_gitignore", ["--no-gitignore"])
run_cmp("no_dot_ignore", ["--no-dot-ignore"])
run_cmp("no_default_patterns", ["--no-default-patterns"])
run_cmp("multi_dirs", [], targets=[fix, fix2], cwd=work_dir)

# 4. Token encodings
for enc in ["o200k_base", "cl100k_base", "p50k_base", "p50k_edit", "r50k_base"]:
    run_cmp(f"encoding_{enc}", ["--token-count-encoding", enc], check_tokens=True)

# 5. --stdout and -o -
for flag_name, fargs in [("stdout_flag", ["--stdout"]), ("output_dash", ["-o", "-"])]:
    rp = subprocess.run(["node", rm_bin, fix, *fargs], cwd=neutral_cwd, env=env_base, capture_output=True)
    bp = subprocess.run([bm_bin, fix, *fargs], cwd=neutral_cwd, env=env_base, capture_output=True)
    if rp.returncode == 0 and bp.returncode == 0 and rp.stdout == bp.stdout:
        passed += 1
        print(f"PASS | {flag_name:42} | stdout=BYTE-IDENTICAL ({len(bp.stdout)} bytes)")
    else:
        failed += 1
        msg = f"FAIL | {flag_name:42} | rm={rp.returncode}/{len(rp.stdout)}B bm={bp.returncode}/{len(bp.stdout)}B"
        print(msg); failures.append(msg)

# 6. --stdin (must honor .gitignore, .ignore, .repomixignore, default patterns; reject dir args)
stdin_list = "src/app.js\nREADME.md\nskip.ignored\ndot_ignored.txt\nbuild/artifact.js\n# comment\n"
rm_st = os.path.join(work_dir, "rm_stdin.xml")
bm_st = os.path.join(work_dir, "bm_stdin.xml")
rp = subprocess.run(["node", rm_bin, "--stdin", "-o", rm_st], cwd=fix, input=stdin_list, env=env_base, capture_output=True, text=True)
bp = subprocess.run([bm_bin, "--stdin", "-o", bm_st], cwd=fix, input=stdin_list, env=env_base, capture_output=True, text=True)
c = subprocess.run(["cmp", rm_st, bm_st], capture_output=True, text=True)
if rp.returncode == 0 and bp.returncode == 0 and c.returncode == 0:
    passed += 1
    print(f"PASS | {'stdin_mode_with_ignores':42} | cmp=BYTE-IDENTICAL")
else:
    failed += 1
    msg = f"FAIL | {'stdin_mode_with_ignores':42} | rm={rp.returncode} bm={bp.returncode} cmp={c.returncode} {(c.stdout+c.stderr).strip()}"
    print(msg); failures.append(msg)

bp_stdin_dir = subprocess.run([bm_bin, "--stdin", fix], cwd=neutral_cwd, input="README.md\n", env=env_base, capture_output=True, text=True)
if bp_stdin_dir.returncode != 0:
    passed += 1
    print(f"PASS | {'stdin_rejects_dir_args':42} | exit={bp_stdin_dir.returncode}")
else:
    failed += 1
    msg = f"FAIL | {'stdin_rejects_dir_args':42} | expected non-zero exit"
    print(msg); failures.append(msg)

# 7. --split-output
split_dir_rm = os.path.join(work_dir, "split_rm")
split_dir_bm = os.path.join(work_dir, "split_bm")
os.makedirs(split_dir_rm, exist_ok=True)
os.makedirs(split_dir_bm, exist_ok=True)
rp = subprocess.run(["node", rm_bin, fix, "-o", os.path.join(split_dir_rm, "out.xml"), "--split-output", "2kb"], cwd=neutral_cwd, env=env_base, capture_output=True, text=True)
bp = subprocess.run([bm_bin, fix, "-o", os.path.join(split_dir_bm, "out.xml"), "--split-output", "2kb"], cwd=neutral_cwd, env=env_base, capture_output=True, text=True)
rm_parts = sorted(os.listdir(split_dir_rm))
bm_parts = sorted(os.listdir(split_dir_bm))
split_ok = rp.returncode == 0 and bp.returncode == 0 and rm_parts == bm_parts and len(rm_parts) >= 2
if split_ok:
    for pf in rm_parts:
        if subprocess.run(["cmp", os.path.join(split_dir_rm, pf), os.path.join(split_dir_bm, pf)]).returncode != 0:
            split_ok = False
            break
if split_ok:
    passed += 1
    print(f"PASS | {'split_output_2kb':42} | {len(bm_parts)} parts BYTE-IDENTICAL")
else:
    failed += 1
    msg = f"FAIL | {'split_output_2kb':42} | rm={rp.returncode}:{rm_parts} bm={bp.returncode}:{bm_parts} err={bp.stderr.strip()}"
    print(msg); failures.append(msg)

# 8. Config files (JSON, JSONC, JSON5, and JS/TS rejection)
cfg_json5 = os.path.join(work_dir, "custom.json5")
with open(cfg_json5, "w") as f:
    f.write("{\n  // comment\n  output: { style: 'markdown', showLineNumbers: true, },\n  ignore: { customPatterns: ['*.tmp',], },\n}\n")
run_cmp("config_json5", ["-c", cfg_json5])

cfg_ts = os.path.join(work_dir, "repomix.config.ts")
with open(cfg_ts, "w") as f:
    f.write("export default {};\n")
bp_ts = subprocess.run([bm_bin, fix, "-c", cfg_ts, "-o", os.path.join(work_dir, "ts.xml")], cwd=neutral_cwd, capture_output=True, text=True)
if bp_ts.returncode != 0 and "not supported" in bp_ts.stderr.lower():
    passed += 1
    print(f"PASS | {'config_ts_rejected':42} | exit={bp_ts.returncode} clear error")
else:
    failed += 1
    msg = f"FAIL | {'config_ts_rejected':42} | exit={bp_ts.returncode} err={bp_ts.stderr.strip()}"
    print(msg); failures.append(msg)

# 9. --token-budget, --version, --token-count-tree, --top-files-len, --init
bp_bud_fail = subprocess.run([bm_bin, fix, "--token-budget", "10", "-o", os.path.join(work_dir, "bud.xml")], cwd=neutral_cwd, capture_output=True, text=True)
bp_bud_ok = subprocess.run([bm_bin, fix, "--token-budget", "100000", "-o", os.path.join(work_dir, "bud.xml")], cwd=neutral_cwd, capture_output=True, text=True)
if bp_bud_fail.returncode != 0 and bp_bud_ok.returncode == 0:
    passed += 1
    print(f"PASS | {'token_budget_gate':42} | over=exit {bp_bud_fail.returncode}, under=exit 0")
else:
    failed += 1
    msg = f"FAIL | {'token_budget_gate':42} | over={bp_bud_fail.returncode} under={bp_bud_ok.returncode}"
    print(msg); failures.append(msg)

bp_ver = subprocess.run([bm_bin, "--version"], capture_output=True, text=True)
rp_ver = subprocess.run(["node", rm_bin, "--version"], capture_output=True, text=True)
if bp_ver.returncode == 0 and bp_ver.stdout.strip() == rp_ver.stdout.strip():
    passed += 1
    print(f"PASS | {'version_flag':42} | {bp_ver.stdout.strip()}")
else:
    failed += 1
    msg = f"FAIL | {'version_flag':42} | rm={rp_ver.stdout.strip()} bm={bp_ver.stdout.strip()}"
    print(msg); failures.append(msg)

init_dir = os.path.join(work_dir, "init_test")
os.makedirs(init_dir, exist_ok=True)
bp_init = subprocess.run([bm_bin, "--init"], cwd=init_dir, capture_output=True, text=True)
if bp_init.returncode == 0 and os.path.exists(os.path.join(init_dir, "repomix.config.json")):
    passed += 1
    print(f"PASS | {'init_flag':42} | created repomix.config.json")
else:
    failed += 1
    msg = f"FAIL | {'init_flag':42} | exit={bp_init.returncode}"
    print(msg); failures.append(msg)

# 10. Unsupported flags must fail loudly
unsup_ok = True
for uflag in ["--mcp", "--watch", "--skill-generate", "--remote-trust-config", "--compress", "--definitely-unknown-flag"]:
    r = subprocess.run([bm_bin, fix, uflag], cwd=neutral_cwd, capture_output=True, text=True)
    if r.returncode == 0 or not r.stderr.strip():
        unsup_ok = False
        failures.append(f"FAIL | unsupported_{uflag} did not fail loudly")
if unsup_ok:
    passed += 1
    print(f"PASS | {'unsupported_flags_fail_loudly':42} | all 6 exited non-zero with stderr")
else:
    failed += 1

# 10b. Emoji & Unicode filename sorting parity
emoji_dir = os.path.join(work_dir, "emoji_fix")
os.makedirs(os.path.join(emoji_dir, "বাংলা"), exist_ok=True)
for rel, txt in [("😀.py", "# emoji\n"), ("9.txt", "9\n"), ("-dash.txt", "d\n"), ("a.txt", "a\n"), ("é.txt", "e\n"), ("বাংলা/নাম.txt", "বাংলা\n")]:
    with open(os.path.join(emoji_dir, rel), "w", encoding="utf-8") as ef:
        ef.write(txt)
run_cmp("emoji_unicode_sort", ["--no-git-sort-by-changes"], targets=[emoji_dir])

# 10c. QA & security CLI validation gates (--include-logs-count 0, unsafe --remote values)
cli_sec_ok = True
r_lc0 = subprocess.run([bm_bin, fix, "--include-logs", "--include-logs-count", "0"], cwd=neutral_cwd, capture_output=True, text=True)
if r_lc0.returncode == 0:
    cli_sec_ok = False; failures.append("FAIL | --include-logs-count 0 was accepted")
for bad_rem in [
    "https://github.com/o/r/tree/main/../victim",
    "git@-oProxyCommand=echo:o/r",
    "https://u:supersecret99@github.com/o/r",
]:
    rr = subprocess.run([bm_bin, "--remote", bad_rem], cwd=neutral_cwd, capture_output=True, text=True)
    if rr.returncode == 0 or "supersecret99" in (rr.stdout + rr.stderr):
        cli_sec_ok = False; failures.append(f"FAIL | unsafe remote not safely rejected: {bad_rem}")
if cli_sec_ok:
    passed += 1
    print(f"PASS | {'cli_validation_and_remote_safety':42} | logs-count=0 and 3 unsafe remotes rejected")
else:
    failed += 1

# 11. --remote against tiny public GitHub repo (octocat/Hello-World)
if skip_remote != "1":
    rm_rem = os.path.join(work_dir, "rm_remote.xml")
    bm_rem = os.path.join(work_dir, "bm_remote.xml")
    rp = subprocess.run(["node", rm_bin, "--remote", "octocat/Hello-World", "-o", rm_rem], cwd=neutral_cwd, env=env_base, capture_output=True, text=True)
    bp = subprocess.run([bm_bin, "--remote", "octocat/Hello-World", "-o", bm_rem], cwd=neutral_cwd, env=env_base, capture_output=True, text=True)
    c = subprocess.run(["cmp", rm_rem, bm_rem], capture_output=True, text=True)
    if rp.returncode == 0 and bp.returncode == 0 and c.returncode == 0:
        passed += 1
        print(f"PASS | {'remote_octocat_Hello_World':42} | cmp=BYTE-IDENTICAL")
    else:
        failed += 1
        msg = f"FAIL | {'remote_octocat_Hello_World':42} | rm={rp.returncode} bm={bp.returncode} cmp={c.returncode} bm_err={bp.stderr.strip()}"
        print(msg); failures.append(msg)

# 12. Real repo: blood/ across all 4 styles with security check ON
blood_dir = os.path.join(bench_dir, "blood")
if os.path.isdir(blood_dir):
    for st in ["xml", "markdown", "json", "plain"]:
        run_cmp(f"blood_repo_{st}", ["--style", st], targets=[blood_dir])

print(f"\nPARITY SUMMARY: {passed}/{passed + failed} passed, {failed} failed")
if failures:
    print("FAILURES:")
    for f in failures:
        print(" ", f)
sys.exit(0 if failed == 0 else 1)
PY
