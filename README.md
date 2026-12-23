# USP VR — Unnamed Shoot Project VR

USP VR started as a fork of [Unnamed SDVX Clone (USC)](https://github.com/Drewol/unnamed-sdvx-clone) by Guus Waals, Emil Draws and [the USC contributors](https://github.com/Drewol/unnamed-sdvx-clone/graphs/contributors).

USP VR is an open-source rhythm game for standalone Meta Quest, inspired by K-Shoot MANIA. Play KSH charts with two Touch controllers. Use the grips and triggers for BT, press X and A for FX, and roll your wrists to follow the lasers.

<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/dial.mp4"><img src="docs/gameplay/dial.webp" width="32%" alt="Turning the right controller to follow the pink laser in Dial mode"></a>
<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/fx.mp4"><img src="docs/gameplay/fx.webp" width="32%" alt="Hitting BT notes and holding the orange FX notes"></a>
<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/slams.mp4"><img src="docs/gameplay/slams.webp" width="32%" alt="Playing blue laser slams and a pink sweep to reach a 357 chain"></a>

*Click a clip to watch at 60 fps without sound.*

You start at an [arcade cabinet](docs/images/arcade.png) with six buttons and two knobs. Uncheck **Arcade** under the logo to bring the lanes right up to your hands in [Immersive](docs/images/arc.png).

Three tracks are included. *Elise* starts at 120 BPM, *Undertow* shifts between 96 and 144, and *Switchyard* runs at 174. USC handles chart playback, judgments, the gauge and effects.

## Install on Quest

1. Open the [latest successful build](https://github.com/aiexr/uspvr/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess) while signed in to GitHub. Download **USP-VR-Quest-test** under **Artifacts** and unzip it.
2. Connect your Quest 2, Pro, 3 or 3S over USB. Allow USB debugging and install **USP-VR.apk** with [SideQuest Desktop](https://sidequestvr.com/setup-howto).
3. Launch **USP VR** from **Unknown Sources** in your headset library.

## Update on Quest

**Keep USP VR installed.** Install the new APK in SideQuest or run [`adb install -r USP-VR.apk`](https://developer.android.com/tools/adb). Your settings, scores, favorites and songs stay on the headset.

Android requires the [same signing key](https://developer.android.com/studio/publish/app-signing). If you see `INSTALL_FAILED_UPDATE_INCOMPATIBLE`, keep your current version. Uninstalling erases your data.

GitHub test downloads expire after 14 days. Check the build summary before updating. A temporary key means that APK can’t update an earlier build. [Signing your own builds](docs/vr-port.md#packaging-and-signing)

## Add songs

Already play USC? Launch USP VR once, then copy your entire USC `songs` folder into `Android/data/dev.uscvr.rhythm/files/` on the Quest. Keep the packs, charts and audio together. Japanese titles and artist names work with both UTF-8 and Windows-31J charts. Open **Play** after restarting, or choose **Get Songs → Scan folder** if the game is running.

For individual songs, **Get Songs → Import files** accepts a ZIP or a `.ksh` and its audio together. [USB instructions and supported formats](docs/controls.md#add-songs)



## Controls

| | Left Touch | Right Touch |
| --- | --- | --- |
| Grip | BT-A | BT-D |
| Trigger | BT-B | BT-C |
| Face button | X · FX-L | A · FX-R |
| Motion | VOL-L | VOL-R |

**[Hand tracking](docs/controls.md#hand-tracking)** is experimental in Arcade. Put down both controllers, pinch with your right hand to select a chart and tap the cabinet keys with your fingers. Adjust deck height and distance in **Settings → Display**.

In **Play**, scroll with either thumbstick or point at a song to hear its preview. If it has multiple charts, choose a level on the right to see your best score and its [skill radar](docs/controls.md#song-select). Select **Continue** to open the chart.

Open **Folders** to browse a pack. Star a song to save all its difficulties under **Favorites**. [Search](docs/controls.md#song-search) also accepts romaji. Try `yozora` for `夜空` in your library.

**Dial** is the default. Roll your wrists to turn the knobs. Press **X** on the chart screen to cycle through [laser controls](docs/controls.md#laser-controls).

**Practice** lets you scrub through the song by ear and play from there at 50–150% speed. Pitch follows tempo. Practice runs stay out of local scores.

Press **Menu** on the left controller to pause. Choose **Note speed** to preview the scroll speed and save it for this chart or all charts.

**Tutorial** walks you through all five laser modes. **Settings → Laser assist** adjusts how strongly your markers snap to the ribbons.

<img src="docs/images/songs.png" width="49%" alt="Elise with the skill radar and a simulated personal best"> <img src="docs/images/results.png" width="49%" alt="Timing and note types from a simulated play">

### USB controllers · experimental

For a controller in gamepad mode with analog knobs, select **Settings → Controller input → Bind gamepad**. Follow the prompts, then choose **Buttons** and **Lasers** separately. Hold **START** and turn **VOL-L** to adjust note speed during play. Tap **START** to pause and turn either knob to scroll. [Setup and limitations](docs/controls.md#usb-gamepad)

[Laser modes and calibration](docs/controls.md) · [MIT license](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## LLM disclosure

6.3 Astra was used to generate code for USP VR.
