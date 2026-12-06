# Azahar YW Compatibility Fork v0.6.4 (prerelease)

## Experimental NetPass support

- Implemented HLE CECD SPR state, metadata, send-slot and receive-slot operations used by NetPass (#65). NetPass can navigate locations and deliver StreetPass messages to compatible games without switching CECD to LLE.
- Validated actual incoming wandering Yo-kai in Yo-kai Watch 2, outgoing slot processing and server HTTP 200 responses.
- Added input validation, duplicate handling, Inbox and mailbox consistency checks, notification handling and rollback of partial writes when recovery operations succeed.
- Existing local-room StreetPass was tested bidirectionally with four messages per instance, including persistence after restart.

NetPass support is experimental. End-to-end delivery of outgoing NetPass messages to an independent online client has not yet been verified. Full atomicity is not guaranteed if storage fails during rollback. This release does not implement every CECD or HTTP command.

## Linux and build fixes

- Fixed Qt plugin deployment and added AppImage startup smoke tests (#66).
- Updated both x86_64 release AppImage variants to Qt 6.12.1, with Wayland EGL integration bundled in the Wayland variant (#68).
- Improved NVIDIA Wayland OpenGL compatibility and added Linux Qt compatibility settings for platform selection, shader cache and the automatic NVIDIA workaround.
- Fixed MSVC build errors in the 3GX tests and Qt frontend (#67).

## Validation

- Local CTest: 269 passed, 5 skipped, 0 failed (274 total); CECD-specific tests: 4 cases and 38 assertions.
- Native Wayland/NVIDIA and local-room StreetPass were tested using isolated profiles.
- All release distribution targets and verified payload checks must pass before publication.

## Project policy

- Adopted fork-specific AI and contribution policies (#63).

---

## 日本語

### NetPassへの実験的対応

- HLE CECDのSPR関連処理を実装し、LLE CECDへ切り替えることなくNetPassでの場所移動とすれ違い通信の受信に対応しました。
- 妖怪ウォッチ2でさすらい妖怪の受信、送信スロット処理、サーバーからのHTTP 200応答を確認しました。
- 受信データの検証、重複対策、Inbox・メールボックスの整合性検査、通知および途中書き込み失敗時のロールバックを追加しました。
- 既存のローカルルーム経由のすれ違い通信は2インスタンス間で各4件の双方向送受信と再起動後の保持を確認しました。

NetPass対応は実験的です。独立した別のオンラインクライアントへの送信データの到達は未検証です。復元処理自体がストレージ障害で失敗する場合、完全な原子性は保証されません。すべてのCECD・HTTPコマンドに対応したわけではありません。

### Linux・ビルド関連

- AppImageのQtプラグイン同梱を修正し、起動スモークテストを追加しました。
- x86_64向けAppImageの両バリアントをQt 6.12.1へ更新し、Wayland版にWayland EGL連携プラグインを同梱しました。
- NVIDIA環境のWayland OpenGL互換性を改善し、Linux向けQt互換性設定を追加しました。
- MSVCでの3GXテスト・Qtフロントエンドのコンパイルエラーを修正しました。
- フォーク独自のAI・コントリビューションポリシーを採用しました。

ローカルCTestは274件中269件成功、5件スキップ、失敗0件。CECD専用テストは4ケース・38アサーション成功です。正式公開は全配布対象のdry-runと成果物検証の成功後に行います。
