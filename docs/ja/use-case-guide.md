# ユースケースガイド

*[English](../en/use-case-guide.md)*

以下の各節は「何を実現したいか」から出発し、**1つの**推奨APIを示し、代替手段が適用される場合(があれば)その条件を述べます。すべてのコード例は高レベルAPIである `zcrypto_box`(`src/include/openabe/zcrypto_box.h`)を使用しており、`examples/` 配下の実行可能なコードと一致しています。ここに掲載した各例の完全な実行可能版はそのディレクトリにあります。各ファイルの分類(本番想定の例 / 最小動作例 / 教育用の例 / テスト専用の例 / 安全でない例)については[`examples/README.md`](../../examples/README.ja.md)を参照してください。

このガイドのすべての例は**フェイルクローズ**です: 復号や検証の呼び出しが失敗を報告した場合、コードはそこで止まり、出力を使用しません。

---

## UC1(第一推奨): 認証情報がポリシーを満たす任意の相手に向けてデータを暗号化する

**実現する内容:** 「循環器科の医師なら誰でも、または管理者承認を得た看護師なら誰でも読めるようにこの文書を暗号化したい——それが具体的に誰になるかを事前に知る必要はない。」これは**コンテンツベースのアクセス制御**です。

**推奨API:** `OpenABECryptoContext("CP-ABE")`(暗号文ポリシー型ABE)。属性は*鍵*(ユーザごとに発行される)に紐付き、ブールの*ポリシー*は暗号化時に*暗号文*に紐付きます。

**脅威モデル:** 暗号文とマスター公開パラメータ、および(組み合わせても)ポリシーを満たさない任意個数の鍵を持つ攻撃者は、平文を復元できてはなりません(共謀耐性——`README.md` の「Collusion-Resistant」を参照)。CCA安全性が既定です(`OpenABE_createContextABESchemeCCA`、`src/zcrypto_box.cpp:61`)。したがって、暗号文を改ざんできる攻撃者であっても機密性を破れないはずです。

**前提条件:** 発行機関が一度 `generateParams()` を実行し、マスター公開パラメータ(MPK)を暗号化者に配布済みであり、信頼できるID/属性情報源に基づいて帯域外でユーザに属性付きの鍵を発行していること(OpenABEは属性の主張をあなたの代わりに認証してはくれません——[`concepts-and-roles.md`](concepts-and-roles.md)を参照)。

```cpp
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <string>

#include <openabe/openabe.h>
#include <openabe/zsymcrypto.h>

using namespace std;
using namespace oabe;

int main() {
  // 1. Library init — must be first, and ShutdownOpenABE() must run on
  //    every exit path (including exceptions), or RELIC/OpenSSL state
  //    leaks across the process lifetime.
  InitializeOpenABE();

  try {
    // 2. Create a CP-ABE context. base64encode defaults to true, so
    //    exported keys/ciphertexts are safe to embed in text formats (JSON,
    //    YAML, log-adjacent stores) — but base64 is encoding, not secrecy;
    //    see key-and-state-management.md before writing key blobs anywhere.
    OpenABECryptoContext cpabe("CP-ABE");

    // 3. Authority: generate a fresh MPK/MSK pair. This chooses the
    //    library's default pairing curve (BN_P254) and default AES-256-GCM
    //    hybrid parameters for you — do not try to override these; see
    //    parameters-and-algorithms.md for why.
    cpabe.generateParams();

    // 4. Authority: issue a key for a user's verified attributes.
    //    Attribute-list syntax: a leading '|' followed by '|'-separated
    //    attribute strings (grammar: src/zparser.yy, confirmed against
    //    src/include/openabe/utils/zattributelist.h, ATTR_SEP = '|').
    //    Use ':' (colon) for a "type: value" string attribute such as
    //    role:doctor -- the colon is just part of the attribute's LEAF
    //    token text (src/zscanner.ll's LEAF regex explicitly allows ':').
    //    '=' is NOT a general key/value separator: the grammar only
    //    accepts `name=NUMBER` (and a date-range form) after '=' --
    //    `name=doctor` is a syntax error ("expecting an integer"),
    //    reproduced directly in this pass (see VALIDATION_REPORT.md).
    cpabe.keygen("|role:doctor|dept:cardiology", "user_alice_key");

    // 5. Encryptor: encrypt under a policy. Policy syntax supports
    //    'and'/'or' and parentheses over attribute names (grammar:
    //    src/zparser.yy). This is the boolean access-control policy.
    string plaintext = "patient record contents";
    string ciphertext;
    cpabe.encrypt(
        "(role:doctor and dept:cardiology) or role:admin",
        plaintext, ciphertext);
    // ciphertext (and, separately, MPK) is what you store/transmit. It is
    // safe to treat as non-secret in the sense that it does not decrypt
    // without a satisfying key, but it does reveal the policy string in
    // cleartext structure — do not put attributes you consider sensitive
    // directly into the policy/attribute strings themselves.

    // 6. Recipient: decrypt with their own key. decrypt() returns bool and
    //    is fail-closed: on any failure (policy not satisfied, tampered
    //    ciphertext, wrong key) it returns false and does NOT populate a
    //    usable plaintext. Always check the return value explicitly — do
    //    not rely on assert() for this (assert is compiled out entirely
    //    when NDEBUG is defined, e.g. many optimized release builds,
    //    which would silently turn this into a fail-OPEN check).
    string recovered;
    bool ok = cpabe.decrypt("user_alice_key", ciphertext, recovered);
    if (!ok) {
      cerr << "decryption failed: key's attributes do not satisfy the "
              "policy, or ciphertext was tampered with" << endl;
      ShutdownOpenABE();
      return 1;
    }

    cout << "Recovered: " << recovered << endl;
    assert(recovered == plaintext); // internal consistency check for this demo only

  } catch (const oabe::ZCryptoBoxException &ex) {
    // Thrown for programmer/setup errors (bad scheme id, malformed
    // attribute/policy syntax, missing params) — NOT for a normal failed
    // decryption, which returns false instead. See errors-and-diagnostics.md.
    cerr << "OpenABE usage error: " << ex.what() << endl;
    ShutdownOpenABE();
    return 1;
  }

  // 7. Always shut down, on every exit path.
  ShutdownOpenABE();
  return 0;
}
```

