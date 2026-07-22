/// 
/// Copyright (c) 2018 Zeutro, LLC. All rights reserved.
/// 
/// This file is part of Zeutro's OpenABE.
/// 
/// OpenABE is free software: you can redistribute it and/or modify
/// it under the terms of the GNU Affero General Public License as published by
/// the Free Software Foundation, either version 3 of the License, or
/// (at your option) any later version.
/// 
/// OpenABE is distributed in the hope that it will be useful,
/// but WITHOUT ANY WARRANTY; without even the implied warranty of
/// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
/// GNU Affero General Public License for more details.
/// 
/// You should have received a copy of the GNU Affero General Public
/// License along with OpenABE. If not, see <http://www.gnu.org/licenses/>.
/// 
/// You can be released from the requirements of the GNU Affero General
/// Public License and obtain additional features by purchasing a
/// commercial license. Buying such a license is mandatory if you
/// engage in commercial activities involving OpenABE that do not
/// comply with the open source requirements of the GNU Affero General
/// Public License. For more information on commerical licenses,
/// visit <http://www.zeutro.com>.
///
/// \brief  Minimal runnable example: public-key encryption round trip.
///
/// Classification: Minimal runnable example (see examples/README.md).
/// See docs/use-case-guide.md (UC3) for the fully-annotated version, and
/// for guidance on when to use this instead of CP-ABE/KP-ABE.
///
/// KNOWN ISSUE (reproduced in this pass, not a bug in this example): on
/// the toolchain used to validate this repository (GCC 13.3.0/libstdc++
/// 13, Ubuntu 24.04), pke.keygen() below segfaults inside the library's
/// EC group code (oabe::G_t::exp, src/zml/zelement_ec.cpp). See
/// VALIDATION_REPORT.md and API_USABILITY_GAPS.md (finding
/// pke-keygen-segfault-nist-p256) before relying on OpenPKEContext.
///

#include <iostream>
#include <string>
#include <openabe/openabe.h>
#include <openabe/zsymcrypto.h>

using namespace std;
using namespace oabe;
using namespace oabe::crypto;

int main(int argc, char **argv) {

  InitializeOpenABE();

  cout << "Testing PKE context" << endl;

  try {
    OpenPKEContext pke;

    pke.keygen("user0");

    string pt1 = "hello world!", pt2, ct;

    bool enc_ok = pke.encrypt("user0", pt1, ct);
    if (!enc_ok) {
      cerr << "FATAL: PKE encryption failed." << endl;
      ShutdownOpenABE();
      return 1;
    }

    // Fail-closed check -- see test_cp.cpp for why assert() must not be
    // used for this.
    bool result = pke.decrypt("user0", ct, pt2);
    if (!result || pt1 != pt2) {
      cerr << "FATAL: PKE decryption failed or produced a mismatched "
              "plaintext -- refusing to use the result." << endl;
      ShutdownOpenABE();
      return 1;
    }

    cout << "Recovered message: " << pt2 << endl;
  } catch (const oabe::ZCryptoBoxException &ex) {
    cerr << "OpenABE usage error: " << ex.what() << endl;
    ShutdownOpenABE();
    return 1;
  }

  ShutdownOpenABE();

  return 0;
}
