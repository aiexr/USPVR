# USC VR

Play *Afterglow* on a standalone Meta Quest with two Touch controllers. Tap six buttons in time, hold long notes, and steer two lasers through a 3D track. This experimental VR adaptation uses [USC](https://github.com/Drewol/unnamed-sdvx-clone) for chart playback, scoring and audio effects.

<p>
  <img src="docs/images/ready.png" width="49%" alt="Full mix setup with Arc selected">
  <img src="docs/images/arc.png" width="49%" alt="Following the cyan and pink ribbons in Arc mode">
</p>

*Single-eye views rendered on desktop from the game with simulated controller input.*

## Install on Quest

The APK targets Quest 2, Pro, 3 and 3S. Hardware testing across these models is still pending.

1. Sign in to GitHub and open the [successful Quest builds](https://github.com/aiexr/uspvr/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess). Open the newest run, download **USC-VR-Quest-test** under **Artifacts**, and unzip it. Builds expire after 14 days. You can also [build the APK](docs/vr-port.md).
2. Enable developer mode, connect the headset by USB, and allow USB debugging in the headset. Use the APK installer in [SideQuest Desktop](https://sidequestvr.com/setup-howto) to install **USC-VR.apk**.
3. Open **Unknown Sources** in the headset library and choose **USC VR**.

Test builds can use different signing keys. If Android rejects an update because the signatures differ, uninstalling the old build will erase local settings and scores. Build locally with the same key to keep them across updates.

## Play your first song

Aim with the right controller and pull the trigger, or move the left stick and press **A**. Press **B** to go back or pause.

Choose **Play → Practice → Start Practice** for an 18-second button warm-up. After the four-count, squeeze the left grip when the first note reaches the white line. Hold long notes to the end.

| Left outer | Left inner | Right inner | Right outer | Left FX | Right FX |
| --- | --- | --- | --- | --- | --- |
| Left grip | Left trigger | Right trigger | Right grip | X | A |

Choose **Full mix** for all 50 seconds. On **Get ready**, press **X** to change laser mode or choose **Rehearse lasers**. In **Arc**, move your hands along the ribbons. In **Point**, aim at the strike line. Follow cyan with your left hand and pink with your right.

Click either stick to recenter. Flick the left stick sideways before starting or while paused to change note speed. See the [controls guide](docs/controls.md) for wrist controls and audio calibration.

The demo includes one song. Custom song imports and PC VR are unavailable. There’s no store listing or stable release yet.

[MIT license](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)
