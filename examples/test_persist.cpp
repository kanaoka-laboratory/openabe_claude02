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
/// \brief  Production-oriented example: persist CP-ABE master public
///         parameters, master secret parameters, and a user key to disk,
///         then reload them into separate contexts (simulating separate
///         authority / encryptor / decryptor processes) and complete an
///         encrypt/decrypt round trip.
///
/// Classification: Production-oriented example (see examples/README.md).
///
/// IMPORTANT (see docs/key-and-state-management.md): OpenABECryptoContext's
/// exportUserKey()/exportSecretParams() return PLAINTEXT key bytes
/// (base64-encoded only, never encrypted) -- there is no password
/// parameter anywhere in this API. This example is the reference pattern
/// for the *minimum* mitigation available without adding your own
/// encryption-at-rest layer: create key files with O_CREAT|O_EXCL so
/// there is no window where the file exists with default/world-readable
/// permissions, restrict them to 0600 before any data is written, and
/// verify the resulting mode. This is NOT the same as encryption at
/// rest -- anyone who can read the file as its owner (or root) still
/// reads the real secret key.
///

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <openabe/openabe.h>
#include <openabe/zsymcrypto.h>

using namespace std;
using namespace oabe;
using namespace oabe::crypto;

namespace {

// Writes `data` to a brand-new file at `path` with owner-only (0600)
// permissions, with no window during which the file is more permissive.
// Fails closed: throws std::runtime_error on any error, including if the
// file already exists (O_EXCL) -- callers should use a fresh temporary
// directory per run rather than fixed filenames, exactly as this example
// does, to keep that guarantee meaningful.
void writeSecretFile(const string &path, const string &data) {
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (fd < 0) {
    throw runtime_error("writeSecretFile: open(" + path + ") failed: " +
                         strerror(errno));
  }
  // Belt-and-suspenders: some platforms' open() umask handling can widen
  // the requested mode, so set it explicitly too.
  if (fchmod(fd, 0600) != 0) {
    int err = errno;
    close(fd);
    throw runtime_error("writeSecretFile: fchmod(" + path + ") failed: " +
                         string(strerror(err)));
  }
  ssize_t written = write(fd, data.data(), data.size());
  if (written < 0 || static_cast<size_t>(written) != data.size()) {
    int err = errno;
    close(fd);
    throw runtime_error("writeSecretFile: short/failed write to " + path +
                         ": " + string(strerror(err)));
  }
  if (close(fd) != 0) {
    throw runtime_error("writeSecretFile: close(" + path + ") failed: " +
                         string(strerror(errno)));
  }

  // Verify the permission bits actually landed as expected -- do not
  // trust that the requested mode was honored (e.g. restrictive mount
  // options, unusual filesystems).
  struct stat st;
  if (stat(path.c_str(), &st) != 0) {
    throw runtime_error("writeSecretFile: stat(" + path + ") failed: " +
                         string(strerror(errno)));
  }
  if ((st.st_mode & 0777) != 0600) {
    throw runtime_error("writeSecretFile: " + path +
                         " ended up with unexpected permissions (not 0600) "
                         "-- refusing to proceed with a key file that may "
                         "be readable by other local users.");
  }
}

string readFile(const string &path) {
  ifstream in(path, ios::binary);
  if (!in) {
    throw runtime_error("readFile: could not open " + path);
  }
  ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// Best-effort cleanup of the temporary directory this example creates.
// Removes exactly the fixed set of files this program itself writes
// (no shelling out, no wildcard expansion) and then the now-empty
// directory. Failures here are reported but do not change the process's
// exit code -- this is cleanup, not the operation under test.
void cleanupDir(const string &dir) {
  if (dir.empty()) return;
  static const char *knownFiles[] = {
      "/mpk.blob", "/msk.blob", "/alice.key", "/message.ct"};
  for (const char *suffix : knownFiles) {
    unlink((dir + suffix).c_str()); // ignore errors: file may not exist yet
  }
  if (rmdir(dir.c_str()) != 0) {
    cerr << "warning: cleanup of temporary directory " << dir
         << " may not have fully succeeded; remove it manually." << endl;
  }
}

} // namespace

int main(int argc, char **argv) {

  InitializeOpenABE();

  // A fresh, uniquely-named, process-private directory so O_CREAT|O_EXCL
  // above can never collide with a pre-existing file left by a previous
  // run or another user.
  char dirTemplate[] = "/tmp/openabe_persist_XXXXXX";
  char *dirResult = mkdtemp(dirTemplate);
  if (dirResult == nullptr) {
    cerr << "FATAL: could not create a temporary key directory: "
         << strerror(errno) << endl;
    ShutdownOpenABE();
    return 1;
  }
  string keyDir(dirResult);
  cout << "Using temporary key directory: " << keyDir << endl;

  const string mpkPath = keyDir + "/mpk.blob";
  const string mskPath = keyDir + "/msk.blob";      // Authority-only; never distributed
  const string aliceKeyPath = keyDir + "/alice.key"; // Sent only to Alice's decryptor process
  const string ctPath = keyDir + "/message.ct";

  try {
    // ---- Authority phase (run once; only this scope ever touches MSK) ----
    {
      OpenABECryptoContext authority("CP-ABE");
      authority.generateParams();
      authority.keygen("|role:doctor|dept:cardiology", "alice");

      string mpk, msk, aliceKeyBlob;
      authority.exportPublicParams(mpk);
      authority.exportSecretParams(msk);
      authority.exportUserKey("alice", aliceKeyBlob);

      writeSecretFile(mpkPath, mpk);
      writeSecretFile(mskPath, msk);
      writeSecretFile(aliceKeyPath, aliceKeyBlob);

      cout << "Authority: wrote MPK, MSK, and Alice's key to disk "
              "(0600 permissions verified)." << endl;
    } // authority context destroyed here -- MSK is not touched again below

    // ---- Encryptor phase (separate context; only ever loads MPK) ----
    string ciphertext;
    {
      OpenABECryptoContext encryptor("CP-ABE");
      string mpk = readFile(mpkPath);
      encryptor.importPublicParams(mpk);

      string plaintext = "patient record contents";
      encryptor.encrypt("role:doctor and dept:cardiology", plaintext, ciphertext);
      // Ciphertext confidentiality does not depend on file permissions,
      // but writing it with the same helper costs nothing and avoids
      // accidentally making it world-writable.
      writeSecretFile(ctPath, ciphertext);
      cout << "Encryptor: encrypted message under policy "
              "'role:doctor and dept:cardiology'." << endl;
    }

    // ---- Decryptor phase (separate context; only ever loads MPK + Alice's key) ----
    {
      OpenABECryptoContext decryptor("CP-ABE");
      string mpk = readFile(mpkPath);
      string aliceKeyBlob = readFile(aliceKeyPath);
      string ct = readFile(ctPath);

      decryptor.importPublicParams(mpk);
      decryptor.importUserKey("alice", aliceKeyBlob);

      string recovered;
      bool ok = decryptor.decrypt("alice", ct, recovered);
      if (!ok) {
        cerr << "FATAL: decryption failed after round-tripping keys/"
                "parameters through disk." << endl;
        cleanupDir(keyDir);
        ShutdownOpenABE();
        return 1;
      }
      if (recovered != "patient record contents") {
        cerr << "FATAL: recovered plaintext does not match what was "
                "encrypted." << endl;
        cleanupDir(keyDir);
        ShutdownOpenABE();
        return 1;
      }
      cout << "Decryptor: recovered message after full export/import "
              "round trip: " << recovered << endl;
    }

  } catch (const std::exception &ex) {
    cerr << "FATAL: " << ex.what() << endl;
    cleanupDir(keyDir);
    ShutdownOpenABE();
    return 1;
  }

  // In a real deployment, MSK and the user key file would persist under
  // access control appropriate to their owner (the Authority, and Alice,
  // respectively) rather than being deleted -- this example cleans up
  // only because it deliberately created a throwaway temporary directory
  // for demonstration/test purposes.
  cleanupDir(keyDir);

  ShutdownOpenABE();
  return 0;
}
