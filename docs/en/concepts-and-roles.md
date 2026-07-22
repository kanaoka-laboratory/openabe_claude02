# Concepts and Roles

*[日本語](../ja/concepts-and-roles.md)*

## Actors

| Actor | Runs | Holds | May hold | Must never hold | Trust level |
|---|---|---|---|---|---|
| **Authority** | `generateParams()`, `keygen()` | MPK, MSK | — | — | Fully trusted. Compromise of the authority (specifically MSK) lets an attacker mint a key for *any* attribute/policy combination, defeating the entire system. |
| **Encryptor** | `encrypt()` | MPK | — | MSK, any user's private key | Trusted to apply the correct policy/attributes to the correct data. A malicious encryptor can misclassify data (wrong policy) but cannot forge keys or break confidentiality of correctly-encrypted data. |
| **Decryptor / user** | `decrypt()` | MPK, own private key(s) | — | MSK, other users' private keys | Trusted only with data their own attributes/policy satisfy. Collusion resistance (README.md) means two decryptors combining their keys must not gain more than each has individually. |
| **Verifier** (signatures) | `verify()` | Signer's public key | — | Signer's private key | Trusted to reject on `verify() == false`, nothing more. |
| **Key transport / storage** (files, DB, KMS) | — | Ciphertexts, exported key blobs | — | — | **Not trusted for confidentiality by the library** — exported key blobs from the high-level API are plaintext bytes (base64 only); the storage layer's own access control is your only protection unless you add encryption yourself. See `key-and-state-management.md`. |

In CP-ABE (UC1), attributes are bound to **decryptor keys**; the policy is
bound to the **ciphertext**. In KP-ABE (UC2) it is the reverse: the policy
is bound to the **decryptor key**, attributes to the **ciphertext**.
Whichever scheme you use, the Authority is the only actor that should ever
call `keygen()`, because `keygen()` requires MSK.

## Trust boundaries

```mermaid
flowchart LR
    subgraph Authority_Boundary["Authority (fully trusted)"]
        MSK[(MSK - master secret)]
        A[generateParams / keygen]
    end
    subgraph Encryptor_Boundary["Encryptor"]
        E[encrypt]
    end
    subgraph Decryptor_Boundary["Decryptor / user"]
        D[decrypt]
        UK[(user private key)]
    end
    MPK[(MPK - master public, non-secret)]

    A -- generates --> MPK
    A -- generates --> MSK
    A -- issues per-user key --> UK
    MPK -- distributed to --> E
    MPK -- distributed to --> D
    E -- ciphertext --> Storage[(Ciphertext store / transport)]
    Storage -- ciphertext --> D
    D -- uses --> UK
```

Nothing outside the Authority boundary should ever see MSK. Nothing
outside a specific Decryptor's boundary should see that decryptor's
private key. MPK and ciphertexts are the only things designed to cross
trust boundaries freely.

## Data flow (CP-ABE, UC1)

```mermaid
sequenceDiagram
    participant Auth as Authority
    participant Enc as Encryptor
    participant Store as Ciphertext/Key store
    participant Dec as Decryptor (Alice)

    Auth->>Auth: InitializeOpenABE()
    Auth->>Auth: generateParams() -> MPK, MSK
    Auth->>Store: exportPublicParams() -> MPK (public)
    Auth->>Auth: keygen("|role:doctor", "alice") (needs MSK)
    Auth->>Dec: exportUserKey("alice") -> alice's key (protect in transit + at rest)
    Enc->>Store: importPublicParams(MPK)
    Enc->>Store: encrypt(policy, plaintext) -> ciphertext
    Dec->>Store: importPublicParams(MPK), importUserKey("alice", key)
    Store->>Dec: ciphertext
    Dec->>Dec: decrypt("alice", ciphertext) -> bool + plaintext
    Note over Dec: If bool is false: discard output, do not use plaintext
    Auth->>Auth: ShutdownOpenABE() (each process, on exit)
```

## API call-order requirements (enforced only partially by the library)

1. `InitializeOpenABE()` — **required first call**, in every process using
   the library. `AssertLibInit()` (`src/openabe.cpp`) throws
   `runtime_error` if library APIs are used before this, but only for the
   subset of internal code paths that call it — do not rely on this as a
   substitute for calling `InitializeOpenABE()` yourself.
