# はじめに

*[English](../en/getting-started.md)*

対象バージョン: OpenABE `1.0.0`(`VERSION` ファイル)、`master` 上のコミット
`b8f9d3c8a2620c1185ca972248f7af39c1eae68c`。

## 1. サポート環境(`README.md` による)

- Debian 7-9 / Ubuntu 12.04+
- CentOS 6/7、RHEL 6/7
- macOS 10.8+
- Windows 7+(MSYS2/MinGW-w64経由)
- Android(NDK r10e)

これらは上流で*ドキュメント化されている*プラットフォームです。このドキュメント一式は、**Ubuntu 24.04** 上での実際のビルドとテスト実行によって作成・検証されています([`VALIDATION_REPORT.ja.md`](../../VALIDATION_REPORT.ja.md)を参照)——これは上記のサポート対象一覧のどれよりも新しい環境です。`libgmp-dev`、`flex`、`bison` をインストールし(下記手順3)、GCC 13のヘッダの推移的インクルードに関するより厳格な扱いに対応するための最小限の4箇所の `#include` 不足の修正を適用すれば(`VALIDATION_REPORT.ja.md` に記載、このブランチには既に適用済み)、ライブラリ・CLI・すべてのサンプルバイナリはビルドでき、正常に実行できます。**ただし**`OpenPKEContext`/`examples/test_pk` はこのツールチェーン上でクラッシュします——このクラスに依存する前に、手順5と `API_USABILITY_GAPS.ja.md` の指摘事項0を参照してください。

## 2. 必要な依存関係

`deps/install_pkgs.sh`、`deps/Makefile` を読み、この環境で実際にビルドを試みることで確認済み:

| 依存関係 | 理由 | 確認方法 |
|---|---|---|
| C++11コンパイラ(g++/clang++) | コアライブラリとサンプル | `Makefile.common`(`CXX11FLAGS`) |
| GNU Make、CMake 3.5以上 | OpenABE本体およびベンダー同梱の依存関係のビルドシステム | `deps/relic` のCMakeビルド、トップレベルの `Makefile` |
| **`flex`** | `src/zscanner.ll`(ポリシー/属性の字句解析器)から `src/zscanner.cpp` を生成 | `src/Makefile:63`、生成物はgitにチェックインされていない |
| **`bison`** | `src/zparser.yy`(ポリシー/属性の文法)から `src/zparser.tab.cc` を生成 | `src/Makefile:58` |
| **`libgmp-dev`**(GMPヘッダ) | RELICの多倍長整数バックエンド(`src/low/gmp`) | `VALIDATION_REPORT.ja.md` に記録されたビルド失敗: `relic_types.h:40: fatal error: gmp.h: No such file or directory` |
| OpenSSL開発用ヘッダ、**または** 同梱の `deps/openssl` に自前でビルドさせる | AES-GCM、HKDF、PBKDF2、ECDSA、X.509 | `src/include/openabe/zsymcrypto.h` が `<openssl/evp.h>` 等をインクルード |
| Google Test(`deps/gtest` に同梱) | ライブラリの単体テスト(`make test`) | `deps/Makefile`、CMakeとC++コンパイラのみでビルド成功 |

`flex` と `bison` は**省略できません**: OpenABEのポリシー/属性リスト文法(`src/zparser.yy`、`src/zscanner.ll`)は、ビルドのたびにソースからコンパイルされ、事前生成されたパーサはチェックインされていません。これらがないと、`make src` は `zparser.o`/`zscanner.o` の段階で失敗します。

## 3. 依存関係のインストール

### Debian/Ubuntu
```bash
cd openabe_claude02/
sudo -E ./deps/install_pkgs.sh   # build-essential、flex、bison、libgmp-dev等をインストール(README.mdによる)
```
`install_pkgs.sh` を実行できない場合(制限された/root権限のない環境など)は、同等のパッケージを手動でインストールしてください——最低限:
```bash
sudo apt-get install build-essential cmake flex bison libgmp-dev libssl-dev
```

### CentOS/RHEL、macOS、Windows、Android
トップレベルの `README.md`(「Installation」)のプラットフォーム別セクションに従ってください。これらの手順は本ドキュメント作成時には再検証していません。**リポジトリに記載されているのみで、独立に確認されたものではない**として扱ってください。

## 4. ビルド

```bash
cd openabe_claude02/
. ./env          # ZROOTおよびその他のビルド変数を設定——sourceする必要があり、実行してはいけない
make deps        # deps/root/ 配下に、同梱のRELIC、OpenSSL、gtestをビルド
make             # src/、cli/、examples/ をビルド
make test        # C++の単体テストスイート(src/test_*.cpp)を実行
```

`. ./env` は(先頭のドットを付けて)**source**する必要があり、スクリプトとして実行してはいけません——現在のシェルに `ZROOT` をエクスポートするためのもので、この手順を省略すると `Makefile` の `check-env` ターゲットが意図的に失敗します(`$(error ZROOT is undefined...)`)。これはフェイルクローズなビルドガードの好例です。

その後、システム全体にインストールする場合:
```bash
sudo -E make install     # 既定では /usr/local にインストール。変更するには INSTALL_PREFIX を設定
```

## 5. ビルドが健全であることの最小限の確認

