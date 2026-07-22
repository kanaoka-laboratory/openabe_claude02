# OpenABE 開発者向けドキュメント

*[English](../en/index.md)*

> **範囲に関する注記(最初にお読みください):** このドキュメント一式は、以下に示すリポジトリの状態に基づいて作成されています。ここに書かれているのは、上流のマーケティング資料や同梱PDFが主張する内容ではなく、*実際のコードとテストが行っていること*です。ソースコードから検証できなかった主張には、明示的に**未確認**と記載しています。
>
> | | |
> |---|---|
> | リポジトリ | `openabe_claude02`(ローカルクローン) |
> | 上流プロジェクト | [Zeutro OpenABE](https://github.com/zeutro/openabe) |
> | 作成時点のブランチ | `master`(ドキュメントは `ai/crypto-docs-and-examples` に追加) |
> | 作成時点のコミット | `b8f9d3c8a2620c1185ca972248f7af39c1eae68c` |
> | ライブラリバージョン(`VERSION` ファイル) | `1.0.0` |
> | ドキュメント作成日 | 2026-07-22 |
> | ビルド・検証環境 | Ubuntu 24.04コンテナ、g++ 13.3.0、OpenSSL 3.0.13、CMake 3.28.3、`libgmp-dev` なし、`flex`/`bison` なし、root/sudo権限なし |

この環境で実際に何がビルド・実行され、何が検証されなかったかについては[`VALIDATION_REPORT.ja.md`](../../VALIDATION_REPORT.ja.md)を、これらの文書中の記述をソースコードの行やテストへ1件ずつ対応付けたものは[`DOCUMENTATION_EVIDENCE.ja.md`](../../DOCUMENTATION_EVIDENCE.ja.md)を参照してください。

## OpenABEとは何か

OpenABEは、**属性ベース暗号(ABE)** ——CP-ABE(暗号文ポリシー型)およびKP-ABE(鍵ポリシー型)——を実装したC++暗号ライブラリであり、それに加えて完全なツールキットとして使えるようにするための補助的なプリミティブ、すなわち認証付き共通鍵暗号(AES-256-GCM)、公開鍵暗号方式(ワンパスDiffie-Hellman KEM)、ECDSAデジタル署名、X.509証明書処理、CTR_DRBG型のPRNGを備えています。開発者が直接触れる主要なインタフェースは、`src/include/openabe/zcrypto_box.h` にある「crypto box」API(クラス `OpenABECryptoContext`、`OpenPKEContext`、`OpenPKSIGContext`)です。

属性ベース暗号を使うと、特定の受信者の公開鍵に対してではなく、**属性に関するブールポリシー**(例: `(role:doctor or role:nurse) and dept:cardiology`)に対してデータを暗号化できます。ポリシーを満たす属性を持つ秘密鍵の保持者であれば誰でも復号でき、暗号化する側は誰が復号することになるかを事前に知る必要がありません。登場人物と信頼モデルについては[`concepts-and-roles.md`](concepts-and-roles.md)を、具体的な利用方法については[`use-case-guide.md`](use-case-guide.md)を参照してください。

## 想定する読者

アクセス制御付き暗号化をシステムに組み込む、**暗号の専門家である必要はない**アプリケーション開発者を対象としています。このドキュメントはC++11に関する知識を前提としますが、ペアリングベース暗号、ABE方式、楕円曲線に関する知識は前提としません。

## 適用範囲・対象外の範囲

**OpenABEの適用範囲:**
- CP-ABEポリシーまたはKP-ABE属性集合に基づくデータの暗号化
- ABE鍵、PKE鍵、PKSIG鍵の生成・エクスポート・インポート
- ハイブリッド暗号化: OpenABEは常に、メッセージごとの共通鍵の下でペイロードデータをAES-256-GCMで暗号化し、その鍵を設定済みの公開鍵/ABE機構でラップします(`src/abe/zcontextabe.cpp`、`src/zsymcrypto.cpp` で確認済み)。
- シングルオーソリティ、および(部分的に、低レベルAPIに限り)マルチオーソリティのABE。**未確認/高レベルAPIからは利用不可**: [`API_USABILITY_GAPS.ja.md`](../../API_USABILITY_GAPS.ja.md)の指摘事項 `MA-ABE-string-unsupported` を参照。

**適用範囲外——OpenABEが提供しないため、自分で構築する必要があるもの:**
- トランスポートセキュリティ(TLS)。OpenABEは保存データ/ペイロード内のデータを暗号化するものであり、ネットワーク経路そのものを保護するものではありません。
- 鍵を要求している*本人が誰か*の認証(身元確認)。ライブラリは渡された属性リスト/ポリシー文字列に対してそのまま鍵を発行します。あるユーザが実際にその属性を持つ資格があるかどうかの検証は、アプリケーション/オーソリティ側の責任です。
- 高レベルAPI `zcrypto_box` における保存時の鍵保護。低レベルのコンテキストクラス(`OpenABEContextSchemeCCA`、`OpenABEContextPKE`)はエクスポートする鍵データをパスワードで暗号化するオプションを受け付けますが(`src/abe/zcontextcca.cpp`、`src/pke/zcontextpke.cpp`)、`OpenABECryptoContext::exportUserKey` / `OpenABECryptoContext::exportSecretParams`、および `OpenPKEContext`/`OpenPKSIGContext` のエクスポートメソッドは**このパラメータを公開していません**(検証済み: `src/zcrypto_box.cpp` に `password` の出現なし)。エクスポートされた鍵データを書き込んだファイルは、アプリケーション自身が暗号化しない限り、平文の鍵素材そのものです。
- 鍵失効リスト/属性の失効。`src/` 内を "revoke"/"rotate"/"expir" で検索したところ、失効の仕組みはX.509証明書に対してのみ存在し(`src/utils/zx509.cpp`、`CertRevList::revokeCertificate`)、ABEやPKEの秘密鍵には存在しません。メモリ上の `OpenABEKeystoreManager` はローカルキャッシュの追い出しに使う鍵ごとの*有効期限タイムスタンプ*をサポートしていますが(`src/include/openabe/utils/zkeymgr.h`)、これは暗号学的な失効とは異なります。
- 安全なマルチパーティ鍵発行プロトコル、アクセス制御ポリシーの作成・管理UI、監査ログ、稼働中の鍵発行局サービス——これらはアプリケーション側の関心事です。

## 既知の重大な不具合(このリポジトリを実際にビルド・実行して確認済み)

`OpenPKEContext::keygen()`(一対一の公開鍵暗号化、`use-case-guide.md` のUC3)は、このドキュメント一式の検証に用いたツールチェーン(Ubuntu 24.04 / GCC 13)上で**SIGSEGVでクラッシュします**。このクラッシュは、本リポジトリに既存のテストスイート(`src/test_pke.cpp`)とサンプルコードの双方で再現します。CP-ABE、KP-ABE、デジタル署名は影響を受けません。`OpenPKEContext` に何かを依存させる前に、`security-considerations.md`、`use-case-guide.md` のUC3、および `API_USABILITY_GAPS.ja.md` の指摘事項0(Critical)を参照してください。

## 本ライブラリが提供するセキュリティ上の保証(マーケティングではなくソースコードに基づく)

- **設定したポリシーの下での機密性**: 暗号文のポリシーを満たす属性を持つ鍵(CP-ABE)、または暗号文の属性がポリシーを満たす鍵(KP-ABE)のみが共通鍵を復元できます。設計上の根拠は `README.md`("Collusion-Resistant")を参照してください。
- **既定でのCCA安全性(選択暗号文攻撃耐性)**: `OpenABECryptoContext` は常にCCA安全な方式コンテキストを構築し(`src/zcrypto_box.cpp` の `OpenABE_createContextABESchemeCCA`)、より弱いCPAのみの版は使いません。
- **認証付きペイロード暗号化**: AES-256-GCMを用い、呼び出しごとに新規のランダムIVを使用し、平文を返す前に認証タグを検証します(`src/zsymcrypto.cpp`、`OpenABESymKeyAuthEnc::decrypt` はタグ検証に失敗した場合、部分的に復号された平文ではなく `false` を返します)。

## 本ライブラリが**保証しない**もの

- **ソースコード中にサイドチャネル対策の主張は見当たりません。** RELICベースのペアリング演算について、定数時間性の監査やサイドチャネル耐性に関する記述はこのリポジトリ内に見つかりませんでした。サイドチャネル耐性は**未確認**として扱い、独立したレビューなしに共有/信頼できないハードウェア上へデプロイしないでください。
- ABE鍵の危殆化に対する**前方秘匿性はありません**: ABE鍵/マスター秘密は自動的にはローテーションされず、鍵が失効した後に古い暗号文を読めなくするプロトコルレベルの仕組みもありません([`security-considerations.md`](security-considerations.md)を参照)。
- **エクスポートした鍵/平文ファイルの管理を誤った場合の保護はありません**——上記の保存時の鍵保護に関する項目を参照してください。
- **BN-254曲線のセキュリティマージン**: 既定のABEペアリング曲線は `BN_P254` です(確認済み: `DEFAULT_BP_PARAM = "BN_P254"`、`src/include/openabe/openabe.h:161`)。プロジェクト自身の `README.md` はこれを「AES-128相当」と説明しています。2016年頃以降の独立した暗号解読研究(タワーNFS攻撃に関するKim–Barbulescuらの研究など、ペアリングフレンドリー曲線に対するもの)は、254ビットBN曲線の実効的な安全性は128ビットを大きく下回ると論じています。これは**外部の、出典が明示された懸念事項**であり、このコードベース自体から得られた指摘ではありません——出典と、それをどう評価すべきかについては[`security-considerations.md`](security-considerations.md)を参照してください。

## ドキュメント一覧

| ドキュメント | 目的 |
|---|---|
| [`getting-started.md`](getting-started.md) | ビルド、インストール、初回実行、よくある導入時エラー |
| [`use-case-guide.md`](use-case-guide.md) | タスク → 推奨API、完全なコード例付き |
| [`concepts-and-roles.md`](concepts-and-roles.md) | 登場主体、信頼境界、データフロー、ライフサイクル |
| [`parameters-and-algorithms.md`](parameters-and-algorithms.md) | すべての可変パラメータ: 既定値、推奨値、禁止値 |
| [`key-and-state-management.md`](key-and-state-management.md) | 鍵/IV/nonce/saltのライフサイクル、保存、破棄 |
| [`errors-and-diagnostics.md`](errors-and-diagnostics.md) | すべてのエラーコード: 発生条件、対応、ログに残してよい内容 |
| [`testing-and-verification.md`](testing-and-verification.md) | 統合コードを安全にテストする方法 |
| [`security-considerations.md`](security-considerations.md) | 脅威モデル、責任分担、残存リスク |
| [`maintenance-and-migration.md`](maintenance-and-migration.md) | バージョニング、非推奨事項、アップグレード指針 |
| [`troubleshooting.md`](troubleshooting.md) | 症状 → 原因 → 対処 |

ルート直下の関連文書: [`DOCUMENTATION_EVIDENCE.ja.md`](../../DOCUMENTATION_EVIDENCE.ja.md)、[`VALIDATION_REPORT.ja.md`](../../VALIDATION_REPORT.ja.md)、[`API_USABILITY_GAPS.ja.md`](../../API_USABILITY_GAPS.ja.md)。
