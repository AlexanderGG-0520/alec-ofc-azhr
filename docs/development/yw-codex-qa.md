# Codex CLI local QA runbook (Linux)

This runbook implements the agent workflow in [AGENTS.md](../../AGENTS.md).
Use the CLI specification in [yw-automated-qa.md](yw-automated-qa.md) for
protocol details. The automation interface is experimental. Do not claim
working real-game QA until the actual build and smoke test succeed.

## 1. Check the checkout and local resources

From the existing validation checkout, inspect (do not discard modifications):

```sh
git status --short --branch
git rev-parse HEAD
git submodule status --recursive
df -h . /tmp
free -h
```

If an existing Release build is configured, reuse it. On a clean checkout,
initialize the pinned submodules using `git submodule update --init --recursive`
only if needed. For a new build, use:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DENABLE_QT=ON -DENABLE_TESTS=ON -DENABLE_OPENGL=ON \
  -DENABLE_VULKAN=ON -DENABLE_LTO=OFF -DENABLE_ROOM_STANDALONE=OFF \
  -DENABLE_QT_UPDATE_CHECKER=OFF
```

Use ccache launchers if already installed and appropriate for the existing
configuration. Do not install packages or change host settings without approval.
Reuse equivalent compiler flags for baseline and candidate.

Run tests and build with a conservative concurrency limit (adjust downward
if available RAM is low):

```sh
python3 -m unittest discover -s tools/tests -p 'test_yw_qa*.py' -v
python3 -m unittest discover -s tools/tests -p 'test_azaharctl.py' -v
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure --parallel 4
```

Run each stage separately and stop on failure. Record exit codes, not merely
the final output line. CTest skips are not successes. Do not start a game
while a build is running.

## 2. Select an approved local fixture

Ask the maintainer only for missing information: a separate, complete,
closed portable QA seed (not the production profile), expected title ID,
executable content path relative to seed/user, and permission for the chosen
offline workload. Never guess which .app is executable merely by size or name.
If the title's content path is unknown, inspect installed metadata or loader
information read-only within the approved seed. Do not dump/decrypt new
content, modify the seed, or access production storage.

For example, the installed content directory for Japanese YW2 Shinuchi is
identified by title ID 0004000000155100. This is an example, not an automatic
selection or proof of a valid installed title.

The following commands use POSIX shell syntax. For fish, define variables
with `set seed /approved/seed`, `set game 'relative/path'`, and
`set exe (realpath build/bin/Release/azahar)`. Never source a POSIX script in
fish or use an exit command in an interactive shell.

```sh
python3 tools/yw_qa_preflight.py --profile "$seed" --game "$game" \
  --exe "$exe" --qt-platform wayland
```

The preflight only reads metadata/config and checks preliminary disk/RAM
headroom and display environment. Default floors are 5 GiB free disk and
4 GiB available memory, not capacity guarantees. It cannot prove reflink
support, full copy integrity, offline settings, or absence of active writers.
Verify those separately. Never use /tmp for the profile. A failed reflink
copy is a blocker, not permission to retry using a full copy.

## 3. First real-game smoke test

Use one renderer, native scale or the approved seed's existing configuration,
and a single live instance. Do not change the seed's settings. Before start,
ensure the seed's offline configuration and disabled stereoscopic rendering
are appropriate for screenshots. Make sure external storage paths and plugins
cannot write outside the clone; the QA runner is not an OS sandbox.

```sh
python3 tools/azaharctl.py start --exe "$exe" --profile "$seed" \
  --game "$game" --qt-platform wayland
```

Read the JSON run_dir and PID; assign run to that exact path. Never run
commands against an inferred path or a different instance. Verify expected
title_id and actual renderer/resolution in status. Observe initial image
locally before any input. For image analysis, use only screenshots explicitly
approved for the agent's processing, and avoid personal or identifying data.

```sh
python3 tools/azaharctl.py status --run "$run"
python3 tools/azaharctl.py screenshot --run "$run" --screen both
python3 tools/azaharctl.py telemetry --run "$run" --samples 5 --require-gpu
```

Confirm both screens visually (header/size validation is insufficient).
Choose a harmless input in the current game context, send it for a short
duration, and wait for input_pending=false. Do not blindly press through
save, deletion, purchase, or network dialogs. Example only if appropriate:

```sh
python3 tools/azaharctl.py input --run "$run" --buttons A --polls 24
python3 tools/azaharctl.py status --run "$run"
```

Wait using bounded status polling. Check a fresh screenshot for expected
response. Do not claim semantic success solely from the pending flag.

```sh
python3 tools/azaharctl.py pause --run "$run"
python3 tools/azaharctl.py advance --run "$run" --frames 3
python3 tools/azaharctl.py resume --run "$run"
```

Confirm completion and exactly three paused renderer boundary steps.
If a mutation times out, inspect status and logs; do not retry automatically.
If a modal or crash blocks progress, retain evidence rather than bypassing it.

State-save/load are optional, after checking extra RAM/disk headroom and
obtaining approval to overwrite a slot in this disposable clone. Use the
same build; they require running emulation. Test a visible state change and
restore, then observe the game. Do not assume external storage rollback.

```sh
python3 tools/azaharctl.py state-save --run "$run" --slot 1
python3 tools/azaharctl.py state-load --run "$run" --slot 1
```

The previous examples alone do not test restore semantics without an observed
intermediate state change.

```sh
python3 tools/azaharctl.py quit --run "$run"
```

Check that the exact launched process exited (PID and process identity, not
just a name). Keep the run directory and evidence. If it did not exit, inspect
state and report the blocker; do not use a broad kill command. Do not start
another live instance until the first is closed.

## 4. Performance investigation

Use live exploratory measurements separately from reproducible CTM tests.
No screenshots or save/load operations during timed CTM runs. Start from
a single previously validated input recording:

```sh
python3 tools/yw_qa.py matrix --exe "$exe" --profile "$seed" \
  --game "$game" --movie "$movie" --renderers vulkan \
  --resolutions 1 --repeat 1 --output "$report"
```

The report path must be a new local file outside the seed and should be
outside the repository. Repeat the test with OpenGL after smoke validation.
For quantitative performance comparison prepare a separate compatible
baseline executable with the same QA hooks, telemetry and build flags but
without the optimization under test. Use --baseline-exe only when that is
available. Then use multiple trials and compare P95/P99 and cache deltas,
along with memory and cold/warm conditions. Do not invent a baseline or
threshold. Presentation latency, exact VRAM use and shader compilation
latency require additional measurements.

## 5. Report and hand back

Record local evidence in the approved run directories or another explicitly
approved local output directory. A concise final report should include:

- Commit, branch, build configuration, compiler, Qt platform and renderer.
- Test pass/fail/skip counts and exact exit codes.
- Approved workload and actual title, screenshot/input/step/state/quit
  outcomes (not run when skipped).
- Measured P95/P99 processing durations, cache counts/rates, RSS and
  limitations; baseline and trial counts if available.
- Reproduction steps, suspected cause versus confirmed cause, patch and tests.
- Remaining blockers, whether the instance is still running, and local
  evidence locations. Redact any report before external sharing.

Do not publish or merge without maintainer approval. Do not add local fixture
paths, save data, screenshots, logs or generated reports to the repository.
