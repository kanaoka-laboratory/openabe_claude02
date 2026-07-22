# Getting Started

*[日本語](../ja/getting-started.md)*

Target version: OpenABE `1.0.0` (`VERSION` file), commit
`b8f9d3c8a2620c1185ca972248f7af39c1eae68c` on `master`.

## 1. Supported environments (per `README.md`)

- Debian 7-9 / Ubuntu 12.04+
- CentOS 6/7, RHEL 6/7
- macOS 10.8+
- Windows 7+ (via MSYS2/MinGW-w64)
- Android (NDK r10e)

These are the platforms *documented* upstream. This documentation set was
authored and validated with a real build and test run on **Ubuntu 24.04**
(see [`VALIDATION_REPORT.md`](../../VALIDATION_REPORT.md)) — newer than
anything in the supported list above. With `libgmp-dev`, `flex`, and
`bison` installed (step 3 below) and four minimal missing-`#include`
fixes required by GCC 13's stricter header transitivity (documented in
`VALIDATION_REPORT.md`, already applied on this branch), the library,
CLI, and all example binaries build and run successfully, **except**
`OpenPKEContext`/`examples/test_pk`, which crashes on this toolchain —
see step 5 and `API_USABILITY_GAPS.md` finding 0 before relying on that
specific class.

## 2. Required dependencies

Confirmed by reading `deps/install_pkgs.sh`, `deps/Makefile`, and by
attempting the build in this environment:

| Dependency | Why | Confirmed by |
|---|---|---|
| C++11 compiler (g++/clang++) | Core library and examples | `Makefile.common` (`CXX11FLAGS`) |
| GNU Make, CMake ≥ 3.5 | Build system for OpenABE and vendored deps | `deps/relic` CMake build, top-level `Makefile` |
| **`flex`** | Generates `src/zscanner.cpp` from `src/zscanner.ll` (policy/attribute lexer) | `src/Makefile:63`, no generated file is checked into git |
| **`bison`** | Generates `src/zparser.tab.cc` from `src/zparser.yy` (policy/attribute grammar) | `src/Makefile:58` |
| **`libgmp-dev`** (GMP headers) | RELIC's big-number backend (`src/low/gmp`) | build failure captured in `VALIDATION_REPORT.md`: `relic_types.h:40: fatal error: gmp.h: No such file or directory` |
| OpenSSL dev headers, **or** let the bundled `deps/openssl` build its own copy | AES-GCM, HKDF, PBKDF2, ECDSA, X.509 | `src/include/openabe/zsymcrypto.h` includes `<openssl/evp.h>` etc. |
| Google Test (vendored under `deps/gtest`) | Library unit tests (`make test`) | `deps/Makefile`, builds successfully with only CMake + a C++ compiler |

`flex` and `bison` are **not** optional: the OpenABE policy/attribute-list
grammar (`src/zparser.yy`, `src/zscanner.ll`) is compiled from source on
every build, and no pre-generated parser is checked in. Without them,
`make src` fails at `zparser.o`/`zscanner.o`.

## 3. Install dependencies

### Debian/Ubuntu
```bash
cd openabe_claude02/
sudo -E ./deps/install_pkgs.sh   # installs build-essential, flex, bison, libgmp-dev, etc. (per README.md)
```
If you cannot run `install_pkgs.sh` (e.g. restricted/no-root environment),
install the equivalent packages manually — at minimum:
```bash
sudo apt-get install build-essential cmake flex bison libgmp-dev libssl-dev
```

### CentOS/RHEL, macOS, Windows, Android
Follow the platform-specific sections of the top-level `README.md`
("Installation"). Those steps were not re-validated in this documentation
pass; treat them as **repository-documented, not independently confirmed**.

## 4. Build

```bash
cd openabe_claude02/
. ./env          # sets ZROOT and other build variables — must be sourced, not executed
make deps        # builds vendored RELIC, OpenSSL, gtest under deps/root/
make             # builds src/, cli/, examples/
make test        # runs the C++ unit test suites (src/test_*.cpp)
```

`. ./env` must be **sourced** (leading dot), not run as a script — it
exports `ZROOT` into your current shell, and `Makefile`'s `check-env`
target deliberately fails (`$(error ZROOT is undefined...)`) if you skip
this step, which is a good example of a fail-closed build guard.

To install system-wide afterward:
```bash
sudo -E make install     # installs to /usr/local by default; set INSTALL_PREFIX to change
```

## 5. Minimal verification that the build is healthy