**保存すべきもの:** MPK(公開情報。将来のすべての暗号化者に必要)、暗号文、そして受信者ごとにエクスポートされた秘密鍵(`exportUserKey`)——[`key-and-state-management.md`](key-and-state-management.md)に記載の方法で保護してください。MSKは発行機関のみが保持し、決して配布してはいけません。

**やってはいけないこと:** マスター秘密パラメータ(MSK)を暗号文の中に暗号化して入れる、機密と考える情報を含む平文の属性リストをログに出す(属性はポリシー評価を可能にするため暗号文中に平文の構造として現れます)、`decrypt()` の戻り値のチェックを省略する。

---

## UC2(代替): アクセス規則が鍵作成時に固定される鍵を発行する

**実現する内容:** 「このアナリストの鍵は、後で何が暗号化されようとも、`to=engineering and date-range(...)` に一致する*どの*メールでも常に読めるようにしたい」——つまり、アクセス規則が**鍵発行**時に決まっており、暗号化者はデータに属性でタグ付けするだけです。これはOpenABEの用語で**役割ベースのアクセス制御**です(README.md)。

**UC1の代わりにこちらを使う場面:** *ポリシー*が受信者/役割に自然に紐付く性質のもの(監査、「この鍵にXへの包括的アクセスを与える」)であり、属性集合が個々の暗号文に自然に紐付く性質のもの(メールヘッダなど)である場合。もし*ポリシー*が暗号化のたびに変わるために繰り返し鍵を再発行しているなら、代わりにUC1(CP-ABE)を使うべきです。

