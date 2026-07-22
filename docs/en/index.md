# OpenABE Developer Documentation

*[日本語](../ja/index.md)*

> **Scope note (read first):** This documentation set was written against the
> repository state below. It documents what the *code and tests actually do*,
> not what upstream marketing material or the bundled PDFs claim. Where a
> claim could not be verified from source, it is explicitly marked
> **Unconfirmed**.
>
> | | |
> |---|---|
> | Repository | `openabe_claude02` (local clone) |
> | Upstream project | [Zeutro OpenABE](https://github.com/zeutro/openabe) |
> | Branch at time of writing | `master` (docs added on `ai/crypto-docs-and-examples`) |
> | Commit at time of writing | `b8f9d3c8a2620c1185ca972248f7af39c1eae68c` |
> | Library version (`VERSION` file) | `1.0.0` |
> | Documentation authored | 2026-07-22 |
> | Build/verification environment | Ubuntu 24.04 container, g++ 13.3.0, OpenSSL 3.0.13, CMake 3.28.3, no `libgmp-dev`, no `flex`/`bison`, no root/sudo access |

See [`VALIDATION_REPORT.md`](../../VALIDATION_REPORT.md) for exactly what was
and was not verified by building/running code in this environment, and
[`DOCUMENTATION_EVIDENCE.md`](../../DOCUMENTATION_EVIDENCE.md) for a claim-by-claim
mapping from statements in these documents to source lines and tests.

## What OpenABE is

OpenABE is a C++ cryptographic library implementing **Attribute-Based
Encryption (ABE)** — CP-ABE (Ciphertext-Policy) and KP-ABE (Key-Policy) —
plus supporting primitives it needs to be usable as a complete toolkit:
authenticated symmetric encryption (AES-256-GCM), a public-key
encryption scheme (one-pass Diffie-Hellman KEM), ECDSA digital
signatures, X.509 certificate handling, and a CTR_DRBG-style PRNG.
The primary developer-facing surface is the "crypto box" API in
`src/include/openabe/zcrypto_box.h` (classes `OpenABECryptoContext`,
`OpenPKEContext`, `OpenPKSIGContext`).

Attribute-based encryption lets you encrypt data to a **boolean policy
over attributes** (e.g. `(role:doctor or role:nurse) and dept:cardiology`)
instead of to a specific recipient's public key. Any user holding a
private key whose attributes satisfy the policy can decrypt — without the
encryptor knowing in advance who that will be. See
[`concepts-and-roles.md`](concepts-and-roles.md) for the actors and trust
model, and [`use-case-guide.md`](use-case-guide.md) for concrete recipes.

## Intended audience

Application developers integrating access-controlled encryption into a
system, who are **not required to be cryptographers**. This documentation
assumes C++11 familiarity but not familiarity with pairing-based
cryptography, ABE schemes, or elliptic curves.

## In scope / out of scope

**In scope for OpenABE:**
- Encrypting data under a CP-ABE policy or KP-ABE attribute set.
- Generating, exporting, and importing ABE, PKE, and PKSIG keys.
- Hybrid encryption: OpenABE always encrypts payload data with AES-256-GCM
  under a per-message symmetric key, and wraps that key using the
  configured public-key/ABE mechanism (confirmed in
  `src/abe/zcontextabe.cpp`, `src/zsymcrypto.cpp`).
- Single-authority and (partially, at the low-level API only) multi-authority
  ABE. **Unconfirmed / not usable via the high-level API**: see
  [`API_USABILITY_GAPS.md`](../../API_USABILITY_GAPS.md) finding
  `MA-ABE-string-unsupported`.

**Out of scope — OpenABE does *not* provide, and you must build these
yourself:**
- Transport security (TLS). OpenABE encrypts data at rest / in a payload;
  it does not secure a network channel.
- Authentication of *who* is requesting a key (identity proofing). The
  library issues a key for whatever attribute list/policy string you pass
  it; verifying that a user is entitled to those attributes is an
  application/authority responsibility.
- Key-at-rest protection for the high-level `zcrypto_box` API. The
  low-level context classes (`OpenABEContextSchemeCCA`, `OpenABEContextPKE`)
  accept an optional password to encrypt exported key blobs
  (`src/abe/zcontextcca.cpp`, `src/pke/zcontextpke.cpp`), but
  `OpenABECryptoContext::exportUserKey` /
  `OpenABECryptoContext::exportSecretParams` and the `OpenPKEContext`/
  `OpenPKSIGContext` export methods do **not** expose this parameter
  (verified: no `password` occurrences in `src/zcrypto_box.cpp`). Any
  file you write with an exported key blob is plaintext key material
  unless your application encrypts it itself.
- Key revocation lists / attribute revocation. Searched `src/` for
  "revoke"/"rotate"/"expir": revocation exists only for X.509 certificates
  (`src/utils/zx509.cpp`, `CertRevList::revokeCertificate`), not for ABE or
  PKE private keys. The in-memory `OpenABEKeystoreManager` supports a
  per-key *expiration timestamp* used for local cache eviction
  (`src/include/openabe/utils/zkeymgr.h`), which is not the same as
  cryptographic revocation.
- Secure multi-party key issuance protocols, access-control policy
  authoring/management UI, audit logging, or a running key-authority
  service — those are application concerns.

## Known critical defect (confirmed by building and running this repository)

`OpenPKEContext::keygen()` (point-to-point public-key encryption, UC3 in
`use-case-guide.md`) **crashes with SIGSEGV** on the toolchain this
documentation set was validated against (Ubuntu 24.04 / GCC 13), and the
crash reproduces both in this repository's own pre-existing test suite
(`src/test_pke.cpp`) and in the example code. CP-ABE, KP-ABE, and digital
signatures are unaffected. See `security-considerations.md`,
`use-case-guide.md` UC3, and `API_USABILITY_GAPS.md` finding 0 (Critical)
before relying on `OpenPKEContext` for anything.

## Security guarantees this library provides (per source, not marketing)

- **Confidentiality under the configured policy**: only keys whose
  attributes satisfy the ciphertext's policy (CP-ABE) or whose policy is
  satisfied by the ciphertext's attributes (KP-ABE) can recover the
  symmetric key. See design rationale in `README.md` ("Collusion-Resistant").
- **Chosen-ciphertext security (CCA)** by default: `OpenABECryptoContext`
  always builds a CCA-secure scheme context
  (`OpenABE_createContextABESchemeCCA` in `src/zcrypto_box.cpp`), not the
  weaker CPA-only variant.
- **Authenticated payload encryption**: AES-256-GCM with a fresh random IV
  per call and an authentication tag checked before any plaintext is
  returned (`src/zsymcrypto.cpp`, `OpenABESymKeyAuthEnc::decrypt`
  returns `false` — not partially-decrypted plaintext — on tag-verification
  failure).

## What OpenABE does **not** guarantee

- **No side-channel hardening claim found in source.** No constant-time
  audit, no documentation of side-channel resistance for the RELIC-based
  pairing arithmetic was found in this repository. Treat side-channel
  resistance as **unconfirmed** — do not deploy on shared/untrusted
  hardware without independent review.
- **No forward secrecy** across ABE key compromise: an ABE key/master
  secret does not rotate automatically, and there is no protocol-level
  mechanism to make old ciphertexts unreadable after a key is revoked
  (see [`security-considerations.md`](security-considerations.md)).
- **No protection if you mismanage exported key/plaintext files** — see the
  key-at-rest point above.
- **BN-254 curve security margin**: the default ABE pairing curve is
  `BN_P254` (confirmed: `DEFAULT_BP_PARAM = "BN_P254"`,
  `src/include/openabe/openabe.h:161`). The project's own `README.md`
  describes this as "AES-128 equivalent." Independent cryptanalysis since
  ~2016 (Kim–Barbulescu and related work on the tower NFS attack against
  pairing-friendly curves) has argued the effective security of 254-bit
  BN curves is materially below 128 bits. This is an **external,
  cited concern**, not a finding from this codebase — see
  [`security-considerations.md`](security-considerations.md) for the
  citation and how to weigh it.

## Documentation map

| Document | Purpose |
|---|---|
| [`getting-started.md`](getting-started.md) | Build, install, first run, common setup errors |
| [`use-case-guide.md`](use-case-guide.md) | Task → recommended API, with complete examples |
| [`concepts-and-roles.md`](concepts-and-roles.md) | Actors, trust boundaries, data flow, lifecycles |
| [`parameters-and-algorithms.md`](parameters-and-algorithms.md) | Every tunable: default, recommended, forbidden |
| [`key-and-state-management.md`](key-and-state-management.md) | Key/IV/nonce/salt lifecycle, storage, disposal |
| [`errors-and-diagnostics.md`](errors-and-diagnostics.md) | Every error code: cause, response, what to log |
| [`testing-and-verification.md`](testing-and-verification.md) | How to test your integration safely |
| [`security-considerations.md`](security-considerations.md) | Threat model, responsibilities, residual risk |
| [`maintenance-and-migration.md`](maintenance-and-migration.md) | Versioning, deprecations, upgrade guidance |
| [`troubleshooting.md`](troubleshooting.md) | Symptom → cause → fix |

Root-level companion documents: [`DOCUMENTATION_EVIDENCE.md`](../../DOCUMENTATION_EVIDENCE.md),
[`VALIDATION_REPORT.md`](../../VALIDATION_REPORT.md),
[`API_USABILITY_GAPS.md`](../../API_USABILITY_GAPS.md).
