# USC VR

USC VR started as a fork of [Unnamed SDVX Clone (USC)](https://github.com/Drewol/unnamed-sdvx-clone) by Guus Waals, Emil Draws and [the USC contributors](https://github.com/Drewol/unnamed-sdvx-clone/graphs/contributors).

Play USC on a standalone Meta Quest. Use the grips and triggers for BT, X and A for FX, and each controller for a laser. USC handles KSH playback, judgments, gauge and effects.

The demo includes *Elise*, a 120 BPM edit of Beethoven’s *Für Elise*. You can play the full chart or just the opening BT and FX section. Custom song imports aren’t available yet.

<img src="docs/images/arc.png" width="49%" alt="USC VR gameplay in Arc mode with both lasers active"> <img src="docs/images/results.png" width="49%" alt="Results for a simulated perfect run of the full chart">

## Install on Quest

1. Open the [latest successful build](https://github.com/aiexr/uspvr/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess) while signed in to GitHub. Download **USC-VR-Quest-test** under **Artifacts** and unzip it.
2. Connect your Quest 2, Pro, 3 or 3S over USB. Allow USB debugging and install **USC-VR.apk** with [SideQuest Desktop](https://sidequestvr.com/setup-howto).
3. Launch **USC VR** from **Unknown Sources** in your headset library.

Test builds expire after 14 days and may use different signing keys. Uninstalling the app erases your scores. [Building and signing updates](docs/vr-port.md#standalone-quest-build)

## Controls

| | Left Touch | Right Touch |
| --- | --- | --- |
| Grip | BT-A | BT-D |
| Trigger | BT-B | BT-C |
| Face button | X · FX-L | A · FX-R |
| Motion | VOL-L | VOL-R |

Use either thumbstick to scroll through charts. Press **A** to select or **X** to see local scores for the highlighted chart. Results show how many points you gained or lost against your previous best.

On the setup screen, press **X** to change laser modes and move the left stick sideways to adjust note speed. Click either stick to recenter. **B** pauses.

**Tutorial** runs through all five laser modes in one chart. Adjust the pull under **Settings → Laser assist**.

[Laser modes and calibration](docs/controls.md) · [MIT license](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
