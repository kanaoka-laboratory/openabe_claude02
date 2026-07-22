# Security Considerations

*[日本語](../ja/security-considerations.md)*

## Threat model

**In scope (the library defends against):**
- A passive attacker holding ciphertexts, MPK, and any number of user keys
  whose attributes do not (individually or in combination) satisfy the
  ciphertext's policy — confidentiality holds (collusion resistance,
  `README.md`).
- An active attacker who can modify ciphertext bytes in transit/at rest —
  detected via the AES-GCM authentication tag before any plaintext is
  released (`src/zsymcrypto.cpp`); CCA security is the default construction
  path (`OpenABE_createContextABESchemeCCA`, `src/zcrypto_box.cpp:61`).
- An attacker who tampers with a signed message — detected by
  `OpenPKSIGContext::verify()` returning `false`.

**Confirmed memory-safety defect (not merely a reliability bug):**
`OpenPKEContext::keygen()` was found, by actually building and running
this repository's own code in this pass's validation environment, to
crash with SIGSEGV due to what AddressSanitizer identifies as a read of
an invalid/garbage `shared_ptr` control-block pointer inside
`oabe::G_t::exp()` (`src/zml/zelement_ec.cpp:468`). Undefined behavior
of this shape (a corrupted reference-counted pointer) is, in general, a
security concern in its own right — this class of bug is a common root
cause of exploitable memory-corruption vulnerabilities, not only crashes
— even though this pass did not attempt to determine whether it is
exploitable beyond a crash. See `API_USABILITY_GAPS.md` finding 0 and
`VALIDATION_REPORT.md` for the full reproduction, backtraces, and what
was and was not root-caused. **Treat `OpenPKEContext` as unverified for
production use until this is resolved or you independently confirm it
does not reproduce on your target toolchain.**

**Out of scope (the library does not defend against, and this repository
found no code addressing):**
- Compromise of the Authority / MSK (see `key-and-state-management.md`,
  "Key-compromise response" — full system compromise, no cryptographic
  containment).
- Side-channel attacks (timing, cache, power) against the pairing
  arithmetic (RELIC-based) or OpenSSL primitives. **No side-channel audit
  or constant-time claim was found anywhere in this repository.** Treat
  this as **unconfirmed / assume vulnerable** unless you independently
  verify the specific RELIC build configuration and OpenSSL version you
  deploy.
- Memory-disclosure attacks (core dumps, swap, cold boot) against
  plaintext or key material held in ordinary `std::string`/`std::vector`
  buffers — only a subset of internal buffers are explicitly zeroized
  (see `key-and-state-management.md`, "Memory handling of secrets").
- Traffic analysis (ciphertext size, timing, and access patterns can leak
  information about the policy or which keys were used, even though
  content is protected).
- Denial of service — nothing in this library is rate-limited or
  resource-bounded against a hostile input source (e.g., attacker-supplied
  policy strings driving pathological parser behavior); apply your own
  input-size/complexity limits before passing untrusted strings to
  `encrypt()`/`keygen()`.
- Authentication of the *party* requesting a key, or of the *claim* that a
  user actually holds the attributes they're being issued a key for —
  entirely an application/identity-system responsibility.

## Division of responsibility

| Responsibility | Library | Application developer | Operator |
|---|---|---|---|
| Payload confidentiality/integrity under a correctly-applied policy | ✔ | — | — |
| Correct policy/attribute string applied to the right data | — | ✔ | — |
| Identity proofing before issuing a key for claimed attributes | — | ✔ | — |
| Key-at-rest protection (high-level API) | — | ✔ (library provides no default) | ✔ (storage ACLs, disk encryption) |
| Transport security for key distribution | — | ✔ | ✔ |
| Key rotation / revocation policy | — | ✔ | ✔ |
| Library/OpenSSL version patching | — | — | ✔ |
| Side-channel-safe deployment (isolated hardware, no co-tenant timing exposure) | — | — | ✔ |
| Audit logging of key issuance/use | — | ✔ | ✔ |

## Key-management constraints affecting security

See `key-and-state-management.md` for full detail. Summary: no built-in
key-at-rest protection at the high-level API, no rotation, no
cryptographic revocation, PBKDF2 iteration count for the low-level
password-protection path (10000) is low by current guidance. All of these
are **application-layer gaps to fill**, not bugs to wait for upstream to
fix, if you need them.

## Side-channel constraints

Not evaluated in this repository, and no claims found in source or the
bundled design PDF's plain-text-extractable content. If your deployment
faces a threat model that includes local co-tenants or physical access to
the host running key operations, commission an independent side-channel
review before relying on this library for that threat.

