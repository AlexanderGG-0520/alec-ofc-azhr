# Local replay QA (Linux)

For Codex CLI instructions and the local smoke-test sequence, see
[the agent runbook](yw-codex-qa.md) and [AGENTS.md](../../AGENTS.md).

This opt-in tool reuses the emulator's CTM (TAS movie) input recording and playback.
It is a smoke/performance runner, not a gameplay oracle. ROMs, save data, CTMs and
raw logs must remain local.

## Prerequisites

- A build from this branch with Qt enabled and the `--qa-exit-after-movie` option.
- A complete portable profile (a directory containing `user/config/qt-config.ini`),
  with custom NAND/SDMC storage disabled. Close all emulators using the profile.
- A reflink-capable disk filesystem with free space for changes. The runner refuses
  tmpfs/ramfs and never falls back to a full profile copy.
- A trusted local CTM recorded from the same initial save, game version, emulation
  settings and firmware. Use offline scenarios; this runner is not a network sandbox.
- Python 3.10+ and Linux coreutils/util-linux.

## Record once

Make a separate reflink clone of the seed profile for recording, leaving the seed
unchanged. From that clone's working directory, launch the executable with
`--movie-record /absolute/path/scenario.ctm /absolute/path/to/cloned/game.app`.
Play a representative offline scenario, then stop emulation and acknowledge the
movie-saved dialog. The recording must start with the same initial profile used for
replays. CTM files are input recordings, not video files or save-state snapshots.
The game path is the actual executable game content (not a CIA archive or TMD).
When using installed games, determine the content path from the game's local data.

## Replay

```sh
python3 tools/yw_qa.py replay \
  --exe /absolute/path/to/build/bin/Release/azahar \
  --profile /absolute/path/to/seed-profile \
  --movie /absolute/path/to/scenario.ctm \
  --game 'sdmc/Nintendo 3DS/.../title/00040000/.../content/00000000.app' \
  --qt-platform wayland \
  --timeout 300
```

Replace the illustrative game path with the actual path relative to the seed's
`user` directory. Choose the renderer and resolution in the seed settings before
recording/replay; per-game overrides can take precedence. Run again with
`--qt-platform xcb` to test XWayland. The script clones the seed before every
execution using `cp -a --reflink=always` and rejects links outside the profile.
It leaves each run directory alongside the seed so reports can be inspected;
after verifying the seed and backups, remove only disposable run directories
when no longer needed.

The frontend pauses when playback finishes and schedules shutdown after the
blocking movie callback returns, allowing the frame-time CSV to be written.
Normal interactive playback retains its completion dialog. A passing replay
requires exit code zero, a fresh title-matched CSV, the playback completion log
marker, and no reported input-type desynchronization. Configure logging to
include Movie INFO messages. This does not prove that every in-game action or
pixel was correct: CTM playback can desynchronize without an explicit error,
especially across revisions. Confirm the first recording/replay manually.

## Analyze

```sh
python3 tools/yw_qa.py analyze /path/to/frametimes.csv --discard-frames 120
python3 -m unittest discover -s tools/tests -p 'test_yw_qa.py'
```

Each run emits JSON, an emulator log, console log, and the original CSV. The
existing CSV records **system frame processing duration in milliseconds excluding
frame-limiter wait**, not host presentation intervals or game FPS. Percentiles
and slow processing-frame counts must not be interpreted as display FPS or
visible stutters. RSS is sampled at 250 ms, not an exact peak or PSS. VRAM,
presentation timing and screenshot assertions are follow-up work. Logical
surface cache counters are available below. Use the same recording and initial profile for repeated comparisons; report cold/warm cache
conditions separately. No ROM or save data belongs in CI.

## Renderer/resolution matrix

```sh
python3 tools/yw_qa.py matrix \
  --exe /absolute/path/to/candidate/azahar \
  --profile /absolute/path/to/seed-profile \
  --movie /absolute/path/to/scenario.ctm \
  --game 'sdmc/Nintendo 3DS/.../title/00040000/.../content/00000000.app' \
  --renderers vulkan opengl --resolutions 1 3 5 --repeat 3 \
  --qt-platform wayland --timeout 300 --discard-frames 120 \
  --output /absolute/path/to/new-matrix.json
```

