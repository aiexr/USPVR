#!/usr/bin/env bash
# NativeActivity has no Java or Dex payload. Package just the arm64 libraries and chart.
set -euo pipefail
cd "$(dirname "$0")"
sdk=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}}
ndk=${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}
tools="$sdk/build-tools/35.0.0"
export PATH="$sdk/cmake/3.22.1/bin:$PATH"
version=1.1.49
aar="build/openxr-$version.aar"
mkdir -p build/{xr,assets/licenses,lib/arm64-v8a}
if [[ ! -f "$aar" ]]; then
    curl -fLsS "https://repo.maven.apache.org/maven2/org/khronos/openxr/openxr_loader_for_android/$version/openxr_loader_for_android-$version.aar" -o "$aar.tmp"
    mv "$aar.tmp" "$aar"
fi
echo "9a731db8a21bfc5c4be47c8862a508a2e4db3d7167062dc65683cedf7563f0cd  $aar" | shasum -a 256 -c -
unzip -qo "$aar" 'jni/arm64-v8a/*' 'prefab/modules/headers/*' 'META-INF/LICENSE' -d build/xr

cmake -S . -B build/android -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-32 -DANDROID_STL=c++_static \
    -DXR_DIR="$PWD/build/xr"
cmake --build build/android
cp build/xr/jni/arm64-v8a/libopenxr_loader.so build/lib/arm64-v8a/
"$ndk"/toolchains/llvm/prebuilt/*/bin/llvm-strip --strip-unneeded \
    -o build/lib/arm64-v8a/libuscvr.so build/android/libuscvr.so
cp Afterglow.ksh build/assets/
java -Djava.awt.headless=true FontAtlas.java ../bin/fonts/settings/NotoSans-Regular.ttf build/assets/type.bin
cp Noto-OFL.txt build/assets/licenses/
cp ../LICENSE.md build/assets/licenses/USC.txt
head -n 15 ../Shared/include/Shared/Timer.hpp > build/assets/licenses/Timer.txt
head -n 20 ../Shared/src/UTF8.cpp > build/assets/licenses/UTF8.txt
head -n 28 ../third_party/nlohmann_json/json.hpp > build/assets/licenses/JSON.txt
cp build/xr/META-INF/LICENSE build/assets/licenses/OpenXR.txt
cp "$ndk/sources/android/native_app_glue/NOTICE" build/assets/licenses/native_app_glue.txt
cp "$ndk/NOTICE.toolchain" build/assets/licenses/
"$tools/aapt2" compile --dir res -o build/resources.zip
"$tools/aapt2" link -I "$sdk/platforms/android-36/android.jar" --manifest AndroidManifest.xml \
    -A build/assets -o build/base.apk build/resources.zip
(cd build && zip -q base.apk lib/arm64-v8a/{libopenxr_loader,libuscvr}.so)
"$tools/zipalign" -f 4 build/base.apk build/aligned.apk
key="${HOME}/.android/debug.keystore"
if [[ ! -f "$key" ]]; then
    key="$PWD/build/test.keystore"
    if [[ ! -f "$key" ]]; then
        keytool -genkeypair -keystore "$key" -alias androiddebugkey -storepass android \
            -keypass android -keyalg RSA -validity 10000 -dname "CN=Android Debug"
    fi
fi
"$tools/apksigner" sign --ks "$key" --ks-key-alias androiddebugkey --ks-pass pass:android \
    --out build/USC-VR.apk build/aligned.apk
"$tools/apksigner" verify --verbose build/USC-VR.apk
echo "$PWD/build/USC-VR.apk"
