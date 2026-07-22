# APIユーザビリティ上の課題

*[English](API_USABILITY_GAPS.md)*

`docs/`内の開発者向けドキュメントを作成する過程で、`src/include/openabe/zcrypto_box.h`とその実装(`src/zcrypto_box.cpp`)、およびそれがラップしているクラス群をレビューして得られた指摘事項をまとめる。これらは、ドキュメントやコード例による対応では部分的にしか緩和できない課題であり、文章の中でうやむやにするのではなく、レビューの対象範囲としてここに個別に記載する。優先度の高い順に並べている。

---

## 0. `OpenPKEContext::keygen()`は検証済みツールチェーン上でセグメンテーション違反を起こす(再現済みだが、単一箇所への根本原因特定には至っていない)

**優先度: Critical**

**問題:** `OpenPKEContext::keygen(id)`(PKE鍵ペアを生成する推奨かつ文書化された方法。デフォルト曲線は`NIST_P256`)を呼び出すと、正常に戻り値を返したり例外を投げたりする代わりに、プロセスがSIGSEGVでクラッシュする。これは、本ドキュメント・コード例作成パスがその検証環境で完全なビルドを成功させた後、*既存の*`examples/test_pk.cpp`(本パスの新規コードではない)を実際にビルド・実行することで発見された —— そのビルドがどのように達成されたか(リポジトリの他の部分では不要だった環境上の回避策が必要だった)については`VALIDATION_REPORT.md`を参照。

**該当API:** `OpenPKEContext::keygen(const std::string key_id)`、`src/include/openabe/zcrypto_box.h:151`。

**根拠・再現手順:**
```
$ cd examples && ./test_pk
Testing PKE context
Segmentation fault (core dumped)
```
`gdb`のバックトレース:
```
#0  __gnu_cxx::__atomic_add_dispatch (...) at .../ext/atomicity.h:109
#1  std::_Sp_counted_base<...>::_M_add_ref_copy (this=<garbage pointer>) at .../shared_ptr_base.h:152
...
#5  oabe::G_t::exp (this=..., z=...) at zml/zelement_ec.cpp:468
#6  oabe::OpenABEContextOPDH::generateDecryptionKey (...) at pke/zcontextpke.cpp:167
#7  oabe::OpenPKEContext::keygen (...) at src/zcrypto_box.cpp:373
#8  main at test_pk.cpp:52
```
同じコード例を`-fsanitize=address,undefined -O0`で再ビルドしても、まったく同じクラッシュ箇所が再現する(`ASan: SEGV ... in __gnu_cxx::__atomic_add_single`、`G_t::exp` → `generateDecryptionKey` → `OpenPKEContext::keygen`という同一の呼び出しスタック)。これにより、これが実在するメモリ破壊バグであり、特定のビルドフラグ下だけで発生するスタックオーバーフロー等のノイズではないことを確認した。

