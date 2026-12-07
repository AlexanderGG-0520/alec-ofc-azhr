# Azahar YW Compatibility Fork

**『妖怪ウォッチ』シリーズの互換性と使いやすさを改善する、非公式・独立の3DSエミュレーターAzaharフォークです。**

[AlexanderGG](https://github.com/AlexanderGG-0520) が保守し、[Azahar](https://github.com/azahar-emu/azahar) と [utosa123氏のYW2ローカル通信修正](https://github.com/utosa123/azahar) を基盤としています。

[**ダウンロード**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases) · [**English**](README.md) · [**不具合報告**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues)

## ダウンロード・導入

| OS | 配布形式 |
| --- | --- |
| Windows | インストーラー、ポータブルZIP |
| Linux | AppImage（通常版・Wayland版）、Arch/CachyOS向けパッケージ |
| macOS | Universal ZIP |
| Android | 署名付きarm64 APK、Obtainiumによる更新管理 |

[Releases](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases) で公開済みのバージョンと添付ファイルを確認してください。詳細は[導入手順（英語）](docs/INSTALLATION.md)を参照してください。

> [!IMPORTANT]
> Azahar公式、任天堂、レベルファイブ、NetPass、Level256 Networkとは独立した非公式プロジェクトです。導入・更新・実験的機能の使用前に、セーブデータ・NAND・SDMC・ユーザーデータをバックアップしてください。

## 主な独自機能

- 妖怪ウォッチ2のローカル通信、カメラ、HOMEメニューの互換性改善。
- マルチプレイルーム経由のすれちがい通信と、HLE CECDによるNetPassへの実験的対応（v0.6.4）。
- 妖怪ウォッチ3・バスターズ2向け仮想YCチップ管理・妖気解放。
- Level256 Networkへのオプトイン形式の実験的対応。
- 描画、入力、セーブ日時、安定性・性能の改善、Linux Wayland/NVIDIA向け修正。
- フォーク専用アップデート通知とOS別更新機能（Arch版はpacman）。

全タイトル・全OS・全外部サービスの動作を保証するものではありません。

## ドキュメント

- [導入・更新手順（英語）](docs/INSTALLATION.md)
- [独自機能の使い方（英語）](docs/FEATURES.md)
- [動作確認状況・制限（英語）](docs/COMPATIBILITY.md)
- [不具合報告・コントリビューション方針](CONTRIBUTING.md)
- [AI利用方針](AI-POLICY.md)

## ブランチと開発方針

`master` は公開案内および旧コードのブランチです。最新の独自機能を含む主要開発ブランチは [`integration/yw`](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/integration/yw) です。公開版は[リリースタグ](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases)を参照してください。

不具合・要望は [Issues](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues) へ。Issueによる報告を優先し、実装・採否はメンテナーが判断します。AI支援による開発・貢献を認めています。

現在の開発ブランチは [GPL-3.0-or-later](https://github.com/AlexanderGG-0520/alec-ofc-azhr/blob/integration/yw/LICENSE) で配布され、旧ブランチは[従来のライセンス表示](license.txt)を保持します。既存リリースや第三者のライセンス・クレジットは維持します。

ゲームROM、ファームウェア、暗号鍵、Level256プラグイン・認証情報等は配布していません。
