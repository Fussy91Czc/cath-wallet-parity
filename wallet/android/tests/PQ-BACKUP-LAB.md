# CATH offline wallet recovery test

Configure the wallet build with `-DCATH_WALLET_PQ_BACKUP_LAB=ON -DBUILD_TESTING=ON`, build `test-pq-backup`, then run `ctest -R offline-pq-backup --output-on-failure`. The option defaults to off. It builds a separate test executable and requires Qt 6 and OpenSSL 3.5 or newer with ML-DSA-65 available at runtime. The second test also requires an OpenSSL CLI with that algorithm.

The component generates a fresh ML-DSA-65 private key. It emits encrypted PKCS#8 DER using PBES2, PBKDF2-HMAC-SHA-256 with 600,000 iterations, a random 16-byte salt and AES-256-CBC. The recovery rehearsal uses a random 256-bit secret. The old CATH spend key and 25 words are never inputs.

The caller must independently retain the original SHA3-256 commitment to the raw 1,952-byte public key and the SHA-256 digest of the encrypted file. CBC alone does not authenticate a backup. Accepting both pins from the same untrusted file would defeat substitution detection. Restoration checks the file digest, exact encryption profile, and original owner. It returns a native OpenSSL key handle in memory. The test encrypts every private-key file, refuses to overwrite an existing backup, and checks a fresh signature with the recovered key.

The local export helper stages ciphertext in the selected directory and verifies its bytes before renaming it. Android document-provider URIs need a separate Qt/Storage Access Framework adapter and tests for interruption and readback. A wallet release also needs a design for trusted pin recovery after device loss, secure handling of a user's separate recovery secret, and an explicit successful restore before any funds can be moved.

## Private two-node interoperability test

Build `qt-lab2-backup-fixture` with the same option on Linux. Point the runner to the LAB2 source and compiled daemon and the project's CATH release QA source.

```sh
python3 -B tests/qt_lab2_nodes.py --fixture /path/to/qt-lab2-backup-fixture \
  --native-root /path/to/native-lab2 --daemon /path/to/cathd-regtest \
  --qa-root /path/to/cath-release-qa
```

The runner starts two offline nodes in a network namespace containing only loopback. The Qt fixture generates a disposable owner and exits. Its next process restores the encrypted file and signs a fixed 200-to-199 CATH rehearsal payment with a one-CATH fee. That signature is bound to the LAB2 genesis and miner-output index zero. Both nodes must agree on the confirmed bytes and reject another signed payment from the same output. The helper is separate from the wallet application.