**判明したこと・判明しなかったこと:** `pke/zcontextpke.cpp:167`の`g.exp(a)`は、`OpenABEEllipticCurve::getGenerator()`(`src/zml/zelliptic.cpp:220`)から得られた`G_t g`に対して呼び出されており、検査した限りではその`G_t`は正しく設定された`shared_ptr<ECGroup>`を持って構築・返却されている。`G_t`はコピーコンストラクタを宣言しているがムーブコンストラクタは宣言していない(`src/include/openabe/zml/zelement_ec.h:143-146`)ため、値渡しでの返却は、コンパイラがコピーを省略する(NRVO)か、コピーコンストラクタにフォールバックするかのいずれかに依存する —— `G_t(const G_t&)`(`src/zml/zelement_ec.cpp:432-440`)を検査した限り、いずれの経路にも誤りは見当たらない。**本パスでは、`.exp()`が実行される時点で`g`の`ecgroup`がなぜ破損しているのかという根本原因の完全な特定には至らなかった** —— 考えられる要因として、以下のいずれとも確定していない: (a) 1つのバイナリにリンクされているRELICの2つの別々にビルドされた構成(BNペアリング曲線用の通常の`librelic`(`ARITH=easy`)と、このNIST曲線経路用の`librelic_ec`(`ARITH=gmp`、`LABEL=ec`) —— `deps/relic/Makefile`参照)の間でのODR/ABI相互作用、(b) EC/GMPベースのRELICコードパスの他の箇所での未定義動作が隣接するヒープ・スタックメモリを破損させ、たまたまここでクラッシュとして顕在化しているだけである可能性、あるいは(c) このライブラリが文書上サポートするツールチェーン(`README.md`のDebian 7-9/Ubuntu 12.04+等は、本パスの検証に使用したGCC 13.3.0よりもかなり古いGCC/libstdc++を示唆している)よりも新しいコンパイラのより厳格な最適化・ABI前提によって顕在化した、既存の真正な欠陥である可能性。なお、BNペアリング経路(CP-ABE/KP-ABE、`examples/test_cp.cpp`/`test_kp.cpp`)ではこのクラッシュは**発生しない** —— これはEC/NIST曲線のコードパス(`OpenPKEContext`、および恐らくは`OpenPKSIGContext`の基盤となる曲線コードにも及ぶと考えられるが、`test_pksig.cpp`は本パスでは**クラッシュしなかった** —— 何が問題なく動作し何がクラッシュしたかの詳細は`VALIDATION_REPORT.md`参照)に固有の問題である。

**セキュリティへの影響:** `OpenPKEContext`に依存するあらゆる利用者にとってHigh〜Criticalである —— クラッシュは少なくともフェイルクローズではある(平文や鍵材料が黙って誤って扱われることはない)が、初期化されていない・破損した`shared_ptr`の参照カウントは未定義動作であり、暗号ライブラリにおける未定義動作はそれ自体がセキュリティ上の懸念事項である(メモリ破損バグは単なる信頼性の問題にとどまらず、悪用可能であることが多い)。これは、この特定の現れ方が「このビルドでは単なるクラッシュで済んでいる」かどうかとは独立した論点である。

**誤用の可能性:** 同様のツールチェーン上で`OpenPKEContext::keygen()`を呼び出すあらゆるアプリケーションにおいて確実に発生する —— これは誤用パターンではなく、考えられる限り最も単純な正しい使用方法で再現する。本パス自身のコード例を超えた独立した確認として、リポジトリ**自身の既存のGoogleTestスイート**、`src/test_pke.cpp`(`PK_ODPH.TestCCASecurityForScheme`)も、この検証環境で実行するとコアダンプする(`cd src && ./test_pke` → 「監視しているコマンドがコアダンプしました」)。これは同じ`OpenABEContextOPDH`のコードパスを経由している。これにより、このクラッシュが`zcrypto_box`のラッパーや本パスのコード例に固有のものである可能性は排除される —— ライブラリ自身の公式テストスイートからも再現するものである。

**ドキュメントでの緩和:** 部分的 —— `docs/ja/use-case-guide.md`(UC3)には現在、目立つ警告とこの項目へのリンクを記載している。これにより、本ドキュメント一式を読んだ開発者が不意打ちを受けることは防げるが、問題自体は何も解決しない。

**ラッパーでの緩和:** 不可 —— これはライブラリ自身のオブジェクトライフタイム管理内部で発生するクラッシュであり、アプリケーション側での正しい呼び出し方法をどれだけ徹底してもこれを回避することはできない。

**API・ライブラリ変更の要否:** 必要 —— これには上流での調査が必要である(理想的には、このライブラリが本来サポートする、より古いツールチェーンを使ったデバッグビルドで同様に再現するかどうかを確認し、`G_t`のコピー・ムーブセマンティクスと、RELICの二重ビルドのリンクにおけるODR問題を、`-fsanitize=address`や`-Wodr`/LTO診断などを用いてより詳しく監査する必要がある)。

**後方互換性:** 該当なし(バグ修正のため)。

---