## Impact of key leakage

- **MSK leak:** total system compromise (see above).
- **Single user key leak:** confidentiality of any content whose policy
  that key's attributes satisfy is lost, for as long as that ciphertext
  exists (no forward secrecy) — this is inherent to ABE generally, not an
  OpenABE-specific weakness.
- **PKE/PKSIG private key leak:** standard public-key crypto impact —
  loss of confidentiality (PKE) or ability to forge signatures in that
  party's name (PKSIG) until the corresponding public key is revoked
  out-of-band and stops being trusted by verifiers/encryptors.

## Impact of misconfiguration

- Constructing `OpenABECryptoContext` with an unrecognized scheme string
  (including the documented-but-unsupported `"MA-ABE"` — see
  `API_USABILITY_GAPS.md`) fails closed with an exception at construction
  time — safe, if unexpected.
- Using an unaccepted curve-ID string with `OpenPKEContext`/
  `OpenPKSIGContext` fails closed (`OpenABE_ERROR_INVALID_PARAMS_ID`).
- Mismatched `base64encode` flag between the process that exported a key
  and the process that imports it will not silently succeed with
  corrupted data — `Base64Decode` on non-base64 bytes, or omitting decode
  on base64 text, will produce garbage that fails to parse as a valid key
  header (`OpenABE_ERROR_INVALID_KEY_HEADER`) rather than a subtle
  cryptographic weakness. Still worth testing explicitly (see
  `testing-and-verification.md`).

## Impact of using non-recommended/deprecated approaches

No deprecated cryptographic algorithm was found reachable through the
high-level API in this version (searched `src/` for
`deprecat`/`legacy`/`insecure`/`unsafe`/`weak` with no relevant hits
outside comments unrelated to algorithm choice). The one credible
external concern is the pairing curve's security margin — see next
section.

## External note: BN-254 pairing curve security margin (not a finding from this codebase)

OpenABE's ABE schemes default to and, at the high-level API, exclusively
use the `BN_P254` pairing-friendly curve (`DEFAULT_BP_PARAM`, confirmed in
source — see `parameters-and-algorithms.md`). The project's own
`README.md` (unchanged in this pass) describes this as providing
"AES-128"-equivalent security. Independent academic cryptanalysis
following Kim and Barbulescu's 2016 work on the (extended) tower Number
Field Sieve algorithm against pairing-friendly curves ("Extended
Tower Number Field Sieve: A New Complexity for the Medium Prime Case,"
CRYPTO 2016, and follow-on estimates by Barbulescu–Duquesne and Menezes–
Sarkar–Singh, ca. 2016–2017) argued that 254-bit BN curves provide
materially less than 128 bits of classical security — commonly cited
estimates fall in roughly the 100–110-bit range, though exact figures
vary by paper and assumptions. **This is external context, not a
statement about OpenABE's code, and this documentation pass did not
independently re-derive or verify those cryptanalytic estimates** — it is
presented so you can weigh it against your own threat model (e.g., data
with a multi-decade confidentiality requirement may warrant re-evaluating
whether BN-254 is an acceptable margin, independent of whether OpenABE
itself has any implementation defect). If this matters to your
deployment, treat it as a question for a cryptography specialist and/or
upstream maintainers, not something resolvable by documentation alone —
see `API_USABILITY_GAPS.md` finding `no-curve-choice-for-abe` for the
related API-design observation that the high-level API gives you no way
to choose a different curve even if you wanted to.

## Encryption alone does not guarantee

- **Availability** — a lost/corrupted MPK or all copies of a user's key
  means that data is permanently unrecoverable; back up MPK and (securely)
  MSK/user keys per your organization's backup policy.
- **Authorization beyond the policy you encoded** — ABE enforces exactly
  the boolean policy you wrote; if the policy is wrong (too permissive or
  too restrictive), the library faithfully enforces the wrong rule. Policy
  authoring correctness is an application/process concern.
- **Non-repudiation** — CP-ABE/KP-ABE encryption alone provides
  confidentiality, not proof of who encrypted something; combine with
  `OpenPKSIGContext` (UC4) if you need that property.
- **Audit trail** — the library keeps no log of key issuance, encryption,
  or decryption events; build this into your application if required for
  compliance.

## Relationship to backups and logging

See `key-and-state-management.md` ("Backup and archival") and
`errors-and-diagnostics.md` ("What to log") — both are entirely
application/operational responsibilities that this library does not
automate or enforce.
