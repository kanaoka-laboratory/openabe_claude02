# 検証報告書

*[English](VALIDATION_REPORT.md)*

| | |
|---|---|
| リポジトリ | `openabe_claude02` |
| 検証対象ブランチ | `ai/crypto-docs-and-examples`(`master`からの派生) |
| ベースコミット | `b8f9d3c8a2620c1185ca972248f7af39c1eae68c` |
| 日付 | 2026-07-23 |
| 検証環境 | Ubuntu 24.04コンテナ、root/sudo権限なし、Dockerも利用不可 |

## 環境

```
$ g++ --version
g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0
$ clang++ --version
Ubuntu clang version 18.1.3
$ openssl version   (system OpenSSL — NOT what OpenABE was built against, see below)
OpenSSL 3.0.13 30 Jan 2024
$ cmake --version
cmake version 3.28.3
$ make --version
GNU Make 4.3
```

これは`README.md`が対応環境として記載しているどのプラットフォームよりも新しい(Debian 7-9/Ubuntu 12.04+、CentOS 6/7、RHEL 6/7、macOS 10.8+)。動作するビルドを得るには相応の作業が必要だった(後述)。見つかったビルド・移植性上の問題のいくつかは、一般的な欠陥ではなくこの世代のツールチェーンに固有のものである可能性が高く、各指摘事項ごとにその旨を明記している。

## sudo・rootDockerなしで実際に動作するビルドを得た方法

この報告書の以前の草稿(およびこのリポジトリの`deps/install_pkgs.sh`)は、`libgmp-dev`、`flex`、`bison`、`m4`が`sudo apt-get install`でインストールできることを前提としていた。`sudo`は本タスクの運用上の制約により禁止されており、このアカウントには利用可能なDockerもない(`docker ps` → 権限拒否)。そこで代わりに以下を行った。

1. `apt-get download <pkg>`(root権限不要 —— `.deb`をカレントディレクトリにダウンロードするだけでインストールはしない)を用いて、`bison`、`flex`、`libfl-dev`、`libfl2`、`m4`、`libgmp-dev`をディストリビューション自身のリポジトリから取得した。
2. 各`.deb`を`dpkg-deb -x <pkg>.deb <local-prefix>/`でスクラッチディレクトリに展開した —— これは通常のアーカイブ展開であり、システム全体へのインストールではない。このスクラッチディレクトリおよびリポジトリ自身のビルド出力ディレクトリ(`deps/root`/`root`)以外には一切手を加えていない。
3. ビルドは、`Makefile.common`が既にサポートしている`LOCAL_INCLUDE`/`LOCAL_LIB_ROOT`変数と、`BISON`/`FLEX`/`M4`環境変数(`src/Makefile.inc`は外部から設定された`BISON`を既にサポートしていたが、`FLEX`/`M4`にはこの環境向けに同様の対応が必要だった)、およびRELICの`cmake/gmp.cmake`が参照する`CMAKE_INCLUDE_PATH`/`CMAKE_LIBRARY_PATH`を介して、このローカルプレフィックスを向くよう設定した。
4. RELIC 0.5.0をGCC 13でコンパイルするために、ベンダー同梱の依存ライブラリのソースに対する2つのパッチが必要だった(いずれも**`deps/relic/relic-toolkit-0.5.0/`内のローカル限定の変更であり、このディレクトリはgit管理対象外である —— `.gitignore`参照**)。
   - `src/md/blake2.h`: ベンダー同梱のBLAKE2リファレンスコードは、ワイヤーフォーマット用の`*_param`構造体と(それぞれ`__attribute__((aligned(64)))`を個別に持つ)メモリ内表現用の`*_state`構造体の両方を、1つの`#pragma pack(push,1)`領域内に配置している。GCC 9以降ではこの組み合わせが拒否され("size of array element is not a multiple of its alignment")、アラインメント指定された型の配列が宣言された時点でエラーとなる。修正: 1バイトパッキングの範囲を実際にそれを必要とする`*_param`構造体のみに限定し、未使用の`blake2sp_state`/`blake2bp_state`(並列BLAKE2型)を削除した(このRELICベンダーツリー内の他のどこからも参照されていないことを確認済み)。
   - ローカルのパッケージ展開用プレフィックス内で、`libgmp.so`シンボリックリンクが本来解決すべき先を指しておらずダングリング状態になっていたため、CMakeの`find_library`が非PICの`libgmp.a`へ黙ってフォールバックしてしまい、RELICの共有ライブラリへのリンクに失敗していた(`recompile with -fPIC`)。これは、ローカルプレフィックスの`libgmp.so`シンボリックリンクを実際のシステム上の`libgmp.so.10.5.0`へ向け直すことで修正した。
