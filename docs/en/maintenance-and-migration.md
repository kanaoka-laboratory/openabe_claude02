# Maintenance and Migration

*[日本語](../ja/maintenance-and-migration.md)*

## Target version of this documentation

`VERSION` file: `1.0.0`. Commit at time of writing:
`b8f9d3c8a2620c1185ca972248f7af39c1eae68c` (branch `master`).
`OpenABE_LIBRARY_VERSION` (the byte embedded in every serialized key
header, `src/keys/zkeystore.cpp:304`) is defined in
`src/include/openabe/openabe.h` — re-check this constant's value if you
are diagnosing a cross-version key-import failure.

## Support period

**Unconfirmed.** No `SECURITY.md`, no support-policy statement, and no
dated release notes were found in this repository. The upstream project
is `github.com/zeutro/openabe`; consult that repository's issue tracker
and release history directly for current maintenance status before
depending on this library for a new production deployment — this
documentation set cannot make a support-period claim it cannot verify
from the checked-out source.

## Deprecated / deprecated-adjacent items found in this repository

A repository-wide search for `deprecat` in source comments/identifiers
(`src/**/*.h`, `src/**/*.cpp`) returned no hits describing a deprecated
*cryptographic* API. The only "deprecated" references found in `git log`
concern **build-system variables**, not the crypto API surface:
- `LOCAL_INSTALL_BIN` — noted as deprecated in favor of `INSTALL_PREFIX`
  (commit `a8f4b3a`, "LOCAL_INSTALL_BIN is deprecated - set INSTALL_PREFIX
  that is used currently"; see also commit `5dd7a5c`). If your build
  scripts still reference `LOCAL_INSTALL_BIN`, migrate to setting
  `INSTALL_PREFIX` in `Makefile`/environment instead.

No deprecated algorithm, mode, or parameter was found reachable through
`zcrypto_box.h`. This is worth re-confirming on every upgrade, not
assumed to remain true — re-run the same search
(`grep -rniE "deprecat" src/`) as part of your upgrade checklist.

## Data / key format compatibility across versions

Every exported key/parameter blob embeds a library-version byte that is
validated on import: `ASSERT(keyHeader.at(0) <= OpenABE_LIBRARY_VERSION,
OpenABE_ERROR_INVALID_LIBVERSION)` (`src/keys/zkeystore.cpp:304`). This
means:
- A blob exported by a **newer** library version than the one importing
  it will be rejected (fail-closed) with
  `OpenABE_ERROR_INVALID_LIBVERSION` ("Input structure does not match
  library version").
- A blob exported by an **older or equal** version is accepted by this
  check (the check is `<=`), but that does not by itself guarantee the
  serialized body format is unchanged — treat any major/minor version
  jump as a compatibility question to test explicitly (see
  `testing-and-verification.md`, "Version-compatibility tests"), not
  something this single version byte fully proves safe.

## Upgrade checklist

1. Diff `src/include/openabe/utils/zerror.h` between your current and
   target version — new error codes may need new handling in your
   application's error-response table (`errors-and-diagnostics.md`).
2. Diff `src/include/openabe/zcrypto_box.h` for signature changes to the
   classes your application calls directly.
3. Re-run the deprecated/insecure keyword search above against the new
   source tree.
4. Re-run your stored key/ciphertext compatibility corpus (see
   `testing-and-verification.md`) against the new build.
5. Re-read `parameters-and-algorithms.md`'s table against the new
   source — defaults (e.g. `DEFAULT_BP_PARAM`, `DEFAULT_AES_SEC_LEVEL`,
   `OpenABE_KDF_ITERATION_COUNT`) are compile-time constants that a new
   version could change without an API signature change, so a signature
   diff alone will not catch this.
6. Re-check `deps/relic`, `deps/openssl` vendored versions for known CVEs
   before rebuilding.

## Security updates / vulnerability information

**Unconfirmed from this repository.** No `SECURITY.md` or vulnerability
disclosure process was found. Track the upstream `zeutro/openabe`
repository's issues/releases, and separately track CVEs for the vendored
dependencies your build actually links against (OpenSSL version used —
confirm via `openssl version` against whatever `deps/openssl` or your
system OpenSSL provides; GMP; RELIC toolkit).
