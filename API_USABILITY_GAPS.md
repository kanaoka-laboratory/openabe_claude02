# API Usability Gaps

*[日本語](API_USABILITY_GAPS.ja.md)*

Findings from reviewing `src/include/openabe/zcrypto_box.h` and its
implementation (`src/zcrypto_box.cpp`), plus the classes it wraps, while
writing the developer documentation in `docs/`. These are gaps that
documentation and example code can only partially mitigate — flagged here
separately, per the review scope, rather than papered over in prose.
Ordered by priority.

---

## 0. `OpenPKEContext::keygen()` segfaults on the validated toolchain (reproduced, not root-caused to a single line)

**Priority: Critical**

**Problem:** Calling `OpenPKEContext::keygen(id)` (the recommended,
documented way to generate a PKE keypair, default curve `NIST_P256`)
crashes the process with SIGSEGV instead of returning or throwing. This
was found by actually building and running the *pre-existing*
`examples/test_pk.cpp` (not new code from this pass) after this
documentation/example pass got a full build working in its validation
environment — see `VALIDATION_REPORT.md` for exactly how that build was
achieved (it required environment workarounds not needed for the rest of
the repository).

**API:** `OpenPKEContext::keygen(const std::string key_id)`,
`src/include/openabe/zcrypto_box.h:151`.

**Source / reproduction:**
```
$ cd examples && ./test_pk
Testing PKE context
Segmentation fault (core dumped)
```
`gdb` backtrace:
```
#0  __gnu_cxx::__atomic_add_dispatch (...) at .../ext/atomicity.h:109
#1  std::_Sp_counted_base<...>::_M_add_ref_copy (this=<garbage pointer>) at .../shared_ptr_base.h:152
...
#5  oabe::G_t::exp (this=..., z=...) at zml/zelement_ec.cpp:468
#6  oabe::OpenABEContextOPDH::generateDecryptionKey (...) at pke/zcontextpke.cpp:167
#7  oabe::OpenPKEContext::keygen (...) at src/zcrypto_box.cpp:373
#8  main at test_pk.cpp:52
```
Rebuilding the same example with `-fsanitize=address,undefined -O0`
reproduces the identical crash location (`ASan: SEGV ... in
__gnu_cxx::__atomic_add_single`, same call stack through `G_t::exp` →
`generateDecryptionKey` → `OpenPKEContext::keygen`), confirming this is a
real memory-corruption bug and not, e.g., stack-overflow-only-under-one-
build-flag noise.

**What was and was not established:** `g.exp(a)` at
`pke/zcontextpke.cpp:167` is called on a `G_t g` obtained from
`OpenABEEllipticCurve::getGenerator()` (`src/zml/zelliptic.cpp:220`),
which by inspection constructs and returns its `G_t` with a correctly
populated `shared_ptr<ECGroup>`. `G_t` declares a copy constructor but no
move constructor (`src/include/openabe/zml/zelement_ec.h:143-146`), so
the by-value return relies on the compiler either eliding the copy (NRVO)
or falling back to the copy constructor — neither of which, by inspection
of `G_t(const G_t&)` (`src/zml/zelement_ec.cpp:432-440`), looks
incorrect. **This pass did not fully root-cause *why* `g`'s `ecgroup`
ends up corrupt by the time `.exp()` runs** — plausible contributing
factors not confirmed either way: (a) an ODR/ABI interaction between the
two separately-built RELIC configurations linked into one binary (plain
`librelic`, `ARITH=easy`, for the BN pairing curve, vs. `librelic_ec`,
`ARITH=gmp`, `LABEL=ec`, for this NIST-curve path — see `deps/relic/Makefile`),
(b) undefined behavior elsewhere in the EC/GMP-backed RELIC code path
that happens to corrupt adjacent heap/stack memory and only manifests as
a crash here, or (c) a genuine pre-existing defect exposed by a newer
compiler's stricter optimization/ABI assumptions than this library's
documented supported toolchains (`README.md`'s Debian 7-9/Ubuntu 12.04+
etc. imply considerably older GCC/libstdc++ than the GCC 13.3.0 used to
validate this pass). Note that the BN-pairing path (CP-ABE/KP-ABE,
`examples/test_cp.cpp`/`test_kp.cpp`) does **not** exhibit this crash —
it is specific to the EC/NIST-curve code path (`OpenPKEContext`, and by
extension likely `OpenPKSIGContext`'s underlying curve code, though
`test_pksig.cpp` did **not** crash in this pass — see
`VALIDATION_REPORT.md` for exactly what ran clean vs. crashed).