5. **追跡対象かつ本来の作業範囲内である**OpenABEソースファイルにおいて、`#include`の不足による4件のコンパイル失敗が発生し、**この検証実行のためだけに一時的に**パッチを当て、**このパスのコミット前に元に戻した**(正確な4つの1行修正と、それらをコミット済みの差分に含めなかった理由については`API_USABILITY_GAPS.ja.md`の「ビルド移植性に関する補足」を参照)。同様に新しいGCC/libstdc++でこのビルドを再現しようとする場合、上流がこれに対応するまでは同じ4つの修正をローカルで再適用する必要がある。

以上のいずれも、このリポジトリのチェックアウトとセッションローカルのスクラッチディレクトリ以外には一切変更を加えていない。システムパッケージのインストールも行っておらず、リポジトリ内の既存の未コミットの作業に触れることもなかった(そもそも本セッション開始時点で`git status --short`は空だった)。

## ビルド結果(本パス —— 以前の草稿の「ビルド不可能」という結論を訂正する)

| ステップ | 結果 |
|---|---|
| `make deps`(RELIC) | ✅ **成功**(上記の回避策を適用) |
| `make deps`(OpenSSL 1.1.1-dev、ベンダー同梱) | ✅ 成功 |
| `make deps`(gtest 1.8.0) | ✅ 成功 |
| `make src`(コアライブラリ、`libopenabe.a`/`.so`) | ✅ 成功(上記の4つの一時的なincludeパッチを適用。コミット前に取り消し済み) |
| `make cli`(`oabe_setup`/`oabe_keygen`/`oabe_enc`/`oabe_dec`) | ✅ 成功 |
| `make examples`(本パスで追加した2つを含む全6バイナリ) | ✅ 成功 |
| `make -C src`のテストバイナリ(`test_libopenabe`, `test_zml`, `test_zml1`, `test_zml2`, `test_abe`, `test_pke`, `test_ske`, `test_zsym`, `test_keystore`) | ✅ すべてビルド成功 |

## テスト実行結果(単にビルドしただけでなく、実際に実行した結果)

### `src/`のGoogleTestスイート(本パスで変更していない既存のライブラリテスト)

| スイート | 結果 | 詳細 |
|---|---|---|
| `test_zml` | ✅ **36/36 合格** | BNペアリング(Zeutro Math Library)の群・ペアリング演算 |
| `test_zml1` | ✅ **3/3 合格** | ライブラリの初期化・終了処理のライフサイクルチェック |
| `test_zml2` | ❌ **SIGSEGV**(終了コード139) | `OpenABEEllipticCurve`(NIST/EC群)のテストセットアップ内でクラッシュ —— 下記の指摘事項を参照 |
| `test_abe` | ✅ **106/106 合格** | CP-ABE/KP-ABEのポリシー充足判定、属性・ポリシーパーサ(異常系のパーサテストを含む) |
| `test_pke` | ❌ **SIGSEGV**(終了コード139) | `PK_ODPH.TestCCASecurityForScheme`がクラッシュ —— 下記の指摘事項を参照 |
| `test_ske` | ✅ **11/11 合格** | PBKDF2(RFC 6070形式のベクタを含む)、パスワードハッシュの異常系テスト |
| `test_zsym` | ✅ 合格 | AES-256-GCMの対称暗号往復テスト |
| `test_keystore` | ✅ **2/2 合格** | キーストアマネージャの有効期限・プルーニング |
| `test_libopenabe` | ❌ **46件中26件合格後にSIGSEGV**(終了コード139) | テスト#27、`libopenabe.PKOPDHKemContext`でクラッシュ —— 上記`test_pke`と同じPKE/OPDHのコードパス。それ以前の26件(CP-ABE/KP-ABEのcrypto-box、対称暗号、シリアライズの往復テストなど)はすべて合格 |
| `test_policy` | 該当なし | 位置引数を要求するCLI形式のツールでありgtestスイートではない。ルートの`Makefile`の`test`ターゲットにも含まれていない。スイートとしては実行していない |

