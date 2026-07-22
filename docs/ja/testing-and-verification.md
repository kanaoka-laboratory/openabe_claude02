# テストと検証

*[English](../en/testing-and-verification.md)*

以下で説明するテストはいずれも本番環境の認証情報やネットワークを必要としません — すべてローカルで生成した鍵/パラメータに対して実行されます。

## リポジトリ自身のテストスイートがすでに証明していること

| スイート | 証明する内容 | 場所 |
|---|---|---|
| `src/test_libopenabe.cpp`, `src/test_abe.cpp` | CP-ABE/KP-ABEの中核的な正しさ、CCA安全性ラッパーの挙動、エラーコード経路(「無効なparams ID」のネガティブテストを含む、例: `test_libopenabe.cpp:963`) | `make test`(リポジトリルートから、ビルド成功が前提) |
| `src/test_ske.cpp` | RFC 6070の既知解ベクトルに対するPBKDF2、パスワードハッシュの正常系/異常系(空ハッシュ、不正な16進数、誤ったパスワード) | 同上 |
| `src/test_pke.cpp`, `src/test_zsym.cpp` | PKEとAES-GCMの往復テスト | 同上 |
| `src/test_keystore.cpp` | キーストアマネージャの有効期限/プルーニング挙動 | 同上 |
| `examples/test_cp.cpp`, `test_kp.cpp`, `test_pk.cpp`, `test_km.cpp` | 高レベルAPIのエンドツーエンド往復テスト。`test_km.cpp`には属性がポリシーを満たさない場合の意図的なネガティブケースを含む | `make -C examples && make -C examples test` |

## *あなたの*連携コードに推奨するテスト種別(ライブラリ自体ではなく)

### 正常系(ポジティブ)テスト
既知のポリシー/属性セットで暗号化し、それを満たす鍵で復号し、復元した平文が元の平文と一致することを確認します。アプリケーションがCP-ABEとKP-ABEの両方を使う場合は両方について実施してください。テンプレートとして`examples/test_cp.cpp`/`test_kp.cpp`を参照してください。

### 異常系テスト(必須、任意ではない)
- 属性がポリシーを満たさない鍵で復号する → `decrypt()`が`false`を返すこと、およびあなたのコード経路がこれを「拒否」として扱い「空メッセージ」として扱わないことを確認する。(`examples/test_km.cpp`は、それが利用する下位レイヤーで捕捉例外を通じた同等のケースを示しています。あなた自身の連携テストでは、高レベルの`decrypt()`が返す`bool`値をアサートすべきです。)
- 正当な暗号文の途中の1バイトを改ざんする(base64デコード後のバイト列の1ビットを反転する) → `decrypt()`が`false`を返すことをアサートする。これは特にAES-GCMのタグ検証(`src/zsymcrypto.cpp:334-343`)を検証します。
- 別のスキーム/曲線向けに生成した鍵ブロブを誤ったコンテキスト型にインポートする → クラッシュや無言の誤動作ではなく、`ZCryptoBoxException`がスローされることをアサートする。
- 構文的に不正なポリシー/属性文字列を渡す(例: 括弧の不整合、属性リスト先頭の`|`欠落) → `OpenABE_ERROR_INVALID_POLICY`/`OpenABE_ERROR_INVALID_ATTRIBUTE_LIST`のセマンティクスを伴う`ZCryptoBoxException`がスローされることをアサートする(メッセージ文言は`errors-and-diagnostics.md`参照)。
- `generateParams()`/`importPublicParams()`より前に`encrypt()`/`keygen()`を呼び出す → `ZCryptoBoxException`(`OpenABE_ERROR_NO_PUBLIC_PARAMS`/`NO_SECRET_PARAMS`)がスローされることをアサートする。
- 署名後に改ざんされたメッセージに対して`OpenPKSIGContext::verify()`を呼ぶ → `false`をアサートする。

### ストレージ経由の往復テスト
MPK/MSK/ユーザー鍵をバイト列(または`examples/test_persist.cpp`に倣ってファイル)にエクスポートし、インメモリのコンテキストを破棄し、同一プロセスまたは新規プロセスで新しいコンテキストを構築してバイト列を再インポートし、暗号化/復号がなお機能することを確認します。これは、エクスポート側とインポート側で`base64`フラグが食い違うバグ(「鍵の読み込み」の項、`key-and-state-management.md`参照)を検出できるテストです。

