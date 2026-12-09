# CATH Wallet 1.0.33 source snapshot

The complete cross-platform GUI source is tracked in [`wallet/android`](../../../wallet/android). The manifest identifies all **615 files (9,364,655 bytes)** retained by the Linux and Android 1.0.33 builds; the two source trees were compared byte for byte and are identical.

## Build and verification

- [Build instructions and provenance limits](build-and-provenance.md)
- [Complete source manifest](source-manifest.json)
- [Source checksums](SOURCE-SHA256SUMS.txt)
- [Fresh build and seven passing test suites](validation.json)

From the repository root, verify this version's source snapshot without executing the wallet:

```sh
python3 wallet-releases/1.0.33/source/verify-source-snapshot.py . \
  wallet-releases/1.0.33/source/source-manifest.json
```

This version-specific manifest belongs to the source-sync commit. Later source changes should record their own source manifest rather than alter this historical evidence.

## Scope

The previous GitHub mirror contained 267 GUI files. This synchronization adds or updates 386 files and reuses 229 unchanged Git blobs; it removes no source file. The pinned public 1.0.27 source archive already contains 592 files of the full implementation. Against that public archive, this snapshot has 57 added or changed files. All 12 license files are retained.

The new or changed binary resources are the ZXing JAR, a notification WAV and two QM translations. The JAR and WAV match the already public source archive. Source paths and content were reviewed for private keys, credentials, wallets and production backups; no such private material was included. Synthetic constants in unit tests remain explicitly test data.

The actual GUI target compiled with GCC 14.2.0, Qt 6.8.2 and OpenSSL 3.5.7. Seven selected test suites passed in an isolated user/network namespace. This proves source completeness and buildability with that toolchain. It does **not** prove byte-for-byte regeneration of earlier published binaries, clear the Debian 13 security finding, or qualify an Android/Windows installation.

The native RPC is a separately built and packaged runtime. It is not included here. Existing production PQ activation remains at height 4657 and staking at 10000; neither is changed by this source synchronization. Private PQ receipt support and combined-source spending are not enabled.