2. Construct a context (`OpenABECryptoContext`, `OpenPKEContext`,
   `OpenPKSIGContext`).
3. Either `generateParams()` (Authority, once) **or**
   `importPublicParams()`/`importSecretParams()` (everyone else, every
   process start) before `keygen()`/`encrypt()`/`decrypt()`. Calling
   `encrypt()`/`keygen()` before params exist throws `ZCryptoBoxException`
   from inside the lower-level scheme context (verified indirectly: every
   `encrypt`/`keygen`/`exportKey` path in `zcrypto_box.cpp` checks
   `OpenABE_ERROR` return codes from the scheme context and converts
   non-`OpenABE_NOERROR` into a thrown exception) — this **is** enforced,
   not merely documented.
4. `keygen()` before `decrypt()` with that key ID, and `exportUserKey()`
   only after `keygen()`.
5. `ShutdownOpenABE()` — should run on every exit path of every process
   that called `InitializeOpenABE()`, including exception paths. **Not
   enforced by the library**: nothing crashes if you skip it in a
   short-lived CLI process, but omitting it in a long-running/multi-init
   process is a resource-lifecycle bug (see `security-considerations.md`
   for the "state and shutdown" residual-risk note, and
   `API_USABILITY_GAPS.md` finding `shutdown-not-raii`).

## Key lifecycle (per scheme instance)

```mermaid
stateDiagram-v2
    [*] --> Uninitialized
    Uninitialized --> ParamsGenerated: generateParams() [Authority only]
    Uninitialized --> ParamsImported: importPublicParams()/importSecretParams()
    ParamsGenerated --> KeyIssued: keygen()
    ParamsImported --> KeyIssued: keygen() [only if MSK imported]
    KeyIssued --> KeyExported: exportUserKey()
    KeyExported --> KeyImported: importUserKey() [different process/party]
    KeyImported --> InUse: decrypt()/encrypt()
    KeyIssued --> InUse: decrypt()/encrypt() [same process]
    InUse --> Deleted: deleteKey() [zeroizes in-memory copy]
    KeyExported --> [*]: application must separately destroy the on-disk/at-rest copy
    Deleted --> [*]
```

`deleteKey()` (`OpenABEKeystore::deleteKey`, `src/keys/zkeystore.cpp`)
calls `key->zeroize()` before erasing the map entry — this *does* securely
wipe the in-memory representation, not just drop a reference. It has no
effect on any copy you have already written to disk, sent over the
network, or held in another `std::string` (e.g. after `exportUserKey`) —
those are outside the library's control. See `key-and-state-management.md`.

## Encryption/decryption relationship (hybrid construction)

OpenABE's ABE ciphertext is a **hybrid construction**: your plaintext is
encrypted with AES-256-GCM under a random per-message symmetric key
(`src/zsymcrypto.cpp`, `OpenABESymKeyAuthEnc`), and that symmetric key is
itself wrapped using the ABE key-encapsulation mechanism under your
policy/attributes. This is why decryption authenticity (the GCM tag) and
policy satisfaction are both required for `decrypt()` to succeed — a
correct key with a tampered ciphertext still fails, and a well-formed but
policy-non-satisfying key also fails, and both failures look the same to
the caller (a `false` return) by design (fail-closed, no oracle
distinguishing the two failure reasons is exposed at the high-level API).

## Signing/verification relationship

`OpenPKSIGContext` is a straightforward sign-then-verify relationship: the
signer holds a private key never exposed to the verifier; the verifier
holds only the imported public key. `verify()` returns a boolean; there is
no partial/soft-fail state. Treat `false` identically to "this message is
untrusted," regardless of whether the cause was corruption, wrong key, or
active tampering — the API does not (and should not, for signature
schemes) distinguish these to the caller.

## External systems

OpenABE does not talk to a network, a database, or a key-management
service on its own. Every "external system" interaction — distributing
MPK, transporting exported user keys to their owner, storing ciphertexts,
revocation/allow-lists, audit logging of key issuance — is an application
responsibility layered around the library's pure in-process API calls.