## 1. 高水準APIには、下位層がサポートしているにもかかわらず、保存時の鍵保護機能が存在しない

**優先度: High**

**問題:** `OpenABECryptoContext::exportUserKey`、`exportPublicParams`、`exportSecretParams`、および`OpenPKEContext`/`OpenPKSIGContext`の`exportPrivateKey`は、いずれも平文の鍵バイト列を返す(オプションでbase64エンコードされるが、暗号化は一切されない)。これらのメソッドおよびそれに対応するコンストラクタのいずれにも、パスワードやその他の保存時保護のためのパラメータは存在しない。

**該当API:** `src/include/openabe/zcrypto_box.h` —— `OpenABECryptoContext`、`OpenPKEContext`、`OpenPKSIGContext`のすべての`export*`メソッド。

**根拠:** `src/zcrypto_box.cpp`を`password`でgrepしても一致箇所はゼロである。これは、`src/abe/zcontextcca.cpp`(75, 433, 711行目のドキュメントコメント:「エクスポートする鍵を暗号化するためのパスワード(オプション)」)や`src/pke/zcontextpke.cpp`(465, 497, 550行目)がまさにこの機能を1つ下の層で、`encryptUnderPassword`/`decryptUnderPassword`(`src/utils/zcryptoutils.cpp:208-283`、PBKDF2-HMAC-SHA256 + AES-256-GCM)を介して実装しているのと対照的である。

**再現手順:** `OpenABECryptoContext::exportSecretParams(msk)`を呼び出し、`msk`を確認する —— これは(base64層を除けば)そのまま使用可能な鍵材料であり、高水準APIに対してそれを保護するよう求める方法は一切ない。

**セキュリティへの影響:** 文書化された高水準APIのみを使用する開発者(これは、このリポジトリの過去のすべてのコード例、および本パスで新たに追加されたすべてのコード例が採用している方法である)には、エクスポートしたMSKやユーザー鍵を保存時に保護するライブラリ内蔵の手段が一切ない。「base64エンコードされているのだから、何らかの形でエンコード・保護されているはずだ」という自然だが誤った思い込みは容易に生じ得るが、このAPIはそれを正す手立てを何も提供していない。

**誤用の可能性:** High。これはまさに実運用における典型的な統合パターンそのものである。すなわち、鍵を一度生成し、後のプロセス起動のためにMPK/MSK/ユーザー鍵を永続化する(`docs/ja/use-case-guide.md` UC5参照)というのは、「バイト列をただファイルに書き込む」というバグが自然に生まれる箇所である。

**ドキュメントでの緩和:** 部分的 —— `docs/ja/key-and-state-management.md`と`docs/ja/use-case-guide.md`(UC5)には現在これが明示的に記載されており、`examples/test_persist.cpp`は利用可能な最小限の緩和策(ファイル権限の制限)を実演している。ただし、根本的な課題自体は解決されていない。

**ラッパーでの緩和:** 部分的 —— アプリケーション(または本ライブラリの将来のバージョン)は、`zcrypto_box`のバージョンの代わりに低水準の`exportKey(..., password)`経路を呼び出す薄いラッパーを提供できる可能性がある。ただし、それには公開APIとして文書化されていない内部クラス(`OpenABEContextSchemeCCA`、`OpenABEContextPKE`)まで降りる必要があり、「ヘルパー関数を1つ追加する」よりも大きな作業になる。

**API・ライブラリ変更の要否:** 完全に解決するには必要 —— 最も綺麗な修正方法は、高水準の`export*`/`import*`メソッドにオプションの`password`パラメータ(デフォルトは空文字列=現状の挙動、後方互換性のため)を追加し、下位層が既に持つ同じ`encryptUnderPassword`/`decryptUnderPassword`の仕組みに接続することである。

**後方互換性への影響:** 現状の挙動を維持するデフォルト値を持つオプションパラメータの追加であれば、非破壊的である。

---

## 2. 文書化されているスキームID(`"MA-ABE"`)は実装されておらず、実行時にのみ失敗する

