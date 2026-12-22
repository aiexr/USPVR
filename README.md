# USP VR — Unnamed Shoot Project VR

USP VR started as a fork of [Unnamed SDVX Clone (USC)](https://github.com/Drewol/unnamed-sdvx-clone) by Guus Waals, Emil Draws and [the USC contributors](https://github.com/Drewol/unnamed-sdvx-clone/graphs/contributors).

USP VR is an open-source rhythm game for standalone Meta Quest, inspired by K-Shoot MANIA. In **Immersive**, the lanes run up to your hands. In **Arcade**, you play on a portrait monitor with a six-button deck and two knobs. Check **Arcade** below the main menu logo to switch to the cabinet.

<img src="docs/images/arcade.png" width="49%" alt="Arcade view with Elise running on the cabinet monitor"> <img src="docs/images/arc.png" width="49%" alt="Immersive view with both Arc lasers active">

Play your own KSH charts or try the three included tracks. *Elise* starts at 120 BPM, *Undertow* shifts between 96 and 144, and *Switchyard* runs at 174. USC handles chart playback, judgments, the gauge and effects.

## Install on Quest

1. Open the [latest successful build](https://github.com/aiexr/uspvr/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess) while signed in to GitHub. Download **USP-VR-Quest-test** under **Artifacts** and unzip it.
2. Connect your Quest 2, Pro, 3 or 3S over USB. Allow USB debugging and install **USP-VR.apk** with [SideQuest Desktop](https://sidequestvr.com/setup-howto).
3. Launch **USP VR** from **Unknown Sources** in your headset library.

Test builds expire after 14 days and may use different signing keys. Uninstalling erases scores and imported songs. [Building and signing updates](docs/vr-port.md#standalone-quest-build)

## Add songs

Open **Get Songs → Import files** and select a song ZIP, or select a `.ksh` and its audio together. The audio filename must match the chart’s `m=` entry. If your headset has no file picker, [copy the folder over USB](docs/controls.md#add-songs) and select **Scan folder**.



## Controls

| | Left Touch | Right Touch |
| --- | --- | --- |
| Grip | BT-A | BT-D |
| Trigger | BT-B | BT-C |
| Face button | X · FX-L | A · FX-R |
| Motion | VOL-L | VOL-R |

Select **Play** to [search, filter or sort](docs/controls.md#song-search). Choose a chart to see its radar and your local best. Use either stick to move through the options, **A** to select, **X** to cycle laser modes and **B** to go back or pause. Click either stick to recenter.

**Practice** lets you scrub through the song by ear and play from there at 50–150% speed. Pitch follows tempo. Practice runs stay out of local scores.

To change **note speed** during play, press **Menu** on the left controller. Watch the chart preview, adjust with the left stick, then choose **Set for this chart** or **Set for all charts**. This only changes how fast notes scroll.

**Tutorial** walks you through all five laser modes. **Settings → Laser assist** adjusts how strongly your markers snap to the ribbons.

<img src="docs/images/songs.png" width="49%" alt="Elise with the skill radar and a simulated personal best"> <img src="docs/images/results.png" width="49%" alt="Timing and note types from a simulated play">

### USB controllers · experimental

For a controller in gamepad mode with analog knobs, select **Settings → Controller input → Bind gamepad**. Follow the prompts, then choose **Buttons** and **Lasers** separately. Set **Analog sens.** while watching the two knob markers. [Setup and limitations](docs/controls.md#usb-gamepad)

[Laser modes and calibration](docs/controls.md) · [MIT license](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
