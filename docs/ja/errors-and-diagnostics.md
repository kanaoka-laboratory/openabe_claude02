# エラーと診断

*[English](../en/errors-and-diagnostics.md)*

## 2種類の異なる失敗通知スタイル — どちらが使われているかを把握する

OpenABEは2つのエラー報告の方式を混在させており、ある呼び出しがどちらの方式を使っているかを取り違えることが、「静かな失敗」バグの最も多い原因である。

1. **例外(`oabe::ZCryptoBoxException`、`oabe::MessageException`/`std::exception` のサブクラス)** — *セットアップ・プログラマー起因*のエラーに対して送出される: 不正なスキームID、不正な形式のポリシー・属性構文、MPK/MSKの欠落、不正な鍵ID。`what()` は `OpenABE_errorToString()` が返す文字列を返す(下表参照)。
   送出元: `OpenABECryptoContext` のコンストラクタ、`keygen()`、`encrypt()`、`exportUserKey()`/`exportPublicParams()`/`exportSecretParams()`、`importUserKey()`/`importPublicParams()`/`importSecretParams()`、`OpenPKEContext`/`OpenPKSIGContext` のエクスポート・インポートメソッド(`src/zcrypto_box.cpp` 全体で確認済み)。
2. **真偽値の戻り値** — *データ依存で、時として失敗することが想定される*操作に対して: `decrypt()`(両方のオーバーロード)と `OpenPKSIGContext::verify()`。これらは「この鍵ではこの暗号文を開けない」「この署名は一致しない」という通常の結果に対して意図的に例外を**送出しない** — それはバグではなく正常な動作であり、APIはそれを、捕捉すべき例外ではなく、チェックすべき値としてモデル化している。
   `bool result = ctx.decrypt(...)` — **出力パラメータを使う前に必ず `result` をチェックすること。** `src/zcrypto_box.cpp` の `decrypt()` は内部で `OpenABE_ERROR` を捕捉して `return false;` に変換しており(約283〜291行目)、捕捉された想定内の復号失敗がこの層で例外として現れることはない。
3. 素の `std::runtime_error` — 下層のRELIC/OpenSSLの初期化・終了処理が失敗した場合の `InitializeOpenABE()` / `ShutdownOpenABE()`(`src/openabe.cpp:132-151`)、および `InitializeOpenABE()` より前に `AssertLibInit()` を呼び出すコード経路が実行された場合(120〜124行目)。

これらの呼び出しの周りで**決して `catch (...) { /* 無視 */ }` を書かないこと** — このリポジトリのすべてのコード例は、真偽値の戻り値を明示的にチェックするか、`oabe::ZCryptoBoxException` を捕捉して操作を報告・中断している。

## エラーコードリファレンス(`OpenABE_ERROR`、`src/include/openabe/utils/zerror.h`)

アプリケーションレベルの統合に関連する主なコード(メッセージ本文は `OpenABE_errorToString`、`src/utils/zerror.cpp` からそのまま引用):

| コード | メッセージ | 典型的な原因 | あなたが取るべき対応 |
|---|---|---|---|
| `OpenABE_ERROR_LIBRARY_NOT_INITIALIZED` | "Library not initialized or shut down due to critical error" | `InitializeOpenABE()` より前、または `ShutdownOpenABE()` より後にAPIを呼び出した | 呼び出し順序を修正すること。再初期化なしにリトライ不可。 |
| `OpenABE_ERROR_INVALID_SCHEME_ID` | "Invalid scheme identifier" | スキーム文字列のタイプミス(例: `"MA-ABE"` — `API_USABILITY_GAPS.ja.md` 参照)、または `"CP-ABE"`/`"KP-ABE"` 以外の文字列 | 呼び出し箇所の文字列を修正すること。リトライ不可。 |
| `OpenABE_ERROR_INVALID_CURVE_ID` / `OpenABE_ERROR_INVALID_PARAMS_ID` | "Invalid curve identifier" / "Invalid group parameters ID" | `OpenPKEContext`/`OpenPKSIGContext` に認識されない `ec_id` 文字列を渡した | 受け付けられる文字列のいずれかを使うこと — `parameters-and-algorithms.md` 参照。同じ入力ではリトライ不可。 |
| `OpenABE_ERROR_NO_PUBLIC_PARAMS` | "Public parameters (MPK) are not available" | `generateParams()`/`importPublicParams()` より前に `encrypt()`/`keygen()`/`decrypt()` を呼び出した | 先にパラメータをインポート・生成すること。状態を修正しない限りリトライ不可。 |
| `OpenABE_ERROR_NO_SECRET_PARAMS` | "Secret parameters are not available" | MSKが存在しない状態で `keygen()` を呼び出した(例えば、暗号化者専用のプロセスが鍵を発行しようとした) | このプロセスは鍵を発行すべきではない。発行機関へルーティングすること。リトライ不可。 |
| `OpenABE_ERROR_INVALID_POLICY` | "Invalid policy" | ポリシー文字列の形式が不正(`zparser.yy` の文法で構文エラーとして捕捉される) | ポリシー文字列を修正すること。半信頼の入力源から受け取ったポリシー構文は事前に検証すること。同じ文字列ではリトライ不可。 |
| `OpenABE_ERROR_INVALID_ATTRIBUTE_LIST` / `OpenABE_ERROR_INVALID_ATTRIBUTE_STRUCTURE` | (enum参照) | 属性リスト文字列の形式が不正(先頭の `|` の欠落、区切り文字の誤用) | 属性リスト文字列を修正すること。正確な文法トークン(`ATTR_SEP = '|'`)については `parameters-and-algorithms.md` を参照。 |
| `OpenABE_ERROR_INVALID_KEY` | "Invalid key or parameters" | 鍵IDが見つからない、または鍵・パラメータの不一致(例: スキームが違う) | 鍵IDが実際にこのコンテキストで生成・インポートされたか確認すること。状態を修正しない限りリトライ不可。 |
| `OpenABE_ERROR_INVALID_KEY_HEADER` | "Error occurred while parsing the key header. Perhaps, key type mismatch?" | 異なるスキーム・曲線・ライブラリバージョンで生成された鍵blob、あるいは破損したblobをインポートしようとした | 正しいblobを正しいコンテキストタイプにインポートしているか確認すること。blobがネットワーク経由で届いたものであれば、データ完全性の問題として扱うこと。 |
| `OpenABE_ERROR_DECRYPTION_FAILED` | "Error occurred during decryption" | 低レベル経路の内部エラー; 高レベルAPIでは、一般的な「ポリシー不一致・暗号文改ざん」のケースでは通常この例外ではなく `decrypt()` が `false` を返す形で現れる | この例外が `false` の戻り値ではなく送出された例外として現れた場合も、失敗した復号と同じように扱うこと: 部分的な出力は破棄し、使用しないこと。 |
| `OpenABE_ERROR_VERIFICATION_FAILED` | "Could not perform verification due to invalid inputs or verification failed" | 低レベルの署名経路の内部エラー; 高レベルAPIでは一般に `verify()` が `false` を返す形で現れる | 上記と同様 — メッセージを拒否すること。 |
| `OpenABE_ERROR_INVALID_TAG_LENGTH` | "Specified an invalid authentication tag length" | 破損・切り詰められた暗号文blob(GCMタグが16バイトでない) | 暗号文を不正・改ざんされたものとして扱うこと。同じバイト列でリトライしないこと。 |
| `OpenABE_ERROR_OUT_OF_MEMORY` | "Out of memory" | メモリ割り当ての失敗(`MALLOC_CHECK_OUT_OF_MEMORY`、例: `src/zsymcrypto.cpp:209`) | 暗号学的な失敗ではない。リソース枯渇状態として扱うこと(操作を失敗させ、タイトループでリトライしないこと)。 |