**優先度: Medium**

**問題:** `OpenABECryptoContext`自身のクラスレベルのDoxygenコメントには次のように記載されている: `Scheme-ID options: "CP-ABE", "KP-ABE", and "MA-ABE"`。しかし実際には、`OpenABE_convertStringToSchemeID`(`src/openabe.cpp:423-435`)は`OpenABE_EC_DSA`、`OpenABE_PK_ENC`、`OpenABE_CP_ABE`、`OpenABE_KP_ABE`の各文字列しか認識しない。`"MA-ABE"`を渡すと`OpenABE_SCHEME_NONE`に解決され、コンストラクタ(`src/zcrypto_box.cpp:55-59`)はこれを`ZCryptoBoxException("Invalid input: unrecognized scheme ID")`として投げる。

**該当API:** `OpenABECryptoContext`コンストラクタ、`src/include/openabe/zcrypto_box.h:83-85`。

**根拠:** `src/include/openabe/zcrypto_box.h:72`(ドキュメントコメント)対`src/openabe.cpp:423-435`および`src/zcrypto_box.cpp:55-59`(実際の挙動)。

**再現手順:** `OpenABECryptoContext maabe("MA-ABE");`は即座に例外を投げる。

**セキュリティへの影響:** それ自体としては低い —— フェイルクローズしている(例外であり、黙った誤動作ではない)。実質的なコストは開発者の時間と信頼である。このクラス自身のドキュメントコメントを読んでそれに基づいてコードを書いた開発者は実行時に不意打ちを受け、ヘッダコメント内の他の記述もまた願望であって実態を反映していないのではないかと合理的に疑うことになりかねない。

**誤用の可能性:** Low〜Medium —— マルチオーソリティABEを具体的に使おうとする開発者にのみ影響するが、そうした開発者にとっては文書化されたエントリポイントにおいて100%再現する行き止まりである。

**ドキュメントでの緩和:** はい、まずこのプロジェクトのドキュメントを読む開発者に対しては —— `docs/ja/use-case-guide.md`と`docs/ja/troubleshooting.md`には現在これが明示的に記載されており、MA-ABE関連のメソッドはより低水準のクラス(`OpenABEContextCCA`/`OpenABEContextABE`、「iff KEM is MA-ABE」と注記されたメソッド群)にのみ存在することも指摘している。ただし、これはヘッダ自身のコメントを修正するものではなく、まずソースコードを読む人にとっては引き続き誤解を招くものとなっている。

**ラッパーでの緩和:** 不可 —— 修正方法は、docstringを訂正する(安価であり、レビュー分類上のカテゴリA)か、実際にMA-ABEを高水準APIまで配線する(実装作業を伴う、カテゴリC)かのいずれかである。

**API・ライブラリ変更の要否:** *コメント*が誤りでなくなるだけであれば: コード変更は不要で、正確なdocstringにするだけでよい —— 些細であり、これが推奨される最初の修正である。MA-ABEをこの層で実際に動作させるには: 必要であり、些細ではない。

**後方互換性への影響:** コメント修正: 影響なし。MA-ABEサポートの実装: 追加的であり、既存の呼び出し元への影響なし。

---

## 3. 2つの`decrypt()`オーバーロード間で失敗の伝達方法が一貫していない

**優先度: Medium**

**問題:** `OpenABECryptoContext`は2つの`decrypt()`オーバーロードを公開している。`decrypt(keyID, ciphertext, plaintext)`は常に`bool`を返す —— 基盤となる`OpenABE_ERROR`さえも内部で捕捉され`false`に変換される(`src/zcrypto_box.cpp:252-291`)。一方`decrypt(ciphertext, plaintext)`(キーストアマネージャによる検索を伴う版)は、マネージャが候補鍵を1つも見つけられなかった場合には代わりに`ZCryptoBoxException`を*投げる*(`src/zcrypto_box.cpp:329-331`)が、候補鍵が見つかった上での実際の暗号処理の失敗に対しては、同じ関数内の344〜349行目で同様のcatchして`false`を返すパターンにフォールバックする。あるオーバーロードに対して正しいエラー処理を書いた開発者が、もう一方のオーバーロードに切り替える(あるいはそちらの呼び出しを追加する)と、片方の種類の失敗を気づかぬまま誤って処理してしまう。

