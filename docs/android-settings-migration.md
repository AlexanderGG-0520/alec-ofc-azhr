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