### バージョン互換性テスト
アプリケーションを異なるOpenABEバージョンに対して複数ビルドして配布する場合は、各バージョンで生成した鍵/暗号文ブロブの小規模なコーパスを保持し、ライブラリをアップグレードしてもそれらが正しくインポート/復号できることを確認してください — `constructKeyFromBytes`は鍵ヘッダー内のライブラリバージョンバイトを検査し(`src/keys/zkeystore.cpp:304`)、実行中のライブラリバージョンより*大きい*バージョンバイトを持つブロブを拒否します。これは前方互換性に関する正しいフェイルクローズの挙動ですが、後方互換性についてはリリースごとに経験的に検証すべきです。

### 境界値/既知解テスト
`OpenABEPBKDF`/`encryptUnderPassword`を直接使うコードを書く場合は、`src/test_ske.cpp`に既にあるPBKDF2のRFC 6070ベクトルを再利用してください。AES-GCM自体について自前の「既知解」を再導出する必要はありません — プリミティブについてはOpenSSL自身のテストスイートを信頼し、あなたのテストは実際にアプリケーション固有のバグが発生する*ポリシー/属性のロジック*層に集中させてください。

### リソースライフサイクルテスト
テスト対象の関数のあらゆる終了経路(例外がスローされる経路を含む)で`ShutdownOpenABE()`が実行されることを確認してください(`try { ... } catch (...) { ...; ShutdownOpenABE(); throw; }`パターン、またはRAIIラッパーを使用)。これがAPIによって構造的に保証されているわけではなく、明示的なテストが必要な理由については`API_USABILITY_GAPS.ja.md`の`shutdown-not-raii`の指摘を参照してください。

## テストしても安全な環境

上記はすべてネットワーク呼び出しや外部サービスなしに完全にプロセス内で実行されます — CI、ローカルの開発コンテナ、あるいは`getting-started.md`に記載のビルド依存関係が揃ったこのサンドボックスでも安全です。本番環境の鍵材料に対してテストしないでください。すべてのテスト実行で使い捨ての新しいMPK/MSK/ユーザー鍵を`generateParams()`経由で生成してください(このリポジトリのすべての例がそうしているように)。

## この環境で実行したこと・していないこと

このサンドボックスには`libgmp-dev`、`flex`、`bison`がシステム全体にはインストールされておらず、本タスクの制約上`sudo`を使ってこれらをインストールすることはできません。それでも、このセッション専用のローカルな、`sudo`を使わないユーザースコープのツールキャッシュを用いて実際のビルドとテスト実行を得ることができました — 具体的な方法は`VALIDATION_REPORT.ja.md`を参照してください。この手段は環境固有のものであり、他所で当てにできるものではないと考えてください。

そのビルドを使って: `examples/test_cp`、`test_kp`、`test_pksig`、`test_km`、`test_persist`はすべてこのパスで正常にビルドされ実行されました。既存の`src/test_zsym`、`test_ske`(11/11)、`test_zml`(36/36)、`test_zml1`(3/3)、`test_abe`(106/106)、`test_keystore`(2/2)の各GoogleTestスイート、およびCLI自身の`cli/runTest.sh`によるエンドツーエンドスクリプト(CP-ABEとKP-ABEの各セクション、期待どおりの失敗・成功の両方の復号を含む全8アサーション)も実行されました。`examples/test_pk`、既存の`src/test_pke`と`test_zml2`の各スイート、`src/test_libopenabe`(46件中27件目のテストでクラッシュ、それまでの26件は成功)、および`cli/runTest.sh`のPKセクションはすべて、`OpenPKEContext`/`OpenABEContextOPDH`における同一の、確認済みの既存の欠陥によりクラッシュ/失敗します — これはこのドキュメントの誤りではありません(`API_USABILITY_GAPS.ja.md`の finding 0 を参照)。Clang Static Analyzerを`examples/`配下の全ファイルに対して実行し、AddressSanitizer/UBSanを用いてPKEのクラッシュがビルドノイズではなく本物のメモリ安全性違反であることを確認しました(`VALIDATION_REPORT.ja.md`参照)。`cppcheck`/`clang-tidy`と依存関係のCVEスキャンは**実行していません** — このライブラリを特定のターゲットツールチェーンで完全に検証済みとみなす前に検証すべき残りの項目の完全なリストについては、`VALIDATION_REPORT.ja.md`の「残存リスク」の節を参照してください。
