# 保守と移行

*[English](../en/maintenance-and-migration.md)*

## 本ドキュメントの対象バージョン

`VERSION`ファイル: `1.0.0`。執筆時点のコミット: `b8f9d3c8a2620c1185ca972248f7af39c1eae68c`(ブランチ`master`)。`OpenABE_LIBRARY_VERSION`(シリアライズされたすべての鍵ヘッダーに埋め込まれるバイト値、`src/keys/zkeystore.cpp:304`)は`src/include/openabe/openabe.h`で定義されています — バージョン間の鍵インポート失敗を診断する場合は、この定数の値を再確認してください。

## サポート期間

**未確認。** `SECURITY.md`、サポートポリシーの記載、日付付きのリリースノートは、いずれもこのリポジトリ内に見つかりませんでした。upstreamプロジェクトは`github.com/zeutro/openabe`です。新規の本番デプロイでこのライブラリに依存する前に、そのリポジトリのissueトラッカーとリリース履歴を直接参照して現在の保守状況を確認してください — 本ドキュメントセットは、チェックアウトしたソースから検証できないサポート期間についての主張を行うことはできません。

## このリポジトリで見つかった非推奨・非推奨的な項目

`src/**/*.h`、`src/**/*.cpp`に対してリポジトリ全体で`deprecat`を検索しましたが、非推奨の*暗号*APIを説明する結果は見つかりませんでした。`git log`内で見つかった「非推奨(deprecated)」への言及は、暗号APIの表面ではなく**ビルドシステムの変数**に関するものだけです:
- `LOCAL_INSTALL_BIN` — `INSTALL_PREFIX`を優先すべき非推奨として記載されています(コミット`a8f4b3a`「LOCAL_INSTALL_BIN is deprecated - set INSTALL_PREFIX that is used currently」、コミット`5dd7a5c`も参照)。ビルドスクリプトがまだ`LOCAL_INSTALL_BIN`を参照している場合は、代わりに`Makefile`/環境変数で`INSTALL_PREFIX`を設定するよう移行してください。

`zcrypto_box.h`経由で到達可能な非推奨のアルゴリズム、モード、パラメータは見つかりませんでした。これはアップグレードのたびに再確認する価値があり、常に真であると仮定すべきではありません — アップグレードチェックリストの一部として同じ検索(`grep -rniE "deprecat" src/`)を再実行してください。

## バージョン間でのデータ/鍵形式の互換性

エクスポートされるすべての鍵/パラメータブロブには、インポート時に検証されるライブラリバージョンバイトが埋め込まれています: `ASSERT(keyHeader.at(0) <= OpenABE_LIBRARY_VERSION, OpenABE_ERROR_INVALID_LIBVERSION)`(`src/keys/zkeystore.cpp:304`)。これは次を意味します:
- インポートする側のライブラリバージョンよりも**新しい**バージョンでエクスポートされたブロブは、`OpenABE_ERROR_INVALID_LIBVERSION`(「入力構造がライブラリバージョンと一致しません」)で拒否されます(フェイルクローズ)。
- **同じかそれより古い**バージョンでエクスポートされたブロブは、このチェック(`<=`による判定)は通過しますが、それだけでシリアライズされた本体のフォーマットが変わっていないことまで保証されるわけではありません — メジャー/マイナーバージョンの変更をまたぐ場合は、このバージョンバイト1つで安全と証明されたとみなさず、互換性の問題として明示的にテストしてください(`testing-and-verification.md`の「バージョン互換性テスト」参照)。

## アップグレードチェックリスト

1. 現在のバージョンとターゲットバージョンの間で`src/include/openabe/utils/zerror.h`を差分比較する — 新しいエラーコードには、アプリケーションのエラー応答テーブル(`errors-and-diagnostics.md`)で新たな対応が必要になる場合があります。
2. アプリケーションが直接呼び出しているクラスのシグネチャ変更について、`src/include/openabe/zcrypto_box.h`を差分比較する。
3. 上記の非推奨/危険キーワード検索を新しいソースツリーに対して再実行する。
4. 保存している鍵/暗号文の互換性コーパス(`testing-and-verification.md`参照)を新しいビルドに対して再実行する。
5. `parameters-and-algorithms.md`の表を新しいソースに対して読み直す — デフォルト値(例: `DEFAULT_BP_PARAM`、`DEFAULT_AES_SEC_LEVEL`、`OpenABE_KDF_ITERATION_COUNT`)はコンパイル時定数であり、新しいバージョンではAPIシグネチャを変えずにこれらが変更される可能性があるため、シグネチャの差分だけではこれを検出できません。
6. 再ビルド前に、`deps/relic`、`deps/openssl`のベンダー版バージョンについて既知のCVEを再確認する。

## セキュリティ更新/脆弱性情報

**このリポジトリからは未確認。** `SECURITY.md`や脆弱性開示プロセスは見つかりませんでした。upstreamの`zeutro/openabe`リポジトリのissue/リリースを追跡し、あなたのビルドが実際にリンクしているベンダー依存関係についてのCVEを別途追跡してください(使用しているOpenSSLバージョン — `deps/openssl`または使用しているシステムOpenSSLに対して`openssl version`で確認、GMP、RELICツールキット)。