約60個あるコードの全リストについては `src/include/openabe/utils/zerror.h` と `src/utils/zerror.cpp` を直接読むこと — 上の表は、高レベルAPIを使うアプリケーション開発者が現実的に遭遇しうるものを網羅している。残りの大部分はペアリング数学層・シリアライズ層の内部エラーであり、何かが破損しているかライブラリのバグがない限り発生しないはずである。

## リトライに関する指針

- `ZCryptoBoxException` を同じ入力で**決してリトライしないこと** — これらは決定的なセットアップ・構文エラーであり、再度実行しても同じように失敗する。
- 同じ入力で `decrypt()`/`verify()` が `false` を返した場合、異なる答えを期待して**決してリトライしないこと** — 変わることはない(唯一の狭い例外は、暗号文・署名のバイト列が転送中に破損しており正当な再送信で直る可能性がある場合 — それはトランスポート層でのリトライであって、暗号層でのリトライではない)。
- `OpenABE_ERROR_OUT_OF_MEMORY` および類似のリソースエラーは、アプリケーションの裁量でバックオフ後にリトライすることが妥当な場合がある。

## ログに出すべきもの・エンドユーザーに見せるべきもの・デバッグ専用のもの

| 情報 | ログ(運用) | エンドユーザーに表示 | デバッグ専用 |
|---|---|---|---|
| `OpenABE_ERROR` コード / `ZCryptoBoxException::what()` の文字列 | 可 | 不可(代わりに汎用的な「操作に失敗しました」というメッセージ) | 全文 |
| 鍵ID、スキーム名、曲線名 | 可 | 不可 | 可 |
| ポリシー・属性文字列 | あなたが機微だと考える情報を含まない場合のみ(役割名・属性名をエンコードしていることが多い) | 不可 | ケースバイケース |
| MSK、エクスポートされた秘密鍵のバイト列、PKE/PKSIGの秘密鍵 | **絶対に不可** | **絶対に不可** | **絶対に不可** |
| 平文 | **絶対に不可** | アプリケーション自身が復号済みコンテンツを正当に表示する場合のみ可(エラー診断の一部としては不可) | **絶対に不可** |
| `enableVerbose()` の出力(`OpenABECryptoContext`) | 不可 — 本番のログ出力経路で有効にする前に、何が出力されるか確認すること(`examples/test_km.cpp:70`) | 不可 | 隔離された開発・デバッグセッションでのみ可 |

## フェイルクローズの要件

このリポジトリの `docs/` と `examples/` 内のすべてのコード例は、チェックされていない・無視された失敗シグナル(`false` の戻り値、捕捉されない例外)を、省略してよいコーナーケースではなく修正すべきバグとして扱っている。OpenABEを呼び出すコードをレビューしていて、それが `decrypt()`/`verify()` の戻り値をチェックしていない、あるいは `ZCryptoBoxException` を捕捉して操作が成功したかのように処理を続けている場合、本ドキュメントの他の箇所で何が書かれていようと、そのコードにはフェイルオープンの欠陥がある。
