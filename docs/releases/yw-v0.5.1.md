# Azahar YW Compatibility Fork v0.5.1 — Prerelease

This is a maintenance update following v0.5.0.

## Android hotfix

- Fix a crash path in the System settings screen when the simulated RTC row is rendered with an empty or malformed `init_time` value.
- Use the same strict UTC date parser for the settings row and date/time picker, accepting decimal epoch seconds and legacy date strings.
- Fall back to the native RTC default for invalid values without rewriting unrelated settings or resetting the emulated console identity.
- Add regression tests for malformed values and unchanged settings edit sessions.

See [PR #50](https://github.com/AlexanderGG-0520/alec-ofc-azhr/pull/50).

## Validation and limitations

The original on-device crash and reported settings reset have not yet been independently reproduced or verified on a physical Android device. The fix addresses an identified crash path; persistent data loss has not been confirmed. Back up the user directory, NAND, SDMC and saves before updating. Please report any remaining issues with sanitized logs and reproduction steps.

This remains an experimental prerelease. The v0.5.0 limitations concerning runtime compatibility, selected upstream backports and savestates still apply.

## Distribution

The release pipeline targets Windows MSYS2 installer and portable ZIP, macOS Universal ZIP, signed Android arm64 APK and SHA256 checksums. Arch packaging is validated separately. Download only assets actually attached to the release. Android package ID remains `io.github.alexandergg0520.azaharyw`. Obtainium users should enable prereleases.

## 日本語

Android版のシステム設定をスクロールしたとき、シミュレート時計の空欄・不正な日時によってクラッシュする経路を修正しました。既存の設定や本体識別情報を意図的に初期化する変更はありません。報告されたクラッシュおよび設定消失については、実機での再検証が必要です。更新前にユーザーデータをバックアップしてください。

## Credits

Azahar Emulator Project, Citra Emulator Project, utosa123, AlexanderGG, and upstream contributors. AI-assisted development and review using ChatGPT/OpenAI Codex. This is an unofficial fork distributed under GPL-3.0-or-later.