Use `replay --renderer vulkan --resolution 3` to check a single combination
before running a full matrix. The matrix runs sequentially and clones the same
seed each time. It overrides only the renderer and resolution, including the
per-title use-global flags, in the run copy and validates the effective values
against the emulator configuration log. It aborts on a failed replay or
configuration mismatch and preserves partial results. The output path must
not already exist and must be outside the seed.

Optional `--baseline-exe /absolute/path/to/baseline/azahar` runs both builds
for each cell, alternating the execution order on successive trials. **Both
executables must support the QA movie-exit hook and frame-time logging**.
An unmodified v0.6.4 release is not a compatible automated baseline; build
a baseline with the same QA hook (and short-recording guard) but without
the optimization under test. No such baseline build is supplied here.

The summary records executable and CTM SHA-256 hashes, per-trial results,
median per-trial percentiles, sampled peak RSS and signed percent changes
(candidate minus baseline; negative processing-time deltas are improvements).
The comparison rejects differing logged Core/Renderer configurations; it
does not verify every possible setting or guarantee identical guest state.
The seed is assumed unchanged and both executables must use equivalent build
flags, driver settings and runtime conditions. A matrix pass means that the
replays completed and settings matched, not that performance necessarily
improved. No automatic performance threshold has been imposed yet.

The default matrix is 18 runs (36 with a baseline); start with one cell and
one repetition. Each run directory is retained and modified blocks consume
disk space. Do not run a large matrix without checking available space.

## Live control for Codex CLI (Linux, experimental)

Build the Qt frontend from this branch and use the Python standard-library client
`tools/azaharctl.py`. It creates a new disk-backed reflink clone from a closed
portable QA seed; do not supply the production profile as a seed. It refuses
unsafe links and custom storage and disables legacy UDP RPC and the GDB stub
in the clone. The new interface does not open a network socket.

```sh
python3 tools/azaharctl.py start \
  --exe /absolute/path/to/build/bin/Release/azahar \
  --profile /absolute/path/to/seed-profile \
  --game 'sdmc/Nintendo 3DS/.../title/00040000/.../content/00000000.app' \
  --qt-platform wayland
```

Use the actual installed game content path relative to the seed's user folder.
The JSON response contains the generated `run_dir`. Use that directory (not
the seed) in subsequent commands:

```sh
python3 tools/azaharctl.py status --run /absolute/path/to/azahar-qa-live-...
python3 tools/azaharctl.py telemetry --run /absolute/path/to/azahar-qa-live-... --samples 30
python3 tools/azaharctl.py pause --run /absolute/path/to/azahar-qa-live-...
python3 tools/azaharctl.py advance --run /absolute/path/to/azahar-qa-live-...
python3 tools/azaharctl.py resume --run /absolute/path/to/azahar-qa-live-...
python3 tools/azaharctl.py quit --run /absolute/path/to/azahar-qa-live-...
```

All commands emit JSON. `advance` waits for the next confirmed paused frame boundary. Do not send concurrent mutations or retry a timed-out
mutation automatically; a claimed request may still execute. `stop` stops
the game without closing the frontend; `quit` requests graceful shutdown.
Movie recording/playback and video dumping have restrictions on live controls.
Modal dialogs may prevent commands from executing. Telemetry is the cached
status-bar sample (roughly one second), not per-frame presentation timestamps.
RSS is read from Linux procfs by the client; GPU time measures CPU-side GPU
command processing, not measured GPU execution duration.

The interface is enabled only with the explicit environment variable and
the expected private control directory in a matching portable QA clone.
Requests are bounded JSON files atomically published and processed on the Qt
thread, with one command per timer tick. This is a trusted same-user QA tool,
not an OS security sandbox; external services, arbitrary plugins, and other
absolute paths in copied settings are not fully isolated. Keep testing offline,
use a trusted seed and executable, and never upload private ROMs, saves,
credentials or raw logs. The agent should not delete run directories or mutate
the seed. Close each run normally before starting another.

