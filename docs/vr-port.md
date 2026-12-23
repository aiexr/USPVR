# Build USP VR

## Standalone Quest build

On macOS or Ubuntu, install a C++ compiler, CMake 3.18 or newer, Python 3.9 or newer, JDK 21 and the Android SDK command-line tools. The build also uses `curl`, `zip`, `unzip` and `shasum`.

Set `ANDROID_HOME` to your SDK directory. The default on macOS is `~/Library/Android/sdk`. From the repository root, install the Android packages and build the APK.

```sh
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
"$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" \
  'platforms;android-36' 'build-tools;35.0.0' 'ndk;28.2.13676358' 'cmake;3.22.1'
./Quest/build-apk.sh
```

The first build downloads the OpenXR loader, libogg and libvorbis and checks their hashes. Install **`Quest/build/USP-VR.apk`** with [SideQuest Desktop](https://sidequestvr.com/setup-howto) or ADB.

```sh
adb install -r Quest/build/USP-VR.apk
adb logcat -s USP-VR
```

Local builds share the release package name, `io.github.aiexr.uspvr`. A debug key cannot update a release installation. Use a separate headset for development if you already have release saves.

For updates, reuse the same signing key. The script uses `~/.android/debug.keystore` if present. Otherwise it creates `Quest/build/test.keystore`. If Android reports a signature mismatch, check which key signed the installed app. Uninstalling deletes its local data.

## Run the tests

The C++ tests exercise gameplay and input. The Java tests cover song imports and search. Both run without a headset.

```sh
cmake -S Quest -B Quest/build/host
cmake --build Quest/build/host -j4
ctest --test-dir Quest/build/host --output-on-failure
javac --release 11 -d Quest/build/host Quest/Romaji.java Quest/SongFiles.java Quest/tests/SongFilesTest.java
java -cp Quest/build/host dev.uscvr.rhythm.SongFilesTest
```

## Source archive

Run `python3 Quest/package-source.py` to create `Quest/build/USP-VR-source.zip`. CI extracts that ZIP before testing and building. If a file is missing in CI, check [source-files.txt](../Quest/source-files.txt).

## Sign a release

Increase `versionCode` and update `versionName` in [AndroidManifest.xml](../Quest/AndroidManifest.xml). Set `USCVR_KEYSTORE` to the absolute path of the release keystore outside Git and `USCVR_KEY_ALIAS` to its alias. Enter the password when prompted.

```sh
./Quest/build-apk.sh --release
python3 Quest/verify-apk.py Quest/build/USP-VR-release.apk
"$ANDROID_HOME/build-tools/35.0.0/apksigner" verify --print-certs Quest/build/USP-VR-release.apk
```

Compare the certificate SHA-256 with the previous release. Test an in-place update on Quest before uploading the signed file as **USP-VR.apk**. The build packages the [licenses and credits](../THIRD_PARTY_NOTICES.md) under `assets/licenses/`.

## Where to change things

USP VR uses the chart reader, playback, scoring and gauge from [USC at 6c3a33f](https://github.com/Drewol/unnamed-sdvx-clone/tree/6c3a33f9c66460f13934df034dca7ae3f9a130f9). [Quest/usc/CMakeLists.txt](../Quest/usc/CMakeLists.txt) lists the sources compiled for Quest.

- [Engine.cpp](../Quest/src/Engine.cpp) connects USC to the VR game. [Audio.cpp](../Quest/src/Audio.cpp) keeps chart time in sync with playback.
- [Android.cpp](../Quest/src/Android.cpp) handles OpenXR, Touch input and saves. [Gamepad.hpp](../Quest/src/Gamepad.hpp) handles USB bindings.
- [SongFiles.java](../Quest/SongFiles.java) scans and decodes imports. [Romaji.java](../Quest/Romaji.java) indexes Japanese readings.
- [Scene.cpp](../Quest/src/Scene.cpp) draws the menus and lanes. [Arcade.cpp](../Quest/src/Arcade.cpp) projects the lanes onto the cabinet screen.
