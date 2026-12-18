# USC VR

A standalone Quest rhythm game built from USC. Play the original track *Afterglow* with two Touch controllers. Start with a short button-only Practice run, then try the full chart with lasers.

The Quest app uses USC's KSH parser, beatmap playback, scoring, normal gauge and audio effects. OpenXR handles the headset and controllers. The original desktop build is still at the repository root.

## Play on Quest

### 1. Get the APK

USC VR uses a locally built Android app package (APK). No public download or SideQuest listing is confirmed. If you already have a trusted local build of `USC-VR.apk`, skip to installation.

To build from a fresh checkout on macOS, install:

- A JDK (tested with Java 21)
- Android SDK platform 36 and Build Tools 35.0.0
- Android CMake 3.22.1 and NDK 28.2.13676358

From the repository root, run:

```sh
./Quest/build-apk.sh
```

The first build downloads the OpenXR dependency and verifies its checksum. The finished APK is **`Quest/build/USC-VR.apk`**.

See the [Quest build and port notes](docs/vr-port.md) for SDK locations, configuration and signing details.

### 2. Install with SideQuest

1. Enable developer mode on your Quest and install [SideQuest Desktop](https://sidequestvr.com/setup-howto) on your computer.
2. Connect the headset to your computer with a USB data cable.
3. Put on the headset and authorize USB debugging when prompted.
4. Open SideQuest Desktop and wait for it to recognize the headset.
5. Use the APK installer to select `Quest/build/USC-VR.apk` and wait for installation to finish.

SideQuest installs the local file directly. You don't need to search its store for USC VR.

### 3. Launch and navigate

In the headset's app library, open **Unknown Sources** and select **USC VR**. Have both Touch controllers ready.

| Menu action | Control |
| --- | --- |
| Point and select | Aim with the right controller and pull the right trigger |
| Move through choices | Flick the left stick up or down for one row, or hold to scroll |
| Select the highlighted choice | Press A |
| Go back | Press B |
| Pause during a song | Press B |

Reverse the stick to change direction immediately. Let it return to center after opening a menu. Going back highlights the item you came from.

### 4. Start with Practice

Try **How to play** to see all six controls light up without scoring. Tap the outlined keys, hold until the bar fills, or press a pair together for a chord. Release all buttons to advance. Flick the left stick left or right to switch exercises, up to repeat, or down to open **Practice** on **Get ready**. Press **B** to return home.

1. Choose **Play → Practice** for an 18-second button-only run, including the count-in. There are no lasers in Practice.
2. On **Get ready**, check for **Practice / 18 sec / Buttons only**. Rest both hands comfortably and select **Start Practice**.
3. Watch the four-beat countdown above the lanes. The last count turns cyan. Press **left grip** when the first note reaches the white line, then follow the remaining notes.

The four main lanes are arranged from left to right. Gold notes use the FX buttons.

| Lane | Left outer | Left inner | Right inner | Right outer | Left FX | Right FX |
| --- | --- | --- | --- | --- | --- | --- |
| Control | Left grip | Left trigger | Right trigger | Right grip | X | A |

Hold long notes through the end. Above the lanes, your score is on the left, combo and latest judgment in the center, and gauge on the right. **CRITICAL** is a precise hit, **NEAR** a less precise hit, and **ERROR** a miss. The white gauge marker shows the 70% clear threshold.

### 5. Play Full mix

From the Practice results, choose **Song select → Full mix** for the 50-second *Afterglow* chart. From the home menu, choose **Play → Full mix**.

1. On **Get ready**, aim at a laser mode and pull the right trigger, or press **X** to cycle through the five modes. The filled tile marks the active mode. The preview bars show your left controller in cyan and your right in pink.
2. Try the movements described below. Check for **Full mix / 50 sec / Buttons + two lasers**, rest your hands comfortably and select **Start Full mix**.
3. Play the opening buttons after the four-beat count-in. The first lasers arrive at **18 seconds**. Follow cyan with your left hand and pink with your right.
4. At **34 seconds**, watch for buttons and lasers together. Keep tracing while you hit the notes.

## Rehearse before starting

On **Get ready** for either chart, choose **Rehearse lasers**. Match the cyan left dot and pink right dot to their rings. Start with the left hand, then the right, then reverse both together. The eight-second exercise has no score and doesn't start the song.

Press **A** to repeat at any time, **X** to try the next mode, or **B** to return to **Get ready** with the same chart and mode. Click either stick to center your hands. Practice itself remains buttons only.

## Laser controls

**Settings** and **Get ready** share the same mode. Highlight the row of five tiles and press **A** to cycle, or point and select a tile directly. In **Settings**, you can also flick the left stick sideways on that row. In Practice, the lasers are for preview and rehearsal only.

- **Wrist** maps each wrist angle to an absolute position. Roll back to neutral to return to the center.
- **Dial** uses the direction and amount of each wrist roll with USC's knob assist. You can keep rolling past the preview edge.
- **Arc** uses controller positions. Start with your hands apart in front of you. Follow each raised ribbon sideways and upward with the matching hand. Notes and ribbons at the same chart time share the same depth. Match position and height at the strike line. On fast turns, swipe in the direction of the ribbon for extra reach.
- **Point** uses both controllers as pointers. Aim left at cyan and right at pink where each ribbon meets the white line. No button is needed for tracing. Keep the triggers and grips free for notes.
- **Knob** turns each laser like a tabletop knob. Keep your hands in place and twist around a vertical axis. Looking down, turn clockwise to move right or counterclockwise to move left.

In Arc and Point, a nearby ribbon glows. Your marker snaps onto it with a short pulse. A **diamond** beside the ribbon means you're holding it. Follow the arrow as it changes direction. The diamond disappears as soon as you release, even if the ribbon is still close enough to glow.

To change where you aim, choose **Settings**, select the **Point** tile, then flick the left stick sideways on **Laser Height**. The white line and ribbons move together in 5 cm steps, up to 15 cm above or below the default. **Reset Height** restores the original position.

## Recenter and adjust comfort

Open **Settings → Menu comfort** to preview the menus from your seated or standing position. Select **Distance** (145–195 cm) or **Scale** (90–110%), then flick the left stick sideways or point at **−** or **+** and pull the right trigger. **Save** keeps the preview. **Cancel** or **B** restores the previous view. **Reset preview** returns to 165 cm and 100% until you save or cancel. These controls do not move the note highway.

Rest both hands comfortably and **click either thumbstick** or press **Y** once. Both controllers pulse and **Hands centered** appears briefly with a cyan and pink bar. This works in Get ready, laser rehearsal, during play and while paused. The song and score carry on without restarting.

Arc aligns both hands to the same strike line. Point keeps your aim and selected laser height. Centering does not move the menus or change your laser mode. Start preserves a center you set in the preview.

If controller tracking drops, the song pauses with your score and combo intact. Bring both controllers back into view before resuming or recentering. Select **Resume** or press **B**. If you're holding a long note, keep holding it and press **B** after tracking returns. If B was already down, release it first.

With just one controller tracked, you can still choose **Restart** or **Song select**. Use the right pointer and trigger, or the left stick and **X**.

Flick the left stick sideways on **Get ready** or **Paused** to adjust note speed from 50% to 250%. The audio and judgment windows stay fixed.

**Settings** also controls wrist range, dead zone and laser mode.

### Calibrate audio timing

Choose **Settings → Calibrate timing → Start metronome**. Listen for four clicks, then tap **A** once per click for eight beats. Release A between taps. If fewer than six taps agree, try again.

Review the suggested offset. Negative values compensate for early taps; positive values compensate for late taps. **Apply offset** saves it for both charts. **B** cancels without changing your offset. To remove a correction, choose **Reset to zero → Apply offset**. You can also flick the left stick sideways on **Calibrate timing** to adjust manually in 10 ms steps.

## More information

- [Quest build and port notes](docs/vr-port.md)
- [Upstream license](LICENSE.md)
