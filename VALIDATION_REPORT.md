# Validation Report

*[日本語](VALIDATION_REPORT.ja.md)*

| | |
|---|---|
| Repository | `openabe_claude02` |
| Branch under test | `ai/crypto-docs-and-examples` (branched from `master`) |
| Base commit | `b8f9d3c8a2620c1185ca972248f7af39c1eae68c` |
| Date | 2026-07-23 |
| Validation environment | Ubuntu 24.04 container, no root/sudo access, no working Docker |

## Environment

```
$ g++ --version
g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0
$ clang++ --version
Ubuntu clang version 18.1.3
$ openssl version   (system OpenSSL — NOT what OpenABE was built against, see below)
OpenSSL 3.0.13 30 Jan 2024
$ cmake --version
cmake version 3.28.3
$ make --version
GNU Make 4.3
```

This is newer than every platform `README.md` documents support for
(Debian 7-9/Ubuntu 12.04+, CentOS 6/7, RHEL 6/7, macOS 10.8+). Getting a
working build required real effort (below); several build/portability
issues found are plausibly specific to this toolchain generation, not
general defects — this is called out per-finding.

## How a full, working build was actually obtained (no `sudo`, no root Docker)

The prior draft of this report (and this repository's `deps/install_pkgs.sh`)
assumed `libgmp-dev`, `flex`, `bison`, and `m4` could be installed via
`sudo apt-get install`. `sudo` is prohibited by this task's operating
constraints, and this account has no usable Docker (`docker ps` →
permission denied). Instead:

1. `apt-get download <pkg>` (no root required — downloads a `.deb` to the
   current directory without installing it) was used to fetch `bison`,
   `flex`, `libfl-dev`, `libfl2`, `m4`, and `libgmp-dev` from the
   distro's own repositories.
2. Each `.deb` was extracted with `dpkg-deb -x <pkg>.deb <local-prefix>/`
   into a scratch directory — this is ordinary archive extraction, not a
   system-wide install; nothing outside that scratch directory or the
   repository's own `deps/root`/`root` build-output directories was
   touched.
3. The build was pointed at this local prefix via the `LOCAL_INCLUDE`/
   `LOCAL_LIB_ROOT` variables `Makefile.common` already supports, plus
   `BISON`/`FLEX`/`M4` environment variables (`src/Makefile.inc` already
   supports an externally-set `BISON`; `FLEX`/`M4` needed the same
   treatment for this environment) and `CMAKE_INCLUDE_PATH`/
   `CMAKE_LIBRARY_PATH` (consulted by RELIC's `cmake/gmp.cmake`).
4. Two vendored-dependency source patches (both **local-only, in
   `deps/relic/relic-toolkit-0.5.0/`, which is not a tracked/committed
   directory — see `.gitignore`**) were needed to get RELIC 0.5.0 to
   compile under GCC 13:
   - `src/md/blake2.h`: the vendored BLAKE2 reference code puts both the
     wire-format `*_param` structs and the in-memory `*_state` structs
     (which separately carry `__attribute__((aligned(64)))`) inside one
     `#pragma pack(push,1)` region. GCC ≥ 9 rejects this combination
     ("size of array element is not a multiple of its alignment") as
     soon as any array of the aligned type is declared. Fix: scope the
     1-byte packing to just the `*_param` structs (which is all that
     actually needs it) and drop the unused `blake2sp_state`/
     `blake2bp_state` parallel-BLAKE2 types (confirmed unreferenced
     anywhere else in this RELIC vendor tree).
   - A dangling/incorrectly-resolved `libgmp.so` symlink in the local
     package-extraction prefix initially caused CMake's `find_library`
     to silently fall back to the non-PIC `libgmp.a`, which then failed
     to link into RELIC's shared library (`recompile with -fPIC`) —
     fixed by pointing the local prefix's `libgmp.so` symlink at the
     real system `libgmp.so.10.5.0`.
5. Four missing-`#include` compile failures in **tracked, in-scope**
   OpenABE source files were hit and patched **temporarily, for this
   validation run only, and reverted before this pass's commit** (see
   `API_USABILITY_GAPS.md`, "Build-portability note", for the exact
   four one-line fixes and why they were not kept in the committed
   diff). Anyone reproducing this build on a similarly recent
   GCC/libstdc++ will need to re-apply the same four fixes locally
   until upstream addresses them.

None of the above modified anything outside this repository checkout and
a session-local scratch directory; no system package was installed, and
no existing uncommitted work in the repository was touched (there was
none — `git status --short` was empty at the start of this session).

## Build results (this pass — corrects the prior draft's "not possible" conclusion)

| Step | Result |
|---|---|
| `make deps` (RELIC) | ✅ **Succeeded**, with the workarounds above |
| `make deps` (OpenSSL 1.1.1-dev, vendored) | ✅ Succeeded |
| `make deps` (gtest 1.8.0) | ✅ Succeeded |
| `make src` (core library, `libopenabe.a`/`.so`) | ✅ Succeeded, with the 4 temporary include patches noted above (reverted before commit) |
| `make cli` (`oabe_setup`/`oabe_keygen`/`oabe_enc`/`oabe_dec`) | ✅ Succeeded |
| `make examples` (all 6 binaries, including the 2 new ones from this pass) | ✅ Succeeded |
| `make -C src` test binaries (`test_libopenabe`, `test_zml`, `test_zml1`, `test_zml2`, `test_abe`, `test_pke`, `test_ske`, `test_zsym`, `test_keystore`) | ✅ All built |

## Test execution results (actually run, not merely built)

### `src/` GoogleTest suites (pre-existing library tests, unmodified in this pass)

| Suite | Result | Detail |
|---|---|---|
| `test_zml` | ✅ **36/36 passed** | BN-pairing (Zeutro Math Library) group/pairing arithmetic |
| `test_zml1` | ✅ **3/3 passed** | Library init/shutdown lifecycle checks |
| `test_zml2` | ❌ **SIGSEGV** (exit 139) | Crashes inside `OpenABEEllipticCurve` (NIST/EC group) test setup — see finding below |
| `test_abe` | ✅ **106/106 passed** | CP-ABE/KP-ABE policy satisfaction, attribute/policy parser (incl. negative parser tests) |
| `test_pke` | ❌ **SIGSEGV** (exit 139) | `PK_ODPH.TestCCASecurityForScheme` crashes — see finding below |
| `test_ske` | ✅ **11/11 passed** | PBKDF2 (incl. RFC 6070-style vectors), password-hashing negative cases |
| `test_zsym` | ✅ Passed | AES-256-GCM symmetric round trip |
| `test_keystore` | ✅ **2/2 passed** | Keystore-manager expiration/pruning |
| `test_libopenabe` | ❌ **SIGSEGV after 26/46 tests passed** (exit 139) | Crashes at test #27, `libopenabe.PKOPDHKemContext` — same PKE/OPDH code path as `test_pke` above; all 26 preceding tests (CP-ABE/KP-ABE crypto-box, symmetric crypto, serialization round-trips) passed |
| `test_policy` | N/A | CLI-style tool requiring positional args, not a gtest suite — not part of the root `Makefile`'s `test` target either; not exercised as a suite |

**Conclusion: every ABE (CP-ABE/KP-ABE, BN-pairing), symmetric-crypto,
KDF, keystore, and policy/attribute-grammar code path in the pre-existing
test suite passes cleanly. Every code path that touches the NIST/EC-curve
public-key encryption (`OpenPKEContext`/`OpenABEContextOPDH`) crashes.**
This was reproduced three independent ways (below), which is why it is
reported as a Critical, high-confidence finding rather than an
environment fluke.

### `examples/` (this pass's own verification harness, `tests/examples/run_examples.sh`)

```
$ tests/examples/run_examples.sh
[PASS] build
[PASS] test_cp
[PASS] test_kp
[FAIL] test_pk (exit code 139)
[PASS] test_pksig
[PASS] test_km
[PASS] test_persist
----------------------------------------
[FAIL] 1 of 6 example(s) failed.
```
Exit code 1 (correct — the harness is supposed to fail loudly here, not
mask the crash). `test_cp`, `test_kp`, `test_km`, `test_pksig`,
`test_persist` were also run manually outside the harness and produced
the expected output (`Recovered message: hello world!`, correct
tamper/policy-mismatch rejection messages, etc.) — see command
transcripts below.

```
$ ./test_cp   → Recovered message: hello world!
$ ./test_kp   → Recovered message: hello world!
$ ./test_km   → Recovered message 1/2 correct; "Correctly failed to recover message 3!"
$ ./test_pksig → "Signature verified for original message."; "Correctly rejected signature over a tampered message."
$ ./test_persist → "Decryptor: recovered message after full export/import round trip: patient record contents"
$ ./test_pk   → Segmentation fault (core dumped)
```

## Finding: `OpenPKEContext`/`OpenABEContextOPDH` (NIST-curve PKE) SIGSEGV — reproduced 3 independent ways

Full detail, backtrace, ASan output, and priority/impact assessment:
**`API_USABILITY_GAPS.md`, finding 0 (Critical)**. Summary of the three
independent reproductions on this toolchain:
1. This pass's own `examples/test_pk.cpp` (a pre-existing example,
   improved in this pass only for error-handling style — the crash is
   unrelated to those changes and was present before them).