**該当API:** `OpenABECryptoContext::decrypt`の両オーバーロード、`src/include/openabe/zcrypto_box.h:116-118`。

**根拠:** `src/zcrypto_box.cpp:252-291`対`:293-349`。

**再現手順:** `enableKeyManager()`を有効にした状態で、暗号文の属性・ポリシーを満たすインポート済みの鍵が1つもない状態で2引数版の`decrypt()`を呼び出す → 例外を投げる。存在はするがポリシーを満たさない鍵IDを指定して3引数版の`decrypt()`を呼び出す → 例外を投げず`false`を返す。

**セキュリティへの影響:** Medium —— アプリケーションコードが(もう一方のオーバーロードでテスト済みだからと合理的に判断して)これらの呼び出しのうち片方だけをtry/catchで囲んでいる場合、テストされていない方のオーバーロードの失敗モードが捕捉されないまま、意図的に処理されるのではなく未処理の例外として伝播しかねない(周囲のコード次第では、プロセスがクラッシュしたり後始末処理が飛ばされたりする可能性がある —— 指摘事項4参照)。

**誤用の可能性:** Medium —— ほとんどのアプリケーションはどちらか一方のオーバーロードを選んでそれに固執するため露出は限定的だが、両方を使うコードベース(例: あるパスではメッセージごとに明示的な鍵IDを使い、別のパスではキーストアマネージャによる自動選択を使う)は露出することになる。

**ドキュメントでの緩和:** はい —— `docs/ja/errors-and-diagnostics.md`と`examples/test_km.cpp`の更新されたコメントには現在これが明示的に記載されており、コード例では両方を捕捉する様子を実演している。ただし、根本的な不整合自体は変わっていない。

**ラッパーでの緩和:** はい、完全に緩和可能 —— 両方のオーバーロードを単一の`try { ... } catch (ZCryptoBoxException&) { return false; }`の形に正規化するアプリケーション層のラッパーを用意すれば、ライブラリ自体に手を加えることなくこの落とし穴を除去できる。

**API・ライブラリ変更の要否:** 根本的に修正するには必要。回避するだけであれば不要。

**後方互換性への影響:** 検索失敗のケースを例外から`return false`に変更することは、既にその例外を捕捉しているコードにとって**破壊的な挙動変更**となる —— 既存のメソッドをその場で変更するのではなく、メジャーバージョンの引き上げ、あるいは別名の新しいメソッドが必要になる。

---

## 4. `InitializeOpenABE()`/`ShutdownOpenABE()`に対するRAII・スコープガードが存在しない

**優先度: Low〜Medium**

**問題:** このライブラリは、あらゆる使用の前後で手動かつ対になった`InitializeOpenABE()`/`ShutdownOpenABE()`の呼び出しを要求するが、RAIIヘルパー(例: デストラクタで`ShutdownOpenABE()`を呼ぶガードオブジェクト)は一切提供されていない。このリポジトリ内のすべてのコード例(本ドキュメント作成パスの前後を問わず)は、例外パスを含むすべての終了経路で`ShutdownOpenABE()`を呼ぶことを手作業で忘れないようにする必要がある。

**該当API:** `InitializeOpenABE()`/`ShutdownOpenABE()`、`src/include/openabe/openabe.h`(宣言)、`src/openabe.cpp`(実装)。

**根拠:** `src/openabe.cpp:132-151` —— `src/include/openabe/`のどこにもRAIIラッパークラスは存在しない。

**再現手順:** `InitializeOpenABE()`と手書きの`ShutdownOpenABE()`呼び出しの間で、`try/catch`等で囲まれていない状態で例外を投げるコードパスは、すべて終了処理をスキップする。

