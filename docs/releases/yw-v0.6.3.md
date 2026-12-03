# Azahar YW Compatibility Fork v0.6.3 (prerelease)

## Fixes

- Fixed a Windows installer auto-update race: the updater now launches an independent helper that waits for the original Azahar process to exit before starting the verified installer.
- The helper stops waiting after 120 seconds without forcibly terminating Azahar. On failure, the downloaded installer is retained and a manual recovery path is displayed.
- Portable, macOS and AppImage update paths are unchanged.

## Validation and limitations

- All distribution targets must pass the release dry-run before publication. Windows end-to-end automatic update testing remains pending.
- Updating from an older affected release may still encounter the original race because the old updater performs that transition. If necessary, close all Azahar instances and run the verified installer manually.

---

## 日本語

- Windows版の自動更新時、Azaharのプロセス終了前にインストーラーが起動する競合を修正しました。独立したヘルパーがプロセス終了を待ってから検証済みインストーラーを起動します。
- 待機の上限は120秒です。強制終了は行わず、失敗時はインストーラーを保持し、手動実行用パスを表示します。
- ポータブル版、macOS、AppImageの更新処理は変更していません。
- 公開前に全配布対象のdry-run成功を必須とします。Windowsの自動更新実動作検証は未完了です。旧版からの更新時は旧アップデーターが動作するため、従来の不具合が再発する可能性があります。その場合はAzaharをすべて終了し、検証済みインストーラーを手動で実行してください。
