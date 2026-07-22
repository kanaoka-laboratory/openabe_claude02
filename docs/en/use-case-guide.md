# Use-Case Guide

*[日本語](../ja/use-case-guide.md)*

Each section below starts from "what you want to accomplish," gives **one**
recommended API, and states when (if ever) an alternative applies. All code
examples use the high-level `zcrypto_box` API
(`src/include/openabe/zcrypto_box.h`) and match the runnable code under
`examples/`. Full, runnable versions of every example here live in that
directory; see [`examples/README.md`](../../examples/README.md) for the
classification (Production-oriented / Minimal runnable / Educational /
Test-only / Insecure) of each file.

All examples in this guide are **fail-closed**: if a decrypt or verify
call reports failure, the code stops and does not use the output.

---

## UC1 (primary recommendation): Encrypt data for anyone whose credentials satisfy a policy

**Realizes:** "Encrypt this document so that any doctor in cardiology, or
any nurse with admin approval, can read it — without me knowing in advance
who that will be." This is **content-based access control**.

**Recommended API:** `OpenABECryptoContext("CP-ABE")` (Ciphertext-Policy
ABE). Attributes are attached to *keys* (issued per user); the boolean
*policy* is attached to the *ciphertext* at encryption time.

**Threat model:** An attacker who has the ciphertext, the master public
parameters, and any number of keys whose attributes do **not**, even in
combination, satisfy the policy must not be able to recover the plaintext
(collusion resistance — see `README.md`, "Collusion-Resistant"). CCA
security is the default (`OpenABE_createContextABESchemeCCA`,
`src/zcrypto_box.cpp:61`), so an attacker with ciphertext-modification
capability should not be able to violate confidentiality either.

**Preconditions:** An authority has run `generateParams()` once and
distributed the master public parameters (MPK) to encryptors, and issues
attribute-carrying keys to users out of band from an identity/attribute
source you trust (OpenABE does not authenticate attribute claims for you —
see [`concepts-and-roles.md`](concepts-and-roles.md)).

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

**What to store:** MPK (public, needed by every future encryptor), the
ciphertext, and — per recipient — their exported private key
(`exportUserKey`), protected as described in
[`key-and-state-management.md`](key-and-state-management.md). MSK must be
kept only by the authority and never distributed.

**Do not:** encrypt the master secret parameters (MSK) into a ciphertext,
log a plaintext attribute list containing information you consider
sensitive (attributes appear in cleartext structure in the ciphertext to
enable policy evaluation), or skip checking `decrypt()`'s return value.

---

## UC2 (alternative): Issue a key whose access rule is fixed when the key is created

**Realizes:** "This analyst's key should always be able to read *any*
email matching `to=engineering and date-range(...)`, whatever gets
encrypted later" — i.e., the access rule is decided at **key issuance**
time, and the encryptor just tags data with attributes. This is
**role-based access control** in OpenABE's terminology (README.md).

**When to use instead of UC1:** the *policy* is naturally a property of
the recipient/role (audit, "give this key blanket access to X"), and the
attribute set is naturally a property of each individual ciphertext
(e.g., mail headers). If you find yourself repeatedly re-issuing keys
because the *policy* changes per encryption, you want UC1 (CP-ABE) instead.

