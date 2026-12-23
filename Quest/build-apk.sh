#!/usr/bin/env bash
# Native OpenXR game with a small Android service for song files and decoding.
set -euo pipefail
cd "$(dirname "$0")"
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}}
ndk=${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}
tools="$sdk/build-tools/35.0.0"
export PATH="$sdk/cmake/3.22.1/bin:$PATH"
version=1.1.49
aar="build/openxr-$version.aar"
[[ $# -le 1 ]] || { echo "Usage: $0 [--release]" >&2; exit 2; }
case "${1:-}" in
    "") output=USP-VR.apk ;;
    --release)
        : "${USCVR_KEYSTORE:?Set the absolute path to your release keystore}"
        : "${USCVR_KEY_ALIAS:?Set the release key alias}"
        [[ "$USCVR_KEYSTORE" = /* && -f "$USCVR_KEYSTORE" ]] || exit 1
        output=USP-VR-release.apk ;;
    *) echo "Usage: $0 [--release]" >&2; exit 2 ;;
esac
mkdir -p build
stage=$(mktemp -d "$PWD/build/package.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage"/{assets/licenses,lib/arm64-v8a}
if [[ ! -f "$aar" ]]; then
    curl -fLsS "https://repo.maven.apache.org/maven2/org/khronos/openxr/openxr_loader_for_android/$version/openxr_loader_for_android-$version.aar" -o "$aar.tmp"
    mv "$aar.tmp" "$aar"
fi
echo "9a731db8a21bfc5c4be47c8862a508a2e4db3d7167062dc65683cedf7563f0cd  $aar" | shasum -a 256 -c -
unzip -qo "$aar" 'jni/arm64-v8a/*' 'prefab/modules/headers/*' 'META-INF/LICENSE' -d "$stage/xr"

# Build the decoder from the Xiph releases, checking both source and notices.
mkdir -p build/xiph
fetch_codec() {
    local name=$1 version=$2 checksum=$3 archive="build/xiph/lib$1-$2.tar.gz"
    if [[ ! -f "$archive" ]]; then
        /usr/bin/curl -fLsS --retry 2 "https://downloads.xiph.org/releases/$name/lib$name-$version.tar.gz" -o "$archive.tmp"
        mv "$archive.tmp" "$archive"
    fi
    echo "$checksum  $archive" | shasum -a 256 -c -
    tar xzf "$archive" -C build/xiph
    cmp "build/xiph/lib$name-$version/COPYING" "licenses/lib$name.txt"
}
fetch_codec ogg 1.3.6 83e6704730683d004d20e21b8f7f55dcb3383cdf84c0daedf30bde175f774638
fetch_codec vorbis 1.3.7 0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab

cmake -S . -B build/android -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-32 -DANDROID_STL=c++_static \
    -DXR_DIR="$stage/xr"
cmake --build build/android
lib="$stage/lib/arm64-v8a"
cp "$stage/xr/jni/arm64-v8a/libopenxr_loader.so" "$lib/"
"$ndk"/toolchains/llvm/prebuilt/*/bin/llvm-strip --strip-unneeded \
    -o "$lib/libuscvr.so" build/android/libuscvr.so
gzip -dc readings.tsv.gz > "$stage/assets/readings.tsv"
cp {Elise,Switchyard,Undertow}.{ksh,pcm} "$stage/assets/"
mkdir -p "$stage"/{classes,dex}
platform="$sdk/platforms/android-36/android.jar"
javac --release 11 -cp "$platform" -d "$stage/classes" Romaji.java SongFiles.java SongActivity.java
"$tools/d8" --min-api 32 --lib "$platform" --output "$stage/dex" "$stage"/classes/dev/uscvr/rhythm/*.class
cp "$stage/dex/classes.dex" "$stage/"
java -Djava.awt.headless=true FontAtlas.java fonts/ChakraPetch-Medium.ttf fonts/RussoOne-Regular.ttf ../bin/fonts/NotoSansCJKjp-Regular.otf "$stage/assets/type.bin"
notices="$stage/assets/licenses"
cmp "$stage/xr/META-INF/LICENSE" licenses/Apache-2.0.txt
cmp "$ndk/sources/android/native_app_glue/NOTICE" licenses/native_app_glue.txt
cp ../LICENSE.md ../THIRD_PARTY_NOTICES.md licenses/*.txt "$notices/"
cp "$ndk"/{NOTICE,NOTICE.toolchain} "$notices/"
"$tools/aapt2" compile --dir res -o "$stage/resources.zip"
"$tools/aapt2" link -I "$sdk/platforms/android-36/android.jar" --manifest AndroidManifest.xml \
    -A "$stage/assets" -o "$stage/base.apk" "$stage/resources.zip"
(cd "$stage" && zip -q base.apk classes.dex lib/arm64-v8a/{libopenxr_loader,libuscvr}.so)
"$tools/zipalign" -P 16 4 "$stage/base.apk" "$stage/aligned.apk"
python3 verify-apk.py "$stage/aligned.apk"
if [[ "${1:-}" == --release ]]; then
    # apksigner prompts locally. Never pass release passwords on the command line.
    signing=(--ks "$USCVR_KEYSTORE" --ks-key-alias "$USCVR_KEY_ALIAS")
else
    key="${HOME}/.android/debug.keystore"
    if [[ ! -f "$key" ]]; then
        key="$PWD/build/test.keystore"
        if [[ ! -f "$key" ]]; then
            keytool -genkeypair -keystore "$key" -alias androiddebugkey -storepass android \
                -keypass android -keyalg RSA -validity 10000 -dname "CN=Android Debug"
        fi
    fi
    signing=(--ks "$key" --ks-key-alias androiddebugkey --ks-pass pass:android)
fi
"$tools/apksigner" sign "${signing[@]}" --v4-signing-enabled false \
    --out "$stage/signed.apk" "$stage/aligned.apk"
"$tools/apksigner" verify --verbose --print-certs "$stage/signed.apk" > "$stage/signature"
if [[ "${1:-}" == --release ]] && grep -qi 'Android Debug' "$stage/signature"; then
    echo "Refusing a debug certificate for release" >&2
    exit 1
fi
"$tools/zipalign" -c -P 16 4 "$stage/signed.apk"
# Older builds produced an incremental-install signature for a different APK.
rm -f "build/$output.idsig"
mv "$stage/signed.apk" "build/$output"
echo "$PWD/build/$output"