**結論: 既存テストスイート内の、ABE(CP-ABE/KP-ABE、BNペアリング)、対称暗号、KDF、キーストア、ポリシー・属性文法に関わるすべてのコードパスは問題なく合格している。NIST/EC曲線を用いる公開鍵暗号(`OpenPKEContext`/`OpenABEContextOPDH`)に触れるコードパスは、例外なくすべてクラッシュする。**これは(後述の通り)3つの独立した方法で再現されており、それゆえ単なる環境依存の偶発事象ではなく、Critical(重大)かつ高い確度の指摘事項として報告している。

### `examples/`(本パス独自の検証ハーネス、`tests/examples/run_examples.sh`)

```
$ tests/examples/run_examples.sh
[PASS] build
[PASS] test_cp
[PASS] test_kp
[FAIL] test_pk (exit code 139)
[PASS] test_pksig
[PASS] test_km
[PASS] test_persist
----------------------------------------
[FAIL] 1 of 6 example(s) failed.
```
終了コード1(正しい挙動 —— このハーネスはクラッシュを隠すのではなく、ここで大きく失敗を報告すべきものである)。`test_cp`、`test_kp`、`test_km`、`test_pksig`、`test_persist`はこのハーネスの外でも手動で実行し、期待通りの出力(`Recovered message: hello world!`、正しい改ざん・ポリシー不一致の拒否メッセージなど)を確認した —— 以下のコマンド実行記録を参照。

```
$ ./test_cp   → Recovered message: hello world!
$ ./test_kp   → Recovered message: hello world!
$ ./test_km   → Recovered message 1/2 correct; "Correctly failed to recover message 3!"
$ ./test_pksig → "Signature verified for original message."; "Correctly rejected signature over a tampered message."
$ ./test_persist → "Decryptor: recovered message after full export/import round trip: patient record contents"
$ ./test_pk   → Segmentation fault (core dumped)
```

## 指摘事項: `OpenPKEContext`/`OpenABEContextOPDH`(NIST曲線PKE)のSIGSEGV —— 3つの独立した方法で再現

詳細な内容・バックトレース・ASan出力・優先度と影響度の評価: **`API_USABILITY_GAPS.ja.md`の指摘事項0(Critical)**を参照。このツールチェーン上での3つの独立した再現の概要を以下に示す。

1. 本パス自身の`examples/test_pk.cpp`(既存のコード例であり、本パスではエラー処理のスタイルのみを改善した —— クラッシュはその変更とは無関係で、変更前から存在していた)。
2. リポジトリ自身の公式GoogleTestスイート、`src/test_pke.cpp`(`PK_ODPH.TestCCASecurityForScheme`) —— 本パスでは一切変更していない。
3. リポジトリ自身の公式GoogleTestスイート、`src/test_libopenabe.cpp`(`libopenabe.PKOPDHKemContext`)および`src/test_zml2.cpp`(その`OpenABEEllipticCurve`を用いるテスト) —— こちらも一切変更していない。

`gdb`のバックトレース(`examples/test_pk`から取得)、および`-fsanitize=address,undefined -O0`で再ビルドして同一のクラッシュ箇所を再現した結果は、いずれも`API_USABILITY_GAPS.ja.md`の指摘事項0に、根本原因として何が判明し何が判明しなかったか(RELICの2つの別々にビルドされた構成の間でのODR/ABI相互作用の可能性、あるいはより新しいコンパイラによって顕在化した既存の潜在バグである可能性 —— 本パスでは決定的な特定には至らなかった)とともに記録している。

**これは本検証パスにおける最も重要な結果である**。これはコードレビューだけでは(呼び出し側のコードは検査上正しいため)発見できず、実際にソフトウェアをビルド・実行して初めて発見できたものであり、それゆえ`docs/ja/use-case-guide.md`(UC3)と`examples/README.ja.md`には、対象の展開先ツールチェーンで独自に動作確認をせずに`OpenPKEContext`に依存することへの明確な警告を記載している。

## 指摘事項: `role=value`形式の属性記法はパーサエラーであり、単なる使い勝手上の些細な問題ではない —— 再現し修正済み

