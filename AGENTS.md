# AGENTS.md — Azahar YW Compatibility Fork

## Scope and authority

Follow [AI-POLICY.md](AI-POLICY.md), the independent fork's contribution policy,
and preserve license notices. The maintainer owns merge and release decisions.
Do not submit changes to upstream Azahar, publish releases, push unrelated
branches, or modify external services unless explicitly requested.
Read relevant code and tests before editing. Keep changes focused; report
actual verification separately from hypotheses and untested functionality.

## Current QA workflow

The v0.7 performance work uses branch `feature/yw-v0.7-performance` and draft
PR #70 (base `integration/yw`). Check the actual branch and HEAD before work;
do not assume that this historical branch is still current. Preserve existing
local changes. Do not reset, clean, force-push, rebase, or switch a dirty tree.
Use [the local QA specification](docs/development/yw-automated-qa.md) and
[agent runbook](docs/development/yw-codex-qa.md). Inspect CLI --help before use.

1. Inspect git status, submodules, existing CMake cache, disk and memory.
2. Run the Python synthetic tests and incremental native build, then CTest.
   Do not treat a successful build as proof of real game compatibility.
3. Use only an explicitly approved, complete, closed, disk-backed portable QA
   seed. Preflight with `python3 tools/yw_qa_preflight.py --help`.
4. Start a single isolated live instance with `tools/azaharctl.py`. Read the
   returned run_dir and PID; never infer a run path or reuse an old instance.
5. Verify the title, screenshot, input handling, frame boundary, telemetry and
   graceful shutdown. Save/load tests are a separate optional stage.
6. Use `tools/yw_qa.py` CTM replay/matrix for reproducible performance work.
   Start with one renderer, one scale, one repetition. Compare only equivalent
   workloads and builds; alternate execution order and report variance.
7. Fix a demonstrated issue, add a regression test, rebuild and rerun the
   failing scenario. Stop on unexpected storage, protocol or guest-state errors.

## Local data safety

- The user must supply/approve the seed and game relative path. Never use the
  production emulator profile (including azahar-alpha/omega) as a QA seed.
  Never modify the seed, its original saves, extdata, NAND, SDMC or ROMs.
  A reflink clone is not a backup or an OS security sandbox.
- Use only `cp -a --reflink=always` for the approved profile. Never fall back to
  a full copy, hardlinks, or RAM-backed /tmp. A failed clone is not runnable.
  Check actual disk and memory headroom before every run/build/state operation.
- Keep tests offline. Do not enable legacy memory RPC, GDB, remote controller
  services, public rooms or external game networks. Do not bypass network
  restrictions or anti-cheat. Do not operate other users' accounts or services.
- Do not install dependencies, use sudo, change system/session settings, kill
  unrelated processes, delete directories or clear caches without explicit
  approval. On failure retain the evidence and request only necessary access.
- Keep ROMs, decrypted content, firmware, saves, extdata, CTMs, savestates,
  screenshots, raw logs, credentials and local absolute paths private.
  Never add them to commits, PRs, CI artifacts, or external uploads. Inspect
  and redact any excerpts before sharing. Use synthetic fixtures in CI.
- Do not escalate Codex sandbox permissions globally. If the workspace cannot
  access the approved seed or desktop session, explain the exact blocker and
  request the narrowest access needed.

## Live control contract

Use `python3 tools/azaharctl.py <command> --run <returned-run-dir>` and check
both exit status and JSON ok. One mutation at a time; a timeout is not
cancellation. Do not automatically retry a timed-out mutation.

- input: complete pad/touch state for 1..7020 HID polls at 234 Hz. Wait for
  input_pending=false before the next input. Do not use simultaneous physical
  inputs. If paused, advance/resume to consume input.
- screenshot: running OpenGL/Vulkan, stereo disabled. Read the returned local
  PNG with a local image tool if available; do not infer game state from a
  filename or header. At scale 1 both screens are 400x480, bottom offset
  (40,240). Bottom-only is 320x240. Convert touch coordinates accordingly.
- pause/advance: wait for completed=true and renderer frame boundary; not a
  guest instruction counter. Resume before screenshot or state-save/load.
- state-save/load: slots 1..10 in the disposable clone only; wait for the
  correlated state_id completion. Loading can recreate the renderer and does
  not roll back external storage. Failed load may invalidate the guest.
- telemetry: use --require-gpu for cache investigations. Compare deltas only
  within one renderer generation. Do not capture screenshots during timed runs.
- quit: requests graceful shutdown; verify the specific launched process
  stopped. Never blindly kill by process name. If shutdown is blocked, retain
  the instance/logs and report the blocker.

## Interpretation and reporting

Frame-time CSVs measure system-frame processing time excluding limiter wait,
not display presentation intervals. Cached GPU processing time is CPU-side.
Surface counters count logical cache events, not VRAM bytes or driver
allocations. RSS is sampled, not exact peak or PSS. Missing measurements are
unavailable, never zero. A matrix pass is not a performance improvement.
No automatic improvement threshold is approved yet.

Report exact revision, build flags, renderer/resolution, desktop backend,
workload, trial count, results (including failures/skips), evidence paths
(local only), limitations and changes. Mark real-game tests unverified unless
they actually ran. Do not merge or release until the maintainer explicitly
approves after review.
