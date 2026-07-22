# Parameter and Algorithm Guide

*[日本語](../ja/parameters-and-algorithms.md)*

Legend: **Fixed** = not exposed as a choice anywhere in the high-level API
(hardcoded); **Choosable** = you pass a value; **Choosable (low-level
only)** = only reachable through classes below `zcrypto_box`, not through
`OpenABECryptoContext`/`OpenPKEContext`/`OpenPKSIGContext`.

"Selectable" is not the same as "recommended to select." Where a
parameter is choosable, the table states whether you should actually
change it.

| Item | Default | Recommended | Non-default values accepted | Forbidden / dangerous | Should you change it? | Evidence |
|---|---|---|---|---|---|---|
| ABE payload cipher | AES-256-GCM | Same (only option) | none | — | **Fixed.** No config point exists. | `src/zsymcrypto.cpp:124`, `EVP_aes_256_gcm()` selected whenever `securitylevel == DEFAULT_AES_SEC_LEVEL`; no other branch sets `this->cipher`. |
| Symmetric key length | 256-bit (32 bytes) | Same | none (constructor throws `OpenABE_ERROR_INVALID_LENGTH` otherwise) | — | **Fixed**, and enforced at construction. | `src/zsymcrypto.cpp:352-354` (`OpenABESymKeyHandleImpl` ctor), `DEFAULT_SYM_KEY_BYTES = 32` (`zconstants.h:49`). |
| GCM IV | 16 bytes (`AES_BLOCK_SIZE`), fresh random per `encrypt()` call via `RAND_bytes` | Same | none — no caller-supplied-IV code path found in `zsymcrypto.h`/`.cpp` | **Never** reuse an IV — but the API gives you no way to, which is the correct design. | **Fixed**, and safe by construction (no reuse possible through this API). | `src/zsymcrypto.cpp:152-155` (`chooseRandomIV`), called unconditionally inside `encrypt()` at line 223. |
| GCM tag | 16 bytes, verified before plaintext is returned | Same | none | — | **Fixed.** | `src/zsymcrypto.cpp:290,334-343` (`decrypt` returns `false` unless `EVP_DecryptFinal_ex` reports tag match). |
| ABE pairing curve | `BN_P254` (`DEFAULT_BP_PARAM`) | Same, **unless** independent guidance on BN-254's post-2016 security margin changes your risk tolerance — see `security-considerations.md` | None via `OpenABECryptoContext` — `generateParams()` takes no curve argument at all (`zcrypto_box.cpp:81-84`) | — | **Not choosable at the high-level API** — this is a library-level design constraint, not a per-application decision. If you need a different pairing curve you must use the lower-level `OpenABEContextSchemeCCA::generateParams(paramsID, ...)` API directly, outside the scope of the examples in this repo. | `src/include/openabe/openabe.h:161`; every call site in `src/*.cpp` passes `DEFAULT_BP_PARAM` explicitly (see `grep DEFAULT_BP_PARAM`). |
| PKE/PKSIG curve (`ec_id`) | `"NIST_P256"` | `"NIST_P256"` for interoperability; `"NIST_P384"`/`"NIST_P521"` for a larger security margin if performance allows | `"NIST_P384"`, `"NIST_P521"`, `"BN_P256"`, `"BN_P382"` (only strings `OpenABE_convertStringToCurveID` recognizes) | Any other string throws `OpenABE_ERROR_INVALID_PARAMS_ID` at `generateParams()` — this includes weaker curves like `BN_P158`, which the enum defines (`zconstants.h:80`) but the string-lookup table does not accept, so they are **not reachable** through this constructor path. | Choosable; default is reasonable. Raise to P384/P521 only if your threat model specifically calls for >128-bit classical security and you have measured the performance cost. | `src/include/openabe/zcrypto_box.h:142,174` (default arg), `src/openabe.cpp:465-483` (`OpenABE_convertStringToCurveID`). |
| `base64encode` (all three context classes) | `true` | `true` for text-safe transport (logs, JSON, config); `false` only if your storage/transport is already binary-safe and you want to save the encoding overhead | `true`/`false` | — | Choosable, low security impact (encoding, not secrecy) either way. | `src/include/openabe/zcrypto_box.h:85,142,174`. |
| Password-protected key export | **Not available** at the high-level API | N/A | — | Do not assume `exportUserKey`/`exportSecretParams`/`exportPublicKey`/`exportPrivateKey` encrypt anything — they do not. | Not your choice to make — this is a gap in the high-level API. See `API_USABILITY_GAPS.md`. | grep for `password` in `src/zcrypto_box.cpp` returns no matches; contrast with `src/abe/zcontextcca.cpp` and `src/pke/zcontextpke.cpp`, which do accept an optional password and route it through `encryptUnderPassword`/`decryptUnderPassword`. |
| Low-level password-based key encryption (`encryptUnderPassword`/`decryptUnderPassword`) | PBKDF2-HMAC-SHA256, 10000 iterations, random 32-byte salt per call, AES-256-GCM | Consider this a **legacy-strength** KDF iteration count by current guidance (e.g., OWASP's 2023 recommendation is far higher for PBKDF2-SHA256); if you use this path for high-value keys, consider adding your own additional KDF stretching before calling it. | `iterationCount` is a function parameter of `OpenABEPBKDF` with a default — only reachable if you call the low-level `zkdf.h` API directly; the higher-level `encryptUnderPassword` always uses the default. | — | Choosable only if you drop to the `zkdf.h` API directly. Otherwise fixed at 10000. | `src/include/openabe/utils/zconstants.h:52` (`OpenABE_KDF_ITERATION_COUNT 10000`), `src/utils/zcryptoutils.cpp:223-224` (`encryptUnderPassword` calls `OpenABEPBKDF` with no iteration override). |
| RNG for keys/IVs/salts | OpenSSL `RAND_bytes` (`OpenABERNG`, the default used throughout `zsymcrypto.cpp`, `zcryptoutils.cpp`) | Same | An alternative CTR_DRBG implementation (`OpenABECTR_DRBG`, NIST SP 800-90A) exists in `zprng.h`/`.cpp` but is **not** what the symmetric-encryption or key-generation paths use by default | Do not implement your own RNG and feed it into the library; there is no supported extension point for that, and none of the examples need you to. | Not something application code should touch. | `src/tools/zprng.cpp:69-77` (`OpenABERNG::getRandomBytes` calls `RAND_bytes`); `src/zsymcrypto.cpp:154` (`chooseRandomIV` also calls `RAND_bytes` directly, not through `OpenABERNG`). |
| Attribute-list separator | `|` (`ATTR_SEP`) | Same | Fixed grammar token | Do not use `|` inside an attribute *name* itself — it is the delimiter. | Fixed by the parser grammar. | `src/include/openabe/utils/zattributelist.h:38` (`#define ATTR_SEP '|'`), grammar `src/zparser.yy`. |
| String-valued ("type: value") attribute separator | `:` (colon, part of the `LEAF` token text, not a separate grammar operator) | Use `:` for any non-numeric attribute, e.g. `role:doctor` | — | **Do not use `=` for a string value** (e.g. `role=doctor`) — the grammar only accepts `name=NUMBER` (or a date-range form) after `=`; a string after `=` is a parser syntax error ("expecting an integer"), reproduced directly in this pass. | Not your choice — `:` is the only working separator for string-valued attributes at this grammar version. | `src/zscanner.ll:74` (`LEAF` regex includes `:` in the continuation character class); `src/zparser.yy:184` (`attrlist: LEAF '=' number` — no string-RHS production exists); reproduced failure captured in `VALIDATION_REPORT.md`. |
| Numeric attribute/policy comparison (`=`, `<`, `>`, `<=`, `>=`, `in`) | `name=NUMBER` (also date-range forms) | Use only for genuinely numeric or date attributes (e.g. `Floor=3`, per `cli/README.md`) | — | Do not attempt `name=word` — see row above. | Application-level choice of which attributes are numeric vs. string-valued. | `src/zparser.yy:121-190` (`number`, `policy`, `attrlist` productions). |
| Policy boolean operators | `and`, `or`, parentheses, numeric comparisons (`==`,`<=`,`>=`, `in`) | Use the smallest policy that expresses your access rule; deeply nested policies are harder to audit, not more secure | — | — | Application-level choice; keep policies reviewable. | `src/zparser.yy` tokens `EQ`, `LEQ`, `GEQ`, `IN`, `OF`. |

## Curve/algorithm identifiers reference

Enum values exist in `src/include/openabe/utils/zconstants.h` for
`NIST_P256`, `NIST_P384`, `NIST_P521`, `BN_P158`, `BN_P254`, `BN_P256`,
`BN_P382`, `BN_P638` — but **only** `NIST_P256`, `NIST_P384`, `NIST_P521`,
`BN_P256`, `BN_P382` are reachable by name through
`OpenABE_convertStringToCurveID` (`src/openabe.cpp:465-483`), which is
what `OpenPKEContext`/`OpenPKSIGContext`'s `ec_id` string argument
ultimately resolves through. `BN_P158` (a smaller, weaker curve) and
`BN_P638`/`BN_P254` outside the ABE-specific `DEFAULT_BP_PARAM` path are
**not selectable via a curve-name string** at any documented entry point —
this appears to be accidental dead code / internal-only usage rather than
a deliberately offered weak option, but it is called out here in case a
future version changes this table without changing this documentation
(re-verify against `OpenABE_convertStringToCurveID` if you upgrade).

## "Selectable but you should not select it"

There is exactly one such case identified in this codebase: nothing.
Every parameter that is selectable through the high-level `zcrypto_box`
API in this version either has no unsafe values reachable through the
string-conversion validation (curve IDs) or has no security-relevant
range at all (`base64encode`). This is a deliberate design property worth
preserving — see `API_USABILITY_GAPS.md` if you are considering adding a
new configuration knob to the high-level API, and make sure any new knob
maintains this property (i.e., every value the type system/string-parser
accepts should also be a value it is safe to use).