For Codex CLI, use live status/telemetry for exploratory investigation and
the CTM matrix for reproducible performance comparisons. GPU surface cache counters are available via the telemetry command below. The synthetic protocol test does not validate the
C++ frontend or the real game execution.

```sh
python3 -m unittest discover -s tools/tests -p 'test_azaharctl.py' -v
```

## Live pad and touch input

The live instance supports A/B/X/Y, L/R, Start/Select, D-pad, circle pad and
bottom-screen touch. Inputs replace the ordinary HID pad/touch sample for a
bounded number of guest HID polls (234 per emulated second), then emit a
neutral sample and return to ordinary input. They do not depend on host
window focus or Wayland input injection.

```sh
python3 tools/azaharctl.py input --run "$run" --buttons A --polls 24
python3 tools/azaharctl.py input --run "$run" --circle 0 1 --polls 234
python3 tools/azaharctl.py input --run "$run" --buttons B --circle 1 0 --polls 117
python3 tools/azaharctl.py input --run "$run" --touch 160 120 --polls 24
python3 tools/azaharctl.py input-release --run "$run"
python3 tools/azaharctl.py status --run "$run"
```

Here `run` is the live instance path returned by `start`. Each input
command specifies a full pad/touch sample, not an incremental change.
Circle coordinates are normalized, within the unit circle, positive X right,
positive Y up. Touch coordinates are integers X=0..319, Y=0..239.
Duration is 1..7020 HID polls (at most 30 emulated seconds), not display frames
or wall-clock milliseconds. An input request can be queued while paused;
it will be consumed when emulation advances. The reply acknowledges acceptance
only. Wait for `input_pending=false` in status before sending the next sample;
if emulation is paused or stalled the sample may remain pending. Do not
automatically retry timed-out mutations. `input-release` cancels the pending
sample and schedules a neutral sample for the next HID update.

The override is host-only and cleared during system shutdown/state reload.
It is not available during movie playback/recording or Artic controller use.
Motion sensors, C-stick and ZL/ZR are not implemented. Do not use simultaneous
physical input while testing. Use CTM for replayable fixed workloads;
live input is intended for exploratory offline QA.

Synthetic tests:
```sh
python3 -m unittest discover -s tools/tests -p 'test_azaharctl.py' -v
ctest --test-dir build --output-on-failure
```

## Live screenshots for visual QA

```sh
python3 tools/azaharctl.py screenshot --run "$run" --screen both
python3 tools/azaharctl.py screenshot --run "$run" --screen top --scale 2
python3 tools/azaharctl.py screenshot --run "$run" --screen bottom
```

The game must be running (not paused), with OpenGL or Vulkan and stereoscopic
rendering disabled. Capture uses the renderer's next-frame readback rather
than a Wayland/X11 desktop screenshot. Screen coordinates are independent of
the desktop layout. At scale 1, top is 400x240, bottom is 320x240, and both
is 400x480 with the bottom screen at (40,240). Scale 2 and 3 multiply these
coordinates. For touch, use native bottom-screen coordinates; subtract the
bottom-screen offset and divide by the screenshot scale for a combined image.
For example, at scale 1 combined image point (200,360) maps to touch (160,120).

Successful commands return JSON with the absolute local PNG path, dimensions,
screen, scale and completed=true after the PNG is atomically published and its
header/dimensions are checked. Files remain in the private run's control
directory; they may be inspected locally by the agent. A timeout does not
cancel an already queued GPU readback. Do not retry automatically or request
concurrent captures. Capture is intended for exploratory QA, not for timing
measurements: readback and PNG encoding affect frame performance. Renderer
post-processing, eye selection and cursor behavior can affect the pixels.
The API does not perform OCR or semantic image recognition. The CLI tests use
synthetic PNG headers and do not prove actual rendered pixels are correct.

The renderer keeps its screenshot pending flag set until the callback returns;
the ordinary Qt capture path now also checks that flag before replacing its
image buffer. Live captures retain their image buffer through a shared
callback and do not access Qt frontend widgets from the rendering thread.

## Confirmed frame steps and savestates