本ドキュメント作成パスの初期草稿自体において、`docs/ja/use-case-guide.md`、`docs/ja/index.md`、`docs/ja/concepts-and-roles.md`、`examples/test_persist.cpp`で`role=doctor`/`dept=cardiology`形式の属性文字列を使用していた。実際のコードを実行したところ、以下が表面化した。
```
Driver::error string stream:1.18: syntax error, unexpected '|', expecting an integer
FATAL: Invalid functional input for ABE key
```
根本原因(`src/zparser.yy`/`src/zscanner.ll`に対して確認済み): `=`は文法上`name=NUMBER`(または日付範囲形式)専用に予約されており、`=`の後に数値以外の値が来ると構文エラーになる。修正(文字列値を持つ属性には`=`の代わりに`:`を使う。例: `role:doctor`)は、影響を受けたすべての`docs/ja/*.md`ファイルと`examples/test_persist.cpp`に適用し、**`test_persist`を再ビルド・再実行して修正が機能することを確認した**(上記の実行記録を参照 —— エクスポート・インポート・復号の完全な往復処理が今では成功する)。これは`API_USABILITY_GAPS.ja.md`の指摘事項7としても記録している(エラーメッセージ自体は修正方法へのヒントを一切与えない)。また`docs/ja/parameters-and-algorithms.md`/`docs/ja/troubleshooting.md`には、`:`と`=`の違いを明示的に記載した。この発見は、手作業・モデルによるレビューだけを信頼するのではなく、すべてのコード例を実際にコンパイル・実行することに本パスがこだわった理由を直接示すものである。

### `cli/runTest.sh`(リポジトリ自身のエンドツーエンドCLIリグレッションスクリプト)

直接実行(`cd cli && ./runTest.sh input.txt`):

| セクション | 結果 | 詳細 |
|---|---|---|
| PK(公開鍵暗号)の往復テスト | ❌ 失敗 | `oabe_keygen -s PK`が上記と同じ`OpenABEContextOPDH`/`OpenPKEContext`の原因により静かに失敗する(クラッシュメッセージ自体はスクリプトに届かないが、`alice.pk.pkenc`等が一切作成されず、後続処理で"public key file not encoded properly"にカスケード的につながる。「失敗すべき」「成功すべき」どちらの復号アサーションも終了コード255になる) |
| CP-ABEの往復テスト(setup → keygen(alice, charlie) → ポリシー下での暗号化 → charlieの鍵での復号(失敗を期待) → aliceの鍵での復号(成功を期待)) | ✅ **4つのアサーションすべてPASS** | 誤った鍵による復号は正しく`'Error occurred during decryption'`を投げ、それを捕捉した。正しい鍵による復号は成功した |
| KP-ABEの往復テスト(setup → keygen(analyst) → 異なる属性セットで2つの暗号文を作成 → それぞれ復号) | ✅ **4つのアサーションすべてPASS** | analystのポリシーに一致する暗号文は復号でき、一致しない方は正しく例外を投げそれを捕捉した |

これはPKE/OPDHのクラッシュに関する4番目の独立した再現(C++ APIだけでなくCLI層でも発生)であり、同時にCP-ABE/KP-ABEのCLIツールがそのネガティブケース(失敗を期待するケース)を含めエンドツーエンドで正しく動作することの独立した確認でもある。

## 実際に実施した静的解析・動的解析