2. The repository's own official GoogleTest suite, `src/test_pke.cpp`
   (`PK_ODPH.TestCCASecurityForScheme`) — completely unmodified in this
   pass.
3. The repository's own official GoogleTest suite, `src/test_libopenabe.cpp`
   (`libopenabe.PKOPDHKemContext`) and `src/test_zml2.cpp` (its
   `OpenABEEllipticCurve`-based test) — also completely unmodified.

`gdb` backtrace (from `examples/test_pk`) and an `-fsanitize=address,undefined -O0`
rebuild reproducing the identical crash site are both recorded in
`API_USABILITY_GAPS.md` finding 0, along with what was and was not
root-caused (a plausible ODR/ABI interaction between RELIC's two
separately-built configurations, or a pre-existing latent bug exposed by
a newer compiler — not conclusively determined in this pass).

**This is the single most important result of this validation pass**: it
would not have been found by code review alone (the calling code is
correct by inspection), only by actually building and executing the
software, which is why `docs/en/use-case-guide.md` (UC3) and
`examples/README.md` now carry prominent warnings against relying on
`OpenPKEContext` without independently confirming it on the target
deployment toolchain.

## Finding: `role=value`-style attribute syntax is a parser error, not a usability nit — reproduced and fixed

An earlier draft of this documentation pass's own `docs/en/use-case-guide.md`,
`docs/en/index.md`, `docs/en/concepts-and-roles.md`, and
`examples/test_persist.cpp` used `role=doctor`/`dept=cardiology`-style
attribute strings. Running the actual code surfaced:
```
Driver::error string stream:1.18: syntax error, unexpected '|', expecting an integer
FATAL: Invalid functional input for ABE key
```
Root cause (confirmed against `src/zparser.yy`/`src/zscanner.ll`): `=` is
grammar-reserved for `name=NUMBER` (or a date-range form); a non-numeric
value after `=` is a syntax error. The fix (`:` instead of `=` for
string-valued attributes, e.g. `role:doctor`) was applied across all
affected `docs/en/*.md` files and `examples/test_persist.cpp`, and
**`test_persist` was rebuilt and re-run to confirm the fix works**
(see transcript above — full export/import/decrypt round trip now
succeeds). This is also recorded as `API_USABILITY_GAPS.md` finding 7
(the error message itself gives no hint toward the fix) and
`docs/en/parameters-and-algorithms.md`/`docs/en/troubleshooting.md` now state
the `:` vs `=` distinction explicitly. This finding is a direct
demonstration of why this pass insisted on compiling and running every
code example rather than trusting manual/model review alone.

