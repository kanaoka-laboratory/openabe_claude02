# Troubleshooting

*[日本語](../ja/troubleshooting.md)*

Symptom-first index. For error-code detail, see
[`errors-and-diagnostics.md`](errors-and-diagnostics.md); for build
problems, see [`getting-started.md`](getting-started.md).

## Build / setup

| Symptom | Cause | Fix |
|---|---|---|
| `make: *** ZROOT is undefined. Need to source env file: . ./env.` | Ran `make` without sourcing `env` first, or ran `./env` (executed, not sourced) | `. ./env` (leading dot) in the same shell, then `make` |
| `fatal error: gmp.h: No such file or directory` during `make deps` (building RELIC) | Missing `libgmp-dev` (or platform equivalent) | Install GMP dev headers; see `getting-started.md` §2–3. **Confirmed in this environment**: this exact failure was reproduced — see `VALIDATION_REPORT.md`. |
| `zparser.yy`/`zscanner.ll` build step fails / "bison: command not found" / "flex: command not found" | Missing `flex`/`bison` | Install both; there is no pre-generated parser checked into the repo |
| Link errors mentioning `relic`/`crypto`/`ssl` symbols | Built `examples`/`cli` before `make deps && make src` completed, or mixed a partial build with a fresh one | `make clean` at repo root, rebuild in order |

## Runtime — construction / initialization

| Symptom | Cause | Fix |
|---|---|---|
| `std::runtime_error("InitializeOpenABE: Could not initialize the OpenABE")` | RELIC or OpenSSL init failed inside `OpenABE_initialize` | Check that the build's vendored/linked OpenSSL is intact; this is not something application code can work around, only rebuild/redeploy |
| `runtime_error` from `AssertLibInit` ("Library not initialized...") | Some API call ran before `InitializeOpenABE()` in this process | Call `InitializeOpenABE()` as the very first line of `main()` (or equivalent process entry point) |
| `ZCryptoBoxException("Invalid input: unrecognized scheme ID")` constructing `OpenABECryptoContext` | Passed a string other than exactly `"CP-ABE"` or `"KP-ABE"` — notably, `"MA-ABE"` is **not** accepted despite being mentioned in the class's own header comment | Use `"CP-ABE"` or `"KP-ABE"`; see `API_USABILITY_GAPS.md` finding `MA-ABE-string-unsupported` |
| `ZCryptoBoxException` constructing `OpenPKEContext`/`OpenPKSIGContext` with a custom `ec_id` | Passed a curve-ID string not recognized by `OpenABE_convertStringToCurveID` (only `NIST_P256`, `NIST_P384`, `NIST_P521`, `BN_P256`, `BN_P382` are accepted) | Use one of the accepted strings; see `parameters-and-algorithms.md` |

## Runtime — encryption / key issuance

| Symptom | Cause | Fix |
|---|---|---|
| Exception mentioning "Public parameters (MPK) are not available" | Called `encrypt()`/`keygen()` before `generateParams()` (Authority) or `importPublicParams()` (everyone else) | Fix call order — see `concepts-and-roles.md` §"API call-order requirements" |
| Exception mentioning "Secret parameters are not available" | Called `keygen()` in a process that only imported MPK, not MSK | Only the Authority process (which called `generateParams()` or `importSecretParams()`) should call `keygen()` |
| Exception mentioning "Invalid policy" / "Invalid function input" | Policy or attribute-list string has a syntax error (unbalanced parens, wrong separator) | Attribute lists need a leading `|` and `|`-separated attribute names (`ATTR_SEP`); policies use `and`/`or`/parentheses; see `parameters-and-algorithms.md` |
| `Driver::error ...: syntax error, unexpected '\|', expecting an integer` (or similar, mentioning "expecting an integer") thrown from `keygen()`/`encrypt()` as `ZCryptoBoxException("Invalid functional input for ABE key")` | Used `=` with a non-numeric value, e.g. `"role=doctor"` — the grammar only accepts `name=NUMBER` after `=`. **Reproduced directly in this pass** (see `VALIDATION_REPORT.md`). | Use `:` instead for string-valued attributes: `"role:doctor"`. Reserve `=` strictly for numeric/date attributes (e.g. `Floor=3`). See `parameters-and-algorithms.md`. |

## Runtime — decryption

| Symptom | Cause | Fix |
|---|---|---|
| `decrypt()` returns `false`, no exception | Either the key's attributes don't satisfy the policy (expected, not a bug), or the ciphertext was corrupted/tampered (GCM tag check failed), or the wrong key ID was used | This is fail-closed by design — do not "unwrap" further; verify you used the intended key and that the ciphertext bytes were not altered/truncated in transit/storage |
| `decrypt()` succeeds (`true`) but recovered text is garbage | Almost certainly a `base64encode` flag mismatch between the exporting and importing context, or importing the wrong key blob into the wrong key ID slot | Verify both sides constructed their context with the same `base64encode` value, and are using matching key/param blobs; add a round-trip test per `testing-and-verification.md` |
| Two-argument `decrypt(ciphertext, plaintext)` throws `ZCryptoBoxException("Key Manager not enabled!")` | Called the keystore-manager-search overload without first calling `enableKeyManager(userId)` | Call `enableKeyManager()` before using the single-argument `decrypt()` overload, or use the two-argument `decrypt(keyID, ciphertext, plaintext)` overload if you already know the key ID |

## Runtime — signatures

| Symptom | Cause | Fix |
|---|---|---|
| `verify()` returns `false` | Message was altered after signing, wrong public key imported, or signature bytes corrupted | Treat identically regardless of cause: reject the message. Do not attempt to "partially trust" it |

## General diagnostic approach

1. Identify which of the two error-signaling styles applies to the call
   that's misbehaving (exception vs. boolean return —
   `errors-and-diagnostics.md`).
2. If an exception: print `ex.what()` in a dev/debug build (never in
   production end-user output) and match it against the message table in
   `errors-and-diagnostics.md`.
3. If a boolean `false`: confirm call order, key/param provenance
   (exported by whom, with what `base64encode` setting), and that the
   ciphertext bytes are exactly what was produced by `encrypt()` (no
   accidental whitespace/newline trimming, truncation, or double
   encoding along the way — a very common transport-layer bug that looks
   like a "decryption failure").
4. If neither: check `getting-started.md` for a build/link/install
   problem before assuming it's a logic bug in your code.