**セキュリティへの影響:** 現実的なほとんどの展開形態ではLow(短命なCLI形式のプロセスはいずれにせよ終了時にプロセスグローバルな状態を解体するため)だが、ライブラリの初期化・使用・終了を繰り返す長時間稼働のサーバプロセスや、無関係な例外を捕捉して処理を継続するプロセスでは、例外パスで終了処理がスキップされた場合にRELIC/OpenSSLのグローバル状態が繰り返しの反復をまたいでリークする可能性がある。

**誤用の可能性:** Medium —— このリポジトリ内のすべてのコード例について、`catch`ブロック内を含むすべての`return`で`ShutdownOpenABE()`が呼ばれていることを、本ドキュメント作成パスで個別に再確認する必要があった。これはまさに、機械的な(RAIIによる)保証があれば取り除けるはずの、見落としやすい類の詳細である。

**ドキュメントでの緩和:** はい —— `docs/ja/concepts-and-roles.md`にはこの要件が明示的に記載されており、本パスの`examples/`内のすべてのコード例は、あらゆる経路で`ShutdownOpenABE()`を呼ぶよう書き直されている。

**ラッパーでの緩和:** はい、完全かつ安価に緩和可能 —— アプリケーション(あるいはこのライブラリへの小さな追加)は、次のように定義できる。
```cpp
struct OpenABEGuard {
  OpenABEGuard() { oabe::InitializeOpenABE(); }
  ~OpenABEGuard() { oabe::ShutdownOpenABE(); }
};
```
これにより、実質的にコストゼロで対になった呼び出しを構造的に保証できる。本ドキュメント作成パスでは、このようなラッパーをライブラリ自体には追加していない(それはライブラリのソース変更にあたり、ドキュメント・コード例作成パスの対象範囲外である)が、近い将来の純粋な追加的改善として推奨する。

**API・ライブラリ変更の要否:** 不要 —— 純粋に追加的なものであり、既存の挙動に触れることなくヘッダオンリーの新しい便利クラスとして実装できる。

**後方互換性への影響:** 完全に追加的であり、影響なし。

---

## 5. 高水準APIでは、ABE用の曲線を選択できない

**優先度: Low / Informational**

**問題:** `OpenABECryptoContext::generateParams()`は一切パラメータを取らない(`src/zcrypto_box.cpp:81-84`) —— ペアリング曲線は常に`DEFAULT_BP_PARAM`(`BN_P254`)である。`docs/ja/security-considerations.md`のBN-254のセキュリティマージンに関する議論の記載を読んだ上で、別の曲線を使いたいと考える開発者には、このクラス経由でサポートされている方法が一切ない。`zcrypto_box`を完全に迂回して`OpenABEContextSchemeCCA`を直接構築する必要があるが、これはこのリポジトリのどこにも公開の統合ポイントとして文書化されていない。

**該当API:** `OpenABECryptoContext::generateParams()`、`src/include/openabe/zcrypto_box.h:88`。

**根拠:** `src/zcrypto_box.cpp:81-84`。`ec_id`文字列を受け付ける`OpenPKEContext`/`OpenPKSIGContext`との対比。

**セキュリティへの影響:** Low —— 現在のデフォルトは、このライブラリ自身が掲げる設計目標に照らして妥当な選択であり、この指摘事項はデフォルトが安全でないと主張するものではなく、特定の展開先のリスク許容度が異なる場合に逃げ道がないという点のみを指摘している。

**誤用の可能性:** Low —— ほとんどの開発者はこれを変更する必要がなく、変更したいと考える開発者は(黙って誤ったことをするのではなく)この制約に気づく可能性が高い。

**ドキュメントでの緩和:** はい —— `docs/ja/parameters-and-algorithms.md`には、これが固定されていること、また選択肢が存在するかのように装うのではなく、なぜ危険な値に到達できないのかが記載されている。