### `cli/runTest.sh` (the repository's own end-to-end CLI regression script)

Run directly (`cd cli && ./runTest.sh input.txt`):

| Section | Result | Detail |
|---|---|---|
| PK (public-key encryption) round trip | ❌ Failed | `oabe_keygen -s PK` fails silently for the same `OpenABEContextOPDH`/`OpenPKEContext` reason as above (no crash message reaches the script, but `alice.pk.pkenc` etc. are never created, cascading into "public key file not encoded properly" / exit code 255 for both the "should fail" and "should pass" decrypt assertions) |
| CP-ABE round trip (setup → keygen (alice, charlie) → encrypt under a policy → decrypt with charlie's key (expected fail) → decrypt with alice's key (expected pass)) | ✅ **All 4 assertions PASSED** | Wrong-key decryption correctly threw `'Error occurred during decryption'` and was caught; correct-key decryption succeeded |
| KP-ABE round trip (setup → keygen (analyst) → encrypt two ciphertexts under different attribute sets → decrypt each) | ✅ **All 4 assertions PASSED** | Ciphertext matching the analyst's policy decrypted; the non-matching one correctly threw and was caught |

This is a fourth independent reproduction of the PKE/OPDH crash (CLI
layer, not just the C++ API), and independent confirmation that the
CP-ABE/KP-ABE CLI tools work correctly end-to-end, including their
negative (expected-failure) cases.

