# USP VR · Quest notices

These credits cover the standalone Quest app and its source archive. The APK contains the texts under `assets/licenses/`. In the source tree see [Quest/licenses](Quest/licenses/), [LICENSE.md](LICENSE.md) and [Noto Sans CJK JP license](Quest/licenses/NotoSansCJKjp-OFL.txt).

## Game and text

- [USC](https://github.com/Drewol/unnamed-sdvx-clone/tree/6c3a33f9c66460f13934df034dca7ae3f9a130f9) by Guus Waals, Emil Draws and contributors. MIT, reproduced as LICENSE.md. This fork adapts the engine to standalone VR.
- The arcade room and OpenXR hand tracking adapt WashingVR’s procedural booth (ArcadeBooth.cs) and Quest input code (Quest/src/Android.cpp). Copyright (c) 2026 WashingVR contributors. [MIT license](Quest/licenses/WashingVR.txt).
- LineGraph derives from [masaka's KSH parser](https://github.com/kshootmania/legacy-cpp-ksh-parser/tree/e57032f4ace94e25de3b622976a807b5065192df). MIT, KSH.txt.
- Shared Timer and Transform include code by Jan de Graaf, ISC, jlib.txt. UTF8.cpp includes code by SegFault aka ErV, UTF8.txt.
- JSON for Modern C++ 3.6.1 by Niels Lohmann, MIT, JSON.txt. Includes work copyright (c) 2009 Florian Loitsch and copyright (c) 2008-2009 Bjoern Hoehrmann <bjoern@hoehrmann.de> under the MIT license.
- Japanese search uses a [word list](Quest/build-readings.py) derived from [UniDic 2.1.2](https://clrd.ninjal.ac.jp/unidic/back_number.html), copyright 2011–2013 The UniDic Consortium. [BSD license](Quest/licenses/UniDic.txt).
- [Chakra Petch Medium](https://github.com/google/fonts/tree/main/ofl/chakrapetch), copyright 2018 The Chakra Petch Project Authors. SIL Open Font License 1.1, ChakraPetch-OFL.txt.
- [Russo One](https://github.com/google/fonts/tree/main/ofl/russoone), copyright 2011–2012 Jovanny Lemonad. Reserved Font Name "Russo". SIL Open Font License 1.1, RussoOne-OFL.txt.
- [Noto Sans CJK JP Regular](bin/fonts/NotoSansCJKjp-Regular.otf), version 2.001, © 2014–2019 Adobe (http://www.adobe.com/). SIL Open Font License 1.1, NotoSansCJKjp-OFL.txt.

The source archive includes the unmodified fonts. The APK includes a generated glyph atlas and all three font licenses.

## Android runtime

- [Xiph.Org](https://xiph.org/downloads/) libogg 1.3.6 and libvorbis 1.3.7 (including libvorbisfile), BSD 3-Clause. See [libogg.txt](Quest/licenses/libogg.txt) and [libvorbis.txt](Quest/licenses/libvorbis.txt).
- [OpenXR SDK 1.1.49](https://github.com/KhronosGroup/OpenXR-SDK/tree/release-1.1.49), Khronos Group, Apache-2.0.txt. Copyright (c) 2017-2025 The Khronos Group Inc., 2017-2019 Valve Corporation and LunarG, Inc., 2019-2021 Collabora, Ltd., and 2016 Oculus VR, LLC. The unmodified Android loader includes JsonCpp (public domain or MIT, JsonCpp.txt), jnipp (MIT, jnipp.txt) and Android JNI wrappers (Boost Software License 1.0, android-jni-wrappers.txt).
- Android NDK 28.2.13676358. Native app glue is covered by native_app_glue.txt and Apache-2.0.txt. NOTICE and NOTICE.toolchain include runtime and toolchain notices, including LLVM and libc++. Both are stored as gzip files in source and plain text in the APK. The complete NDK notices also cover tools outside the app.

## Music and artwork

*Elise* is a USP VR arrangement of Ludwig van Beethoven’s *Für Elise*, WoO 59. The piano comes from [V. Gao’s performance, 18 July 2006](https://commons.wikimedia.org/wiki/File:FurElise.ogg), dedicated to the public domain under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The [original Ogg recording](https://upload.wikimedia.org/wikipedia/commons/7/7b/FurElise.ogg) has SHA-256 `8deefb57df989a2b53a6bdd3e59813b6c34d61dca666caa39e53fa9597b378e3`.

The edit in `Quest/Elise.pcm` excerpts and retimes the piano, rearranges phrases and adds percussion, bass, synths and delay. The project supplies its own KSH chart, tutorial, jacket, launcher icon and effects. No external chart packs or desktop skins ship in the Quest build.

*Switchyard* and *Undertow* are original USP VR tracks. [The composition script](Quest/compose.py) synthesizes their audio and writes the KSH charts. They use no external recordings, samples or charts. The APK includes the rendered PCM and KSH files. NumPy is only used to regenerate them during development.

The Quest release works offline. Imported charts, audio and jackets remain on the headset.

Project and product names belong to their respective owners. This is an independent project.