**API・ライブラリ変更の要否:** 追加するには必要 —— `generateParams()`には(現状の挙動をデフォルトとする)オプションの曲線ID引数が必要であり、それを下位層で既に`paramsID`引数を受け付けている`OpenABEContextSchemeCCA::generateParams`まで配線する必要がある。

**後方互換性への影響:** 現在の曲線をデフォルトとするオプションパラメータとして実装すれば追加的である。

---

## 6. 曲線ID列挙型には、文字列ベースのコンストラクタから到達できない値が含まれているが、その理由は文書化されていない

**優先度: Informational**

**問題:** `OpenABECurveID`(`src/include/openabe/utils/zconstants.h`)は、`OpenABE_convertStringToCurveID`経由で名前によって到達可能なもの以外に、`OpenABE_BN_P158_ID`、`OpenABE_BN_P638_ID`、`OpenABE_BN_P254_ID`も定義している。特に`BN_P158`はより小さく弱い曲線である。これは本パスでレビューしたいかなる文字列ベースのコンストラクタからも到達不可能である(これは文書化された保証ではなく、安全な偶然である)が、これが意図的なもの(弱い曲線を意図的に内部限定にしている)なのか、それとも偶発的なもの(以前のバージョンからの死んだ列挙値)なのかを説明するコメントはどこにも存在しない。将来の貢献者が`OpenABE_convertStringToCurveID`をすべての列挙値に対して対称的に扱うよう「修正」した場合、セキュリティ上の意味に気づかないまま弱い曲線を選択可能にしてしまう可能性がある。

**該当API:** `OpenABECurveID`列挙型と`OpenABE_convertStringToCurveID`、`src/include/openabe/utils/zconstants.h`、`src/openabe.cpp:465-483`。

**セキュリティへの影響:** 現時点ではなし(弱い値には到達できない)が、将来のメンテナにとっての潜在的なリスクである。

**ドキュメントでの緩和:** はい —— `docs/ja/parameters-and-algorithms.md`には、現時点でどの列挙値に到達可能でどれが不可能かが正確に記録されており、将来このマッピングを変更する人にとっての注意喚起となっている。

**API・ライブラリ変更の要否:** 推奨: 列挙型の定義箇所および/または変換関数に、`BN_P158`がセキュリティマージン不足を理由に意図的に文字列ベースの選択から除外されていることを明記するコメントを追加し、将来の変更で誤ってそれを露出させないようにすること。

**後方互換性への影響:** 該当なし(ドキュメント・コメントのみの推奨事項のため)。

---

## 7. `=`と`:`はいずれも有効な属性文字だが両立しない意味を持ち、混同した場合のエラーが分かりにくい

**優先度: Low**

**問題:** 属性・ポリシーの文法は、文字列属性名の中の通常の文字として`:`を受け付ける(`role:doctor`)が、`=`は厳密に`name=NUMBER`(または日付範囲形式)専用に予約している —— `name=word`は構文エラーになる。これは仮説上の懸念ではなかった。本ドキュメント作成パス自身の初期草稿では、複数の`docs/en/*.md`ファイルと`examples/test_persist.cpp`全体にわたって`role=doctor`形式の属性を使用しており、これは実際にコードをビルド・実行して初めて発覚した(`VALIDATION_REPORT.md`参照)。結果として発生するエラー —— `Driver::error ...: syntax error, unexpected '|', expecting an integer`、これが`zcrypto_box`層では`ZCryptoBoxException("Invalid functional input for ABE key")`として表面化する —— は、`=`と`:`のどちらであるべきかにも属性にも一切言及せず、修正方法へのヒントも一切与えない。

**該当API:** `src/zparser.yy`(文法)、`src/zscanner.ll`(字句解析器)。`OpenABECryptoContext::keygen()`/`encrypt()`経由で表面化する。

**セキュリティへの影響:** Low —— フェイルクローズしている(投げられる例外であり、黙った誤動作ではない)が、誤用の可能性の項を参照。

