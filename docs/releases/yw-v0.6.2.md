# Azahar YW Compatibility Fork v0.6.2 (prerelease)

## Fixes

- Fixed a Windows-specific SOC compatibility issue where a blocking TCP send could fail with `ENOTCONN` before a previous nonblocking connection had completed, potentially causing Level256 Network to display "Cannot reach server". For the affected addressless stream-send IPC, Azahar now waits for connection readiness and retries the failed send once, with a bounded five-second readiness wait. Nonblocking sends and UDP sends are unchanged.
- Affected versions: reproduced on v0.6.1; Windows builds v0.3.2 through v0.6.1 may have been affected. The missing connection-completion handling predates the fork; older releases were inspected but not individually reproduced.
- Initialize default filesystem I/O delay generators when creating archive and file backends, retaining the existing fallback timings and explicit device-specific generators. Normalize null generators when loading older savestates.
- Improve kernel diagnostics: routine OpenProcess target-not-found responses are no longer reported as generic errors. Preserve the original guest result, provide target PID in opt-in diagnostics, and report invalid mapping handles with source and destination context. Duplicate invalid-handle context is no longer classified as Critical.

## Validation and limitations

- Controlled Windows TCP handshake-delay reproduction: 0/5 successful early sends before the SOC fix, 5/5 afterward. The original SOC candidate passed all 261 regression tests, and the maintainer confirmed normal Level256 connectivity in the previously affected Windows environment.
- The additional filesystem and logging changes have their own regression tests; all distribution targets must pass the v0.6.2 release dry-run before publication.
- Physical 3DS comparison and exhaustive network failure/long-duration tests are not complete. Remaining unsupported SVCs, memory mapping failures and unmapped writes are not fixed by this release. The virtual YC manager remains experimental; its in-game duplication/consumption regression testing is not yet confirmed. Google Play builds remain excluded.

---

## 日本語

### 修正内容

- Windowsにおいて、ノンブロッキングTCP接続が確立する前にブロッキング送信が実行され、`ENOTCONN` が発生してLevel256 Networkで「Cannot reach server」と表示されることがある問題を修正しました。対象の宛先指定なしTCP送信IPCでは、接続完了を最大5秒待機し、失敗した送信を1回再試行します。ノンブロッキング送信やUDP送信は変更していません。
- 影響バージョン：v0.6.1で再現確認済み。Windows版v0.3.2～v0.6.1にも影響していた可能性があります。接続完了待機の欠如はフォーク以前のSOC実装にも存在していましたが、旧版ごとの再現試験は行っていません。
- FSのアーカイブ・ファイルバックエンド生成時に既定のDelay Generatorを初期化するよう修正しました。既存のフォールバック遅延値と専用Generatorを維持し、旧Savestateの未初期化状態もロード時に補正します。
- カーネル診断ログを改善しました。OpenProcessで対象PIDが存在しない場合の正常な失敗応答を汎用Errorとして重複記録せず、診断モードでは対象PIDを記録します。マッピング失敗時には無効なハンドルを明示し、重複するInvalid Handle補足ログをCriticalからDebugに変更しました。ゲストへの戻り値は変更していません。

### 検証・既知の制限

- WindowsのTCPハンドシェイク遅延再現試験では、修正前0/5回から修正後5/5回の通信成功に改善しました。SOC修正候補の261件の回帰テストが成功し、従来失敗していたWindows実環境でもLevel256接続の正常動作を確認しました。
- FSとログの追加修正は回帰テストを追加済みです。公開前にv0.6.2の全配布対象のdry-run成功を必須とします。
- 3DS実機との挙動比較および通信失敗条件・長時間動作の網羅的検証は未完了です。残存する未対応SVC、メモリマッピング失敗、Unmapped Memory Accessは今回の動作修正の対象外です。仮想YCチップ複製は引き続き実験的機能であり、ゲーム内複製・消費の回帰検証は未確認です。Google Play版は対象外です。
