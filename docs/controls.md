# USP VR controls

Point with the right controller and pull the trigger, or move the left stick and press **A**. **B** goes back. During a song, press **Menu** on the left controller to pause.

| Notes | Left hand | Right hand |
| --- | --- | --- |
| Outer BT lanes | Grip | Grip |
| Inner BT lanes | Trigger | Trigger |
| FX | X | A |
| Lasers | Cyan | Pink |

Hold long notes to the end. **Tutorial** walks through the buttons and all five laser modes in one chart.

[Song select](#song-select) · [Laser controls](#laser-controls) · [Practice](#practice) · [Note speed](#note-speed) · [Scores](#scores) · [Display](#display) · [Hand tracking](#hand-tracking) · [USB gamepad](#usb-gamepad) · [Song imports](#song-imports)

## Song select

Open **Play** and scroll with either stick. Stop on a song to hear a preview. The arrows below the list skip five songs at a time.

Select a song to see its difficulties. Move the stick sideways to compare levels, then choose **Continue**. **More** shows additional levels. If only one chart matches, it opens directly.

- **Folders** lists your packs. Choose **All folders** to see the whole library.
- Star a song to save all its difficulties under **Favorites**.
- **Search** matches title, artist and difficulty. Type Japanese names in romaji. Both `tokyo` and `toukyou` find `東京`. Some names have uncommon readings the dictionary may miss.
- **Sort & filter** lets you narrow the list by level or clear status and sort by title, artist, level, BPM, best score or play count. **Clear filters** also clears the search and folder selection. Your stars stay put.

The radar estimates each chart’s demands. **Notes** and **Peak** show average and peak button density. **Tsumami** measures time on lasers. **One-hand** counts button presses during a single laser. **Hand-trip** counts presses on the laser hand’s side. **Tricky** picks up fast repeats and timing changes.

## Laser controls

Choose a mode on the chart screen or press **X** to cycle through them.

| Mode | Movement |
| --- | --- |
| Dial (default) | Roll your wrist like a dial. Stop turning to leave the cursor in place. |
| Wrist | Roll to a position and hold it. Return your wrist to neutral to center the cursor. |
| Knob | Twist as if turning a knob on a desk. Clockwise moves right. |
| Arc | In Arcade, move your hands left and right. In Immersive, follow the ribbon’s height too. Swipe through sharp turns. |
| Point | Aim each controller where its ribbon crosses the judgment line. Keep the triggers free for notes. |

For **Wrist**, **Arc** or **Point**, rest your hands where you want them and click either stick or press **Y** to recenter. Dial and Knob only measure changes in rotation.

In Arc and Point, a glow means you’re close. A diamond means you’re holding the laser. Adjust **Settings → Laser assist** to change how strongly the cursor snaps to it. Set it to 0% for direct control. In Point, **Laser Height** moves the line you aim at.

## Practice

Choose **Practice** on the chart screen. Hold the right trigger and drag along the timeline to listen, or move the left stick sideways in one-second steps. The bars show where BT and FX notes start.

Set **Playback speed** from 50% to 150% and choose **Start practice**. Pitch follows playback speed. **Menu → Restart** repeats from your chosen position. **Menu → Practice** lets you change it. Practice runs don’t count toward your best score.

## Note speed

Press **Menu → Note speed** during a song. Move the left stick sideways to preview the scroll speed while the music is paused. The default is 4.0×. Changing it leaves the tempo and timing windows alone.

- **Set for this chart** saves the speed for this difficulty.
- **Set for all charts** replaces the default and **clears all individual speeds**.
- To keep individual speeds, change the default from **Settings → Note speed** instead.

## Scores

Open **Scores** on the chart screen. Point at a run to see its laser mode, assist, note speed, playback rate and judgments. Pull the trigger to keep it selected. Results compare your score with your previous best.

The white mark on the gauge is the 70% clear line. **SUPER** means a tap landed within ±20.8 ms. **CRITICAL** gives the same points. **NEAR** earns partial credit and **ERROR** breaks the chain.

**CHIP** counts taps. **LONG** and **TSUMAMI** count hold and laser ticks. Successful ticks count as SUPER. Only taps get an early or late breakdown. A tap you miss entirely counts as late.

If you consistently hit early or late, open **Settings → Calibrate timing → Start metronome**. Listen for four clicks, then tap **A** on the next eight. Choose **Apply offset** to save the correction.

## Display

Uncheck **Arcade** on the main menu to play in Immersive. Under **Settings → Display**, adjust **Track tilt** and **Chain height** in either view. Turn off **Track roll** to keep the lanes steady.

In Arcade, **Screen** moves the monitor. Look down while adjusting **Deck height** and **Deck distance** to put the keys within reach. To move or resize the menus separately, use **Settings → Menu comfort** and choose **Save**.

Leave **Refresh rate** on **Auto** or choose a rate your headset supports, up to 120 Hz. **Active display** shows the current refresh rate. Frame rate can be lower.

## Hand tracking

Experimental in Arcade. Enable hand tracking on Quest, put the controllers down and keep your hands in view. Point and pinch with your right hand to select. Pinch with your left to go back.

- Tap a key and lift your finger clear before tapping again. Gray fingertips can’t press keys. The amber button pauses the song.
- In Dial or Knob, pinch the rim of a knob or drag a fingertip around it. Lift to regrip.
- If you’re using a physical controller, turn off **Settings → Controller input → Finger presses** to prevent accidental hits. Menu pinches still work.

If tracking drops, bring both hands back into view before resuming. With Touch, keep any held notes pressed and press **B** to resume.

## USB gamepad

Experimental. Connect the controller in HID gamepad mode before launching USP VR. Each analog knob needs its own axis that wraps around as you turn.

1. With Touch, open **Settings → Controller input → Bind gamepad**.
2. Press the buttons as prompted. Turn only the requested knob clockwise. If a knob moves backward, set its **VOL-L** or **VOL-R** direction to **Reversed**.
3. Choose **Buttons** and **Lasers** separately. You can play BT and FX on the gamepad while using Touch for lasers. Use Touch for both during the tutorial.

Use **BT-A/D** to move up or down, **BT-B/C** to adjust, **START** to select and **FX-L** to go back. During play, hold **START** and turn **VOL-L** to change note speed for this chart. Tap **START** to pause, then turn either knob to scroll.

**Analog sens.** changes how far each turn moves the cursor. Increase **Analog dead zone** if the cursor drifts.

If Quest sees a keyboard, bind D, F, J, K, C, M and Enter. Press **A** on Touch at the knob prompt to keep those buttons and use Touch for lasers. Mouse movement and keys can’t supply analog rotation.

### GAMO2 FAUCETWO

On the [FAUCETWO](https://www.gamo2.com/en/product/faucetwo/) or [FAUCETWO+](https://www.gamo2.com/en/product/faucetwo%2B/), press **START + FX-L + FX-R + BT-B** together to switch to **HID Joystick** mode. Then follow the binding steps above. Quest compatibility is unverified for both models.

## Song imports

Follow [Add songs](../README.md#add-songs) for SideQuest or the file picker. To copy a library with ADB, launch the app once, then run this from your USC folder.

```sh
adb push songs /sdcard/Android/data/io.github.aiexr.uspvr/files/
```

Choose **Get Songs → Scan folder**. The scanner reads subfolders and skips duplicate charts.

### If a song is missing

- Unzip packs before copying them over USB. For **Import files**, pick a ZIP or select the chart, audio and jacket together.
- Check the first filename in `m=` and the image in `jacket=`. Both paths start at the chart’s folder and must stay inside the library. Try Ogg Vorbis or 16-bit WAV if audio won’t play.
- Save the KSH as UTF-8 or Windows-31J. Limits are 2 MiB per chart, 96 MiB and ten minutes per recording, 8 MiB per jacket and 192 MiB per extracted ZIP.
- Run **Scan folder** again to reread the files and check the skipped count.

Scores and note speeds follow the chart’s contents. Editing the file starts a new record. USC scores, collections, challenges and separate FX recordings stay on your computer. Custom effects, stops and camera commands other than tilt are ignored.
