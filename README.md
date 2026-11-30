# Azahar YW Compatibility Fork

**『妖怪ウォッチ』シリーズの互換性と使いやすさを改善する非公式 [Azahar](https://github.com/azahar-emu/azahar) フォークです。** YW2の通信・カメラ・HOMEメニュー、バスターズ関連の修正、YW3・バスターズ2向け仮想YCチップ機能などを開発しています。

Maintained by [AlexanderGG](https://github.com/AlexanderGG-0520). Based in part on the YW2 local-play fixes from [utosa123/azahar](https://github.com/utosa123/azahar).

> [!IMPORTANT]
> **Azahar公式とは別の非公式フォーク**です。各機能は実験的で、すべてのゲーム・OS・オンラインサービスに対する互換性や動作保証はありません。
>
> **この `integration/yw` が主要開発ブランチです。** `master` には新しい互換性修正が原則未統合です。一方で、開発先端には未リリースのコードが含まれる場合があります。
>
> 使用・アップデートの前に**セーブデータ、NAND、SDMC、ユーザーデータ**をバックアップしてください。

[**Releases（ダウンロード）**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases) · [**v0.5.1 リリースノート**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases/tag/yw-v0.5.1) · [**v0.6.0 変更内容**](docs/releases/yw-v0.6.0.md) · [**Issues**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues) · [**開発ブランチ**](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/integration/yw) · [**English**](#english)

## ブランチとリリース

| 参照先 | 役割 |
| --- | --- |
| [`master`](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/master) | デフォルトブランチ。**最新の独自機能は未統合**。READMEはフォーク全体の案内を兼ねています。 |
| [`integration/yw`](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/integration/yw) | **現在の主要開発ブランチ**。リリース前の実験的な修正を含む場合があります。 |
| [Releases / `yw-vX.Y.Z` タグ](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases) | 各版の固定ソース・配布物・変更履歴。 |
| [`yw2-120fps-v1-beta`](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/yw2-120fps-v1-beta) | 別系統の120 FPS実験。操作への副作用があり、常用非推奨。 |

公開版は[Releases一覧](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases)を参照してください。v0.5.1はAndroid設定の修正版です。`integration/yw`にはPR #55のv0.6.0向け機能が統合済みですが、配布の有無はReleasesで確認してください。**開発ブランチと公開タグは別のコード状態です。**

## 機能・検証状況

以下は主に**`integration/yw` と該当リリース**での実装・検証状況です。`master` のコードに全機能が含まれるという意味ではありません。また、CIビルドの成功とゲーム上の動作確認は区別しています。

| 機能 | 確認できている範囲・制限 |
| --- | --- |
| **YW2ローカル通信** | [utosa123/azahar](https://github.com/utosa123/azahar)由来のNWM/UDS worker-polling修正を継承。日本版の通信成功は元フォークで確認。対戦・交換などの全環境での成功は未保証。 |
| **Multiplayer Room経由のすれちがい通信（CECD）** | 実験的なメッセージ転送。ローカルの『妖怪ウォッチ2 真打』2インスタンスで**ツチノコパンダがVIPルームに出現**したことを確認。全OS・全タイトルは未検証。 |
| **Qt / Linuxカメラ** | キャプチャ開始・停止と共有カメラの処理を改善。Linuxの『YW2 ふしぎなレンズ』で緑一色問題の改善を確認。 |
| **HOME / DSP / APT** | HOME往復に関連するイベント・セマフォ競合への修正を含む。LinuxでYW2との往復成功履歴あり。**v0.4.4**ではDiscord有効時のHOME起動停止箇所を通過したが、同版での画面操作やHOMEからのゲーム起動は未検証。 |
| **Level256 Network v2.0.1** | 署名付き3GXの確認・対象プロセス／Capability限定の互換処理をオプトインで実装。**Linuxの『バスターズ 赤猫団 月兎組』でSELECTメニュー表示、オンライン募集部屋表示・入室を確認**。他OS・全機能の保証ではない。 |
| **Level256追加修正** | `FS_USER::GetMediaType`、乱数IPC、Windowsの非ブロッキング接続エラー変換、タイトル切替時の残存ハンドル／セッション解放など。**Windows MSYS2版をWineで実行したLevel256新規登録成功**は確認済みだが、Windowsネイティブの同等検証ではない。 |
| **Qtデスクトップのマウスボタン割り当て** | v0.4.1で導入、v0.4.3でMB1表記・最大27ボタン対応、`[not set]`表示や入力プロファイル保存の修正。対応数はOS・マウスに依存。 |
| **Discord Rich Presence** | v0.4.3でHOMEからのタイトル切り替え時の更新処理を変更。v0.4.4でDiscord有効時のHOME起動デッドロックを修正。ゲーム操作を含む完全な実機能確認は未完了。 |
| **セーブ日時** | YW2・バスターズの本体Offset Time変更後に生じる将来日時への対応と回帰テスト。重要データのバックアップは必要。 |

| **Azahar 2127系の選択的バックポート（v0.5.0）** | 3GX v3、ROM Bundle（BCCI/BCXI/BCIA）、FastInterp、実験的MSAA、LLEサービスのセーブステート・ローカルRPCなど。公式版との完全な同等性は未保証。 |
| **Android設定（v0.5.1）** | シミュレートRTCの空欄・不正値によるクラッシュ経路を修正。実機再検証は未完了。 |
| **仮想YCチップ（v0.6.0向け）** | Qt・Android Vanillaの管理画面、妖気選択、生成・挿入・取り出し・消費状態の保存。マグナムとスキヤキで一部妖気を検証済み。 |
| **更新機能（v0.6.0向け）** | リリースタグ表示、フォーク専用更新通知、検証付きダウンロード、OS別更新処理。各OSでの実動作検証は未完了。Archはpacmanで管理。 |

Pretendoなど外部サービスの常時利用や全機能の互換性は保証しません。

## 仮想YCチップ・妖気解放（v0.6.0向け）

| タイトル | 検証状況 |
| --- | --- |
| バスターズ2 マグナム | てんくう・だいち・ぼうけん・シャドウの解放を確認。一部で消費後の再読み取りも確認。 |
| YW3 スキヤキ | てんくうの解放・消費・再読み取りで妖気なしを確認。 |
| バスターズ2 ソード / YW3 スシ・テンプラ | 対応候補。実動作検証は保留。 |

1. ゲームを起動して妖気読み取り画面へ進みます。
2. デスクトップでは **File → Virtual YC Chip Manager**、Android Vanillaではゲーム内の **amiibo → Virtual YC Chip Manager** を開きます。
3. 妖気を選択し、名前を付けてチップを生成・挿入します。
4. ゲーム内で妖気を解放し、チップを取り出します。Androidでは管理画面を開き直して消費状態を更新します。

仮想チップは `.ayc` 形式で、デスクトップのユーザーディレクトリ内 `yc-chips` またはAndroidのアプリ専用ストレージに保存されます。97項目のカタログは全妖気の解放保証ではありません。実物メダルの完全互換性も未検証です。[調査記録](docs/yw-yc-nfc-reverse-engineering.md)を参照してください。

## ダウンロード・インストール

[GitHub Releases](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases)から対象版を選んでください。以下は配布ファイルの命名規則です。実際に添付されたアセットのみ利用できます。

| OS | ファイル |
| --- | --- |
| Windows | `azahar-yw-vX.Y.Z-windows-msys2-installer.exe` / `azahar-yw-vX.Y.Z-windows-msys2.zip` |
| macOS | `azahar-yw-vX.Y.Z-macos-universal.zip` |
| Android | `azahar-yw-vX.Y.Z-android-arm64.apk`（署名付きVanilla） |
| Linux | `azahar-yw-vX.Y.Z-linux-appimage.AppImage` / `azahar-yw-vX.Y.Z-linux-appimage-wayland.AppImage`（v0.6.0向け配布予定） |
| Arch / CachyOS | `azahar-yw-git` |
| 共通 | `SHA256SUMS.txt` |

### アプリ内アップデート（v0.6.0向け）

Windows、macOS、AppImage、Android Vanilla向けにフォークの更新通知・検証付きダウンロード・更新処理を実装しています。OSのインストール確認や権限が必要な場合があります。AppImageは手動で再起動してください。各OSでの実動作検証は未完了です。更新に失敗した場合はReleasesから手動更新してください。Arch版はpacmanを使用します。更新前にユーザーデータをバックアップしてください。

### Android / Obtainium

AndroidアプリIDは `io.github.alexandergg0520.azaharyw`。公式Azaharとは別アプリです。Google PlayではなくGitHub Releasesで配布しています。

1. [Obtainium](https://github.com/ImranR98/Obtainium/releases)に `https://github.com/AlexanderGG-0520/alec-ofc-azhr` をGitHubソースとして追加。
2. **Include prereleases** を有効化。
3. APKフィルターに `^azahar-yw-v[0-9]+\.[0-9]+\.[0-9]+-android-arm64\.apk$` を設定。
4. 対象APKをインストールして更新を管理。

上書き更新には同一アプリIDと署名鍵が必要です。debug署名版からの移行などでは再インストールが必要な場合があるため、**削除前にユーザーデータをバックアップ**してください。Android版にはLevel256互換モード・登録診断の設定項目がありますが、**Android実機での動作検証が完了したという意味ではありません**。

### Arch Linux / CachyOS

`integration/yw` に `packaging/aur/PKGBUILD`・ランチャーなどの**`azahar-yw-git`用パッケージ定義**があります。リポジトリに定義があることは**AURへの公開を意味しません**。AUR上で確認できた場合に限ってAUR helperを使用してください。取得した`packaging/aur`ディレクトリでは、必要な依存関係を用意して`makepkg -si`でローカルビルドできます。

このパッケージは`/usr/bin/azahar-yw`を使用し、公式Azaharとは別のXDGユーザーデータ領域を使う設計です。署名付きpacmanリポジトリは公開済みタグに固定してビルドする構成です。設定と署名鍵の確認後、`sudo pacman -Syu azahar-yw-git` で導入・更新できます。実際の配布状況はリポジトリで確認してください。

署名付きpacmanリポジトリの構成・署名鍵の管理・インストール方法は[Arch/CachyOS向けpacmanリポジトリ手順](docs/yw-pacman-repo.md)を参照してください。

### Linux（開発ソースからビルド）

~~~sh
git clone --recursive https://github.com/AlexanderGG-0520/alec-ofc-azhr.git
cd alec-ofc-azhr
git switch integration/yw
git submodule sync --recursive
git submodule update --init --recursive
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DENABLE_ROOM_STANDALONE=OFF \
  -DENABLE_DISCORD_RPC=ON
cmake --build build --parallel 6
./build/bin/Release/azahar
~~~

Azaharの通常のビルド依存関係（CMake・Ninja・Qt 6開発パッケージなど）が必要です。バージョン固定で再現する場合は`git switch --detach yw-v0.5.1`などで**タグ**を選んでください。`master`からのビルドでは新機能が揃いません。

## ローカル通信とすれちがい通信

- **ローカル通信:** 双方でYW2向け修正を含むビルドを使用して、同じAzahar Multiplayer Roomへ接続。仮想本体の識別情報（MACアドレスなど）を重複させず、日本版ではリージョン（JPN）も揃えてください。
- **すれちがい通信:** 対応ビルドの双方がゲームを起動し、ゲーム側ですれちがい通信の登録・設定を済ませてください。Room経由のCECD交換にUDSの対戦開始は不要です。
- 同じRoomにいるだけでゲーム通信の成功を保証するものではありません。CECDはセーブフラグを直接書き換える機能ではありません。**バックアップ済みの検証用データで試してください。**

## 不具合報告・クレジット

[GitHub Issues](https://github.com/AlexanderGG-0520/alec-ofc-azhr/issues)で報告してください。報告時はOS、ゲームの版、再現手順、**ブランチ／リリースタグとコミットSHA**、関係する`azahar_log.txt`の抜粋を揃えてください。共有前にログから**秘密鍵・アカウント情報・個人情報**を削除してください。

- [Azahar Emulator](https://github.com/azahar-emu/azahar): オリジナルのオープンソース3DSエミュレーター
- [utosa123/azahar](https://github.com/utosa123/azahar): YW2ローカル通信互換性の先行修正
- [AlexanderGG](https://github.com/AlexanderGG-0520): このフォークの変更・検証・保守

**ChatGPT / OpenAI Codex** を調査、実装補助、レビュー、文書作成に利用しています。実行時の検証・採否はメンテナーが担います。公式Azaharへの採用・承認を意味しません。

この開発ブランチは GNU GPL version 3 or any later version（GPL-3.0-or-later）で配布します。ライセンス原文は[`LICENSE`](LICENSE)を参照してください。既存のGPLv2+のソースに対するライセンス表示と[`license.txt`](license.txt)（GPLv2原文および既存のアイコン表示）、第三者の著作権・ライセンス表示は維持します。過去のリリースのライセンスは変更しません。ゲームROM、ファームウェア、暗号鍵、Level256プラグイン・認証情報等は配布していません。

---

## English

**Azahar YW Compatibility Fork** is an **unofficial, independent** [Azahar](https://github.com/azahar-emu/azahar) fork maintained by [AlexanderGG](https://github.com/AlexanderGG-0520), based in part on [utosa123's YW2 local-play work](https://github.com/utosa123/azahar). It focuses on *Yo-kai Watch 2* multiplayer, experimental StreetPass, camera and HOME Menu compatibility, plus selected *Yo-kai Watch Blasters* / Level256 work and experimental virtual YC chips for YW3 and Blasters 2.

**Branches:** [`master`](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/master) is the default **legacy-code branch**, while **[`integration/yw`](https://github.com/AlexanderGG-0520/alec-ofc-azhr/tree/integration/yw)** is the main development branch. Do not assume features described above exist on `master`. Release tags contain separate, fixed snapshots.

**Downloads:** Check [Releases](https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases) for the latest published version and its actual assets. v0.5.1 is the Android settings hotfix. The v0.6.0 changes are integrated in this branch; see [release notes](docs/releases/yw-v0.6.0.md). Integration does not mean publication. Windows installer/portable ZIP, macOS Universal ZIP, signed Android arm64 APK and planned Linux AppImages (default/Wayland, v0.6.0) are distribution targets.

### Feature status

- **YW2 local play:** Inherits the upstream-fork NWM/UDS worker-polling workaround; broad compatibility is not guaranteed.
- **StreetPass over multiplayer rooms:** Experimental CECD delivery, locally verified with two YW2 Shin'uchi instances producing a **visible Pandanoko in the VIP room**; other environments remain unverified.
- **Linux camera:** Locally confirmed fix for YW2 Fushigi Lens displaying a solid green image.
- **HOME / Discord:** HOME/DSP event-race mitigations and Discord title updates. v0.4.4 resolves a HOME startup deadlock associated with Discord Rich Presence; passing the previously blocking startup stage was verified, **not** full on-screen HOME navigation or launching a game.
- **Level256 Network v2.0.1:** Opt-in, restricted signed-3GX compatibility. On Linux, the signed plugin displayed its SELECT menu and *Yo-kai Watch Blasters Red Cat Corps* listed and entered an online room. This is **not blanket support** for every service, OS, or game. Level256 is not distributed here.
- **Mouse input:** Qt desktop button mapping, MB1–MB27 labels and profile fixes in v0.4.3 onward; available buttons depend on hardware and OS.
- **Save dates:** Targeted YW2 and Blasters date-normalization fixes. Always back up saved data.

- **v0.5.0:** Selected Azahar 2127-series backports (3GX v3, ROM bundles, FastInterp, experimental MSAA, selected LLE savestates/local RPC). Not full upstream parity.
- **v0.5.1:** Android System settings crash-path fix for invalid simulated RTC values; on-device revalidation remains pending.
- **v0.6.0 development:** Virtual YC manager and fork-specific updates; OS-level runtime verification is pending.

### Virtual YC chips (v0.6.0 development)

Selected Yo-ki unlocks were verified in Japanese Blasters 2 Magnum (Sky, Earth, Adventure, Shadow) and YW3 Sukiyaki (Sky, including consumption and re-read as empty). Sword, Sushi, Tempura and other Yo-ki remain unverified. The 97-entry catalog does not guarantee every aura can be unlocked.

Start the game and enter its Yo-ki scan screen. Open **File → Virtual YC Chip Manager** on desktop or **amiibo → Virtual YC Chip Manager** in Android vanilla. Create a named chip, insert it, perform the in-game unlock, then eject. Reopen the Android manager to refresh status. AYC files persist in the desktop user directory or Android app-private storage. Back up data before uninstalling. Physical medal compatibility is not established.

### In-app updates (v0.6.0 development)

Fork-specific notifications, verified downloads and platform update paths target Windows, macOS, AppImage and Android vanilla. OS permissions and installation confirmation may be required; AppImages require a manual restart. Runtime verification is pending; use the release page if an update fails. Arch Linux uses pacman.

### Installation notes

- **Android / Obtainium:** Add `https://github.com/AlexanderGG-0520/alec-ofc-azhr` as a GitHub source and enable prereleases. APK regex: `^azahar-yw-v[0-9]+\.[0-9]+\.[0-9]+-android-arm64\.apk$`. Android package ID: `io.github.alexandergg0520.azaharyw`. Keep release signing keys consistent; back up data before uninstalling a debug build. Android Level256 behavior is not verified on-device.
- **Arch / CachyOS:** Configure the signed [pacman repository](docs/yw-pacman-repo.md), verify its public key, then use `sudo pacman -Syu azahar-yw-git`. Packages are built from published release tags. A [PKGBUILD](packaging/aur) is also provided; AUR publication is not implied.
- **Linux:** Clone with submodules, switch to `integration/yw`, then build with CMake/Ninja and Qt 6 development dependencies. For reproducible releases, check out the matching `yw-vX.Y.Z` tag.

Use separate console identities and join the same multiplayer room for YW2 local play. For experimental StreetPass, both peers need games running and StreetPass configured. **Always back up your saves, NAND, SDMC and user data.** Build success alone is not proof of game compatibility, including for Level256 and Pretendo.

This is an independently maintained, AI-assisted project with maintainer review and targeted runtime verification. This development branch is distributed under the GNU GPL version 3 or any later version (GPL-3.0-or-later); see [`LICENSE`](LICENSE). Existing GPLv2+ source notices and the original [`license.txt`](license.txt), including its icon notices, are retained, as are third-party license and copyright notices. Previously published releases retain their original licensing.
