#!/usr/bin/env bash
# CATH Wallet macOS application assembly, local QA only.
set -euo pipefail
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
usage() { printf 'Usage: %s [--preflight] <wallet-source-dir> <official-native-1.2.0-source.zip> <new-qa-output-dir>\n' "$0"; }
mode=build; if [[ "${1:-}" == --preflight ]]; then mode=preflight; shift; fi
[[ $# == 3 ]] || { usage >&2; exit 2; }
wallet="$(cd "$1" && pwd -P)" || die "Wallet source unavailable"
native_zip="$(cd "$(dirname "$2")" && pwd -P)/$(basename "$2")"
output="$3"
[[ -f "$wallet/CMakeLists.txt" && -f "$wallet/NativePage.qml" ]] || die "Expected existing CATH wallet source"
grep -qxF "project(CathWallet VERSION 1.0.27 LANGUAGES C CXX ASM)" "$wallet/CMakeLists.txt" || die "Expected reviewed CATH Wallet 1.0.27 source"
[[ -f "$native_zip" ]] || die "Native source zip unavailable"
native_hash=d74fa92f937cce4743b476356c5c7527027616b83f18b3e8dd5d1c681fe3680b
got_hash="$(shasum -a 256 "$native_zip" | awk '{print $1}')"
[[ "$got_hash" == "$native_hash" ]] || die "Native source SHA-256 mismatch; cannot continue"
tool_dir="$(cd "$(dirname "$0")" && pwd -P)"
# Bind the extracted source tree to its exact public release archive.
: "${CATH_PUBLIC_WALLET_ARCHIVE:?Set the exact official public 1.0.27 source archive}"
[[ "$(shasum -a 256 "$CATH_PUBLIC_WALLET_ARCHIVE" | awk '{print $1}')" == d1beeb0f4235c7132fdb0168ba6c296bb52fc646bab28dfb1296d86b6dcd7cbf ]] || die "Public wallet archive SHA-256 mismatch"
python3 "$tool_dir/verify_public_tree.py" "$CATH_PUBLIC_WALLET_ARCHIVE" "$wallet"
[[ "$mode" != preflight ]] || exit 0
[[ "$(uname -s)" == Darwin ]] || die "Apple Xcode/macOS runner required; Linux/Windows cannot validate a Mac package"
arch="$(uname -m)"; [[ "$arch" == arm64 || "$arch" == x86_64 ]] || die "Unknown macOS architecture"
if [[ "$arch" == x86_64 && "$(sysctl -in sysctl.proc_translated 2>/dev/null || true)" == 1 ]]; then die "Intel package requires a real Intel runner, not Rosetta"; fi
[[ "${CATH_DISPOSABLE_QA_ACCOUNT:-}" == YES ]] || die "Run only in disposable CI without real wallet data, secrets, or release credentials"
[[ ! -e "$output" && ! -L "$output" ]] || die "Output must be a new directory"
for t in cmake ninja brew python3 xcrun codesign otool install_name_tool lipo unzip; do command -v "$t" >/dev/null || die "Missing prerequisite: $t"; done
xcrun --find clang >/dev/null || die "Xcode/Command Line Tools not ready"
: "${QT_MAC_PREFIX:?Use the exact architecture-matched Qt toolchain (Qt 6.8.2 expected)}"
[[ -x "$QT_MAC_PREFIX/bin/macdeployqt" ]] || die "Missing Qt macdeployqt"
[[ -x "$QT_MAC_PREFIX/bin/qmake" && "$("$QT_MAC_PREFIX/bin/qmake" -query QT_VERSION)" == 6.8.2 ]] || die "Pin Qt 6.8.2 for the macOS 15 smoke lane"
: "${CATH_MACOS_DEPLOYMENT_TARGET:?Set an explicit deployment target verified against the runner and QtSdk}"
[[ "$CATH_MACOS_DEPLOYMENT_TARGET" =~ ^[0-9]+\.[0-9]+$ ]] || die "Invalid deployment target"
openssl_prefix="${OPENSSL_PREFIX:-$(brew --prefix openssl@3)}"
sodium_prefix="${SODIUM_PREFIX:-$(brew --prefix libsodium)}"
brew_prefix="$(brew --prefix)"
[[ -x "$openssl_prefix/bin/openssl" && -r "$openssl_prefix/include/openssl/evp.h" ]] || die "No compatible OpenSSL SDK"
"$openssl_prefix/bin/openssl" version | awk '{split($2,v,"."); exit !($1=="OpenSSL" && v[1]==3 && v[2]>=5)}' || die "Existing public PQ support requires OpenSSL 3.5+"
[[ -f "$sodium_prefix/lib/libsodium.a" && -r "$sodium_prefix/include/sodium.h" ]] || die "Missing existing libsodium SDK"
mkdir -m 700 -- "$output"; output="$(cd "$output" && pwd -P)"
mkdir -m 700 "$output/native-src"; unzip -q "$native_zip" -d "$output/native-src"
jobs="${CATH_BUILD_JOBS:-2}"; [[ "$jobs" =~ ^[1-9][0-9]?$ ]] || die "Invalid compile job count"
common=(-G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=$arch" "-DCMAKE_OSX_DEPLOYMENT_TARGET=$CATH_MACOS_DEPLOYMENT_TARGET" "-DOPENSSL_ROOT_DIR=$openssl_prefix" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DCMAKE_EXE_LINKER_FLAGS=-Wl,-headerpad_max_install_names" "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-headerpad_max_install_names")
cmake -S "$output/native-src" -B "$output/native-build" "${common[@]}" \
  -DCATH_NETWORK=mainnet -DCATH_PQ_PREACTIVATION=ON -DCATH_PQ_MAINNET_RELEASE=ON -DCATH_PQ_RELEASE_HEIGHT=4657 \
  "-DUNBOUND_INCLUDE_DIR=${CATH_UNBOUND_PREFIX:?Set verified Unbound prefix}/include" "-DUNBOUND_LIBRARIES=$CATH_UNBOUND_PREFIX/lib/libunbound.dylib" \
  -DARCH=default -DBUILD_TESTS=OFF -DSTATIC=OFF "-DCMAKE_PREFIX_PATH=$brew_prefix"
cmake --build "$output/native-build" --target wallet_rpc_server daemon --parallel "$jobs"
rpc="$(find "$output/native-build" -type f -name cath-wallet-rpc-regtest -print -quit)"
daemon="$(find "$output/native-build" -type f -name cathd-regtest -print -quit)"
[[ -x "$rpc" && -x "$daemon" ]] || die "Expected native build targets not found"
for exe in "$rpc" "$daemon"; do lipo "$exe" -verify_arch "$arch"; done
[[ "$("$daemon" --version)" == "CATH Native 1.2.0 (mainnet)" ]] || die "Native daemon version/network mismatch"
cmake -S "$wallet" -B "$output/wallet-build" "${common[@]}" \
  "-DCMAKE_PREFIX_PATH=$QT_MAC_PREFIX;$brew_prefix" "-DSODIUM_INCLUDE_DIR=$sodium_prefix/include" "-DSODIUM_LIBRARY=$sodium_prefix/lib/libsodium.a" \
  -DCATH_WALLET_PQ_MAINNET_CANDIDATE=ON -DCATH_WALLET_PQ_MAINNET_RELEASE=ON -DCATH_PQ_RELEASE_HEIGHT=4657 \
  -DCATH_WALLET_PQ_MIGRATION_LAB=OFF -DCATH_WALLET_PQ_STAKE_LAB=OFF -DBUILD_TESTING=ON
cmake --build "$output/wallet-build" --parallel "$jobs"
QT_QUICK_BACKEND=software ctest --no-tests=error --test-dir "$output/wallet-build" --output-on-failure -R 'pq-profile-policy|pq-profile-signatures|desktop-address-qr-roundtrip|encrypted-pq-wallet-setup|wallet-release-channels|^layout-'
orig="$(find "$output/wallet-build" -type d -name cath-wallet.app -print -quit)"
[[ -x "$orig/Contents/MacOS/cath-wallet" ]] || die "Wallet target bundle not found"
app="$output/CATH Wallet QA.app"; ditto "$orig" "$app"
install -m 755 "$rpc" "$app/Contents/MacOS/cath-wallet-rpc"
# Retain the checked daemon as diagnostic tool only: the current wallet has no
# signed Mac node provider. Do not silently advertise a full node or explorer.
mkdir "$output/native-node-diagnostic"; install -m 755 "$daemon" "$output/native-node-diagnostic/cathd"
PLIST="$app/Contents/Info.plist"
/usr/libexec/PlistBuddy -c 'Set :CFBundleIdentifier eu.lajkto.cathwallet.qa' "$PLIST" || /usr/libexec/PlistBuddy -c 'Add :CFBundleIdentifier string eu.lajkto.cathwallet.qa' "$PLIST"
/usr/libexec/PlistBuddy -c 'Set :CFBundleShortVersionString 1.0.27' "$PLIST" || /usr/libexec/PlistBuddy -c 'Add :CFBundleShortVersionString string 1.0.27' "$PLIST"
plutil -lint "$PLIST"
mkdir -p "$app/Contents/Resources"
for license in LICENSE LICENSES.md LICENSE-UPSTREAM.txt; do
  test -r "$wallet/$license"; install -m 644 "$wallet/$license" "$app/Contents/Resources/$license"
done
# The verified wallet has no QtSql linkage or QML LocalStorage. Omit unused
# drivers only from this job's disposable Qt SDK before macdeployqt scans it.
if otool -arch "$arch" -L "$app/Contents/MacOS/cath-wallet" | grep 'QtSql'; then
  die "QtSql is required; cannot omit the SQL drivers"
fi
if grep -R -En 'QtQuick[.]LocalStorage|Qt6::Sql|QtSql|QSql(Database|Query)' --include='*.cpp' --include='*.h' --include='*.qml' --include='CMakeLists.txt' "$wallet"; then
  die "Wallet source appears to use SQL drivers; review packaging policy"
fi
if [[ -d "$QT_MAC_PREFIX/plugins/sqldrivers" ]]; then
  mv "$QT_MAC_PREFIX/plugins/sqldrivers" "$output/unused-qt-sqldrivers"
fi
"$QT_MAC_PREFIX/bin/macdeployqt" "$app" "-qmldir=$wallet" "-executable=$app/Contents/MacOS/cath-wallet-rpc" -always-overwrite
[[ ! -e "$app/Contents/PlugIns/sqldrivers" ]] || die "Unexpected packaged SQL drivers"
python3 "$tool_dir/relocate_deps.py" "$app" "$arch" "$brew_prefix" "$QT_MAC_PREFIX" | tee "$output/mach-o-audit.log"
# Ad-hoc nested signing is suitable for disposable local QA only, NOT release signing.
codesign --force --deep --sign - "$app"
codesign --verify --strict --deep --verbose=2 "$app"
for exe in "$app/Contents/MacOS/cath-wallet" "$app/Contents/MacOS/cath-wallet-rpc"; do lipo "$exe" -verify_arch "$arch"; done
# --version exits before opening a wallet; use a throwaway macOS account for GUI QA.
"$app/Contents/MacOS/cath-wallet" --version | tee "$output/wallet-version.txt"
grep -qF 1.0.27 "$output/wallet-version.txt" || die "Unexpected wallet version"
"$app/Contents/MacOS/cath-wallet-rpc" --version | tee "$output/native-wallet-rpc-version.txt"
grep -qxF "CATH Native 1.2.0 (mainnet)" "$output/native-wallet-rpc-version.txt" || die "Unexpected wallet RPC version/network"
dittopack="$output/CATH-Wallet-1.0.27-macOS-$arch-QA.zip"
ditto -c -k --sequesterRsrc --keepParent "$app" "$dittopack"
(cd "$output" && shasum -a 256 "$(basename "$dittopack")" > SHA256SUMS.txt)
printf 'Local QA only. No Developer ID/notarization or native Mac node/updater claimed.\n'