**推奨API:** `OpenABECryptoContext("KP-ABE")`。UC1と同じクラスで、スキームIDが変わるだけですが、*ポリシー*/*属性リスト*引数の側が入れ替わります: ポリシーは `keygen()` へ、属性リストは `encrypt()` へ渡します。

```cpp
OpenABECryptoContext kpabe("KP-ABE");
kpabe.generateParams();

// Policy fixed at key-issuance time.
kpabe.keygen("dept:cardiology and (role:doctor or role:nurse)", "auditor_key");

// Attributes tagged per ciphertext at encryption time.
string ciphertext;
kpabe.encrypt("|dept:cardiology|role:nurse", "message body", ciphertext);

string recovered;
bool ok = kpabe.decrypt("auditor_key", ciphertext, recovered);
if (!ok) { /* fail closed, as in UC1 */ }
```

それ以外——初期化/終了処理、エラー処理、保存に関する規則——はUC1とすべて同じです。`examples/test_kp.cpp` を参照してください。

---

## UC3(代替——現在このツールチェーンでは動作不能。警告を参照): 既知の特定の受信者1人に向けて暗号化する

> **⚠ 今回のパスで再現したクラッシュ:** `OpenPKEContext::keygen()`(以下で使用)は、この検証環境(GCC 13.3.0 / libstdc++ 13、Ubuntu 24.04)における本リポジトリ既定のRELIC/GCCツールチェーンで実際にビルド・実行すると**セグメンテーション違反を起こします**——単純なSIGSEGVとして、また、より詳細にはAddressSanitizerの下でも確認済みです。クラッシュは `oabe::G_t::exp()`(`src/zml/zelement_ec.cpp:468`)の内部で発生し、`OpenABEContextOPDH::generateDecryptionKey`(`src/pke/zcontextpke.cpp:167`)から呼び出され、`shared_ptr<ECGroup>` の参照カウントを破壊しています。これは**ドキュメントの問題ではなく**、APIの呼び方を変えても回避できません——完全なバックトレースについては `VALIDATION_REPORT.ja.md`(「OpenPKEContext / test_pk — reproducible SIGSEGV」)を、詳細・優先度・何を根本原因として特定できた/できなかったかについては `API_USABILITY_GAPS.ja.md` の指摘事項 `pke-keygen-segfault-nist-p256` を参照してください。**新規デプロイにおいて、自分のビルド/ツールチェーンで `./examples/test_pk` がクラッシュせず動作することを確認しないまま `OpenPKEContext` に依存してはいけません**——これはこのライブラリが文書上サポートするとしているプラットフォーム(`README.md` に挙げられているDebian 7-9/Ubuntu 12.04+など、この検証環境よりもかなり古いツールチェーン)よりも新しいGCC/libstdc++バージョンに固有の問題である可能性がありますが、今回のパスではそのいずれとも確認できていません。

**実現する内容:** 「これを復号できるべき相手が誰なのか——単一の指名された受信者——を正確に分かっており、ポリシーベースの複数受信者への共有は必要ない。」ここでABEを使うのは不要な複雑さです。CPUコストが余分にかかり(ペアリング演算)、不要な属性の取り扱いを抱え込むことになります。

**推奨API:** `OpenPKEContext`(`src/include/openabe/zcrypto_box.h`)。ワンパスDiffie-Hellmanベースの公開鍵暗号方式(ヘッダのコメントによるとNIST SP 800-56A §6.2.2.2)で、既定の曲線は `NIST_P256` です。

```cpp
#include <iostream>
#include <string>
#include <openabe/openabe.h>
#include <openabe/zsymcrypto.h>

using namespace std;
using namespace oabe;

int main() {
  InitializeOpenABE();
  try {
    OpenPKEContext pke; // default ec_id = "NIST_P256"

    // Recipient generates their long-term keypair once and publishes the
    // public half; keeps the private half.
    pke.keygen("bob");

    string plaintext = "hello bob", ciphertext, recovered;
    bool enc_ok = pke.encrypt("bob", plaintext, ciphertext);
    if (!enc_ok) {
      cerr << "encryption failed (e.g. missing recipient public key)" << endl;
      ShutdownOpenABE();
      return 1;
    }

    bool dec_ok = pke.decrypt("bob", ciphertext, recovered);
    if (!dec_ok) {
      cerr << "decryption failed — do not trust `recovered`" << endl;
      ShutdownOpenABE();
      return 1;
    }
    cout << "Recovered: " << recovered << endl;
  } catch (const oabe::ZCryptoBoxException &ex) {
    cerr << "OpenABE usage error: " << ex.what() << endl;
    ShutdownOpenABE();
    return 1;
  }
  ShutdownOpenABE();
  return 0;
}
```

複数受信者/ポリシーベースの共有には**これを使わないでください**——それはUC1/UC2の役割です。`OpenPKEContext` で同じコンテンツを受信者ごとに1回ずつ再暗号化しても、共謀耐性の保証は得られず、同じようにはスケールしません。

---

## UC4: データの真正性/完全性を証明する(デジタル署名)

**実現する内容:** 「このデータがまさに自分から来たものであり、改ざんされていないことを受信者が検証できるようにしたい」——機密性ではありません。

**推奨API:** `OpenPKSIGContext`(ヘッダのコメントによるとECDSA、既定の曲線は `NIST_P256`)。

```cpp
#include <iostream>
#include <string>
#include <openabe/openabe.h>
#include <openabe/zsymcrypto.h>

using namespace std;
using namespace oabe;

