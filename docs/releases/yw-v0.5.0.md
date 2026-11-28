# Azahar YW Compatibility Fork v0.5.0 — Prerelease

This is a major experimental update incorporating selected improvements from Azahar 2127 and 2127.0.1. It is not a full upstream rebase or a claim of feature parity.

## Highlights

- **3GX v3:** Added v3 header and built-in data handling while retaining v2 compatibility and existing scoped plugin checks.
- **ROM Bundles:** Added desktop discovery, creation and extraction of BCCI/BCXI/BCIA, bounded TAR/Z3DS reads, selected update/DLC handling, and bundle-aware savestate identity. BCIA installation is restricted to supported layouts and rejects conflicting existing content; not all bundle shapes are supported.
- **FastInterp:** Added the optional CPU backend on supported GCC/Clang builds.
- **MSAA:** Backported experimental multisample rendering for OpenGL and Vulkan; off by default.
- **Savestates:** Backported selected LLE service state handling and local save/load RPC requests. Matching configuration is required; live host connections are not restored and LLE audio remains unsupported.
- **Build and reliability:** Fixed ResultVal rvalue dereferencing, Vulkan-Hpp platform definition mismatch, bounded UDP RPC replies, and strengthened archive and state validation.
- **Licensing:** This release is distributed under GPL-3.0-or-later, preserving existing source and third-party notices. Earlier releases retain their original licenses.

## Validation and limitations

The maintainer's Linux Release build at PR #46 commit `a2d13b098` completed successfully. CTest reported 241 passed, 5 skipped (DSP/audio), and zero failed across 246 registered entries. The original build output was redirected to a log, so disappearance of all warnings has not been independently confirmed. These results are not game-level testing.

The new backports and existing compatibility features have not undergone a fresh comprehensive runtime test for this version. In-game regressions, GPU/driver behavior, Level256/Pretendo compatibility, HOME transitions and save-state compatibility are not guaranteed. Keep experimental settings disabled unless needed. Back up saves, NAND, SDMC and user data before upgrading; retain normal in-game saves rather than relying on savestates across versions.

Report reproducible problems in [GitHub Issues](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues), including OS, GPU/driver, title and update version, release/commit, steps and sanitized logs. Do not upload keys, credentials, ROMs or personal data.

## Distribution

The release workflow is configured to build Windows MSYS2 installer and portable ZIP, macOS Universal ZIP, signed Android arm64 APK and SHA256 checksums; Arch packaging is validated separately. Download only assets actually attached to this release. Android application ID remains `io.github.alexandergg0520.azaharyw`; Obtainium users should enable prereleases. Linux users can build from the matching tag.

## 日本語

Azahar 2127 / 2127.0.1 の主要改善を選択的に取り込んだ実験的なプレリリースです。3GX v3、ROM Bundle、FastInterp、MSAA、LLEサービスのセーブステート・ローカルRPCなどを追加し、ビルドや境界チェックを改善しました。公式版との完全な同等性を意味しません。

LinuxのReleaseビルドは成功し、CTestは246件登録・241件成功・5件スキップ・失敗0件でした（PR #46）。本版のゲーム実動作検証は未実施です。不具合はGitHub Issuesで報告してください。アップデート前には必ずユーザーデータをバックアップしてください。

## Credits

Azahar Emulator Project, Citra Emulator Project, utosa123, AlexanderGG, and upstream contributors. AI-assisted development and review using ChatGPT/OpenAI Codex. This is an unofficial fork.
