# 概念と登場主体

*[English](../en/concepts-and-roles.md)*

## 登場主体

| 主体 | 実行する処理 | 保持するもの | 保持してよいもの | 決して保持してはいけないもの | 信頼レベル |
|---|---|---|---|---|---|
| **発行機関(Authority)** | `generateParams()`、`keygen()` | MPK、MSK | — | — | 完全に信頼される。発行機関(具体的にはMSK)が危殆化すると、攻撃者は*任意の*属性/ポリシーの組み合わせに対する鍵を鋳造でき、システム全体が破綻する。 |
| **暗号化者(Encryptor)** | `encrypt()` | MPK | — | MSK、他ユーザの秘密鍵 | 正しいポリシー/属性を正しいデータに適用することについて信頼される。悪意ある暗号化者はデータを誤分類できる(誤ったポリシー)が、鍵を偽造したり、正しく暗号化されたデータの機密性を破ったりすることはできない。 |
| **復号者(Decryptor)/ユーザ** | `decrypt()` | MPK、自分の秘密鍵 | — | MSK、他ユーザの秘密鍵 | 自分自身の属性/ポリシーが満たすデータについてのみ信頼される。共謀耐性(README.md)により、2人の復号者が鍵を組み合わせても、それぞれが個別に持つ以上のものを得てはならない。 |
| **検証者(Verifier)**(署名) | `verify()` | 署名者の公開鍵 | — | 署名者の秘密鍵 | `verify() == false` の場合に拒否することのみ信頼される。それ以上ではない。 |
| **鍵の転送/保存**(ファイル、DB、KMS) | — | 暗号文、エクスポートされた鍵データ | — | — | **ライブラリからは機密性について信頼されていない**——高レベルAPIからエクスポートされた鍵データは平文バイト列(base64のみ)であり、自分で暗号化を追加しない限り、保存層自体のアクセス制御だけが唯一の保護である。`key-and-state-management.md` を参照。 |

CP-ABE(UC1)では、属性は**復号者の鍵**に紐付き、ポリシーは**暗号文**に紐付きます。KP-ABE(UC2)ではその逆で、ポリシーが**復号者の鍵**に、属性が**暗号文**に紐付きます。どちらの方式を使うにせよ、`keygen()` はMSKを必要とするため、`keygen()` を呼び出してよい主体は発行機関だけです。

## 信頼境界

```mermaid
flowchart LR
    subgraph Authority_Boundary["発行機関 Authority (完全信頼)"]
        MSK[(MSK - マスター秘密)]
        A[generateParams / keygen]
    end
    subgraph Encryptor_Boundary["暗号化者 Encryptor"]
        E[encrypt]
    end
    subgraph Decryptor_Boundary["復号者/ユーザ Decryptor"]
        D[decrypt]
        UK[(ユーザの秘密鍵)]
    end
    MPK[(MPK - マスター公開、非秘密)]

    A -- 生成 --> MPK
    A -- 生成 --> MSK
    A -- ユーザごとの鍵を発行 --> UK
    MPK -- 配布 --> E
    MPK -- 配布 --> D
    E -- 暗号文 --> Storage[(暗号文の保存/転送)]
    Storage -- 暗号文 --> D
    D -- 使用 --> UK
```

発行機関の境界の外側にいる者は誰もMSKを見てはいけません。特定の復号者の境界の外側にいる者は誰もその復号者の秘密鍵を見てはいけません。MPKと暗号文だけが、信頼境界を自由に越えるように設計されているものです。

## データフロー(CP-ABE、UC1)

```mermaid
sequenceDiagram
    participant Auth as 発行機関
    participant Enc as 暗号化者
    participant Store as 暗号文/鍵ストア
    participant Dec as 復号者 (Alice)

    Auth->>Auth: InitializeOpenABE()
    Auth->>Auth: generateParams() -> MPK, MSK
    Auth->>Store: exportPublicParams() -> MPK (公開)
    Auth->>Auth: keygen("|role:doctor", "alice") (MSKが必要)
    Auth->>Dec: exportUserKey("alice") -> aliceの鍵(転送中・保存時とも保護すること)
    Enc->>Store: importPublicParams(MPK)
    Enc->>Store: encrypt(policy, plaintext) -> ciphertext
    Dec->>Store: importPublicParams(MPK), importUserKey("alice", key)
    Store->>Dec: ciphertext
    Dec->>Dec: decrypt("alice", ciphertext) -> bool + plaintext
    Note over Dec: boolがfalseの場合: 出力を破棄し、plaintextを使用しない
    Auth->>Auth: ShutdownOpenABE() (各プロセスで、終了時に)
```

## API呼び出し順序の要件(ライブラリによる強制は部分的)