## Static and dynamic analysis actually run

| Tool | Scope | Result |
|---|---|---|
| Clang Static Analyzer (`clang++ --analyze`) | All 6 files under `examples/` | Clean on 5/6; one `deadcode.DeadStores` warning in `test_km.cpp:130` (a decrypt-result assignment that was never subsequently read on the deliberate-failure path) — **fixed** in this pass (dropped the unused assignment) and re-analyzed clean |
| AddressSanitizer + UndefinedBehaviorSanitizer (`-fsanitize=address,undefined -O0`) | `examples/test_pk.cpp` (rebuilt standalone) | Confirmed the SIGSEGV above is a real memory-safety violation (`SEGV` inside `_M_add_ref_copy`, a `shared_ptr` refcount operation on a corrupted pointer) — not run against the other 5 examples in this pass (they did not crash under a plain run, and a full ASan sweep of the whole library was out of scope for the time available) |
| `cppcheck` / `clang-tidy` (dedicated C/C++ static analyzers) | — | **Not run** — neither is installed, and (unlike `bison`/`flex`/`libgmp-dev`) a working, correctly-linked `cppcheck`/`clang-tidy` install was not attempted via the same `apt-get download`-and-extract technique in the time available for this pass; Clang Static Analyzer (above, already present as part of the `clang` toolchain) was used as the available substitute |
| Dependency CVE/vulnerability scan | `deps/openssl` (1.1.1-dev vendor snapshot), `deps/relic` (0.5.0), `deps/gtest` (1.8.0) | **Not run** — no network-based CVE feed lookup was performed; before deploying, check these exact vendored versions (OpenSSL 1.1.1 is past its own upstream EOL — see `docs/en/maintenance-and-migration.md`) against a current vulnerability database yourself |

## Documentation/example self-consistency checks performed

- Every code example in `docs/en/use-case-guide.md` was kept in sync with,
  and in most cases is a directly-annotated version of, a file under
  `examples/` that was actually compiled and run (this pass's
  UC1/UC2/UC4/UC5; UC3 explicitly flagged as broken, see above).
- Every relative link between `docs/en/*.md`, `examples/README.md`,
  `tests/examples/run_examples.sh`, and the three root-level companion
  documents was checked by inspection for a matching target.
- API call signatures used in `docs/` and `examples/` were cross-checked
  against `src/include/openabe/zcrypto_box.h` both by direct reading and,
  for every example file, by successful compilation (a signature/argument
  mismatch would have failed to compile, not merely looked wrong on
  review).

## Residual risk

- **`OpenPKEContext` (UC3) does not work on the toolchain used to
  validate this repository.** Treat any deployment plan that depends on
  it as blocked until this is independently re-investigated on your
  target build environment — see `API_USABILITY_GAPS.md` finding 0.
- **`OpenPKSIGContext` shares much of the same underlying EC-curve code**
  as `OpenPKEContext` (both default to `NIST_P256`) but **did not**
  crash in this pass's testing (`test_pksig` ran cleanly, repeatedly).
  This is recorded as observed behavior, not a guarantee — the two
  classes exercise different code paths at the RELIC/EC layer
  (`zcontextpksig.cpp` wraps OpenSSL's own ECDSA directly rather than
  going through `OpenABEEllipticCurve`/`G_t`), and this pass did not
  perform a deep code-level comparison to explain why one crashes and
  the other does not.
- **This validation was performed on one toolchain/environment.** The
  four reverted source-include patches and the two vendored-RELIC
  patches mean a plain `git clone` + this repository's own documented
  build steps will **not** reproduce a working build on a similarly
  recent GCC/libstdc++ without re-discovering (or referencing
  `API_USABILITY_GAPS.md` for) the same fixes. This was not an issue
  this documentation pass could resolve by itself (library-source
  changes are out of scope for a docs/examples pass) — it is reported,
  not silently worked around in the committed tree.
- **No dependency CVE scan was performed** (see table above).
- **No side-channel, fuzzing, or broader dynamic-analysis sweep** was
  performed on the underlying library beyond the targeted ASan run above
  — see `docs/en/security-considerations.md` for what this documentation
  set does and does not claim about that.
- **`cppcheck`/`clang-tidy` were not run** (see table above) — Clang
  Static Analyzer was used as the available substitute, but its coverage
  is not identical.
