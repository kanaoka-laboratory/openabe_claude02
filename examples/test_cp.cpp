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
/// \brief  Minimal runnable example: CP-ABE encrypt/decrypt round trip.
///
/// Classification: Minimal runnable example (see examples/README.md).
/// This is intentionally short, but every security-relevant check
/// (decrypt() return value, exception handling, shutdown on every exit
/// path) is still performed in full — see docs/use-case-guide.md (UC1)
/// for the fully-annotated version of this same flow.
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

  cout << "Testing CP-ABE context" << endl;

  try {
    OpenABECryptoContext cpabe("CP-ABE");

    string ct, pt1 = "hello world!", pt2;

    cpabe.generateParams();

    cpabe.keygen("|attr1|attr2", "key0");

    cpabe.encrypt("attr1 and attr2", pt1, ct);

    // decrypt() is fail-closed: it returns false (not an exception) when
    // the key's attributes don't satisfy the policy, or the ciphertext
    // was tampered with. NEVER rely on assert() for this check -- assert()
    // is compiled out entirely when NDEBUG is defined (common in
    // optimized/release builds), which would silently turn this into a
    // fail-OPEN check that uses an unrecovered `pt2`.
    bool result = cpabe.decrypt("key0", ct, pt2);
    if (!result || pt1 != pt2) {
      cerr << "FATAL: CP-ABE decryption failed or produced a mismatched "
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
