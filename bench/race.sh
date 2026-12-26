#!/usr/bin/env bash
# Alternating release race: bloodmix vs Repomix 1.19.0 WITH SECURITY CHECK ON (default)
# and REPOMIX_TOKEN_CACHE=0. Runs standalone bloodmix binary with zero external vocab files.
# Reports each run's wall time, peak RSS (via Linux wait4), token total, medians, and exact `cmp`.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BLOODMIX_BIN="${BLOODMIX_BIN:-$REPO_ROOT/bloodmix}"
BENCH_DIR="${BENCH_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/bloodmix-bench}"
REPOMIX_BIN="${REPOMIX_BIN:-$BENCH_DIR/npm/node_modules/.bin/repomix}"
if [[ -z "${OUT_DIR:-}" ]]; then
  RUN_DIR="$(mktemp -d "$(dirname "$REPO_ROOT")/.bloodmix-race-out.XXXXXX")"
else
  mkdir -p "$OUT_DIR"
  RUN_DIR="$(mktemp -d "$OUT_DIR/.bloodmix-race-run.XXXXXX")"
fi
trap 'rm -rf "$RUN_DIR"' EXIT
NEXT_BM_RUNS="${NEXT_BM_RUNS:-5}"
NEXT_RM_RUNS="${NEXT_RM_RUNS:-3}"
BLOOD_BM_RUNS="${BLOOD_BM_RUNS:-5}"
BLOOD_RM_RUNS="${BLOOD_RM_RUNS:-3}"
SELF_BM_RUNS="${SELF_BM_RUNS:-5}"
SELF_RM_RUNS="${SELF_RM_RUNS:-3}"

if [[ ! -x "$BLOODMIX_BIN" ]]; then
  echo "error: missing release binary: $BLOODMIX_BIN" >&2
  exit 1
fi
if [[ ! -e "$REPOMIX_BIN" ]]; then
  echo "error: missing repomix binary: $REPOMIX_BIN" >&2
  exit 1
fi

# Prefer /usr/bin/git so local git shims on PATH don't skew timing comparisons.
if [[ -x /usr/bin/git ]]; then
  export PATH="/usr/bin:/bin:$PATH"
fi

NEUTRAL_CWD="$RUN_DIR/cwd"
mkdir -p "$NEUTRAL_CWD"

python3 - "$BLOODMIX_BIN" "$REPOMIX_BIN" "$BENCH_DIR" "$REPO_ROOT" "$RUN_DIR" "$NEUTRAL_CWD" \
  "$NEXT_BM_RUNS" "$NEXT_RM_RUNS" "$BLOOD_BM_RUNS" "$BLOOD_RM_RUNS" "$SELF_BM_RUNS" "$SELF_RM_RUNS" <<'PY'
import os, re, statistics, subprocess, sys, time

(bm_bin, rm_bin, bench_dir, repo_root, out_dir, neutral_cwd,
 next_bm_n, next_rm_n, blood_bm_n, blood_rm_n, self_bm_n, self_rm_n) = sys.argv[1:13]
next_bm_n, next_rm_n = int(next_bm_n), int(next_rm_n)
blood_bm_n, blood_rm_n = int(blood_bm_n), int(blood_rm_n)
self_bm_n, self_rm_n = int(self_bm_n), int(self_rm_n)

def parse_tokens(text):
    m = re.search(r"Total Tokens:\s*([0-9,]+)\s*tokens", text)
    return m.group(1) if m else "N/A"

def parse_files(text):
    m = re.search(r"Total Files:\s*([0-9,]+)\s*files", text)
    return m.group(1) if m else "N/A"

def parse_chars(text):
    m = re.search(r"Total Chars:\s*([0-9,]+)\s*chars", text)
    return m.group(1) if m else "N/A"

def parse_sec(text):
    m = re.search(r"Security:\s*(.+)", text)
    return m.group(1).strip() if m else "N/A"

