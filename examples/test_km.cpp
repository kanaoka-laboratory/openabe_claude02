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
/// \brief  Example use of the Keystore + OpenABE API with KP-ABE
///
/// Classification: Educational example (see examples/README.md) -- it
/// demonstrates the in-memory multi-key manager, including the two
/// distinct failure modes of the keystore-manager decrypt() overload:
/// it *throws* oabe::ZCryptoBoxException when no imported key's
/// attributes satisfy the ciphertext (a search miss), and returns
/// `false` (no exception) if a candidate key is found but the
/// cryptographic decryption/authentication itself fails. Application
/// code using this overload must handle both.
///

#include <iostream>
#include <string>
#include <map>
#include <vector>
#include <openabe/openabe.h>
#include <openabe/zsymcrypto.h>

using namespace std;
using namespace oabe;
using namespace oabe::crypto;

int main(int argc, char **argv) {

  InitializeOpenABE();

  cout << "Testing KP-ABE context with Key Manager" << endl;

  try {
    OpenABECryptoContext kpabe("KP-ABE");

    string pt1 = "hello world!", pt2 = "another hello!", pt3 = "this should fail!";
    string rpt1, rpt2, rpt3, ct1, ct2, ct3;

    kpabe.generateParams();

    map<string,string> keyBlobs;
    string tmp;
    vector<string> key_inputs = { "(attr1 or attr2) and attr3", "attr1 and attr2", "attr2 and attr3", "attr3 and attr4" };
    // generate keys and delete from context (we will load later)
    for(size_t i = 0; i < key_inputs.size(); i++) {
      const string keyID = "key"+to_string(i+1);
      cout << "Generate " << keyID << ": " << key_inputs[i] << endl;
      kpabe.keygen(key_inputs[i], keyID);
      kpabe.exportUserKey(keyID, tmp);
      keyBlobs[ keyID ] = tmp;
      // deleteKey() securely zeroizes the in-memory key
      // (src/keys/zkeystore.cpp) before removing it -- check its return
      // value rather than assert(), which would be compiled out under
      // NDEBUG and hide a failure to actually free the key slot.
      if (!kpabe.deleteKey(keyID)) {
        cerr << "FATAL: failed to delete key " << keyID << " after export." << endl;
        ShutdownOpenABE();
        return 1;
      }
    }

    // enable use of key manager
    kpabe.enableKeyManager("user1");
    kpabe.enableVerbose(); // more internal output to stdout -- dev/debug only,
                           // see docs/errors-and-diagnostics.md before
                           // enabling this in a production logging path

    map<string,string>::iterator it;
    // load the keystore with the generated keys
    for(it = keyBlobs.begin(); it != keyBlobs.end(); it++) {
        kpabe.importUserKey(it->first, it->second);
    }

    // encrypt
    kpabe.encrypt("|attr1|attr2", pt1, ct1);
    kpabe.encrypt("|attr3|attr4", pt2, ct2);
    // pt3 is deliberately tagged with attributes that no imported key's
    // policy satisfies, to demonstrate the search-miss failure path below.
    kpabe.encrypt("|attr4|attr5", pt3, ct3);

    // decrypt -- explicit fail-closed checks (never assert(); see
    // test_cp.cpp for why).
    bool result = kpabe.decrypt(ct1, rpt1);
    if (!result || pt1 != rpt1) {
      cerr << "FATAL: failed to recover message 1." << endl;
      ShutdownOpenABE();
      return 1;
    }
    cout << "Recovered message 1: " << rpt1 << endl;

    result = kpabe.decrypt(ct2, rpt2);
    if (!result || pt2 != rpt2) {
      cerr << "FATAL: failed to recover message 2." << endl;
      ShutdownOpenABE();
      return 1;
    }
    cout << "Recovered message 2: " << rpt2 << endl;

    // This is the ONE call in this example expected to fail: no imported
    // key's attributes satisfy ct3's tags, so the keystore-manager search
    // throws ZCryptoBoxException rather than returning false (see class
    // comment above). Catching it here and continuing is correct *only*
    // because this is the expected/demonstrated failure case -- do not
    // copy this catch-and-continue pattern for a real failure you have
    // not deliberately engineered.
    try {
      kpabe.decrypt(ct3, rpt3);
      cerr << "FATAL: expected decryption of message 3 to fail, but it "
              "succeeded -- this indicates a policy/attribute bug." << endl;
      ShutdownOpenABE();
      return 1;
    } catch (const oabe::ZCryptoBoxException& ex) {
      cout << "Correctly failed to recover message 3! (" << ex.what() << ")" << endl;
    }
  } catch (const oabe::ZCryptoBoxException &ex) {
    cerr << "OpenABE usage error: " << ex.what() << endl;
    ShutdownOpenABE();
    return 1;
  }

  ShutdownOpenABE();

  return 0;
}
