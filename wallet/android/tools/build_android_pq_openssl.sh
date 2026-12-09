#!/usr/bin/env bash
# Build the isolated arm64 cryptographic library used by the wallet's backup rehearsal.
set -euo pipefail
if [[ $# != 3 ]]; then
    echo "Usage: $0 LINUX_NDK_R26B OPENSSL_3_5_10_TARBALL NEW_OUTPUT_DIRECTORY" >&2
    exit 2
fi
export ANDROID_NDK_ROOT
ANDROID_NDK_ROOT=$(realpath "$1")
archive=$(realpath "$2")
output=$(realpath -m "$3")
expected=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
[[ -x "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/clang" ]]
printf '%s  %s\n' "$expected" "$archive" | sha256sum -c -
test ! -e "$output"
mkdir -p "$(dirname "$output")"
stage=$(mktemp -d "$(dirname "$output")/.cath-pq-openssl-XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
tar -xzf "$archive" -C "$stage"
mkdir "$stage/build"
export PATH="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH"
cd "$stage/build"
perl "$stage/openssl-3.5.10/Configure" android-arm64 -D__ANDROID_API__=26 \
    --prefix="$output" --libdir=lib no-shared no-tests no-apps no-docs no-ssl no-module no-engine no-dso -fPIC
make -j"${JOBS:-4}" build_generated
make -j"${JOBS:-4}" libcrypto.a
mkdir -p "$stage/ready/lib" "$stage/ready/include/openssl"
cp libcrypto.a "$stage/ready/lib/"
cp "$stage/openssl-3.5.10/include/openssl/"*.h "$stage/ready/include/openssl/"
cp include/openssl/*.h "$stage/ready/include/openssl/"
cp "$stage/openssl-3.5.10/LICENSE.txt" "$stage/ready/"
mv -T "$stage/ready" "$output"
