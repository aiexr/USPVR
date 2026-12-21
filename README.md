<p align="center"><img src="docs/images/launcher.svg" width="76" height="76" alt="USC VR app icon"></p>

# USC VR

Play [Unnamed SDVX Clone](https://github.com/Drewol/unnamed-sdvx-clone) on a standalone Meta Quest. Use the grips and triggers for notes, **X** and **A** for FX, and both hands to trace the lasers.

<img src="docs/images/arc.png" width="820" alt="Cyan and pink lasers approaching the strike line in Arc mode">

## Installation

You’ll need a Quest 2, Pro, 3 or 3S and two Touch controllers. The demo comes with one song, *Afterglow*. You can’t import your own charts yet.

1. Sign in to GitHub and open the [latest successful Quest build](https://github.com/aiexr/uspvr/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess). Download **USC-VR-Quest-test** under **Artifacts** and unzip it.
2. [Set up SideQuest Desktop](https://sidequestvr.com/setup-howto), connect your headset by USB and allow USB debugging. Install **USC-VR.apk** through SideQuest.
3. Open **Unknown Sources** in your Quest library and launch **USC VR**.

Test builds expire after 14 days. You can also [build the APK yourself](docs/vr-port.md#standalone-quest-build).

## Playing Afterglow

Point with the right controller and pull the trigger, or use the left stick and press **A**. Press **B** to go back or pause.

Choose **Play → Practice** to learn the four lanes. From left to right, they’re **left grip, left trigger, right trigger, right grip**. Hit the notes as they cross the white line.

For lasers, choose **Full mix** and try **Arc**. Follow cyan with your left hand and pink with your right. Click either stick to recenter. To try the motion before the song starts, choose **Rehearse lasers**.

[Controls and calibration](docs/controls.md) · [Build and signing](docs/vr-port.md)

## License

[MIT](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