```bash
cd examples/
make
./test_cp   # CP-ABE round trip
./test_kp   # KP-ABE round trip
./test_pk   # public-key encryption round trip
./test_km   # ABE + in-memory keystore manager
```
`test_cp`, `test_kp`, and `test_km` print `Recovered message: hello
world!` (or, for `test_km`, recovered messages 1 and 2, plus a
caught-exception line for the message that the test deliberately
encrypts under attributes no generated key satisfies) — **confirmed by
actually running them** in this pass's validation environment (see
`VALIDATION_REPORT.md`). **`test_pk` crashes (`Segmentation fault`) on
that same environment** — this is a confirmed pre-existing defect in
`OpenPKEContext::keygen()`, not a mistake in this getting-started guide;
see `API_USABILITY_GAPS.md` finding 0 before relying on `OpenPKEContext`.
See [`testing-and-verification.md`](testing-and-verification.md) for what
each test actually proves.

New in this documentation pass: `examples/test_pksig.cpp` (digital
signatures — confirmed working, including a deliberately-tampered-message
negative case) and `examples/test_persist.cpp` (exporting/importing keys
and parameters to files across process restarts — confirmed working) —
see [`examples/README.md`](../../examples/README.md).

## 6. Common introductory errors

| Symptom | Cause | Fix |
|---|---|---|
| `make: *** ZROOT is undefined...` | Forgot to `source ./env` | Run `. ./env` (with the leading dot) in the *same* shell before `make` |
| `fatal error: gmp.h: No such file or directory` while building `deps/relic` | `libgmp-dev` (or platform equivalent) not installed | Install GMP development headers; see step 3 |
| `zparser.yy` / `zscanner.ll` step fails, `bison`/`flex` not found | Missing `flex`/`bison` | Install them; see step 2/3 |
| `undefined reference to ...` when linking examples | Built examples before `make deps && make src`, or stale objects from a previous partial build | `make clean` at the repo root, then rebuild in order: `make deps`, `make`, `make examples` |
| Examples link against a *different* OpenSSL than expected | `LOCAL_INCLUDE`/`LOCAL_LIB_ROOT` pointing at a system OpenSSL with a mismatched ABI vs. the vendored one under `deps/root` | Leave `LOCAL_INCLUDE`/`LOCAL_LIB_ROOT` unset unless you specifically need a system OpenSSL, and rebuild cleanly |

## 7. Development vs. production configuration — what NOT to carry into production

- Nothing in `examples/` or `cli/` sets a fixed key, IV, or attribute
  list that should never reach production as-is — but **application code
  copied from these examples must still supply its own real attribute/policy
  strings and real user identities**; the example strings (`"attr1"`,
  `"key0"`, etc.) are placeholders, not a schema to imitate literally.
- `cli/*.sh` test scripts (`runTest.sh`, `runBasicTest.sh`,
  `runComplexTest.sh`, `fuzzTest.sh`) are development/QA tooling. They are
  useful references for CLI usage but are not hardened for untrusted input
  and should not be exposed as a network-facing service.
- The CLI's `setup.cpp` explicitly chooses not to password-protect the
  master public parameters ("don't password protect the master public
  parameters (not necessary here)", `cli/setup.cpp:76`) — that is correct
  for MPK (it is public by design) but **do not extend that assumption to
  the master secret parameters (MSK) or any user secret key** — see
  [`key-and-state-management.md`](key-and-state-management.md).

## 8. Test execution

```bash
make test        # from repo root: runs src/test_libopenabe, test_zml, test_abe, test_pke, test_ske, test_zsym, and a CLI round-trip
```
Every constituent test binary was run individually and directly in this
pass (see `VALIDATION_REPORT.md` for the full transcript):
`test_zml` (36/36), `test_zml1` (3/3), `test_abe` (106/106),
`test_ske` (11/11, including PBKDF2 RFC 6070 vectors), `test_zsym`, and
`test_keystore` (2/2) **all pass**. `test_libopenabe` runs 26 of its 46
tests successfully before crashing at test #27
(`libopenabe.PKOPDHKemContext`); `test_pke` and `test_zml2` also crash —
all three for the same underlying `OpenPKEContext`/`OpenABEContextOPDH`
reason as `examples/test_pk` (see step 5 above,
`API_USABILITY_GAPS.md` finding 0, and `VALIDATION_REPORT.md`). Because
`make test`'s recipe runs each binary with `|| exit 1`, running the
literal aggregate target will currently stop at the first crash
(`test_libopenabe`) rather than completing; this pass ran each binary
directly instead specifically to see past that point. The CLI round-trip
(`cli/runTest.sh`) was not exercised in this pass. On a machine with the
dependencies from step 2 installed, `make test` remains the correct
single command to confirm a healthy build before writing application
code against the library.