```sh
python3 tools/azaharctl.py pause --run "$run"
python3 tools/azaharctl.py advance --run "$run" --frames 10 --timeout 30
python3 tools/azaharctl.py resume --run "$run"
python3 tools/azaharctl.py state-save --run "$run" --slot 1
python3 tools/azaharctl.py state-load --run "$run" --slot 1
python3 tools/azaharctl.py pause --run "$run"
```

`pause` waits for a confirmed paused renderer frame boundary.
`advance` accepts 1..300 steps and verifies the next boundary for each step.
The boundary counter is host-side and counts paused renderer boundaries, not
game-produced frames, total emulated frames or instructions. Auxiliary
startup/savestate waits do not increment it. It is not a guarantee of an
exact guest instruction or presentation timestamp. Do not combine manual UI
controls with these commands. Timeout is not cancellation.

State operations accept slots 1..10 (slot 0 is excluded), require running
emulation, no pending input/capture and an offline supported application.
They run on the emulation thread after async kernel operations settle, with a
five-second safe-point wait limit. The CLI waits for the exact request ID
to report completion or failure; a successful reply does not mean the game
remained paused at the saved state. Resume before saving/loading and pause
afterward if needed. Exact paused-state restore is not supported yet.
Saving can overwrite the specified slot in the disposable clone. A savestate
does not roll back external filesystem/save changes; keep the seed untouched
and use fresh clones for tests that modify guest storage. Use the same
compatible build and settings. A failed deserialization may require a fresh
run; do not automatically retry. The existing frontend may display an error
dialog after load failure. Do not interrupt a state write or run concurrent
mutations. Savestates can require substantial RAM and disk space.

State completion is tracked independently of the guest serialized data.
The state ticket survives the internal shutdown/reinitialization during
restore but is cancelled on ordinary shutdown. Frame stepping and savestate
request correlation are covered by synthetic C++ and Python tests; real
game restore and renderer synchronization still need local validation.

## Surface cache telemetry

Both live QA and CTM replay opt in with `AZAHAR_YW_QA_GPU_STATS=1`.
Without this variable, counters are not accumulated and snapshots are not
published per frame. The live interface reports the last published
snapshot from the shared rasterizer cache without dereferencing GPU objects
that might be destroyed during a state restore.

```sh
python3 tools/azaharctl.py telemetry --run "$run" --samples 30 --interval 1 --require-gpu
```

The result includes samples and `surface_cache_interval` (counter deltas,
recycling and matching hit rates). Generation changes and counter regressions
invalidate the interval; do not compare across a renderer restart or restore.
The frame field is the renderer's frame counter at publication, not a guest
instruction timestamp. The peak is for the whole renderer lifetime, not the
requested sampling window. A zero denominator produces null, not a zero hit rate.

- new_surfaces: new Surface slots from CreateSurface, excluding null/fill slots
- recycled_surfaces: successful reuse from the sentenced list
- custom_replacements: custom image replacements creating a new slot
- sentenced_surfaces: enqueue events for deferred destruction
- gc_erased_surfaces: slots removed by the garbage collector
- pending_surfaces / peak_pending_surfaces: current / lifetime maximum list size
- gc_passes: garbage-collection invocations
- gc_retained_in_use / gc_retained_young: per-pass retention observations;
  a surface can count in both and be observed on multiple passes
- match_hits / match_misses: FindMatch results, including partial/invalid-region
  matches; this is not a hardware texture cache hit rate

Recycle hit rate = recycled / (new + recycled); match hit rate =
hits / (hits + misses). These are logical cache events, not actual Vulkan
allocation or OpenGL texture creation/deletion calls, VRAM bytes, GPU execution
time, or driver cache hits. Destruction during renderer teardown is excluded.

A normal shutdown logs QA_SURFACE_CACHE_V1 with the final logical cache
snapshot. CTM reports parse and preserve it, deduplicate matching console/file
log lines, reject multiple distinct generation summaries, and aggregate
median counts/rates across trials. The counts include boot/warmup (unlike
the optionally trimmed frame-time series). Compare identical workloads and
same instrumentation; a baseline without these counters has no valid cache
comparison. Missing telemetry is reported as null rather than zero.
Software rendering does not have this hardware rasterizer-cache telemetry.
No performance gain is established until the same workload is measured
on both builds.
