# USC VR

A standalone Quest rhythm game built from USC. The Quest app uses USC's KSH parser, beatmap playback, scoring, normal gauge and audio effects. OpenXR handles the headset and two Touch controllers. The original desktop build is still at the repository root.

## Play on Quest

1. Connect a developer-enabled headset to the computer, authorize USB debugging and open [SideQuest Desktop](https://sidequestvr.com/setup-howto).
2. Use the APK installer to select `Quest/build/USC-VR.apk`. Launch **USC VR** from **Unknown Sources** on the headset.
3. Choose **Play → Practice** for 18 seconds of buttons or **Play → Full mix** for the 50-second chart. Both play the original track *Afterglow*. The first lasers arrive at 18 seconds in Full mix.
4. Rest both hands comfortably and select **Start**. Play after the four-beat count-in.

Point with the right controller and pull the right trigger, or move the left stick up and down and press A. B goes back or pauses a song.

| Lane | Left outer | Left inner | Right inner | Right outer | Left FX | Right FX |
| --- | --- | --- | --- | --- | --- | --- |
| Control | Left grip | Left trigger | Right trigger | Right grip | X | A |

Press as a note reaches the white line. Hold long notes through the end. Gold notes use FX. The normal gauge clears at 70%.

## Lasers

On **Get ready**, press X to change modes. The preview bars show the left controller in cyan and the right in pink. **Click either thumbstick** to recenter both hands during play, in the preview or while paused. Y also works. A short pulse and "Hands centered" confirm the reset. The song keeps playing. If you center manually in the preview, Start preserves that position.

- **Wrist** maps each wrist angle to an absolute position. Roll back to neutral to return to the center.
- **Dial** uses the direction and amount of each turn with USC's knob assist. You can keep turning past the preview edge.
- **Arc** uses controller positions. Start with your hands apart in front of you. Follow each raised ribbon sideways and upward with the matching hand. Notes and ribbons at the same chart time share the same depth. Match position and height at the strike line. On fast turns, swipe in the direction of the ribbon for extra reach.
- **Point** uses both controllers as pointers. Aim left at cyan and right at pink where each ribbon meets the white line. No button is needed for tracing. Keep the triggers and grips free for notes.

In Arc and Point, a nearby ribbon glows. Your marker snaps onto it with a short pulse. Pull away to release it. Try Full mix at 34 seconds to read buttons and lasers together.

Flick the left stick sideways on **Get ready** or **Paused** to adjust note speed from 50% to 250%. The audio and judgment windows stay fixed. **Settings** also controls wrist range, dead zone, timing offset and laser mode. Positive timing offsets compensate for late hits.

See [Quest build and port notes](docs/vr-port.md) and the [upstream license](LICENSE.md).
