# Errors and Diagnostics

*[日本語](../ja/errors-and-diagnostics.md)*

## Two different failure signaling styles — know which one you're getting

OpenABE mixes two error-reporting conventions, and mixing up which one a
given call uses is the single most common source of "silent failure" bugs:

1. **Exceptions (`oabe::ZCryptoBoxException`, a subclass of
   `oabe::MessageException`/`std::exception`)** — thrown for
   *setup/programmer* errors: bad scheme id, malformed policy/attribute
   syntax, missing MPK/MSK, invalid key ID. `what()` returns the string
   from `OpenABE_errorToString()` (see table below).
   Thrown from: `OpenABECryptoContext` constructor, `keygen()`,
   `encrypt()`, `exportUserKey()`/`exportPublicParams()`/`exportSecretParams()`,
   `importUserKey()`/`importPublicParams()`/`importSecretParams()`,
   `OpenPKEContext`/`OpenPKSIGContext` export/import methods
   (verified across `src/zcrypto_box.cpp`).
2. **Boolean return value** — for *data-dependent, expected-to-sometimes-fail*
   operations: `decrypt()` (both overloads) and `OpenPKSIGContext::verify()`.
   These deliberately do **not** throw on a routine "this key can't open
   this ciphertext" or "this signature doesn't match" outcome — that is
   normal operation, not a bug, and the API models it as a value you must
   check, not an exception you must catch.
   `bool result = ctx.decrypt(...)` — **check `result` before using the
   output parameter.** `src/zcrypto_box.cpp`'s `decrypt()` internally
   catches `OpenABE_ERROR` and converts it to `return false;`
   (lines ~283-291), so a caught, expected decryption failure never
   surfaces as an exception at this layer.
3. Plain `std::runtime_error` — from `InitializeOpenABE()` /
   `ShutdownOpenABE()` if the underlying RELIC/OpenSSL init/shutdown
   fails (`src/openabe.cpp:132-151`), and from `AssertLibInit()`
   (line 120-124) if any code path that calls it runs before
   `InitializeOpenABE()`.

**Never write `catch (...) { /* ignore */ }`** around these calls — every
example in this repository either checks the boolean return explicitly or
catches `oabe::ZCryptoBoxException` and reports+aborts the operation.

## Error code reference (`OpenABE_ERROR`, `src/include/openabe/utils/zerror.h`)

Selected codes relevant to application-level integration (message text is
copied verbatim from `OpenABE_errorToString`, `src/utils/zerror.cpp`):

