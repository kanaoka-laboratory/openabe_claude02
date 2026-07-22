# Key and State Management

*[日本語](../ja/key-and-state-management.md)*

## Key generation

- **Master parameters (MPK/MSK):** `generateParams()` on an
  `OpenABECryptoContext` generates a fresh keypair using `DEFAULT_BP_PARAM`
  (`BN_P254`) and `OpenABERNG` (OpenSSL `RAND_bytes`) for all randomness
  (`src/zcrypto_box.cpp:81-84`, `src/tools/zprng.cpp:69-77`). Call this
  exactly once per deployment (Authority role); everyone else imports the
  resulting MPK.
- **User keys:** `keygen(attributeOrPolicy, keyID)` requires MSK to be
  present in the calling context (Authority only). There is no
  application-supplied entropy input — you cannot (and should not need to)
  seed this yourself.
- **PKE/PKSIG keypairs:** `OpenPKEContext::keygen(id)` /
  `OpenPKSIGContext::keygen(id)` each generate a fresh keypair on the
  configured curve, again via `OpenABERNG`.

## Randomness

All key material, IVs, and salts in the code paths this documentation
covers go through `OpenABERNG::getRandomBytes`, which calls OpenSSL's
`RAND_bytes` (`src/tools/zprng.cpp:69-77`) — a CSPRNG seeded by the
operating system's entropy source via OpenSSL. There is no
observed fallback to a non-cryptographic RNG (e.g. `rand()`) in any of the
key/IV/salt generation call sites reviewed for this documentation set. A
separate CTR_DRBG implementation (NIST SP 800-90A, `zprng.h`) exists but
is not what these call sites use by default — treat it as internal
plumbing, not something to select from application code.

## Key storage — what the library does and does not do for you

This is the single most important gap to understand before deploying:

| Layer | Encrypts exported key at rest? | Evidence |
|---|---|---|
| `OpenABECryptoContext::exportUserKey`, `exportPublicParams`, `exportSecretParams` | **No.** Base64-encodes (if `base64encode=true`) but does not encrypt. | `src/zcrypto_box.cpp`, `exportUserKey` (~line 124): builds `keyBlob` from the raw exported key bytes, optionally passes through `Base64Encode`, nothing else. No `password` parameter exists anywhere in this file. |
| `OpenPKEContext::exportPrivateKey`, `OpenPKSIGContext::exportPrivateKey` | **No.** Same pattern. | `src/zcrypto_box.cpp`, `OpenPKEContext::exportPrivateKey` / `OpenPKSIGContext::exportPrivateKey`. |
| `OpenABEContextSchemeCCA::exportKey(..., password)` (lower-level, not exposed by `zcrypto_box`) | **Yes, if you pass a non-empty password.** Uses PBKDF2-HMAC-SHA256 (10000 iterations, random salt) to derive an AES-256-GCM key that wraps the exported blob. | `src/abe/zcontextcca.cpp` (doc comments at lines 75, 433, 711: "a password to encrypt the exported key under (optional)"), implementation via `encryptUnderPassword`/`decryptUnderPassword` in `src/utils/zcryptoutils.cpp:208-283`. |
| `cli/` reference tools (`setup.cpp`, `keygen.cpp`, `encrypt.cpp`, `decrypt.cpp`) | Use the lower-level API and PEM-style `BEGIN/END` text wrapping, but `setup.cpp` explicitly does **not** password-protect the exported MPK/MSK by default ("don't password protect the master public parameters (not necessary here)", `cli/setup.cpp:76` — note this comment is about MPK, which is fine to leave in the clear, but MSK export at the same call site is likewise unprotected unless the CLI is invoked with its interactive password option). | `cli/setup.cpp`, `cli/keygen.cpp`. |

**Practical consequence:** if your application uses `OpenABECryptoContext`
/ `OpenPKEContext` / `OpenPKSIGContext` (the classes every example in this
repository uses) and writes an exported key to a file, database column, or
message queue, **that value is the actual secret key material**, not an
encrypted container for it. You are responsible for:

1. Restricting filesystem permissions on any file you write it to
   (`0600`, owner-only) immediately upon creation — see
   `examples/test_persist.cpp` for a pattern using `open()` with
   `O_CREAT|O_EXCL` and explicit `fchmod(fd, 0600)` before any data is
   written, so there is no window where the file is world-readable.
