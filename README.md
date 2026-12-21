# USC VR

USC VR started as a fork of [Unnamed SDVX Clone (USC)](https://github.com/Drewol/unnamed-sdvx-clone) by Guus Waals, Emil Draws and [the USC contributors](https://github.com/Drewol/unnamed-sdvx-clone/graphs/contributors).

Play on a standalone Meta Quest with two Touch controllers. USC handles KSH playback, judgments, gauge and FX. The VR demo includes one chart, *Afterglow*. You can’t load your own songs yet.

<img src="docs/images/arc.png" width="49%" alt="USC VR gameplay in Arc mode with both lasers active"> <img src="docs/images/results.png" width="49%" alt="Results for a simulated perfect run of the full chart">

## Install on Quest

1. Open the [latest successful build](https://github.com/aiexr/uspvr/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess) while signed in to GitHub. Download **USC-VR-Quest-test** under **Artifacts** and unzip it.
2. Connect your Quest 2, Pro, 3 or 3S over USB. Allow USB debugging and install **USC-VR.apk** with [SideQuest Desktop](https://sidequestvr.com/setup-howto).
3. Launch **USC VR** from **Unknown Sources** in your headset library.

GitHub keeps each download for 14 days. [Build from source](docs/vr-port.md#standalone-quest-build)

## Controls

| | Left Touch | Right Touch |
| --- | --- | --- |
| Grip | BT-A | BT-D |
| Trigger | BT-B | BT-C |
| Face button | X · FX-L | A · FX-R |
| Motion | VOL-L | VOL-R |

Choose **Play → Full mix** for the complete chart with lasers. **Practice** is an 18-second button section.

**Tutorial** lets you try Wrist, Dial, Arc, Point and Knob. Flick the left stick sideways to switch lessons.

On the setup screen, **X** cycles laser modes and the left stick adjusts note speed. Click either stick to recenter. **B** pauses.

[Laser modes and calibration](docs/controls.md) · [MIT license](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
