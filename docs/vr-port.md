# VR port notes

Base: [Drewol/unnamed-sdvx-clone](https://github.com/Drewol/unnamed-sdvx-clone), commit `6c3a33f9c66460f13934df034dca7ae3f9a130f9` on upstream `develop`.

## Standalone Quest build

Run from the repo root on macOS or Ubuntu with a C++ compiler, CMake 3.18+, Python 3.9+, curl, zip, unzip, shasum, a JDK (tested with 21), Android platform 36, Build Tools 35.0.0, Android CMake 3.22.1 and NDK 28.2.13676358. The SDK defaults to `~/Library/Android/sdk`. Set `ANDROID_HOME` or `ANDROID_NDK_HOME` to override its location or NDK. The first build fetches the Khronos OpenXR 1.1.49 AAR from Maven Central and [Xiph’s libogg and libvorbis sources](https://xiph.org/downloads/). It verifies the SHA-256 of each download.

```sh
./Quest/build-apk.sh
```

The output is `Quest/build/USP-VR.apk`, package `dev.uscvr.rhythm`. The build targets arm64, Android API 34 with minimum 32, and [Meta's supported Khronos loader path](https://developers.meta.com/vr/documentation/native/android/mobile-openxr/). The local test build uses the Android debug key, falling back to a generated test key in the ignored build directory. Keep the same key for in-place updates. GitHub test builds may use different keys. If Android rejects an update because the signatures differ, uninstalling the previous build erases local settings and scores.

[SideQuest Desktop](https://sidequestvr.com/setup-howto) can install a local APK. A public listing requires separate distribution and review. This repo contains no release key or published app link. The APK includes USC's MIT notice, OpenXR and Android notices, and the font licenses for Chakra Petch, Russo One and Noto Sans CJK JP. The [music credits](../THIRD_PARTY_NOTICES.md#music-and-artwork) ship in the APK. `Quest/Elise.pcm` contains 48 seconds of signed 16-bit little-endian mono audio at 48 kHz. `Music.cpp` prepends four count-in clicks and checks the sample count against the chart.

### Packaging and signing

Run `python3 Quest/package-source.py` to produce `Quest/build/USP-VR-source.zip`. It contains only the files listed in `Quest/source-files.txt`, including the engine files needed by Quest. Add new build inputs there. CI builds from the extracted ZIP. The default GitHub source archive of the full desktop fork is a different artifact.

For a release candidate, set `USCVR_KEYSTORE` to the absolute path of a keystore outside the checkout and `USCVR_KEY_ALIAS` to the signing alias. Run `./Quest/build-apk.sh --release` and enter passwords at the prompts. Only use a newly verified `Quest/build/USP-VR-release.apk` from a successful build. Protect and back up the signing key. Keep the application ID and signing identity stable and increase versionCode before each update. See [Android signing](https://developer.android.com/studio/publish/app-signing).

For updatable GitHub test builds, set the Actions secret `USP_VR_TEST_KEYSTORE_BASE64` to a base64-encoded **dedicated test keystore** with the Android debug alias `androiddebugkey` and default test password `android`. Keep a backup and never use a personal or release key here. Only main pushes and manual main builds use it. Compare the certificate SHA-256 digests in the build summaries before updating. Without the secret each fresh runner signs with a temporary key. Adding a key later cannot update installs signed with a different key.

The build compares the pinned notices with the SDK and checks the packaged files, signature and ZIP alignment. Review license changes with every dependency upgrade. Verify on a real headset before distribution. The screenshots in the README and controls guide use the game scene, font atlas and shaders with a desktop OpenGL profile and simulated controller poses.

## Engine and platform boundary

- `Quest/usc/CMakeLists.txt` compiles selected USC sources with `USC_HEADLESS` and `USC_UTF8_CHARTS_ONLY`. The desktop app retains its normal config, SDL input, replay files, legacy encoding support and SoundTouch pitch shifting.
- `Quest/src/Arcade.cpp` draws the room and cabinet. A fixed perspective projection puts the highway on one plane before the per-eye transforms. Point input inverts that projection at the strike line. Both views use the same chart time and scoring session.
- `Quest/src/Gamepad.hpp` binds one button device and two joystick axes. A keyboard interface can supply buttons separately from the axes. The native event loop passes historical motion samples in order. Buttons latch short taps until the next frame. The Quest menu routes buttons and lasers independently. Knobs use USC’s relative axis wrap, dead zone and sensitivity calculation before entering the Knob scoring path. The app saves the binding with Android device descriptors and looks up the current device IDs on launch and resume.
- `Quest/src/Engine.cpp` loads UTF-8 KSH through USC's memory reader. The renderer consumes note and laser geometry from the parsed chart. The chart and tutorial run BeatmapPlayback, Scoring and GaugeNormal. Wrist, Arc and Point skip the initial automatic snap. Arc and Point acquire nearby laser targets and release them at a slightly wider distance. Fast Arc swipes use measured hand velocity and chart direction. Point projects both aim rays onto the strike line plane. Dial and Knob use the original relative encoder logic for wrist roll and tabletop turns respectively.
- `Quest/src/Audio.cpp` derives song time from the playback cursor and AAudio timestamps. Practice uses a fractional source cursor for both sound and chart time. The preview seeks past the count-in, while a practice run plays the four clicks before the selected beat. The callback uses the gate, bitcrusher, peaking filter and limiter from USC. `Quest/src/Effects.cpp` handles the DSPs used by Elise. Other chart effects, desktop skins, replay files, multiplayer and a PCVR launcher are outside the current build.
- `Quest/Romaji.java` indexes Japanese readings on the scan worker and caches them with each chart header. The [UniDic word list](../Quest/build-readings.py) and [license](../Quest/licenses/UniDic.txt) ship in both the source archive and APK.
- `Quest/SongActivity.java` extends NativeActivity for the Android document picker, MediaExtractor and MediaCodec. `Quest/SongFiles.java` handles bounded extraction, local indexing and conversion to mono 48 kHz PCM. Full Ogg Vorbis loads use libvorbisfile. Other formats and short previews use Android’s decoder. Song select loads visible jackets into a 16-tile atlas. A separate worker decodes short previews and drops stale selections. After 650 ms on an imported song, the library worker starts decoding the recording in the background. A 128 MiB cache shares decoded audio between difficulties and across launches. A manual rescan clears it. The ten-minute limit still applies. A confirmed load survives pointer drift. Back, scrolling away or choosing a different song cancels it. A 2-second lead-in precedes the audio. USC uses the KSH offset, BPM and meter changes. The grid and gate effect follow USC timing points. Subdivisions that do not fit USC’s 240 ticks per quarter note are rejected.
- `Quest/src/Android.cpp` handles the OpenXR session, controller actions, haptics, local settings and the per-chart play log in internal storage. `Scene.cpp` and `Renderer.cpp` draw the world-space menus, note highway and controller effects. The settings file keeps global values on its first line and chart ID and speed pairs on subsequent lines. The app requests optional Quest hand tracking. In Arcade mode, OpenXR supplies joint poses when Touch tracking is unavailable. Joint coordinates stay in memory on the headset. The app does not request camera access.

## Checks

```sh
cmake -S Quest -B Quest/build/host
cmake --build Quest/build/host -j4
ctest --test-dir Quest/build/host --output-on-failure
javac --release 11 -d Quest/build/host Quest/Romaji.java Quest/SongFiles.java Quest/tests/SongFilesTest.java
java -cp Quest/build/host dev.uscvr.rhythm.SongFilesTest
```

The host tests cover menu inputs, hand mapping, calibration, speed changes, synchronized Arc geometry, magnetic capture and release, directional swipes, independent aim rays, USC scoring and DSP output, simulated plays at 72/90/120 Hz, pause, tracking loss and retry. On the headset, check both eyes, actual audio timing, left and right rolls, losing and regaining focus, and the feel of the 3D paths. Filter Android logs by the `USP-VR` tag for session, mode and result events.

On Quest, interrupt each controller in turn during the opening buttons and during a laser. Check that the song stops once, the pause panel explains recovery, and you can still reach Restart and Song select with either remaining controller. Keep a button held on the missing controller while testing both exits. Restore tracking with a menu control held and check that it cannot activate on its own. Interrupt the right-trigger hold at 13.5 seconds and the A hold at 15.5 seconds. Keep each note held and press B after recovery. Listen for a single continuation at the same beat and check for unchanged combo, no stray hits and no change of hand center. Repeat after a second interruption.
