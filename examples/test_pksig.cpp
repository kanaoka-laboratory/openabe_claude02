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
/// \brief  Minimal runnable example of the OpenABE API for digital
///         signatures (OpenPKSIGContext / ECDSA on NIST_P256 by default).
///
/// Classification: Minimal runnable example (see examples/README.md).
/// See docs/use-case-guide.md (UC4) for the fully-annotated version and
/// docs/errors-and-diagnostics.md for how sign()/verify() report failure.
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

  cout << "Testing PKSIG (digital signature) context" << endl;

  try {
    OpenPKSIGContext pksig; // default ec_id = "NIST_P256"

    pksig.keygen("signer1");

    string message = "transfer $100 to account 42";
    string signature;
    pksig.sign("signer1", message, signature);

    // Positive case: verifying the untouched message with the correct key.
    bool valid = pksig.verify("signer1", message, signature);
    if (!valid) {
      cerr << "FATAL: signature verification failed for an untampered "
              "message -- refusing to proceed." << endl;
      ShutdownOpenABE();
      return 1;
    }
    cout << "Signature verified for original message." << endl;

    // Negative case (demonstrated deliberately, not a real attack): verify
    // a message that was altered after signing. verify() MUST return
    // false here -- if this ever prints "unexpectedly verified", that is
    // a serious bug and the binary exits non-zero.
    string tampered_message = message + " ";
    bool should_be_invalid = pksig.verify("signer1", tampered_message, signature);
    if (should_be_invalid) {
      cerr << "FATAL: signature unexpectedly verified for a tampered "
              "message." << endl;
      ShutdownOpenABE();
      return 1;
    }
    cout << "Correctly rejected signature over a tampered message." << endl;

  } catch (const oabe::ZCryptoBoxException &ex) {
    cerr << "OpenABE usage error: " << ex.what() << endl;
    ShutdownOpenABE();
    return 1;
  }

  ShutdownOpenABE();

  return 0;
}