int main() {
  InitializeOpenABE();
  try {
    OpenPKSIGContext pksig; // default ec_id = "NIST_P256"
    pksig.keygen("signer1");

    string message = "transfer $100 to account 42";
    string signature;
    pksig.sign("signer1", message, signature);

    // Verifier side (would normally run in a different process/party with
    // only the signer's exported public key imported — see
    // key-and-state-management.md for exportPublicKey/importPublicKey).
    bool valid = pksig.verify("signer1", message, signature);
    if (!valid) {
      cerr << "signature verification FAILED — reject the message, do not "
              "process it" << endl;
      ShutdownOpenABE();
      return 1;
    }
    cout << "Signature verified." << endl;
  } catch (const oabe::ZCryptoBoxException &ex) {
    cerr << "OpenABE usage error: " << ex.what() << endl;
    ShutdownOpenABE();
    return 1;
  }
  ShutdownOpenABE();
  return 0;
}
```

署名を暗号化と**混同してはいけません**——上記の `message` は平文のまま流れます。機密性と真正性の両方が必要な場合はUC1〜UC3と組み合わせてください。`verify()` が `false` を返した場合、`message` に対して処理を進めては**いけません**。部分的な信頼という状態は存在しません。

---

## UC5: プロセス再起動をまたいで鍵とシステムパラメータを永続化し、複数のユーザに鍵を配布する

**実現する内容:** 「発行機関は一度だけ実行してパラメータを設定し鍵を発行する。暗号化者と復号者は別の、後から起動するプロセスであり、そのパラメータ/鍵をディスク(または別のストア)から読み込む必要がある。」

**推奨API:** 同じ `OpenABECryptoContext` を使い、その `export*`/`import*` 系のメソッド群に加えて、1つのプロセス内に多数の鍵/ユーザがいる場合は `enableKeyManager()` + `importUserKey()` を使います(この基盤となるメモリ内マルチキーのパターンについては `examples/test_km.cpp` を参照)。

**自分自身で保護しなければならないこと(ライブラリはこれを代わりに行いません):** 高レベルAPIの `exportUserKey`/`exportSecretParams` は**平文の**鍵バイト列を返します(base64エンコードされているだけで暗号化されていません)——`src/zcrypto_box.cpp` の `OpenABECryptoContext::exportUserKey` を参照してください。これはパスワード引数を一切取りません。ファイルの権限を制限し、自分でファイルを暗号化することを検討してください。このギャップとその緩和策の詳しい議論については[`key-and-state-management.md`](key-and-state-management.md)を参照してください。

```cpp
// --- Authority process (run once) ---
OpenABECryptoContext cpabe("CP-ABE");
cpabe.generateParams();

string mpk, msk, userKeyBlob;
cpabe.exportPublicParams(mpk);   // safe to share widely
cpabe.exportSecretParams(msk);   // MUST stay with the authority only
cpabe.keygen("|role:doctor", "alice");
cpabe.exportUserKey("alice", userKeyBlob); // plaintext key bytes (base64) — protect the file

// Persist with restrictive permissions (see key-and-state-management.md
// for why 0600 and why that is still not "encrypted at rest").
// Example: examples/test_persist.cpp writes these with chmod 0600 and
// verifies the mode after writing, then reloads them in a second context.

// --- Encryptor process (separate run, only needs MPK) ---
OpenABECryptoContext encryptor("CP-ABE");
encryptor.importPublicParams(mpk);
string ct;
encryptor.encrypt("role:doctor", "hello", ct);

// --- Decryptor process (separate run, only needs MPK + its own key) ---
OpenABECryptoContext decryptor("CP-ABE");
decryptor.importPublicParams(mpk);
decryptor.importUserKey("alice", userKeyBlob);
string pt;
bool ok = decryptor.decrypt("alice", ct, pt);
```

ファイルI/O、権限の強制、すべての手順でのエラー処理を含む完全な実行可能版は `examples/test_persist.cpp` です。

**既知の制約:** OpenABEには鍵のローテーションや暗号学的な失効の仕組みが組み込まれていません(ソース検索により確認済み——[`security-considerations.md`](security-considerations.md)を参照)。ある鍵を使えなくする必要がある場合、アプリケーション側でそれを帯域外に管理する必要があります(使用前にチェックする許可リストなど)——鍵素材自体がまだ有効であれば、あなたが「失効」したと考えている鍵でも、OpenABEは何の問題もなく復号してしまいます。

---

## 高レベルAPIでは直接サポートされないユースケース(隠さず明記します)

- **マルチオーソリティABE(MA-ABE):** `zcrypto_box.h` ヘッダ自身のクラスコメントには `"MA-ABE"` が有効なスキームIDとして挙げられていますが、`OpenABE_convertStringToSchemeID`(`src/openabe.cpp:423`)はその文字列を認識せず、`OpenABECryptoContext("MA-ABE")` は構築時に `ZCryptoBoxException("Invalid input: unrecognized scheme ID")` を送出します。MA-ABEの配管は、より低レベルの `OpenABEContextCCA`/`OpenABEContextABE` 層にのみ存在し(`src/include/openabe/zcontextcca.h`、`zcontextabe.h`、「iff KEM is MA-ABE」と記されたメソッド群)、安全に使いこなすことが実質的により難しいため、ここでは文書化していません。`API_USABILITY_GAPS.ja.md` の指摘事項 `MA-ABE-string-unsupported` を参照してください。高レベルAPIに対してマルチオーソリティ構成のデプロイを試みないでください。
- **高レベルAPIからのパスワード保護された鍵エクスポート:** 利用できません。UC5と `key-and-state-management.md` を参照してください。