2. Considering encryption of the exported blob yourself (e.g., via your
   platform's KMS/secrets manager, or by calling the low-level
   `exportKey(..., password)` path directly if you need this library's
   built-in mechanism) — this is not automatic; see
   `API_USABILITY_GAPS.md` finding `no-key-at-rest-protection-high-level`.
3. Never logging an exported key blob, even at debug level.
4. Treating any base64 encoding as a **transport convenience**, not
   protection — reversing it is trivial.

## Access control on key files

OpenABE has no file-permission enforcement of its own (it does not touch
the filesystem at all in the `zcrypto_box` layer — `export*`/`import*`
work on in-memory strings; you choose whether/how to write them to disk).
Apply your platform's standard practice: owner-only file permissions,
directory permissions that prevent other local users from listing key
files, and disk encryption for any host that may be lost/stolen.

## Key distribution

The library gives you `exportUserKey`/`importUserKey` (and the
PKE/PKSIG equivalents) as the serialization boundary; **how** a key blob
gets from the Authority process to the Decryptor process (network
channel, secure copy, out-of-band) is entirely your application's
responsibility and should use a confidentiality- and integrity-protected
channel (e.g., TLS, or the recipient's separately-established public key
if using `OpenPKEContext` to wrap it — this library does not do that
wrapping for you automatically).

## Key loading

`importPublicParams`/`importSecretParams`/`importUserKey`/`importPublicKey`/
`importPrivateKey` all take the same serialized-blob format that the
corresponding `export*` call produced (base64 state must match — if you
exported with `base64encode=true` you must import into a context
constructed the same way, since decoding is conditional on that
constructor flag, not auto-detected: `src/zcrypto_box.cpp`,
`OpenABECryptoContext::decrypt` checks `if (base64Encode_)` before
`Base64Decode`).

## Key update / rotation

**Not supported by the library.** No API rotates an existing key or MPK/MSK
pair in place; "rotation" in an OpenABE deployment means: generate new
parameters/keys, distribute them, and have your application stop trusting
the old ones — none of which OpenABE tracks for you. Confirmed by
searching `src/` for `rotat` (no non-comment hits outside unrelated
context) and for `revoke`/`expir` (hits only in `zx509.cpp`, which is
X.509 CRL handling for certificates — a separate subsystem — and in
`zkeymgr.h`/`.cpp`, which supports a local cache *expiration timestamp*,
not cryptographic key rotation).

## Key revocation

**Not supported for ABE/PKE/PKSIG keys.** `CertRevList::revokeCertificate`
(`src/utils/zx509.cpp:481`) only applies to X.509 certificates managed
through the separate `zx509` subsystem. If you need to stop a specific
issued ABE key from working, you must track this yourself (e.g., an
attribute you always include in every policy and can flip off, or an
external allow-list checked before you hand data to `decrypt()` — noting
that by the time `decrypt()` runs, the confidentiality is already
"spent" for that key if it was ever legitimately able to decrypt this
class of ciphertext).

## Backup and archival

Not a library concern; MPK, and encrypted/protected copies of MSK and
user keys, should be included in your organization's standard backup
process with the same access controls as the live copies. Since OpenABE
provides no versioning of keys, keep enough metadata alongside any
backup (which curve, which scheme, associated key ID) to know how to
reload it — the serialized key format embeds a library-version byte,
curve ID, scheme ID, and key ID (`src/keys/zkeystore.cpp`,
`OpenABEKeystore::constructKeyFromBytes`), but not a human-readable label
or creation date.

## Key destruction

- **In-memory:** `deleteKey(keyID)` on `OpenABECryptoContext` /
  `OpenABEKeystore::deleteKey` calls `key->zeroize()` before removing the
  map entry (`src/keys/zkeystore.cpp:220-248`) — this is a real, verified
  secure-wipe, not just a reference drop. `OpenABESymKeyHandleImpl`'s
  destructor also clears its key string (`src/zsymcrypto.cpp:385-388`),
  and `OpenABESymKeyAuthEnc`'s destructor zeroizes its AAD buffer
  (`src/zsymcrypto.cpp:144-149`).
- **On disk / in transit:** entirely your responsibility — securely
  delete any file you wrote an exported key blob to (ordinary `rm`/`delete`
  does not overwrite disk contents on most filesystems/SSDs); this is
  outside what any application-level library can guarantee, so treat it
  as an operational control (encrypted-at-rest storage + normal deletion
  is the realistic target, not "overwrite-then-delete").

