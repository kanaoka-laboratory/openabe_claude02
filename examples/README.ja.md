コード例
========

*[English](README.md)*

このディレクトリには、高水準のOpenABE zcrypto_box APIを使用するためのコード例が、各種言語で格納されている。

これらのコード例に対応するユースケース起点の解説は[`../docs/ja/use-case-guide.md`](../docs/ja/use-case-guide.md)を、ビルド・実行方法については[`../docs/ja/getting-started.md`](../docs/ja/getting-started.md)を参照のこと。以下のコード例はすべてフェイルクローズである。`decrypt()`/`verify()`の戻り値はすべて明示的にチェックされ、`oabe::ZCryptoBoxException`は常に捕捉され、無視されるのではなく致命的エラーとして扱われる。

## 分類

各コード例は、トップレベルのドキュメントレビューにおける基準に従って分類されている。

| ファイル | 分類 | 内容 | 実際に実行して確認済みか |
|---|---|---|---|
| `test_cp.cpp` | 最小動作例 | CP-ABEの暗号化・復号の往復処理(docs/ja/use-case-guide.md UC1) | ✅ 合格 |
| `test_kp.cpp` | 最小動作例 | KP-ABEの暗号化・復号の往復処理(UC2) | ✅ 合格 |
| `test_pk.cpp` | 最小動作例 | 一対一の公開鍵暗号(UC3) | ❌ このリポジトリの検証に使用したツールチェーン(GCC 13.3.0/libstdc++ 13)上で**セグメンテーション違反**を起こす —— これはこのコード例自体の欠陥ではなく、公式の`src/test_pke.cpp`スイートでも独立に再現するライブラリ側のバグである。`OpenPKEContext`に依存する前に、`VALIDATION_REPORT.ja.md`と`API_USABILITY_GAPS.ja.md`の指摘事項`pke-keygen-segfault-nist-p256`を参照すること。 |
| `test_pksig.cpp` | 最小動作例 | 電子署名: 署名・検証、および意図的に改ざんしたメッセージに対するネガティブケースを含む(UC4) | ✅ 合格 |
| `test_km.cpp` | 教育用の例 | メモリ内の複数鍵キーストアマネージャ、および同APIの2種類の復号失敗モード(検索失敗時は例外を投げる、暗号処理失敗時は`false`を返す) | ✅ 合格 |
| `test_persist.cpp` | 本番想定の例 | MPK/MSK/ユーザー鍵を0600権限を強制した上でディスクにエクスポートし、それらを発行機関・暗号化者・復号者それぞれ別のコンテキストに再読み込みする一連の処理。完全なエラー処理とクリーンアップを含む(UC5) | ✅ 合格 |

これらのコード例はいずれも、実運用で再利用可能な実在の秘密情報を埋め込んでいない。すべての鍵とパラメータは実行時に`generateParams()`/`keygen()`によってその場で新規生成され、メモリ上に保持されるか、あるいは実行ごとの一時ディレクトリに書き込まれ実行終了時に削除される(`test_persist.cpp`)。

## ビルドと実行

```
. ../env      # リポジトリのルートから、あるいはこのディレクトリから: . ../env
make
./test_cp && ./test_kp && ./test_pk && ./test_pksig && ./test_km && ./test_persist
```

あるいは、このディレクトリで単に`make test`を実行すれば、6つすべてを順番に実行し、最初に失敗した時点で(非ゼロの終了コードで)停止する。または[`../tests/examples/run_examples.sh`](../tests/examples/run_examples.sh)を使うと、6つすべてを独立にビルド・実行し(最初の失敗で止まらない)、最終的な合格・不合格のサマリーを報告する。このリポジトリの検証に際してはいずれも実際に実行しており(`VALIDATION_REPORT.ja.md`参照)、本パスの時点では`run_examples.sh`は正しく6件中5件の合格と、上記の理由による`test_pk`の失敗を報告する。
