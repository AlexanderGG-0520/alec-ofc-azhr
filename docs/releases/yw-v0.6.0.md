# Azahar YW Compatibility Fork v0.6.0 (prerelease)

## Changes

- Virtual YC Chip Manager for desktop and Android vanilla APK: create, insert, eject, rename and delete synthetic chips; persist consumption in the AYC format.
- Shared Japanese Yo-ki catalog for YWB2 and YW3, including the different sealing master numbers.
- Release builds display the release tag instead of a short commit hash.
- Fork-specific update notification and verified downloads. Windows installer, portable ZIP, macOS bundle, Linux AppImage and Android APK have platform-specific update paths. Arch Linux remains managed by pacman.
- Linux AppImage and Wayland AppImage release artifacts.

## Compatibility and known limitations

Experimental: actual aura unlock and consumption were confirmed in YWB2 Magnum and YW3 Sukiyaki for selected Yo-ki. Sword, Sushi and Tempura and other Yo-ki remain unverified. Full runtime regression testing and cross-platform updater testing are deferred; please report problems through GitHub Issues with version, OS, game version and relevant redacted logs.

Android YC management and self-update target the vanilla APK, not Google Play. Updating Android requires the same signing certificate and system installation confirmation. Desktop updates may require permissions; AppImage restart is manual. Keep backups of user data and the old application. Automatic recovery after power loss or a post-update startup crash is not implemented.

Do not use debug-signed validation APKs as release updates.

---

## 日本語

### 主な変更点

- **仮想YCチップマネージャー**をデスクトップ版とAndroid Vanilla APKに追加しました。仮想チップの生成・挿入・取り出し・名前変更・削除が可能で、妖気の消費状態をAYC形式で保存します。
- 妖怪ウォッチバスターズ2（YWB2）と妖怪ウォッチ3（YW3）で日本語の妖気カタログを共通化し、「ふういん」のゲーム別マスター番号にも対応しました。
- リリースビルドのバージョン表示を、短縮コミットハッシュからリリースタグに変更しました。
- フォーク専用の更新通知と検証付きダウンロードを追加しました。Windowsインストーラー・ポータブルZIP、macOSアプリバンドル、Linux AppImage、Android APKにそれぞれの更新処理を用意しています。Arch Linux版は引き続きpacmanで管理します。
- Linux向けAppImage（通常版・Wayland版）の配布を追加しました。

### 互換性と既知の制限

本リリースは実験的なプレリリースです。妖怪ウォッチバスターズ2 マグナムおよび妖怪ウォッチ3 スキヤキの一部の妖気で、ゲーム内の妖気解放・消費を確認しています。ソード・スシ・テンプラおよびその他の妖気は未検証です。包括的な回帰テストと各OSでのアップデーターの実動作検証は保留しています。不具合は [GitHub Issues](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues) に、バージョン・OS・ゲームのバージョン・機密情報を除いた関連ログを添えて報告してください。

Androidの仮想YCチップ管理とアプリ内更新はVanilla APKが対象で、Google Play版は対象外です。上書き更新には同じ署名証明書とOSのインストール確認が必要です。デスクトップでは更新に必要な権限が求められる場合があります。AppImageの更新後は手動で再起動してください。ユーザーデータと旧バージョンのバックアップを保持してください。更新中の停電や更新後の起動時クラッシュからの自動復旧は未実装です。

デバッグ署名された検証用APKをリリース版の更新に使用しないでください。
