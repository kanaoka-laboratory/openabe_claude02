# トラブルシューティング

*[English](../en/troubleshooting.md)*

症状から引く索引です。エラーコードの詳細は[`errors-and-diagnostics.md`](errors-and-diagnostics.md)を、ビルドの問題は[`getting-started.md`](getting-started.md)を参照してください。

## ビルド/セットアップ

| 症状 | 原因 | 対処 |
|---|---|---|
| `make: *** ZROOT is undefined. Need to source env file: . ./env.` | `env`をsourceせずに`make`を実行した、または`./env`を(sourceではなく)実行してしまった | 同じシェルで`. ./env`(先頭のドットを付けて)を実行してから`make`を実行する |
| `make deps`(RELICのビルド)中の`fatal error: gmp.h: No such file or directory` | `libgmp-dev`(またはプラットフォーム相当品)が未インストール | GMP開発ヘッダーをインストールする。`getting-started.md`の§2〜3を参照。**この環境で確認済み**: この失敗がまさにそのまま再現しました — `VALIDATION_REPORT.ja.md`参照。 |
| `zparser.yy`/`zscanner.ll`のビルドステップが失敗する / "bison: command not found" / "flex: command not found" | `flex`/`bison`が未インストール | 両方をインストールする。リポジトリには生成済みのパーサーはチェックインされていない |
| `relic`/`crypto`/`ssl`のシンボルに関するリンクエラー | `make deps && make src`が完了する前に`examples`/`cli`をビルドした、または部分的なビルドと新規ビルドが混在した | リポジトリルートで`make clean`してから順番通りに再ビルドする |

## 実行時 — 構築/初期化

| 症状 | 原因 | 対処 |
|---|---|---|
| `std::runtime_error("InitializeOpenABE: Could not initialize the OpenABE")` | `OpenABE_initialize`内でRELICまたはOpenSSLの初期化に失敗した | ビルドにバンドルされた/リンクされたOpenSSLが健全であることを確認する。これはアプリケーションコード側で回避できるものではなく、再ビルド/再デプロイのみが対策となる |
| `AssertLibInit`からの`runtime_error`(「ライブラリが初期化されていません…」) | このプロセスで`InitializeOpenABE()`より前に何らかのAPI呼び出しが実行された | `main()`(または相当するプロセスのエントリポイント)の一番最初の行として`InitializeOpenABE()`を呼び出す |
| `OpenABECryptoContext`を構築する際の`ZCryptoBoxException("Invalid input: unrecognized scheme ID")` | `"CP-ABE"`または`"KP-ABE"`以外の文字列を渡した — 特に、`"MA-ABE"`はそのクラス自身のヘッダーコメントに記載されているにもかかわらず受け付けられ**ません** | `"CP-ABE"`または`"KP-ABE"`を使用する。`API_USABILITY_GAPS.ja.md`の`MA-ABE-string-unsupported`の finding を参照 |
| カスタムの`ec_id`で`OpenPKEContext`/`OpenPKSIGContext`を構築する際の`ZCryptoBoxException` | `OpenABE_convertStringToCurveID`が認識しない曲線ID文字列を渡した(`NIST_P256`、`NIST_P384`、`NIST_P521`、`BN_P256`、`BN_P382`のみが受理される) | 受理される文字列のいずれかを使用する。`parameters-and-algorithms.md`参照 |

## 実行時 — 暗号化/鍵発行

