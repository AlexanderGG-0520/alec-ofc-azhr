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