| Code | Message | Typical cause | Your response |
|---|---|---|---|
| `OpenABE_ERROR_LIBRARY_NOT_INITIALIZED` | "Library not initialized or shut down due to critical error" | Called an API before `InitializeOpenABE()`, or after `ShutdownOpenABE()` | Fix call order. Not retryable without re-initializing. |
| `OpenABE_ERROR_INVALID_SCHEME_ID` | "Invalid scheme identifier" | Typo'd scheme string (e.g. `"MA-ABE"` — see `API_USABILITY_GAPS.md`), or any string other than `"CP-ABE"`/`"KP-ABE"` | Fix the string at the call site. Not retryable. |
| `OpenABE_ERROR_INVALID_CURVE_ID` / `OpenABE_ERROR_INVALID_PARAMS_ID` | "Invalid curve identifier" / "Invalid group parameters ID" | Unrecognized `ec_id` string passed to `OpenPKEContext`/`OpenPKSIGContext` | Use one of the accepted strings — see `parameters-and-algorithms.md`. Not retryable with the same input. |
| `OpenABE_ERROR_NO_PUBLIC_PARAMS` | "Public parameters (MPK) are not available" | Called `encrypt()`/`keygen()`/`decrypt()` before `generateParams()`/`importPublicParams()` | Import/generate params first. Not retryable without fixing state. |
| `OpenABE_ERROR_NO_SECRET_PARAMS` | "Secret parameters are not available" | Called `keygen()` without MSK present (e.g., an Encryptor-only process trying to issue keys) | This process should not be issuing keys; route to the Authority. Not retryable. |
| `OpenABE_ERROR_INVALID_POLICY` | "Invalid policy" | Malformed policy string (syntax error caught by the `zparser.yy` grammar) | Fix the policy string; validate policy syntax before accepting it from any semi-trusted input source. Not retryable with the same string. |
| `OpenABE_ERROR_INVALID_ATTRIBUTE_LIST` / `OpenABE_ERROR_INVALID_ATTRIBUTE_STRUCTURE` | (see enum) | Malformed attribute-list string (missing leading `|`, bad separator use) | Fix the attribute-list string; see `parameters-and-algorithms.md` for the exact grammar token (`ATTR_SEP = '|'`). |
| `OpenABE_ERROR_INVALID_KEY` | "Invalid key or parameters" | Key ID not found, or key/param mismatch (e.g., wrong scheme) | Verify the key ID was actually generated/imported into this context. Not retryable without fixing state. |
| `OpenABE_ERROR_INVALID_KEY_HEADER` | "Error occurred while parsing the key header. Perhaps, key type mismatch?" | Tried to import a key blob produced by a different scheme/curve/library version, or corrupted blob | Verify you are importing the right blob into the right context type. Treat as a data-integrity problem if the blob came over a network. |
| `OpenABE_ERROR_DECRYPTION_FAILED` | "Error occurred during decryption" | Internal to the low-level path; at the high-level API this generally surfaces as `decrypt()` returning `false`, not this exception, for the common "policy not satisfied / tampered ciphertext" case | If you see this as a thrown exception rather than a `false` return, treat it the same as a failed decrypt: discard any partial output, do not use it. |
| `OpenABE_ERROR_VERIFICATION_FAILED` | "Could not perform verification due to invalid inputs or verification failed" | Internal to the low-level signature path; at the high-level API this generally surfaces as `verify()` returning `false` | Same as above — reject the message. |
| `OpenABE_ERROR_INVALID_TAG_LENGTH` | "Specified an invalid authentication tag length" | Corrupted/truncated ciphertext blob (GCM tag not 16 bytes) | Treat the ciphertext as invalid/tampered. Do not retry with the same bytes. |
| `OpenABE_ERROR_OUT_OF_MEMORY` | "Out of memory" | Allocation failure (`MALLOC_CHECK_OUT_OF_MEMORY`, e.g. `src/zsymcrypto.cpp:209`) | Not a cryptographic failure; handle as a resource-exhaustion condition (fail the operation, do not retry in a tight loop). |

For the full list of ~60 codes, read `src/include/openabe/utils/zerror.h`
and `src/utils/zerror.cpp` directly — the table above covers the ones an
application developer using the high-level API is realistically going to
hit; most of the remainder are internal to the pairing-math and
serialization layers and should not occur unless something is corrupted
or there is a library bug.

## Retry guidance

- **Never retry** a `ZCryptoBoxException` with the same inputs — these are
  deterministic setup/syntax errors that will fail again identically.
- **Never retry** a `decrypt()`/`verify()` returning `false` with the same
  inputs expecting a different answer — it will not change (the one
  narrow exception is if the underlying ciphertext/signature bytes were
  corrupted in transit and a legitimate retransmission might fix it — that
  is a transport-layer retry, not a crypto-layer one).
- `OpenABE_ERROR_OUT_OF_MEMORY` and similar resource errors may be
  reasonable to retry after backing off, at application discretion.

## What to log vs. what to show end users vs. debug-only

| Information | Log (operational) | Show end user | Debug-only |
|---|---|---|---|
| `OpenABE_ERROR` code / `ZCryptoBoxException::what()` string | Yes | No (generic "operation failed" message instead) | Full text |
| Key IDs, scheme names, curve names | Yes | No | Yes |
| Policy/attribute strings | Only if they contain no information you consider sensitive (they often encode role/attribute names) | No | Case-by-case |
| MSK, exported private key bytes, PKE/PKSIG private keys | **Never** | **Never** | **Never** |
| Plaintext | **Never** | Only the application's own legitimate display of decrypted content, not as part of error diagnostics | **Never** |
| `enableVerbose()` output (`OpenABECryptoContext`) | No — review what it prints before ever enabling in a production logging path (`examples/test_km.cpp:70`) | No | Only in an isolated dev/debug session |

## Fail-closed requirement

Every code example in this repository's `docs/` and `examples/` treats an
unchecked/ignored failure signal (`false` return, uncaught exception) as a
bug to fix, not a corner case to skip. If you are reviewing code that
calls into OpenABE and it does not check `decrypt()`'s/`verify()`'s return
value, or catches `ZCryptoBoxException` and continues as if the operation
succeeded, that code has a fail-open defect regardless of what this
documentation says elsewhere.