| 症状 | 原因 | 対処 |
|---|---|---|
| 「公開パラメータ(MPK)が利用できません」という例外 | `generateParams()`(発行機関)または`importPublicParams()`(それ以外の全員)より前に`encrypt()`/`keygen()`を呼び出した | 呼び出し順序を修正する。`concepts-and-roles.md`の「APIの呼び出し順序に関する要件」を参照 |
| 「秘密パラメータが利用できません」という例外 | MPKのみをインポートしMSKをインポートしていないプロセスで`keygen()`を呼び出した | `keygen()`を呼び出すべきは、(`generateParams()`または`importSecretParams()`を呼び出した)発行機関プロセスのみである |
| 「無効なポリシー」/「無効な関数入力」という例外 | ポリシーまたは属性リスト文字列に構文エラーがある(括弧の不整合、区切り文字の誤り) | 属性リストは先頭に`|`が必要で、`|`区切りの属性名を並べる(`ATTR_SEP`)。ポリシーは`and`/`or`/括弧を使う。`parameters-and-algorithms.md`参照 |
| `keygen()`/`encrypt()`から`ZCryptoBoxException("Invalid functional input for ABE key")`としてスローされる、`Driver::error ...: syntax error, unexpected '\|', expecting an integer`(または「expecting an integer」に言及する類似のメッセージ) | `=`を数値でない値とともに使用した。例: `"role=doctor"` — 文法では`=`の後には`name=NUMBER`しか受け付けられない。**本パスで直接再現しました**(`VALIDATION_REPORT.ja.md`参照)。 | 文字列値の属性には代わりに`:`を使う: `"role:doctor"`。`=`は数値/日付属性専用として予約する(例: `Floor=3`)。`parameters-and-algorithms.md`参照。 |

## 実行時 — 復号

| 症状 | 原因 | 対処 |
|---|---|---|
| `decrypt()`が`false`を返し、例外は発生しない | 鍵の属性がポリシーを満たしていない(想定内でありバグではない)、暗号文が破損/改ざんされている(GCMタグ検証失敗)、または誤った鍵IDが使用された、のいずれか | これは設計上のフェイルクローズです — それ以上「開封」しようとしないでください。意図した鍵を使用したか、また暗号文バイト列が転送中/保存中に改変・切り詰められていないかを確認してください |
| `decrypt()`は成功する(`true`)が、復元されたテキストがガーベジである | ほぼ確実に、エクスポート側とインポート側のコンテキストで`base64encode`フラグが食い違っているか、誤った鍵ブロブを誤った鍵IDスロットにインポートしている | 両側が同じ`base64encode`値でコンテキストを構築しているか、また対応する鍵/パラメータのブロブを使用しているかを確認する。`testing-and-verification.md`に従って往復テストを追加する |
| 2引数の`decrypt(ciphertext, plaintext)`が`ZCryptoBoxException("Key Manager not enabled!")`をスローする | 先に`enableKeyManager(userId)`を呼び出さずにキーストアマネージャ検索のオーバーロードを呼び出した | 1引数の`decrypt()`オーバーロードを使う前に`enableKeyManager()`を呼び出す。あるいは、鍵IDが既知であれば2引数版ではなく`decrypt(keyID, ciphertext, plaintext)`オーバーロードを使う |

## 実行時 — 署名

| 症状 | 原因 | 対処 |
|---|---|---|
| `verify()`が`false`を返す | 署名後にメッセージが改変された、誤った公開鍵をインポートした、または署名バイト列が破損した | 原因にかかわらず同じように扱う: メッセージを拒否する。「部分的に信頼する」ことは試みない |

## 一般的な診断アプローチ

1. 問題を起こしている呼び出しが、2種類のエラー通知方式(例外か真偽値の戻り値か — `errors-and-diagnostics.md`参照)のどちらに当てはまるかを特定する。
2. 例外の場合: 開発/デバッグビルドで`ex.what()`を出力し(本番のエンドユーザー向け出力には決して出さない)、`errors-and-diagnostics.md`のメッセージ表と照合する。
3. 真偽値`false`の場合: 呼び出し順序、鍵/パラメータの出所(誰がどの`base64encode`設定でエクスポートしたか)、そして暗号文バイト列が`encrypt()`の出力とまったく同じものであるか(誤って空白/改行が削られていないか、切り詰められていないか、二重エンコードされていないかなど — 「復号失敗」に見える非常によくある転送層のバグ)を確認する。
4. どちらでもない場合: あなたのコードのロジックバグだと決めつける前に、`getting-started.md`でビルド/リンク/インストールの問題がないか確認する。
