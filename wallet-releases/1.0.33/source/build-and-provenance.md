# Building the CATH Wallet 1.0.33 GUI source

The cross-platform GUI source lives in `wallet/android/` for historical reasons. This snapshot restores the full implementation used by the retained Linux and Android 1.0.33 builds. The older `README.md` and historical patch notes in that directory describe earlier milestones; use this guide for this source snapshot.

## Build boundary

The GUI and its tests build from this repository plus Qt, libsodium, OpenSSL and the platform toolchains. The production package also contains a separately built native CATH RPC runtime. Building the GUI does not rebuild or validate that runtime, produce an installable signed Android update, or reproduce a complete published package.

The existing public PQ release profile is fixed to height **4657**; staking remains **10000**. Source synchronization changes neither value nor consensus. Private PQ receipt support and combined-source spending are not introduced by this snapshot. The experimental chain-snapshot feature remains disabled in production.

## Linux source validation

Requirements: a C++17 compiler, CMake 3.21 or later, Ninja, Qt 6.5 or later with Quick, QuickControls2, Multimedia, Network and Test modules, libsodium development files, and OpenSSL 3.5 or later. The fresh source-completeness check used GCC 14.2.0, CMake 3.31.6, Ninja 1.12.1, Qt 6.8.2 and OpenSSL 3.5.7.

From a clean checkout, use dedicated build directories:

```bash
cmake -S wallet/android -B build/wallet-1.0.33 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCATH_LINUX_LEGACY=OFF \
  -DCATH_WALLET_PQ_MAINNET_CANDIDATE=ON \
  -DCATH_WALLET_PQ_MAINNET_RELEASE=ON \
  -DCATH_PQ_RELEASE_HEIGHT=4657 \
  -DCATH_EXPERIMENTAL_CHAIN_SNAPSHOT=OFF \
  -DBUILD_TESTING=ON

cmake --build build/wallet-1.0.33 --parallel 4 --target \
  cath-wallet test-walletrelease test-pq-policy \
  test-pq-migration-journal test-pq-migration-scan test-pq-payment-profile

ctest --test-dir build/wallet-1.0.33 --output-on-failure \
  -R '^(wallet-release-channels|pq-profile-policy|pq-migration-journal|pq-migration-scan|pq-profile-signatures)$'

cmake -S wallet/android/tests/public_migration_mock \
  -B build/public-migration-mock -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/public-migration-mock --parallel 4
ctest --test-dir build/public-migration-mock --output-on-failure
```

Use the tests in a dedicated development environment. The commands compile the GUI but do not launch it. No native RPC or wallet is needed by these selected suites; the migration mock explicitly replaces wallet/RPC dependencies with synthetic responses.

If the dependencies are outside system locations, provide `CMAKE_PREFIX_PATH` for Qt, `OPENSSL_ROOT_DIR` and `SODIUM_INCLUDE_DIR`/`SODIUM_LIBRARY`. Those paths are build inputs, not values to copy from another developer's machine.

## Published low-ABI Linux build

The retained build that supplies the released Ubuntu 22.04 and AppImage GUI used a Debian 11 build root, Qt 6.7.3, a separate OpenSSL 3.5 static installation, and the same production flags above. Its GUI SHA-256 is:

```text
ee929eeb70ac71c6b863375df62280e1908b33e36c7e57341bc96e77ae13a29a
```

Legacy Debian 11 uses the `CATH_LINUX_LEGACY=ON` build to select its update channel. Do not silently substitute the default AppImage-channel binary into that package. Runtime libraries and the native RPC have their own package hashes and release qualification.

The source manifest identifies a retained build input snapshot and was compared byte for byte with the actual Android 1.0.33 build-source directory. A historical immutable source commit was not embedded by the original build process. The fresh build here proves the snapshot can compile with the stated host toolchain; it does not prove deterministic regeneration of the old published binary. Future releases should record the source commit, complete toolchain and dependency manifests before packaging.

## Android

The exact Android and Linux build-source trees were compared across all 615 paths and are identical. Android additionally needs the Qt Android toolchain, SDK/NDK/JDK, the verified ARM64 native RPC, the correct OpenSSL libraries and the optional verified embedded native node. Existing CMake inputs include:

```text
CATH_ANDROID_WALLET_ENGINE
CATH_ANDROID_OPENSSL_DIR
CATH_ANDROID_PQ_OPENSSL_ROOT
CATH_ANDROID_EMBEDDED_NODE
```

Source version is `1.0.33`; Android version code is `133`. An in-place update must retain package name `eu.lajkto.cathwallet` and the original publisher signing identity. No signing secret belongs in the source tree. Runtime upgrade tests and publisher-signature verification are separate release gates; this source build check does not stand in for them.

## Licensing and included resources

Keep `LICENSE`, `LICENSE-UPSTREAM.txt`, `LICENSES.md` and component notices. Vendored QR code sources and the Android ZXing JAR were already present in the pinned public 1.0.27 source archive; their notices are retained. The source manifest also records the binary QM translations and notification WAV. This snapshot includes no private wallet or production-server backup.
