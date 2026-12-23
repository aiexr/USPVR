# USP VR

Play K-Shoot MANIA charts on Meta Quest with two Touch controllers. USP VR started as a fork of [Unnamed SDVX Clone (USC)](https://github.com/Drewol/unnamed-sdvx-clone) by Guus Waals, Emil Draws and [the USC contributors](https://github.com/Drewol/unnamed-sdvx-clone/graphs/contributors).

<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/dial.mp4"><img src="docs/gameplay/dial.webp" width="32%" alt="Turning the right controller to follow the pink laser in Dial mode"></a>
<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/fx.mp4"><img src="docs/gameplay/fx.webp" width="32%" alt="Hitting BT notes and holding the orange FX notes"></a>
<a href="https://github.com/aiexr/uspvr/raw/refs/heads/main/docs/gameplay/slams.mp4"><img src="docs/gameplay/slams.webp" width="32%" alt="Playing blue laser slams and a pink sweep to reach a 357 chain"></a>

The clips show gameplay in [Arcade mode](docs/images/arcade.png). Turn off **Arcade** on the title screen to [play without the cabinet](docs/images/arc.png).

## Install on Quest

1. Sign in to GitHub and open the [latest successful Quest build](https://github.com/aiexr/uspvr/actions/workflows/build.yml?query=branch%3Amain+is%3Asuccess). Under **Artifacts**, download **USP-VR-Quest-test** and unzip it.
2. [Set up SideQuest Desktop](https://sidequestvr.com/setup-howto), connect your Quest over USB and allow USB debugging.
3. Install `USP-VR.apk` in SideQuest. Open **Library → Unknown Sources → USP VR** on your headset.

### Update on Quest

**Keep USP VR installed** to preserve your songs, scores and settings. Install the new APK over the old one in SideQuest. Updates require the [same signing key](docs/vr-port.md#packaging-and-signing). Skip builds marked as using a temporary key.

## Play a song

Open **Play** and pick *Elise*, *Undertow* or *Switchyard*. Use either thumbstick to scroll. Choose a difficulty on the right, then select **Continue → Play**.

Use the grips for the outer BT lanes and the triggers for the inner lanes. Press **X** for FX-L and **A** for FX-R. In [Dial mode](docs/controls.md#laser-controls), roll your left wrist for the blue laser and your right for pink.

Press **Menu** on the left controller to pause and change **Note speed**. To slow down the song or start partway through, choose **Practice** before you play.

## Add songs

After the first launch, copy your USC `songs` folder into `Android/data/dev.uscvr.rhythm/files/` on the headset. Choose **Get Songs → Scan folder**.

For a single song, choose **Get Songs → Import files** and select a ZIP or the `.ksh` file and its audio together.

[Player guide](docs/controls.md) · [Build from source](docs/vr-port.md#standalone-quest-build) · [MIT license](LICENSE.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## LLM disclosure

6.3 Astra was used to generate code for USP VR.
