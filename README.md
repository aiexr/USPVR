# USP VR

Play K-Shoot MANIA charts on Meta Quest with two Touch controllers. USP VR started as a fork of [Unnamed SDVX Clone (USC)](https://github.com/Drewol/unnamed-sdvx-clone) by Guus Waals, Emil Draws and [the USC contributors](https://github.com/Drewol/unnamed-sdvx-clone/graphs/contributors).

<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/dial.mp4"><img src="docs/gameplay/dial.webp" width="32%" alt="Turning the right controller to follow the pink laser in Dial mode"></a>
<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/fx.mp4"><img src="docs/gameplay/fx.webp" width="32%" alt="Hitting BT notes and holding the orange FX notes"></a>
<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/slams.mp4"><img src="docs/gameplay/slams.webp" width="32%" alt="Playing blue laser slams and a pink sweep to reach a 357 chain"></a>

## Features

- Arcade cabinet or immersive lanes
- Adjustable note speed for one chart or your whole library
- [Five laser modes](docs/controls.md#laser-controls) with adjustable aim assist
- Practice from any point at 50–150% playback speed
- Local scores, personal bests and a timing breakdown by note type
- Favorites, difficulty filters and romaji search for Japanese songs
- Display refresh rates up to **120 Hz** on supported headsets
- Experimental [hand tracking](docs/controls.md#hand-tracking) and [USB controller support](docs/controls.md#usb-gamepad)
  - [GAMO2 FAUCETWO and FAUCETWO+ setup](docs/controls.md#gamo2-faucetwo)

<a href="docs/images/arcade.png"><img src="docs/images/arcade.png" width="49%" alt="Arcade mode with the track on the cabinet screen"></a>
<a href="docs/images/arc.png"><img src="docs/images/arc.png" width="49%" alt="Immersive mode with the lanes extending into the room"></a>

## Install on Quest

1. Download **USP-VR.apk** from [GitHub Releases](https://github.com/aiexr/uspvr/releases).
2. [Set up SideQuest Desktop](https://sidequestvr.com/setup-howto), connect your Quest over USB and allow USB debugging.
3. Install the APK in SideQuest. Open **Library → Unknown Sources → USP VR** on the headset.

### Update on Quest

Download the new APK from [Releases](https://github.com/aiexr/uspvr/releases) and install it over the previous release in SideQuest. **Keep the app installed** to preserve your songs, scores and settings.

The first release installs alongside older test builds. Those saves stay with the test build. Copy your songs into the release folder below.

## Add songs

USP VR includes *Elise*, *Undertow* and *Switchyard*. After the first launch, copy your USC `songs` folder into `Android/data/io.github.aiexr.uspvr/files/` on the headset. Choose **Get Songs → Scan folder**.

For a single song, choose **Get Songs → Import files** and select a ZIP or the `.ksh` file and its audio together.

[Player guide](docs/controls.md) · [Build from source](docs/vr-port.md#standalone-quest-build) · [MIT license](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## LLM disclosure

6.3 Astra was used to generate code for USP VR.