**誤用の可能性:** Medium〜High —— `key:value`形式の属性を書く際に`=`は自然で使いたくなる文字であり、エラーメッセージには開発者を正しい`:`構文へ誘導する情報が一切含まれていない。本ドキュメント作成パス自身がこの失敗モードを実演する結果となった。

**ドキュメントでの緩和:** はい —— `docs/ja/parameters-and-algorithms.md`と`docs/ja/troubleshooting.md`には現在、この違いと、検索すべき正確なエラー文言が記載されている。

**ラッパーでの緩和:** 部分的 —— アプリケーションは、OpenABEを呼び出す前に小さな正規表現・パーサで属性・ポリシー文字列を事前検証し、より分かりやすいエラーを出すことができるが、これは本来1箇所で管理されるべき文法の知識を重複させることになる。

**API・ライブラリ変更の要否:** 推奨: `LEAF '=' <非数値>`のパース失敗が検出された場合に`:`を提案するよう、`Driver::error`のメッセージを改善する(または専用のチェックを追加する)。これは判別可能でよくある間違いのパターンだからである。

**後方互換性への影響:** 純粋に追加的(エラー文言の改善のみ)。

---

## まとめ表

| # | 指摘事項 | 優先度 | API変更の要否 |
|---|---|---|---|
| 0 | `OpenPKEContext::keygen()`が検証済みツールチェーン上で再現性のあるセグメンテーション違反を起こす | **Critical** | 必要 —— 実在するバグであり上流での調査が必要 |
| 1 | 高水準の export/import に保存時の鍵保護がない | High | 完全に解決するには必要(オプション引数、追加的) |
| 2 | `"MA-ABE"`が文書化されているがこの層では未実装 | Medium | 誤解を招くドキュメント部分についてはコメント修正のみで不要。完全なMA-ABEサポートには必要 |
| 3 | `decrypt()`オーバーロード間で失敗の伝達方法が一貫していない | Medium | 根本修正には必要(破壊的変更)。回避するだけなら不要 |
| 4 | 初期化・終了処理に対するRAIIガードがない | Low〜Medium | 不要(純粋に追加的な便利クラス) |
| 5 | 高水準APIでABE用の曲線を選択できない | Low/Informational | 追加するには必要(追加的) |
| 6 | 根拠コメントのない弱い曲線の列挙値 | Informational | 不要(コメントのみ) |
| 7 | `=`/`:`の属性構文の混同に対するエラーメッセージが分かりにくい | Low | 推奨(エラー文言の改善)、追加的 |

## ビルド移植性に関する補足(暗号面での指摘事項ではないが、完全性のために記録)

本パスの検証に使用した動作するビルドを得る過程で(`VALIDATION_REPORT.md`参照)、GCC 13.3.0/libstdc++ 13上でビルドを通すために、`#include`不足による4件のコンパイル失敗に遭遇しローカルにパッチを当てた。`src/include/openabe/zobject.h`と`src/include/openabe/utils/zbytestring.h`は`<cstdint>`を include せずに`uint8_t`/`uint32_t`を使用している。`src/openssl_init.cpp`は`<stdexcept>`を include せずに`std::runtime_error`を使用している。そして`src/zparser.yy`のbisonの`%union`(`uint32_t`を必要とする)には、生成されるヘッダにincludeを持ち込むための`%code requires`ブロックがない。これらは潜在的な移植性のバグであり、より古い・緩い標準ライブラリのヘッダが`<cstdint>`/`<stdexcept>`を無償で間接的に取り込んでいたために、これまで表面化していなかっただけである。**これら4つのパッチは、ビルドを完了させるためだけにローカルの検証環境にのみ適用し、本パスのコミット前に元に戻した**(docs/examples作成パスの対象範囲外であるため) —— 将来の貢献者が同じ問題を再発見せずに済むよう、ここに記録している。優先度: Informational/Low(移植性のみであり、セキュリティへの影響はない) —— ただし、現行のDebian/Ubuntuのツールチェーンでビルドしようとする人にとっては障害となる。