**Recommended API:** `OpenABECryptoContext("KP-ABE")`. Same class as UC1;
only the scheme id changes, and the *policy*/*attribute-list* arguments
swap sides: policy goes to `keygen()`, attribute list goes to `encrypt()`.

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

Everything else — init/shutdown, error handling, storage rules — is
identical to UC1. See `examples/test_kp.cpp`.

---

## UC3 (alternative — currently broken on this toolchain, see warning): Encrypt for one specific, already-known recipient

> **⚠ Reproduced crash, this pass:** `OpenPKEContext::keygen()` (used
> below) **segfaults** when actually built and run against this
> repository's default RELIC/GCC toolchain in this validation
> environment (GCC 13.3.0 / libstdc++ 13, Ubuntu 24.04) — confirmed both
> as a plain SIGSEGV and, with more detail, under AddressSanitizer. The
> crash is inside `oabe::G_t::exp()` (`src/zml/zelement_ec.cpp:468`),
> called from `OpenABEContextOPDH::generateDecryptionKey`
> (`src/pke/zcontextpke.cpp:167`), corrupting a `shared_ptr<ECGroup>`
> refcount. This is **not** a documentation issue and cannot be worked
> around by calling the API differently — see `VALIDATION_REPORT.md`
> ("OpenPKEContext / test_pk — reproducible SIGSEGV") for the full
> backtrace and `API_USABILITY_GAPS.md` finding
> `pke-keygen-segfault-nist-p256` for details, priority, and what was and
> was not root-caused. **Do not depend on `OpenPKEContext` in a new
> deployment without first confirming `./examples/test_pk` runs cleanly
> on your own target build/toolchain** — this may be specific to newer
> GCC/libstdc++ versions than this library's documented supported
> platforms (`README.md` lists Debian 7-9/Ubuntu 12.04+, i.e.
> considerably older toolchains than were available in this validation
> environment), but that was not confirmed either way in this pass.

**Realizes:** "I know exactly who should be able to decrypt this — a
single named recipient — and I don't need policy-based, multi-recipient
access." Using ABE here is unnecessary complexity: it costs more CPU
(pairing operations) and gives you attribute plumbing you don't need.

**Recommended API:** `OpenPKEContext` (`src/include/openabe/zcrypto_box.h`),
a one-pass Diffie-Hellman-based public-key encryption scheme
(NIST SP 800-56A §6.2.2.2 per the header comment), defaulting to curve
`NIST_P256`.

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

**Do not** use this for multi-recipient/policy-based sharing — that is
what UC1/UC2 are for. Re-encrypting the same content once per recipient
with `OpenPKEContext` does not give you collusion resistance guarantees
and does not scale the same way.

---

## UC4: Prove authenticity/integrity of data (digital signatures)

**Realizes:** "I need the recipient to be able to verify that this exact
data came from me and was not altered" — not confidentiality.

**Recommended API:** `OpenPKSIGContext` (ECDSA per the header comment,
default curve `NIST_P256`).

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

**Do not** treat a signature as encryption — `message` above travels in
the clear. Combine with UC1–UC3 if you need both confidentiality and
authenticity. **Do not** proceed to act on `message` if `verify()` returns
`false`; there is no partial-trust state.

---

## UC5: Persist keys and system parameters across process restarts, and distribute keys to multiple users

**Realizes:** "The authority runs once to set up parameters and issue
keys; encryptors and decryptors are separate, later-running processes
that need to load those parameters/keys from disk (or another store)."

**Recommended API:** the same `OpenABECryptoContext`, using its
`export*`/`import*` family plus, if you have many keys/users in one
process, `enableKeyManager()` + `importUserKey()`
(see `examples/test_km.cpp` for the in-memory multi-key pattern this
builds on).

**What you must protect yourself (the library does not do this for you):**
the high-level API's `exportUserKey`/`exportSecretParams` return
**plaintext** key bytes (base64-encoded only, not encrypted) — see
`src/zcrypto_box.cpp`, `OpenABECryptoContext::exportUserKey`, which never
takes a password argument. Restrict file permissions and consider
encrypting the file yourself. See
[`key-and-state-management.md`](key-and-state-management.md) for a full
discussion of this gap and mitigation options.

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

A complete, runnable version — including file I/O, permission
enforcement, and error handling on every step — is
`examples/test_persist.cpp`.

**Known constraint:** OpenABE has no built-in key-rotation or
cryptographic-revocation mechanism (confirmed by source search — see
[`security-considerations.md`](security-considerations.md)). If a key
must stop working, your application must track that out of band (e.g. an
allow-list checked before use) — OpenABE will happily decrypt with a key
you consider "revoked" if the key material itself is still valid.

---

## Use cases NOT directly supported by the high-level API (documented, not hidden)

- **Multi-Authority ABE (MA-ABE):** the `zcrypto_box.h` header's own class
  comment lists `"MA-ABE"` as a valid scheme id, but
  `OpenABE_convertStringToSchemeID` (`src/openabe.cpp:423`) does not
  recognize that string, so `OpenABECryptoContext("MA-ABE")` throws
  `ZCryptoBoxException("Invalid input: unrecognized scheme ID")` at
  construction. MA-ABE plumbing exists only at the lower-level
  `OpenABEContextCCA`/`OpenABEContextABE` layer (`src/include/openabe/zcontextcca.h`,
  `zcontextabe.h`, methods marked "iff KEM is MA-ABE"), which is
  undocumented here because it is materially harder to use safely and get
  right; see `API_USABILITY_GAPS.md` finding `MA-ABE-string-unsupported`.
  Do not attempt multi-authority deployments against the high-level API.
- **Password-protected key export from the high-level API:** not
  available; see UC5 and `key-and-state-management.md`.