| ツール | 対象範囲 | 結果 |
|---|---|---|
| Clang Static Analyzer(`clang++ --analyze`) | `examples/`配下の全6ファイル | 6件中5件はクリーン。`test_km.cpp:130`で1件の`deadcode.DeadStores`警告(意図的な失敗パス上で、その後読まれることのない復号結果の代入) —— 本パスで**修正**(不要な代入を削除)し、再解析でクリーンになったことを確認 |
| AddressSanitizer + UndefinedBehaviorSanitizer(`-fsanitize=address,undefined -O0`) | `examples/test_pk.cpp`(単独で再ビルド) | 上記のSIGSEGVが実在するメモリ安全性違反であることを確認(`_M_add_ref_copy`内でのSEGV。これは破損したポインタに対する`shared_ptr`の参照カウント操作である) —— 本パスでは他の5つのコード例に対しては実行していない(通常実行ではクラッシュしなかったこと、また時間の制約上ライブラリ全体へのASanスイープは対象外としたため) |
| `cppcheck` / `clang-tidy`(専用のC/C++静的解析ツール) | — | **未実施** —— いずれもインストールされておらず、(`bison`/`flex`/`libgmp-dev`とは異なり)本パスの時間内には同じ`apt-get download`+展開の手法による動作する正しくリンクされた`cppcheck`/`clang-tidy`の導入は試みていない。代替として利用可能なClang Static Analyzer(上記、`clang`ツールチェーンの一部として既に存在)を使用した |
| 依存関係のCVE・脆弱性スキャン | `deps/openssl`(1.1.1-devのベンダースナップショット)、`deps/relic`(0.5.0)、`deps/gtest`(1.8.0) | **未実施** —— ネットワーク経由のCVEフィード照会は行っていない。デプロイ前に、これらの正確なベンダー同梱バージョン(OpenSSL 1.1.1は自身の上流EOLを既に過ぎている —— `docs/ja/maintenance-and-migration.md`参照)を現行の脆弱性データベースに対して自分自身で確認すること |

## ドキュメント・コード例の自己整合性チェック(実施内容)

- `docs/ja/use-case-guide.md`内のすべてのコード例は、実際にコンパイル・実行した`examples/`配下のファイルと同期を保っており、多くの場合はそのファイルに直接注釈を加えたバージョンになっている(本パスのUC1/UC2/UC4/UC5。UC3は上記の通り明示的に「動作しない」旨を記載)。
- `docs/ja/*.md`、`examples/README.md`、`tests/examples/run_examples.sh`、およびルートレベルの3つの付随文書の間のすべての相対リンクについて、対応先が実在するかを目視で確認した。
- `docs/`および`examples/`で使用しているAPI呼び出しのシグネチャは、`src/include/openabe/zcrypto_box.h`と直接照合するだけでなく、すべてのコード例ファイルについて実際にコンパイルが成功することでも確認した(シグネチャ・引数の不一致があればレビューで見た目上おかしいというだけでなく、コンパイル自体が失敗していたはずである)。

## 残存するリスク

- **`OpenPKEContext`(UC3)は、このリポジトリの検証に使用したツールチェーン上では動作しない。** これに依存する展開計画は、対象のビルド環境で独自に再調査するまでブロックされているものとして扱うこと —— `API_USABILITY_GAPS.ja.md`の指摘事項0を参照。
- **`OpenPKSIGContext`は`OpenPKEContext`と同じ基盤となるEC曲線コードの多くを共有している**(いずれもデフォルトは`NIST_P256`)が、本パスのテストでは**クラッシュしなかった**(`test_pksig`は繰り返し問題なく実行できた)。これは保証ではなく観測された挙動として記録している —— 両クラスはRELIC/EC層において異なるコードパスを通る(`zcontextpksig.cpp`は`OpenABEEllipticCurve`/`G_t`を経由せず、OpenSSL自身のECDSAを直接ラップしている)。本パスでは、なぜ一方がクラッシュしもう一方はしないのかを説明するための深いコードレベルの比較は行っていない。
- **本検証は単一のツールチェーン・環境上で実施したものである。** 元に戻した4つのソースincludeパッチと、2つのベンダー同梱RELICへのパッチにより、単純な`git clone`とこのリポジトリ自身が文書化しているビルド手順だけでは、同様に新しいGCC/libstdc++上で動作するビルドを**再現できない**。`API_USABILITY_GAPS.ja.md`を参照して同じ修正を再度見つけ出さない限りは動作しない。これは本ドキュメント作成パス単独では解決できない性質の課題であり(ライブラリ本体のソース変更はドキュメント・コード例作成パスの対象範囲外である)、コミット済みのツリー内で黙って回避するのではなく、報告することとした。
- **依存関係のCVEスキャンは実施していない**(上記の表を参照)。
- **サイドチャネル、ファジング、またはより広範な動的解析のスイープ**は、上記の的を絞ったASan実行を除き、基盤となるライブラリに対して実施していない —— この点について本ドキュメント一式が何を主張し何を主張していないかは`docs/ja/security-considerations.md`を参照。
- **`cppcheck`/`clang-tidy`は実施していない**(上記の表を参照) —— 代替としてClang Static Analyzerを使用したが、そのカバレッジは同一ではない。