**Security impact:** High/Critical for anyone relying on
`OpenPKEContext` — a crash is at least fail-closed (no plaintext/key
material is silently mishandled), but an uninitialized/corrupted
`shared_ptr` refcount is undefined behavior, and undefined behavior in a
cryptographic library is a security concern in its own right (memory
corruption bugs are frequently exploitable, not merely a reliability
issue), independent of whether this specific manifestation is "just" a
crash on this build.

**Misuse likelihood:** Certain, for any application on a similar
toolchain that calls `OpenPKEContext::keygen()` at all — this is not a
misuse pattern, it reproduces on the simplest possible correct usage.
Independent confirmation beyond this pass's own example code: the
repository's **own pre-existing GoogleTest suite**,
`src/test_pke.cpp` (`PK_ODPH.TestCCASecurityForScheme`), also core-dumps
when run in this validation environment (`cd src && ./test_pke` →
"監視しているコマンドがコアダンプしました" / "the monitored command dumped
core"), via the same `OpenABEContextOPDH` code path. This rules out any
possibility that the crash is specific to `zcrypto_box`'s wrapper or to
this pass's example code — it reproduces from the library's own official
test suite.

**Mitigated by documentation:** Partially — `docs/en/use-case-guide.md`
(UC3) now carries a prominent warning and points here; this prevents a
developer reading this documentation set from being surprised, but fixes
nothing.

**Mitigated by a wrapper:** No — this is a crash inside the library's own
object-lifetime handling; no amount of correct application-level calling
convention avoids it.

**Requires an API/library change:** Yes — this needs upstream
investigation (ideally with a debug build using the library's originally
supported/older toolchain to determine whether it reproduces there too,
and a closer audit of `G_t`'s copy/move semantics and the dual-RELIC-build
linkage for ODR issues, e.g. with `-fsanitize=address` and `-Wodr`/LTO
diagnostics).

**Backward compatibility:** N/A (bug fix).

---

## 1. High-level API provides no key-at-rest protection, despite the lower layer supporting it

**Priority: High**

**Problem:** `OpenABECryptoContext::exportUserKey`,
`exportPublicParams`, `exportSecretParams`, and
`OpenPKEContext`/`OpenPKSIGContext`'s `exportPrivateKey` all return
plaintext key bytes (optionally base64-encoded, never encrypted). None of
these methods, nor their corresponding constructors, take a password or
any other at-rest-protection parameter.

**API:** `src/include/openabe/zcrypto_box.h` — every `export*` method on
`OpenABECryptoContext`, `OpenPKEContext`, `OpenPKSIGContext`.

**Source:** Grep of `src/zcrypto_box.cpp` for `password` returns zero
matches. Contrast with `src/abe/zcontextcca.cpp` (doc comments at lines
75, 433, 711: "a password to encrypt the exported key under (optional)")
and `src/pke/zcontextpke.cpp` (lines 465, 497, 550), which implement this
exact feature one layer down, via `encryptUnderPassword`/
`decryptUnderPassword` (`src/utils/zcryptoutils.cpp:208-283`,
PBKDF2-HMAC-SHA256 + AES-256-GCM).

**Reproduction:** Call `OpenABECryptoContext::exportSecretParams(msk)` and
inspect `msk` — it is directly usable key material (base64 layer aside),
with no way to have asked the high-level API to protect it.

**Security impact:** A developer using only the documented high-level API
(which is what every example historically in this repository, and every
new example added in this pass, uses) has no in-library way to protect an
exported MSK or user key at rest. The natural but incorrect assumption —
"it's base64-encoded, so it must be encoded/protected somehow" — is easy
to make and this API does nothing to correct it.

**Misuse likelihood:** High. This is exactly the shape of a real-world
integration: generate keys once, persist MPK/MSK/user keys for later
process starts (see `docs/en/use-case-guide.md` UC5) — the natural place to
introduce a "just write the bytes to a file" bug.

**Mitigated by documentation:** Partially — `docs/en/key-and-state-management.md`
and `docs/en/use-case-guide.md` (UC5) now state this explicitly and
`examples/test_persist.cpp` demonstrates the minimum available mitigation
(restrictive file permissions). This does not close the underlying gap.

**Mitigated by a wrapper:** Partially — an application (or a future
version of this library) could offer a thin wrapper that calls the
low-level `exportKey(..., password)` path instead of `zcrypto_box`'s
version, but that requires dropping to undocumented internal classes
(`OpenABEContextSchemeCCA`, `OpenABEContextPKE`) not otherwise exposed as
public API surface, which is a bigger step than "add a helper function."

**Requires an API/library change:** Yes, to fully close — the cleanest
fix is adding an optional `password` parameter (default empty = today's
behavior, for backward compatibility) to the high-level `export*`/
`import*` methods, routed to the same `encryptUnderPassword`/
`decryptUnderPassword` machinery the lower layer already has.

**Backward compatibility:** An added optional parameter with a
default that preserves current behavior would be non-breaking.

---

## 2. Documented scheme id (`"MA-ABE"`) is not implemented, and fails only at runtime

**Priority: Medium**

**Problem:** `OpenABECryptoContext`'s own class-level Doxygen comment
states: `Scheme-ID options: "CP-ABE", "KP-ABE", and "MA-ABE"`. In fact,
`OpenABE_convertStringToSchemeID` (`src/openabe.cpp:423-435`) only
recognizes `OpenABE_EC_DSA`, `OpenABE_PK_ENC`, `OpenABE_CP_ABE`, and
`OpenABE_KP_ABE` strings. Passing `"MA-ABE"` resolves to
`OpenABE_SCHEME_NONE`, which the constructor
(`src/zcrypto_box.cpp:55-59`) turns into a thrown
`ZCryptoBoxException("Invalid input: unrecognized scheme ID")`.

**API:** `OpenABECryptoContext` constructor, `src/include/openabe/zcrypto_box.h:83-85`.

**Source:** `src/include/openabe/zcrypto_box.h:72` (doc comment) vs.
`src/openabe.cpp:423-435` and `src/zcrypto_box.cpp:55-59` (actual
behavior).

**Reproduction:** `OpenABECryptoContext maabe("MA-ABE");` throws
immediately.

**Security impact:** Low by itself — it fails closed (an exception, not
silent misbehavior). The real cost is developer time and trust: a
developer who reads the class's own documentation comment and writes code
against it gets a runtime surprise, and may reasonably wonder what
*else* in the header comment is aspirational rather than accurate.

**Misuse likelihood:** Low-Medium — only affects developers specifically
trying to use multi-authority ABE, but for those developers it is a
100%-reproducible dead end at the documented entry point.

**Mitigated by documentation:** Yes, for developers who read this
project's docs first — `docs/en/use-case-guide.md` and
`docs/en/troubleshooting.md` now state this explicitly and point out that
MA-ABE-related methods exist only on lower-level classes
(`OpenABEContextCCA`/`OpenABEContextABE`, methods marked "iff KEM is
MA-ABE"). This does not fix the header's own comment, which remains
misleading to anyone reading source first.

**Mitigated by a wrapper:** No — the fix is either correcting the
docstring (cheap, Category A in review terms) or actually wiring MA-ABE
through to the high-level API (real implementation work, Category C).

**Requires an API/library change:** For the *comment* to stop being
wrong: no code change, just an accurate docstring — trivial, and this is
the recommended first fix. For MA-ABE to actually work at this layer:
yes, non-trivial.

**Backward compatibility:** Fixing the comment: no impact. Implementing
MA-ABE support: additive, no impact on existing callers.

---

## 3. Inconsistent failure signaling between the two `decrypt()` overloads

**Priority: Medium**

**Problem:** `OpenABECryptoContext` exposes two `decrypt()` overloads.
`decrypt(keyID, ciphertext, plaintext)` always returns `bool` — even
underlying `OpenABE_ERROR`s are caught internally and converted to
`false` (`src/zcrypto_box.cpp:252-291`). `decrypt(ciphertext, plaintext)`
(the keystore-manager-search variant) instead *throws*
`ZCryptoBoxException` when the manager finds no candidate key
(`src/zcrypto_box.cpp:329-331`), but falls back to the same
catch-and-return-`false` pattern for an actual crypto failure once a
candidate key is found (lines 344-349 of the same function). A developer
who writes correct error handling for one overload and then switches to
(or adds a call to) the other will silently mishandle one class of
failure.

**API:** Both overloads of `OpenABECryptoContext::decrypt`,
`src/include/openabe/zcrypto_box.h:116-118`.

**Source:** `src/zcrypto_box.cpp:252-291` vs. `:293-349`.

**Reproduction:** Call the two-argument `decrypt()` with `enableKeyManager()`
active but no imported key satisfying the ciphertext's attributes/policy
→ throws. Call the three-argument `decrypt()` with a key ID that exists
but doesn't satisfy the policy → returns `false`, no throw.

**Security impact:** Medium — if application code only wraps one of
these calls in a try/catch (reasonably, having tested against the other
overload), the untested overload's failure mode could go uncaught,
propagating an unhandled exception (which, depending on the surrounding
code, could crash the process or skip cleanup — see finding 4) rather
than being deliberately handled.

**Misuse likelihood:** Medium — most applications pick one overload and
stick with it, limiting exposure, but any codebase using both (e.g.
per-message explicit key ID in one path, keystore-manager auto-selection
in another) is exposed.

**Mitigated by documentation:** Yes — `docs/en/errors-and-diagnostics.md`
and `examples/test_km.cpp`'s updated comments now state this explicitly
and the example demonstrates catching both. This does not change the
underlying inconsistency.

**Mitigated by a wrapper:** Yes, fully — an application-level wrapper
that normalizes both overloads to a single `try { ... } catch
(ZCryptoBoxException&) { return false; }` shape would remove this
footgun without touching the library.

**Requires an API/library change:** Only to fix at the source; not
required to work around.

**Backward compatibility:** Changing the search-miss case from throw to
`return false` would be a **breaking behavior change** for any code
already catching that exception — would need a major-version bump or a
new, differently-named method rather than changing the existing one in
place.

---

## 4. No RAII/scope-guard for `InitializeOpenABE()`/`ShutdownOpenABE()`

**Priority: Low-Medium**

**Problem:** The library requires a manual, paired
`InitializeOpenABE()`/`ShutdownOpenABE()` call around all use, with no
provided RAII helper (e.g. a guard object whose destructor calls
`ShutdownOpenABE()`). Every example in this repository (before and after
this documentation pass) must remember to call `ShutdownOpenABE()` on
every exit path, including exception paths, by hand.

**API:** `InitializeOpenABE()`/`ShutdownOpenABE()`,
`src/include/openabe/openabe.h` (declarations), `src/openabe.cpp`
(implementation).

**Source:** `src/openabe.cpp:132-151` — no RAII wrapper class exists
anywhere in `src/include/openabe/`.

**Reproduction:** Any code path that throws between
`InitializeOpenABE()` and a hand-written `ShutdownOpenABE()` call, without
a `try/catch` or equivalent around it, skips shutdown.

**Security impact:** Low in most realistic deployments (short-lived
CLI-style processes exit anyway, which tears down process-global state
regardless), but a long-running server process that repeatedly
initializes/uses/shuts-down the library, or that catches and continues
after unrelated exceptions, could leak RELIC/OpenSSL global state across
iterations if shutdown is skipped on an exception path.

**Misuse likelihood:** Medium — every example in this repository had to
be specifically re-checked in this documentation pass to ensure
`ShutdownOpenABE()` is called on every `return`, including inside
`catch` blocks; this is exactly the kind of easy-to-miss detail a
mechanical (RAII) guarantee would remove.

**Mitigated by documentation:** Yes — `docs/en/concepts-and-roles.md` states
the requirement explicitly, and every example in `examples/` in this pass
was rewritten to call `ShutdownOpenABE()` on every path.

**Mitigated by a wrapper:** Yes, fully, and cheaply — an application (or
a small addition to this library) could define:
```cpp
struct OpenABEGuard {
  OpenABEGuard() { oabe::InitializeOpenABE(); }
  ~OpenABEGuard() { oabe::ShutdownOpenABE(); }
};
```
and this would structurally guarantee the pairing, at essentially zero
cost. This documentation pass did not add such a wrapper into the library
itself (it would be a library-source change, out of scope for a
docs/examples pass), but recommends it as a near-term, purely additive
improvement.

**Requires an API/library change:** No — purely additive; can be done as
a new header-only convenience class without touching existing behavior.

**Backward compatibility:** Fully additive, no impact.

---

## 5. No curve choice for ABE at the high-level API

**Priority: Low / Informational**

**Problem:** `OpenABECryptoContext::generateParams()` takes no
parameters at all (`src/zcrypto_box.cpp:81-84`) — the pairing curve is
always `DEFAULT_BP_PARAM` (`BN_P254`). A developer who, after reading
`docs/en/security-considerations.md`'s note on BN-254's debated security
margin, wants a different curve has no supported path via this class;
they would need to bypass `zcrypto_box` entirely and construct an
`OpenABEContextSchemeCCA` directly, which is not documented as a public
integration point anywhere in this repository.

**API:** `OpenABECryptoContext::generateParams()`,
`src/include/openabe/zcrypto_box.h:88`.

**Source:** `src/zcrypto_box.cpp:81-84`; contrast with `OpenPKEContext`/
`OpenPKSIGContext`, which do accept an `ec_id` string.

**Security impact:** Low — the current default is a reasonable choice per
the library's own stated design goals, and this finding does not allege
the default is unsafe, only that there is no escape hatch if a specific
deployment's risk tolerance differs.

**Misuse likelihood:** Low — most developers will not need to change
this, and the ones who do are more likely to notice the limitation
(rather than silently doing the wrong thing).

**Mitigated by documentation:** Yes — `docs/en/parameters-and-algorithms.md`
states this is fixed and explains why no dangerous value is reachable
instead of pretending a choice exists.

**Requires an API/library change:** Yes, to add — `generateParams()`
would need an optional curve-id parameter (defaulting to today's
behavior) plumbed through to `OpenABEContextSchemeCCA::generateParams`,
which already accepts a `paramsID` argument at the layer below.

**Backward compatibility:** Additive if implemented as an optional
parameter with the current curve as default.

---

## 6. Curve-ID enum includes values not reachable through the string-based constructors, with no documentation of why

**Priority: Informational**

**Problem:** `OpenABECurveID` (`src/include/openabe/utils/zconstants.h`)
defines `OpenABE_BN_P158_ID`, `OpenABE_BN_P638_ID`, and
`OpenABE_BN_P254_ID` in addition to the ones reachable by name via
`OpenABE_convertStringToCurveID`. `BN_P158` in particular is a smaller,
weaker curve. It happens to be unreachable through any string-based
constructor reviewed in this pass (a safe accident, not a documented
guarantee), but there is no comment anywhere explaining whether this is
intentional (weak curve deliberately kept internal-only) or incidental
(dead enum value from an earlier version). A future contributor "fixing"
`OpenABE_convertStringToCurveID` to handle all enum values symmetrically
could accidentally make a weak curve selectable without realizing the
security implication.

**API:** `OpenABECurveID` enum and `OpenABE_convertStringToCurveID`,
`src/include/openabe/utils/zconstants.h`, `src/openabe.cpp:465-483`.

**Security impact:** None currently (the weak value is not reachable),
but this is a latent risk for future maintainers.

**Mitigated by documentation:** Yes — `docs/en/parameters-and-algorithms.md`
records exactly which enum values are and are not reachable today, as a
tripwire for anyone modifying this mapping in the future.

**Requires an API/library change:** Recommended: an explicit code
comment at the enum definition and/or the conversion function stating
that `BN_P158` is intentionally excluded from string-based selection due
to insufficient security margin, so a future change doesn't accidentally
expose it.

**Backward compatibility:** N/A (documentation/comment-only recommendation).

---

## 7. `=` and `:` are both valid attribute characters but mean incompatible things, with an unhelpful error on mixup

**Priority: Low**

**Problem:** The attribute/policy grammar accepts `:` as an ordinary
character inside a string attribute name (`role:doctor`) but reserves `=`
strictly for `name=NUMBER` (or a date-range form) — `name=word` is a
syntax error. This was not a hypothetical concern: an earlier draft of
this very documentation pass used `role=doctor`-style attributes
throughout several `docs/en/*.md` files and `examples/test_persist.cpp`,
and this was only caught by actually building and running the code (see
`VALIDATION_REPORT.md`). The resulting error —
`Driver::error ...: syntax error, unexpected '|', expecting an integer`,
surfacing at the `zcrypto_box` layer as
`ZCryptoBoxException("Invalid functional input for ABE key")` — does not
mention `=` vs `:`, attributes, or give any hint about the fix.

**API:** `src/zparser.yy` (grammar), `src/zscanner.ll` (lexer),
surfaced through `OpenABECryptoContext::keygen()`/`encrypt()`.

**Security impact:** Low — fails closed (a thrown exception, not silent
misbehavior), but see misuse likelihood.

**Misuse likelihood:** Medium-High — `=` is a natural, easy character to
reach for when writing a `key:value`-shaped attribute, and nothing in the
error message redirects the developer to the correct `:` syntax. This
documentation pass demonstrated the failure mode on itself.

**Mitigated by documentation:** Yes — `docs/en/parameters-and-algorithms.md`
and `docs/en/troubleshooting.md` now state the distinction and the exact
error text to search for.

**Mitigated by a wrapper:** Partially — an application could
pre-validate attribute/policy strings with a small regex/parser before
calling into OpenABE and raise a clearer error, but this duplicates
grammar knowledge that ideally lives in one place.

**Requires an API/library change:** Recommended: improve
`Driver::error`'s message (or add a dedicated check) to suggest `:` when
a `LEAF '=' <non-number>` parse failure is detected, since this is a
distinguishable, common mistake pattern.

**Backward compatibility:** Purely additive (better error text only).

---

## Summary table

| # | Finding | Priority | Needs API change? |
|---|---|---|---|
| 0 | `OpenPKEContext::keygen()` reproducibly segfaults on the validated toolchain | **Critical** | Yes — real bug, needs upstream investigation |
| 1 | No key-at-rest protection in high-level export/import | High | Yes, to fully close (optional param, additive) |
| 2 | `"MA-ABE"` documented but unimplemented at this layer | Medium | No (comment fix) for the misleading-doc part; Yes for full MA-ABE support |
| 3 | Inconsistent `decrypt()` overload failure signaling | Medium | Yes to fix at source (breaking); no to work around |
| 4 | No RAII guard for init/shutdown | Low-Medium | No (purely additive convenience class) |
| 5 | No curve choice for ABE at high-level API | Low/Informational | Yes, to add (additive) |
| 6 | Weak curve enum values with no rationale comment | Informational | No (comment only) |
| 7 | `=`/`:` attribute-syntax mixup has an unhelpful error message | Low | Recommended (better error text), additive |

## Build-portability note (not a cryptographic finding, recorded for completeness)

While obtaining the working build used to validate this pass (see
`VALIDATION_REPORT.md`), four missing-`#include` compile failures were
hit and locally patched to get a build on GCC 13.3.0/libstdc++ 13:
`src/include/openabe/zobject.h` and
`src/include/openabe/utils/zbytestring.h` use `uint8_t`/`uint32_t`
without including `<cstdint>`; `src/openssl_init.cpp` uses
`std::runtime_error` without including `<stdexcept>`; and
`src/zparser.yy`'s bison `%union` (which needs `uint32_t`) has no
`%code requires` block to carry an include into the generated header.
These are latent portability bugs, exposed only because older/looser
standard-library headers used to transitively pull in `<cstdint>`/
`<stdexcept>` for free. **These four patches were applied only in the
local validation environment to complete the build and were reverted
before this pass's commit** (out of scope for a docs/examples change) —
they are recorded here so a future contributor doesn't have to
rediscover them. Priority: Informational/Low (portability only, no
security impact) — but blocking for anyone building on a current
Debian/Ubuntu toolchain.