## Cryptoperiod

Not defined or enforced by the library — decide your own key lifetime
policy and enforce it operationally (see rotation/revocation above; the
mechanism is "issue a new key and stop using the old one," not a
built-in expiry that blocks decryption).

## Key-compromise response

Because there is no cryptographic revocation, a compromised MSK means an
attacker can mint an arbitrary attribute/policy key and must be treated as
a full system compromise: generate new MPK/MSK, re-issue all user keys,
and re-encrypt any data whose confidentiality must be restored (old
ciphertexts remain decryptable by anyone holding the compromised MSK's
derived keys, forever — there is no forward secrecy across an MSK
compromise). A compromised individual user key only affects data whose
policy that key's attributes satisfy — regenerate/reissue that user's key
(and consider whether affected content needs re-encryption under an
updated policy that excludes the compromised key's attribute
combination).

## Logging hygiene

Never log: MSK, any user's exported private key, PKE/PKSIG private keys,
plaintext, or a low-level password used with `encryptUnderPassword`.
Safe to log (with normal operational judgment): MPK, key IDs, ciphertext
lengths, error codes/messages from `errors-and-diagnostics.md`. Note
`enableVerbose()` on `OpenABECryptoContext` exists in the examples
(`examples/test_km.cpp:70`) for debugging — do not enable it in
production logging paths without checking what it prints, since "more
internal output" is exactly the kind of thing that can leak more than
intended if left on by default.

## Memory handling of secrets

Zeroization is applied in several places (see "Key destruction" above),
but ordinary `std::string`s used as intermediate buffers throughout the
example code (including the plaintext/ciphertext locals in every example
in this repository) are **not** guaranteed to be zeroized when they go out
of scope — `std::string`'s destructor does not scrub memory, and neither
does `std::vector` by default. If your threat model includes memory
scraping/core-dump exposure of plaintext or exported keys, add explicit
zeroization (e.g. `OPENSSL_cleanse`, or the library's own
`OpenABEByteString::zeroize()` where you control the type) around
sensitive locals; this is not automatic for plain `std::string` variables
even though the library's own internal `OpenABEByteString` type provides
`zeroize()`.

## IV, nonce, and salt generation/storage

- **AES-GCM IV:** always freshly random (`RAND_bytes`) per `encrypt()`
  call, 16 bytes, and it is stored **alongside** the ciphertext (packed
  into the same serialized blob via `smartPack`,
  `src/zsymcrypto.cpp:413-415`) — you never manage this separately.
- **PBKDF2 salt (low-level password protection only):** 32 random bytes
  per call (`SALT_LEN`, `zconstants.h:45`), stored alongside the encrypted
  blob (`src/utils/zcryptoutils.cpp:224,231`) — again, not something you
  manage separately if you use `encryptUnderPassword`/`decryptUnderPassword`.
- There is no caller-supplied-nonce code path in the APIs covered by this
  documentation, which is the safe design choice — it removes the
  possibility of nonce reuse through misuse of this particular API
  surface.

## Library-specific state to persist

For a working deployment across process restarts you must persist, at
minimum: MPK (Authority + every Encryptor + every Decryptor need it), MSK
(Authority only, protected — see above), and each user's exported key
(that user's Decryptor process only, protected). Nothing else is required
state; `OpenABECryptoContext` does not need to persist any additional
internal counters, sequence numbers, or session state between calls in
the API surface covered here.

## Serialization format

Exported blobs use a library-internal binary format: a header (library
version byte, curve ID byte, scheme ID byte, a fixed-length UID, and the
key/parameter identifier string) followed by the packed key body
(`src/keys/zkeystore.cpp`, `OpenABEKeystore::constructKeyFromBytes`,
`hdrLen = 3 + UID_LEN`). This is not a public/standardized format (not
ASN.1/DER, not JWK) — treat it as opaque and only round-trip it through
this library's own `export*`/`import*` calls, never hand-construct or
hand-parse it.

## File permissions for key files

Not enforced by the library (see "Access control" above). The
`examples/test_persist.cpp` example in this repository demonstrates
creating key files with `O_CREAT | O_EXCL` and `0600` permissions
atomically at creation time, and verifies the resulting mode — treat this
as the minimum pattern to copy into production code that writes exported
keys to disk.
