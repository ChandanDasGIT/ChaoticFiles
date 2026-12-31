#!/usr/bin/env bash
# Builds dist/ChaoticFiles-<version>-arm64.apk and signs it. Phones only install an update signed with the same key.
#
# Usage:  ./packaging/build-apk.sh 1.0
# Needs:  QT_ANDROID        Qt for Android, such as ~/Qt/6.11.2/android_arm64_v8a
#         QT_HOST_PATH      the same version of Qt for this computer
#         ANDROID_SDK_ROOT, ANDROID_NDK_ROOT, and a JDK
#         ANDROID_KEYSTORE_BASE64, ANDROID_KEYSTORE_PASSWORD, ANDROID_KEY_ALIAS   (without them it stays unsigned)
set -euo pipefail

VERSION="${1:?usage: $0 <version>   for example: $0 1.0}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
BUILD="$ROOT/build-apk"
TOOLS="$ANDROID_SDK_ROOT/build-tools/36.0.0"
mkdir -p dist

cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$QT_ANDROID/lib/cmake/Qt6/qt.toolchain.cmake" -DQT_HOST_PATH="$QT_HOST_PATH" \
  -DANDROID_SDK_ROOT="$ANDROID_SDK_ROOT" -DANDROID_NDK_ROOT="$ANDROID_NDK_ROOT" \
  -DANDROID_PLATFORM=android-30 -DQT_ANDROID_ABIS=arm64-v8a
cmake --build "$BUILD" --target apk

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
"$TOOLS/zipalign" -f -P 16 4 "$BUILD/android-build/appChaoticFiles.apk" "$work/aligned.apk"

for format in jpeg gif svg webp tiff; do
  if ! unzip -Z1 "$work/aligned.apk" | grep -c "imageformats_q${format}_" > /dev/null; then
    echo "The app cannot show $format pictures: Qt's module for them is missing." >&2
    exit 1
  fi
done

built="$("$TOOLS/aapt2" dump badging "$work/aligned.apk" | sed -n "s/^package:.* versionName='\([^']*\)'.*/\1/p")"
if [ "$built" != "$VERSION" ]; then
  echo "The app is version $built, not $VERSION: change it in CMakeLists.txt." >&2
  exit 1
fi

if [ -z "${ANDROID_KEYSTORE_BASE64:-}" ]; then
  echo "No signing key: not signed."
  cp "$work/aligned.apk" "dist/ChaoticFiles-$VERSION-arm64-unsigned.apk"
  exit 0
fi
printf '%s' "$ANDROID_KEYSTORE_BASE64" | base64 -d > "$work/release.p12"
"$TOOLS/apksigner" sign --v4-signing-enabled false --ks "$work/release.p12" --ks-key-alias "$ANDROID_KEY_ALIAS" --ks-pass env:ANDROID_KEYSTORE_PASSWORD \
  --out "dist/ChaoticFiles-$VERSION-arm64.apk" "$work/aligned.apk"

# Signed by any other key, every phone would refuse it, so that stops here.
found="$("$TOOLS/apksigner" verify --print-certs "dist/ChaoticFiles-$VERSION-arm64.apk" | sed -n 's/^Signer #1 certificate SHA-256 digest: //p')"
if [ "$found" != "$(tr -d '[:space:]' < packaging/android-certificate.txt)" ]; then
  echo "This signing key does not match packaging/android-certificate.txt." >&2
  rm -f "dist/ChaoticFiles-$VERSION-arm64.apk"
  exit 1
fi
echo "Signed with $found"
