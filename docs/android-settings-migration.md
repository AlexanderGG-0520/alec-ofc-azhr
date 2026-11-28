# Android settings migration — stage 1

Reference: upstream [#1856](https://github.com/azahar-emu/azahar/pull/1856) (DavidRGriswold), followed by [#2698](https://github.com/azahar-emu/azahar/pull/2698).

This is a deliberately partial, fork-adapted first step, not the full upstream refactor.
Introduce immutable typed descriptors and isolated global/override values. Connect the
existing INI reader to the typed store through a temporary enum bridge, applying
parsed values only after a complete successful read. Preserve lookup priority,
existing enum members (including Level256 and diagnostics), INI paths, native
configuration, UI, shared preferences and save paths. Fix malformed value parsing,
embedded equals signs, empty strings/lists and list registration.

The active/editing UI still uses mutable enums. The override store is not wired
to game launch, per-title configuration, or native settings. No new per-game
settings UI or per-game security authorization is enabled.

Next: migrate enum descriptors and active/editing contexts, UI callers and persistence
together; resolve duplicate keys, verify JNI defaults and migrate #2698 on top.
Keep plugin permissions and diagnostic options at their existing scope; do not
change Level256 authorization as part of settings migration.

Validation: pure Kotlin model/parser smoke checks passed (19 assertions); JUnit
coverage added. Full Android Gradle/JNI build and device testing are pending.
Test old config import, custom settings, empty/malformed INI values, scaled
audio volume, layout cycle and combo lists, Level256 toggles (default false),
and runtime settings/reload on a disposable profile. AI-assisted changes.

## Stage 2 — descriptor-owned definitions and detached contexts

The six INI-backed enum families now expose stable typed descriptors and delegate
their legacy accessors to ActiveSettingValues. The enum no longer owns mutable
value fields. Preserve the scaled volume representation, list constraints, legacy
key priority and runtime-editability lists. The four plugin/Level256 permission
and diagnostic settings are explicitly global-only in the new override API.

SettingsFile.readValues can parse without publishing to the active store.
GlobalSettingsEditSession provides a detached baseline and editing copy, with
an explicit one-shot commit that applies changed global values only. Store
operations are synchronized; list descriptors defensively copy values.

The existing Android UI still uses legacy accessors and legacy readFile publishes
to the active store. The new editing session is not yet connected to activities,
UI persistence or native reload. Per-game INI persistence/activation is not
implemented; duplicate key reconciliation (use_frame_limit) is deferred.
The next stage must migrate UI callers and save/reload together.

Validation: added model tests for isolation, global-only settings, list ownership
and changed-only commit. Android/JNI build and runtime tests are pending.

## Stage 3 — global settings UI editing session

The normal settings Activity now loads a detached global editor from config.ini.
The ViewModel retains it across configuration changes. All six INI enum families
are bound explicitly to that editor in SettingsFragmentPresenter, including
region and RGB adapters; slider/list widgets accept the new adapter interfaces.
Save only changed keys into the latest config file, then publish to active
values and perform the existing native reload. On a reported write failure,
do not publish or reload. SAF provider writes are not guaranteed atomic and
process-death recovery is not implemented. SystemSaveGame, controller
preferences, theme and other non-INI setters retain existing immediate behavior.

Per-game launch is rejected rather than silently writing to global settings.
Native game-specific settings and persistence remain unimplemented. Duplicate
legacy key resolution is deferred. Add model regression coverage; Android
compilation and device testing remain required.

## Stage 4 — native per-title overlay

Adapt the native config portion of upstream [#2698](https://github.com/azahar-emu/azahar/pull/2698).
Use config/custom/<16 uppercase hex title ID>.ini, derived only from the boot loader's
program ID. No file creation for missing custom configs. Invalid INI files and invalid
individual overrides fall back to global settings. Use SwitchableSetting's custom
value rather than overwriting the global value, and restore the selected settings
when RunCitra exits, including early load failure. Reload follows the boot title,
not a subsequently activated HOME applet. Load config before graphics API selection.

Initial native allowlist: CPU clock, resolution factor, frame limit/toggle,
texture filter/sampling, linear filtering, integer scaling and volume.
Everything else remains global-only, especially plugin/Level256 authorization,
network credentials, storage/debug settings and renderer backend. Turbo limit
is deferred because the existing Kotlin and C++ section names differ.
No new JNI default registration, Kotlin game editor or persistence yet.
The native reload remains on the existing JNI path; complete runtime thread-safety
and Android device regression require testing. Added pure C++ parser/path/frame
limit tests; full build and integration tests pending.

## Stage 5 — Kotlin per-title persistence

Use the native path config/custom/<16 uppercase hex title ID>.ini. A detached
GameSettingsEditSession uses a typed nine-key registry matching the native allowlist,
including double precision frame limit and normalized volume. Read global values
without touching ActiveSettingValues; explicit per-title edits and inheritance
removals are separate from global edits. Merge only changed keys into the latest
custom file, preserving unrelated keys and comments. Reject malformed or ambiguous
duplicate supported keys instead of rewriting them. Missing files are not created
on open; empty override sets may leave an empty INI. Retire the legacy GameSettings
reader that published custom values globally.

The parser intentionally accepts a conservative single-line INI subset. Native
global parsing of unusual manual values may differ (e.g. out-of-range values).
SAF writes are not atomic and provider failures can leave partial files. No
automatic migration of legacy GameSettings files. Game list/UI, localization and
native reload after UI save remain the next stage. Tests added; Android build
and actual SAF integration remain unverified.

## Stage 6 — game-specific settings UI

Add a non-exported dedicated title editor reachable from the game library's
long-press properties sheet. Use the nine native-supported options only,
existing localized resolution/filter choices, English and Japanese UI strings,
explicit Save, per-option inheritance and reset-all, and a discard confirmation.
Retain the detached session in a ViewModel across Activity recreation. The
global SettingsActivity, SystemSaveGame, native plugin authorization and other
game-library actions remain unchanged. Saved values take effect on the next
game launch; do not reload a different running title.

Storage uses the previous stage's SAF path. Reads/writes are synchronous as in
the existing settings UI; SAF write atomicity and process-death restoration
of unsaved drafts are still unimplemented. No unsupported per-title settings
are exposed. Android build and device tests are required (rotation, back,
discard, save failure, two-title isolation, all nine options, JP/EN strings,
zero title ID, and launch with saved/cleared overrides).
