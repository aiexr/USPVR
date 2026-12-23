# Controls

| Lane | BT-A | BT-B | BT-C | BT-D |
| --- | --- | --- | --- | --- |
| Quest Touch | Left grip | Left trigger | Right trigger | Right grip |

**FX-L** on X · **FX-R** on A · **Pause / resume** on the left Menu button

In menus, point and pull the right trigger, or use the left stick and **A**. **B** goes back.

## Laser controls

Left hand for cyan, right hand for pink. Press **X** before starting a chart to cycle modes.

| Mode | Gesture |
| --- | --- |
| Dial (default) | Roll your wrist. Stop turning to hold the cursor in place. |
| Wrist | Hold the angle. Returning your wrist to neutral centers the cursor. |
| Knob | Twist like a tabletop knob. Clockwise moves right. |
| Arc | Move sideways in Arcade. In Immersive, follow the height too. Swipe through sharp turns. |
| Point | Aim where the laser crosses the judgment line. |

Click either stick or press **Y** to recenter Wrist, Arc or Point.

In Arc and Point, a glow means you’re close. A diamond means you’re on target. Adjust the snap under **Settings → Laser assist**.

## Song select

Scroll with either stick. The arrows skip five songs. Select a song, move sideways to choose a difficulty, then press **Continue**.

**Search** accepts romaji. Both `tokyo` and `toukyou` find `東京`. A star saves every difficulty to **Favorites**.

<details>
<summary>Reading the radar</summary>

**Notes** and **Peak** measure average and peak button density. **Tsumami** measures time on lasers. **One-hand** counts button presses during a single laser. **Hand-trip** counts those on the same side as the laser. **Tricky** measures fast repeats and timing changes.

</details>

## Note speed

Pause and select **Note speed**. Move the left stick sideways to preview the scroll speed (default 4.0×).

- **Set for this chart** saves the speed for one difficulty.
- **Set for all charts** replaces all saved speeds with this one.

To change the default and keep individual chart speeds, use **Settings → Note speed** from the main menu.

## Practice

Select **Practice** before starting a chart. Drag the timeline with the right trigger to listen, or move the left stick sideways to seek in one-second steps.

Choose **Playback speed** (50–150%) and **Start practice**. **Menu → Restart** returns to the same spot. Practice scores aren’t saved.

## Scores

On the chart screen, open **Scores** and point at a run to see its judgments, laser mode, assist, note speed and playback rate.

<details>
<summary>Judgments and timing</summary>

The clear line is 70%. **SUPER** (within ±20.8 ms on taps) and **CRITICAL** award full points. **NEAR** gives partial credit. **ERROR** breaks the chain.

**CHIP** counts taps. **LONG** and **TSUMAMI** count hold and laser ticks. Successful ticks count as SUPER. Only taps get an early or late breakdown. Missed taps count as late.

</details>

## Timing and display

- **Settings → Calibrate timing → Start metronome**. Wait four clicks, tap **A** on the next eight, then choose **Apply offset**.
- Uncheck **Arcade** on the main menu for Immersive.
- **Settings → Display** adjusts screen distance, deck position, tilt, roll, chain height and refresh rate.
- **Settings → Menu comfort** moves and resizes the menus separately.

## Hand tracking

Experimental, Arcade only. Enable hand tracking on Quest and put down both controllers.

- Pinch with your right hand to select or your left to go back.
- Tap a key and lift your finger between hits. Gray fingertips can’t press keys.
- In Dial or Knob, pinch the rim or drag a fingertip around it.
- Press the amber button to pause.

To use menu pinches without hitting keys, turn off **Settings → Controller input → Finger presses**.

## USB gamepad

Experimental. Connect in HID joystick mode before launch. Each knob needs a separate analog axis that wraps around as you turn.

Open **Settings → Controller input → Bind gamepad** with Touch. Press each button when prompted, then turn each knob clockwise, one at a time. You can pair USB **Buttons** with Touch **Lasers**.

| Action | Controller |
| --- | --- |
| Move up / down | BT-A / BT-D |
| Decrease / increase | BT-B / BT-C |
| Select / back | START / FX-L |
| Pause | Tap START |
| Scroll while paused | Turn either knob |
| Change note speed mid-song | Hold START and turn VOL-L |

If a knob moves backward, set **VOL-L** or **VOL-R** to **Reversed**. Increase **Analog sens.** for faster turns or **Analog dead zone** to reduce drift.

### GAMO2 FAUCETWO

On the [FAUCETWO](https://www.gamo2.com/en/product/faucetwo/) or [FAUCETWO+](https://www.gamo2.com/en/product/faucetwo%2B/), press **START + FX-L + FX-R + BT-B** for HID Joystick mode before binding. Neither model has been verified on Quest.

<details>
<summary>Quest detects a keyboard</summary>

Bind D, F, J, K, C, M and Enter. If the knobs send mouse movement or keystrokes, press **A** on Touch at the knob prompt to keep the buttons and use Touch for lasers.

</details>

## Song imports

[USB and file picker instructions](../README.md#add-songs)

<details>
<summary>Copy a USC library with ADB</summary>

Launch USP VR once, then run this from your USC folder.

```sh
adb push songs /sdcard/Android/data/io.github.aiexr.uspvr/files/
```

Choose **Get Songs → Scan folder**. The scanner includes subfolders and skips duplicate charts.

</details>

<details>
<summary>A chart, jacket or audio file is missing</summary>

- Unzip packs before copying them over USB. **Import files** accepts a ZIP or the KSH, audio and jacket selected together.
- Check the first filename in `m=` and the image in `jacket=`. Paths are relative to the chart and must stay inside the library.
- Use UTF-8 or Windows-31J for KSH. Try Ogg Vorbis or 16-bit WAV for audio.
- Limits are 2 MiB per chart, 96 MiB and ten minutes per recording, 8 MiB per jacket and 192 MiB per extracted ZIP.

After edits, choose **Get Songs → Scan folder**. Changing a chart’s contents starts a new score record and resets its note speed.

</details>