```bash
cd examples/
make
./test_cp   # CP-ABEの往復
./test_kp   # KP-ABEの往復
./test_pk   # 公開鍵暗号化の往復
./test_km   # ABE + メモリ内キーストア
```
`test_cp`、`test_kp`、`test_km` は `Recovered message: hello world!` を出力します(`test_km` の場合は、復元されたメッセージ1・2に加えて、テストが意図的に生成済みのどの鍵も満たさない属性の下で暗号化したメッセージについて、例外を捕捉した旨の行が出力されます)——これは今回の検証環境で**実際に実行して確認済み**です(`VALIDATION_REPORT.ja.md` を参照)。**同じ環境で `test_pk` はクラッシュします(`Segmentation fault`)**——これは `OpenPKEContext::keygen()` の確認済みの既存の不具合であり、本ガイドの誤りではありません。`OpenPKEContext` に何かを依存させる前に `API_USABILITY_GAPS.ja.md` の指摘事項0を参照してください。各テストが実際に何を証明しているかについては[`testing-and-verification.md`](testing-and-verification.md)を参照してください。

今回のドキュメント作成で新規追加: `examples/test_pksig.cpp`(デジタル署名——意図的に改ざんしたメッセージに対する否定的なケースを含めて動作確認済み)と `examples/test_persist.cpp`(プロセス再起動をまたいだ鍵・パラメータのファイルへのエクスポート/インポート——動作確認済み)——[`examples/README.md`](../../examples/README.ja.md)を参照してください。

## 6. よくある導入時エラー

| 症状 | 原因 | 対処 |
|---|---|---|
| `make: *** ZROOT is undefined...` | `source ./env` を忘れている | `make` の前に、*同じシェルで* `. ./env`(先頭のドットを付けて)を実行 |
| `deps/relic` のビルド中に `fatal error: gmp.h: No such file or directory` | `libgmp-dev`(またはプラットフォーム相当品)が未インストール | GMP開発用ヘッダをインストール。手順3を参照 |
| `zparser.yy` / `zscanner.ll` の段階で失敗、`bison`/`flex` が見つからない | `flex`/`bison` が不足 | インストールしてください。手順2/3を参照 |
| サンプルのリンク時に `undefined reference to ...` | `make deps && make src` の前にサンプルをビルドした、または以前の部分的なビルドの古いオブジェクトが残っている | リポジトリルートで `make clean` し、`make deps`、`make`、`make examples` の順に再ビルド |
| サンプルが想定と*異なる*OpenSSLにリンクされる | `LOCAL_INCLUDE`/`LOCAL_LIB_ROOT` が、`deps/root` 配下の同梱版とABIが一致しないシステムのOpenSSLを指している | システムのOpenSSLが特に必要な場合を除き `LOCAL_INCLUDE`/`LOCAL_LIB_ROOT` を未設定のままにし、クリーンに再ビルドする |

## 7. 開発環境と本番環境の設定——本番に持ち込んではいけないもの

- `examples/` や `cli/` の中に、そのまま本番に到達してはいけない固定の鍵・IV・属性リストを設定している箇所はありません——ただし、**これらの例をコピーしたアプリケーションコードは、実際の属性/ポリシー文字列と実際のユーザIDを自分で用意する必要があります**。サンプル中の文字列(`"attr1"`、`"key0"` 等)はプレースホルダであり、文字通り模倣すべきスキーマではありません。
- `cli/*.sh` のテストスクリプト(`runTest.sh`、`runBasicTest.sh`、`runComplexTest.sh`、`fuzzTest.sh`)は開発/QA用のツールです。CLIの使い方の参考として有用ですが、信頼できない入力に対して堅牢化されておらず、ネットワークに公開されるサービスとして使うべきではありません。
- CLIの `setup.cpp` は、マスター公開パラメータをパスワード保護しないことを明示的に選択しています(「don't password protect the master public parameters (not necessary here)」、`cli/setup.cpp:76`)——これはMPKについては正しい判断です(MPKは設計上公開されるものだからです)が、**この前提をマスター秘密パラメータ(MSK)やユーザの秘密鍵にまで広げてはいけません**——[`key-and-state-management.md`](key-and-state-management.md)を参照してください。

## 8. テストの実行

```bash
make test        # リポジトリルートから: src/test_libopenabe、test_zml、test_abe、test_pke、test_ske、test_zsym、およびCLIの往復テストを実行
```
今回の作業では、構成するすべてのテストバイナリを個別に直接実行しました(全記録は `VALIDATION_REPORT.ja.md` を参照): `test_zml`(36/36)、`test_zml1`(3/3)、`test_abe`(106/106)、`test_ske`(11/11、PBKDF2のRFC 6070ベクタを含む)、`test_zsym`、`test_keystore`(2/2)は**すべて成功**します。`test_libopenabe` は全46件中26件を成功させた後、27件目(`libopenabe.PKOPDHKemContext`)でクラッシュします。`test_pke` と `test_zml2` もクラッシュします——いずれも `examples/test_pk` と同じ `OpenPKEContext`/`OpenABEContextOPDH` に起因するものです(上記手順5、`API_USABILITY_GAPS.ja.md` の指摘事項0、`VALIDATION_REPORT.ja.md` を参照)。`make test` のレシピは各バイナリを `|| exit 1` 付きで実行するため、集約ターゲットをそのまま実行すると最初のクラッシュ(`test_libopenabe`)で停止し、最後まで完了しません。今回はその先を確認するために、各バイナリを個別に直接実行しました。CLIの往復テスト(`cli/runTest.sh`)は今回の作業では実行していません。手順2の依存関係がインストールされたマシンでは、`make test` が、アプリケーションコードを書く前にビルドが健全であることを確認する正しい単一コマンドであることに変わりはありません。