1. `InitializeOpenABE()` ——このライブラリを使うすべてのプロセスで**最初に呼び出す必要がある**。`AssertLibInit()`(`src/openabe.cpp`)は、これより前にライブラリAPIが使われると `runtime_error` を送出しますが、これを呼び出す内部コードパスの一部に対してのみ有効です——自分で `InitializeOpenABE()` を呼び出す代わりにこれに頼ってはいけません。
2. コンテキスト(`OpenABECryptoContext`、`OpenPKEContext`、`OpenPKSIGContext`)を構築する。
3. `keygen()`/`encrypt()`/`decrypt()` の前に、`generateParams()`(発行機関、一度だけ)**または** `importPublicParams()`/`importSecretParams()`(それ以外の全員、プロセス起動のたびに)のいずれかを実行する。パラメータが存在する前に `encrypt()`/`keygen()` を呼ぶと、より低レベルの方式コンテキスト内部から `ZCryptoBoxException` が送出されます(間接的に確認済み: `zcrypto_box.cpp` 内のすべての `encrypt`/`keygen`/`exportKey` パスは方式コンテキストからの `OpenABE_ERROR` 戻り値をチェックし、`OpenABE_NOERROR` 以外を送出される例外に変換しています)——これは単にドキュメント化されているだけでなく、実際に強制**されています**。
4. あるキーIDで `decrypt()` する前にそのキーIDで `keygen()` していること、また `exportUserKey()` は `keygen()` の後にのみ呼ぶこと。
5. `ShutdownOpenABE()` ——`InitializeOpenABE()` を呼び出したすべてのプロセスの、例外パスを含むすべての終了経路で実行されるべきです。**ライブラリによって強制されてはいません**: 短命なCLIプロセスでこれを省略しても何もクラッシュしませんが、長時間稼働する/複数回初期化するプロセスでこれを省略するのはリソースライフサイクル上のバグです(残存リスクに関する「状態と終了処理」の注記については `security-considerations.md` を、`API_USABILITY_GAPS.ja.md` の指摘事項 `shutdown-not-raii` を参照)。

## 鍵のライフサイクル(方式インスタンスごと)

```mermaid
stateDiagram-v2
    [*] --> Uninitialized
    Uninitialized --> ParamsGenerated: generateParams() [発行機関のみ]
    Uninitialized --> ParamsImported: importPublicParams()/importSecretParams()
    ParamsGenerated --> KeyIssued: keygen()
    ParamsImported --> KeyIssued: keygen() [MSKをインポート済みの場合のみ]
    KeyIssued --> KeyExported: exportUserKey()
    KeyExported --> KeyImported: importUserKey() [別のプロセス/主体]
    KeyImported --> InUse: decrypt()/encrypt()
    KeyIssued --> InUse: decrypt()/encrypt() [同一プロセス]
    InUse --> Deleted: deleteKey() [メモリ上のコピーをゼロ化]
    KeyExported --> [*]: ディスク上/保存済みのコピーはアプリケーションが別途破棄する必要がある
    Deleted --> [*]
```

`deleteKey()`(`OpenABEKeystore::deleteKey`、`src/keys/zkeystore.cpp`)は、マップのエントリを削除する前に `key->zeroize()` を呼び出します——これは*実際に*メモリ上の表現を安全に消去するものであり、単に参照を外すだけではありません。ただし、既にディスクに書き込んだ、ネットワーク越しに送信した、あるいは(`exportUserKey` の後など)別の `std::string` に保持しているコピーには影響しません——それらはライブラリの制御が及ばない範囲です。`key-and-state-management.md` を参照してください。

## 暗号化/復号の関係(ハイブリッド構成)

OpenABEのABE暗号文は**ハイブリッド構成**です: 平文はメッセージごとのランダムな共通鍵の下でAES-256-GCMにより暗号化され(`src/zsymcrypto.cpp`、`OpenABESymKeyAuthEnc`)、その共通鍵自体は、あなたのポリシー/属性の下でABEの鍵カプセル化機構によってラップされます。これが、復号の真正性(GCMタグ)とポリシー充足の両方が `decrypt()` の成功に必要である理由です——正しい鍵でも暗号文が改ざんされていれば失敗し、正しい形式でもポリシーを満たさない鍵でも失敗し、この2つの失敗は呼び出し側から見ると(`false` の戻り値として)同じに見えるよう設計されています(フェイルクローズであり、高レベルAPIではどちらの失敗理由であるかを区別できるオラクルは公開されていません)。

## 署名/検証の関係

`OpenPKSIGContext` は、単純な署名してから検証する、という関係です。署名者は検証者に決して公開されない秘密鍵を保持し、検証者はインポートされた公開鍵のみを保持します。`verify()` はブール値を返し、部分的/緩やかな失敗という状態はありません。原因が破損であれ、誤った鍵であれ、能動的な改ざんであれ、`false` は同じように「このメッセージは信頼できない」として扱ってください——APIは(署名方式である以上そうすべきではないため)これらを呼び出し側に区別して伝えることはしません。

## 外部システム

OpenABEは、それ自体ではネットワーク、データベース、鍵管理サービスと通信しません。MPKの配布、エクスポートされたユーザ鍵をその所有者へ転送すること、暗号文の保存、失効/許可リスト、鍵発行の監査ログといった「外部システム」とのやり取りはすべて、ライブラリの純粋なプロセス内API呼び出しの周りにアプリケーションが構築すべき責任です。
