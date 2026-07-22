# Testing and Verification

*[日本語](../ja/testing-and-verification.md)*

None of this requires production credentials or a network — every test
described below runs against locally-generated keys/parameters.

## What the repository's own test suites already prove

| Suite | Proves | Location |
|---|---|---|
| `src/test_libopenabe.cpp`, `src/test_abe.cpp` | Core CP-ABE/KP-ABE correctness, CCA-security wrapper behavior, error-code paths (including "invalid params ID" negative tests, e.g. `test_libopenabe.cpp:963`) | `make test` (from repo root, requires a successful build) |
| `src/test_ske.cpp` | PBKDF2 against RFC 6070 known-answer vectors; password-hashing correctness/negative cases (empty hash, invalid hex, wrong password) | Same |
| `src/test_pke.cpp`, `src/test_zsym.cpp` | PKE and AES-GCM round trips | Same |
| `src/test_keystore.cpp` | Keystore manager expiration/pruning behavior | Same |
| `examples/test_cp.cpp`, `test_kp.cpp`, `test_pk.cpp`, `test_km.cpp` | End-to-end high-level API round trips, including a deliberate non-satisfying-attribute negative case in `test_km.cpp` | `make -C examples && make -C examples test` |

## Recommended test types for *your* integration code (not the library itself)

### Normal-path (positive) tests
Encrypt with a known policy/attribute set, decrypt with a key that
satisfies it, assert the recovered plaintext equals the original. Do this
for both CP-ABE and KP-ABE if your application uses both. See
`examples/test_cp.cpp`/`test_kp.cpp` as templates.

### Negative tests (required, not optional)
- Decrypt with a key whose attributes do **not** satisfy the policy →
  assert `decrypt()` returns `false` and that your code path treats this
  as "reject," not "empty message." (`examples/test_km.cpp` demonstrates
  the equivalent case via a caught exception at the lower layer it
  exercises; your own integration test should assert on the `bool`
  return of the high-level `decrypt()`.)
- Tamper with a byte in the middle of a valid ciphertext (flip a bit in
  the base64-decoded blob) → assert `decrypt()` returns `false`. This
  specifically exercises the AES-GCM tag check
  (`src/zsymcrypto.cpp:334-343`).
- Import a key blob produced for a different scheme/curve into the wrong
  context type → assert a `ZCryptoBoxException` is thrown, not a crash or
  silent misbehavior.
- Pass a syntactically invalid policy/attribute string (e.g., unbalanced
  parentheses, missing leading `|` on an attribute list) → assert a
  `ZCryptoBoxException` is thrown with `OpenABE_ERROR_INVALID_POLICY`/
  `OpenABE_ERROR_INVALID_ATTRIBUTE_LIST` semantics (message text per
  `errors-and-diagnostics.md`).
- Call `encrypt()`/`keygen()` before `generateParams()`/`importPublicParams()`
  → assert a `ZCryptoBoxException` is thrown (`OpenABE_ERROR_NO_PUBLIC_PARAMS`/
  `NO_SECRET_PARAMS`).
- `OpenPKSIGContext::verify()` on a message that has been altered after
  signing → assert `false`.

### Round-trip-through-storage tests
Export MPK/MSK/user key to bytes (or a file, per
`examples/test_persist.cpp`), destroy the in-memory context, construct a
fresh context in the same or a new process, import the bytes back, and
confirm encrypt/decrypt still works. This is the test that would have
caught a base64-flag mismatch between export and import (see
`key-and-state-management.md`, "Key loading").

### Version-compatibility tests
If you ship more than one build of your application against different
OpenABE versions, keep a small corpus of key/ciphertext blobs generated
by each version and confirm they still import/decrypt correctly after any
library upgrade — `constructKeyFromBytes` checks a library-version byte
in the key header (`src/keys/zkeystore.cpp:304`) and will reject a blob
whose version byte is *greater* than the running library's version, which
is the correct fail-closed behavior for forward compatibility, but you
should still verify backward compatibility empirically per release.

### Boundary/known-answer tests
Reuse the PBKDF2 RFC 6070 vectors already present in
`src/test_ske.cpp` if you build any code around
`OpenABEPBKDF`/`encryptUnderPassword` directly; do not re-derive your own
"known answers" for AES-GCM — trust OpenSSL's own test suite for the
primitive and focus your tests on the *policy/attribute logic* layered on
top, which is where application-specific bugs actually occur.

### Resource-lifecycle tests
Confirm `ShutdownOpenABE()` runs on every exit path of a function under
test, including thrown-exception paths (a `try { ... } catch (...) { ...;
ShutdownOpenABE(); throw; }` pattern, or an RAII wrapper — see
`API_USABILITY_GAPS.md` finding `shutdown-not-raii` for why this needs an
explicit test rather than being structurally guaranteed by the API).

## Environments safe to test in

Everything above runs entirely in-process with no network calls and no
external services — safe in CI, in a local dev container, or in this
sandbox once the build dependencies in `getting-started.md` are
available. Do not test against production key material; generate fresh
throwaway MPK/MSK/user keys for every test run (as every example in this
repository does via `generateParams()`).

## What was and was not executed in this environment

`libgmp-dev`, `flex`, and `bison` are not installed system-wide in this
sandbox, and this task's constraints prohibit using `sudo` to install
them. A real build and test run were nonetheless obtained using a local,
non-`sudo`, user-scoped tooling cache specific to this session — see
`VALIDATION_REPORT.md` for exactly how, and treat that mechanism as
environment-specific, not something to depend on elsewhere.

With that build in hand: `examples/test_cp`, `test_kp`, `test_pksig`,
`test_km`, and `test_persist` were all built and run successfully in this
pass, along with the pre-existing `src/test_zsym`, `test_ske` (11/11),
`test_zml` (36/36), `test_zml1` (3/3), `test_abe` (106/106), and
`test_keystore` (2/2) GoogleTest suites, and the CLI's own
`cli/runTest.sh` end-to-end script (CP-ABE and KP-ABE sections, all 8
assertions, including both expected-fail and expected-pass decrypts).
`examples/test_pk`, the pre-existing `src/test_pke` and `test_zml2`
suites, `src/test_libopenabe` (crashes at test 27 of 46, after the
preceding 26 pass), and `cli/runTest.sh`'s PK section all crash/fail for
the same confirmed, pre-existing defect in `OpenPKEContext`/
`OpenABEContextOPDH` — not a mistake in this documentation (see
`API_USABILITY_GAPS.md` finding 0). Clang Static Analyzer was run against
every file under `examples/`; AddressSanitizer/UBSan were used to
confirm the PKE crash is a genuine memory-safety violation, not build
noise (see `VALIDATION_REPORT.md`). `cppcheck`/`clang-tidy` and a
dependency CVE scan were **not** run — see `VALIDATION_REPORT.md`'s
"Residual risk" section for the complete list of what remains to be
verified before treating this library as fully validated on any given
target toolchain.