def run_measured(cmd, env, cwd):
    t0 = time.monotonic()
    p = subprocess.Popen(cmd, env=env, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    _, status, ru = os.wait4(p.pid, 0)
    wall = time.monotonic() - t0
    stdout = p.stdout.read()
    stderr = p.stderr.read()
    p.stdout.close()
    p.stderr.close()
    rc = os.waitstatus_to_exitcode(status)
    maxrss_mib = ru.ru_maxrss / 1024.0
    return rc, wall, maxrss_mib, stdout, stderr

def race_repo(name, target, bm_runs, rm_runs):
    print(f"\n=== RACE: {name} ({target}) ===")
    print(f"bloodmix runs={bm_runs}, repomix runs={rm_runs} (security check ON, REPOMIX_TOKEN_CACHE=0)")

    schedule = []
    bi = ri = 0
    while bi < bm_runs or ri < rm_runs:
        if bi < bm_runs:
            bi += 1
            schedule.append(("bloodmix", bi))
        if ri < rm_runs:
            ri += 1
            schedule.append(("repomix", ri))

    bm_env = {k: v for k, v in os.environ.items() if k != "BLOODMIX_VOCAB"}
    rm_env = os.environ.copy()
    rm_env["REPOMIX_TOKEN_CACHE"] = "0"

    bm_walls, bm_rss, bm_tokens, bm_files, bm_chars = [], [], [], [], []
    rm_walls, rm_rss, rm_tokens, rm_files, rm_chars = [], [], [], [], []
    bm_sec = rm_sec = "N/A"

    # Reuse the SAME output file path across bloodmix runs to also exercise overwrite performance!
    bm_out = os.path.join(out_dir, f"{name}-bloodmix.xml")
    rm_out = os.path.join(out_dir, f"{name}-repomix.xml")
    for p in (bm_out, rm_out):
        if os.path.exists(p):
            os.remove(p)

    for tool, idx in schedule:
        if tool == "bloodmix":
            cmd = [bm_bin, target, "-o", bm_out]
            rc, wall, rss, stdout, stderr = run_measured(cmd, bm_env, neutral_cwd)
            if rc != 0:
                print(f"  [ERROR] bloodmix #{idx} rc={rc}: {stderr.strip()}")
                sys.exit(rc)
            toks, fls, chs, sec = parse_tokens(stdout), parse_files(stdout), parse_chars(stdout), parse_sec(stdout)
            bm_walls.append(wall); bm_rss.append(rss); bm_tokens.append(toks); bm_files.append(fls); bm_chars.append(chs)
            bm_sec = sec
            print(f"  bloodmix #{idx}: {wall:.3f}s | peak RSS {rss:.1f} MiB | files={fls} tokens={toks} chars={chs}")
        else:
            if os.path.exists(rm_out):
                os.remove(rm_out)
            cmd = ["node", rm_bin, target, "-o", rm_out]
            rc, wall, rss, stdout, stderr = run_measured(cmd, rm_env, neutral_cwd)
            if rc != 0:
                print(f"  [ERROR] repomix #{idx} rc={rc}: {stderr.strip()}")
                sys.exit(rc)
            toks, fls, chs, sec = parse_tokens(stdout), parse_files(stdout), parse_chars(stdout), parse_sec(stdout)
            rm_walls.append(wall); rm_rss.append(rss); rm_tokens.append(toks); rm_files.append(fls); rm_chars.append(chs)
            rm_sec = sec
            print(f"  repomix  #{idx}: {wall:.3f}s | peak RSS {rss:.1f} MiB | files={fls} tokens={toks} chars={chs}")

    bm_med_w = statistics.median(bm_walls)
    rm_med_w = statistics.median(rm_walls)
    bm_med_r = statistics.median(bm_rss)
    rm_med_r = statistics.median(rm_rss)
    speedup = rm_med_w / bm_med_w if bm_med_w > 0 else float("inf")

    cmp_p = subprocess.run(["cmp", rm_out, bm_out], capture_output=True, text=True)
    cmp_res = "BYTE-IDENTICAL (exit 0)" if cmp_p.returncode == 0 else f"DIFF (exit {cmp_p.returncode}): {(cmp_p.stdout + cmp_p.stderr).strip()}"

    print(f"--- SUMMARY ({name}) ---")
    print(f"  bloodmix median wall: {bm_med_w:.3f}s | median peak RSS: {bm_med_r:.1f} MiB | tokens: {bm_tokens[-1]} | files: {bm_files[-1]} | chars: {bm_chars[-1]} | security: {bm_sec}")
    print(f"  repomix  median wall: {rm_med_w:.3f}s | median peak RSS: {rm_med_r:.1f} MiB | tokens: {rm_tokens[-1]} | files: {rm_files[-1]} | chars: {rm_chars[-1]} | security: {rm_sec}")
    print(f"  speedup (repomix/bloodmix): {speedup:.2f}x")
    print(f"  cmp: {cmp_res}")

    for p in (bm_out, rm_out):
        if os.path.exists(p):
            os.remove(p)

    return {
        "name": name,
        "bm_med_w": bm_med_w, "rm_med_w": rm_med_w,
        "bm_med_r": bm_med_r, "rm_med_r": rm_med_r,
        "speedup": speedup,
        "bm_tokens": bm_tokens[-1], "rm_tokens": rm_tokens[-1],
        "cmp": cmp_res,
    }

print("note: Security check is ON (default) for both tools; REPOMIX_TOKEN_CACHE=0; standalone bloodmix binary (no external vocab).")
print("note: bloodmix reuses the same -o output path across runs to verify zero ext4 O_TRUNC overwrite stall.")
r_self  = race_repo("bloodmix", repo_root, self_bm_n, self_rm_n)
r_blood = race_repo("blood", os.path.join(bench_dir, "blood"), blood_bm_n, blood_rm_n)
r_next  = race_repo("next", os.path.join(bench_dir, "next"), next_bm_n, next_rm_n)

speedups = [r["speedup"] for r in (r_self, r_blood, r_next)]
print(f"\n=== OVERALL RANGE (security check ON) ===")
print(f"Speedup range across tested repos: {min(speedups):.2f}x to {max(speedups):.2f}x")
PY
